#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# Copyright (c) 2026 Huawei Device Co., Ltd.
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
# http://www.apache.org/licenses/LICENSE-2.0
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
"""Reuse a complete ArkWeb checkout at its original logical build path.

Only content-identical source input timestamps are restored. Ninja state and
output timestamps are never rewritten. Every checkout gets a private mount
namespace and its own transferable Hvigor dependencies under out/.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import time

NAME = '.incremental-workspace.json'
SCRIPT = 'src/arkweb/build/incremental_workspace.py'
HAP_TARGETS = ['arkweb_prebuild_buildflags', 'arkweb_prebuild_mojom', 'ohos_nweb_hap']
# The group expands to every unit test target, so one seal covers coreut,
# allut, smokeut, preciseut and testtools.
UT_TARGETS = ['arkweb/build:arkweb_test_targets']
CAPTURE_TARGETS = {'w', 'p', 'ohos_nweb_hap'}
CAPTURE_UT_TARGETS = {'coreut', 'allut', 'smokeut', 'preciseut', 'testtools',
                      'arkweb/build/unittests:oh_core_unittests',
                      'arkweb/build/unittests:oh_base_unittests',
                      'arkweb/build/unittests:oh_smoke_unittests',
                      'arkweb/build/tools:arkweb_test_tools'}


def write_json(path, data):
    temporary = path.with_name(path.name + '.%d.tmp' % os.getpid())
    temporary.write_text(json.dumps(data, indent=2) + '\n')
    temporary.replace(path)


def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()


def directory_digest(path):
    entries = [(p.name, 'link:' + os.readlink(p) if p.is_symlink() else
                'directory' if p.is_dir() else 'file') for p in sorted(path.iterdir())]
    return hashlib.sha256(json.dumps(entries).encode()).hexdigest()


def identity(root):
    st = root.stat()
    return [Path('/proc/sys/kernel/random/boot_id').read_text().strip(),
            st.st_dev, st.st_ino]


VALUE_OPTIONS = {'-t', '-o', '-j', '-G', '-m'}
KNOWN_PRODUCTS = {'musl_64', 'rk3568', 'rk3568_64', 'x86_64'}


def request(arguments):
    target = ''
    output = ''
    product = ''
    index = 0
    while index < len(arguments):
        arg = arguments[index]
        if arg in VALUE_OPTIONS:
            if arg == '-t':
                target = arguments[index + 1] if index + 1 < len(arguments) else ''
            elif arg == '-o':
                output = arguments[index + 1] if index + 1 < len(arguments) else ''
            index += 2
            continue
        if arg.startswith('-'):
            index += 1
            continue
        if not product and arg in KNOWN_PRODUCTS:
            product = arg
        index += 1
    if not output:
        output = product
    if not output or '/' in output or output in ('.', '..'):
        return None, target
    return Path('src/out') / output, target


def graph_identity(build):
    result = {}
    for name in ('build.ninja', 'build.ninja.d', 'toolchain.ninja', '.ninja_deps', 'args.gn'):
        p = build / name
        if p.exists():
            st = p.stat()
            result[name] = [st.st_size, st.st_mtime_ns]
    return result


def legacy_workspace(root, build):
    """Recover the logical root of old output without inventing fingerprints.

    Both independent absolute paths in the generated linker rule must agree;
    an SDK path alone could refer to a shared external installation.
    """
    graph = build / 'toolchain.ninja'
    if not graph.is_file() or not (build / 'build.ninja').is_file():
        return None
    text = graph.read_text(errors='replace')

    def roots(option, suffix):
        matches = re.findall(re.escape(option) + r'=(?:"([^"]+)"|([^\s]+))', text)
        values = [quoted or plain for quoted, plain in matches]
        return {Path(value[:-len(suffix)]) for value in values
                if value.endswith(suffix) and Path(value).is_absolute()}

    compilers = roots('--clang-base-dir', '/src/ohos_sdk/openharmony/native/llvm')
    resources = roots('--rejectlist', '/src/arkweb/build/config/paks/resource_rejectlist.json')
    candidates = compilers & resources
    if len(candidates) != 1:
        return None
    canonical = next(iter(candidates))
    if canonical == root or canonical == Path('/'):
        return None
    print(f'incremental workspace: legacy root {canonical} from toolchain.ninja; '
          'source timestamp fingerprints are unavailable', flush=True)
    return {'version': 1, 'canonical_root': str(canonical),
            'build_dir': str(build.relative_to(root)), 'files': {}, 'tools': {},
            'graph': {}, 'origin_instance': None, 'mtime_ceiling_ns': 0,
            'baseline_id': hashlib.sha256(('legacy:' + digest(graph)).encode()).hexdigest(),
            'unsealed': True}


def tool_identities(root):
    paths = ['src/buildtools/linux64/gn', 'src/third_party/ninja/ninja',
             'src/third_party/node/linux/node-linux-x64/bin/node',
             'src/ohos_sdk/openharmony/native/llvm/bin/clang',
             'src/ohos_sdk/openharmony/native/llvm/bin/ld.lld']
    result, hashes = {}, {}
    for name in paths:
        p = root / name
        if p.is_file():
            resolved = p.resolve()
            if resolved not in hashes:
                hashes[resolved] = digest(p)
            result[name] = hashes[resolved]
    return result


def checked_path(root, name, parents=None):
    relative = Path(name)
    if relative.is_absolute() or '..' in relative.parts:
        raise ValueError('Invalid snapshot input: ' + name)
    path = root / relative
    if parents is None:
        resolved = path.resolve()
        resolved_root = root.resolve()
    else:
        if None not in parents:
            parents[None] = root.resolve()
        resolved_root = parents[None]
        parent = path.parent
        if parent not in parents:
            parents[parent] = parent.resolve()
        resolved = parents[parent] / path.name
        if path.is_symlink():
            resolved = resolved.resolve()
    if not resolved.is_relative_to(resolved_root):
        raise ValueError('Snapshot input escapes workspace: ' + name)
    return path


def restore(root, data):
    state = root / data['build_dir'] / '.incremental-restore.json'
    key = [data['baseline_id'], identity(root)]
    if data.get('origin_instance') == identity(root):
        return
    if state.exists() and json.loads(state.read_text()).get('key') == key:
        return
    for name, expected in data['tools'].items():
        path = root / name
        if not path.is_file() or digest(path) != expected:
            raise RuntimeError('Toolchain differs from warmed snapshot: %s' % name)
    counts = {'restored': 0, 'changed': 0, 'missing': 0}
    parents = {}
    for name, record in data['files'].items():
        p = checked_path(root, name, parents)
        if not p.exists():
            counts['missing'] += 1
            continue
        is_directory = record['kind'] == 'directory'
        content = directory_digest(p) if p.is_dir() else digest(p)
        same = (p.is_dir() == is_directory and content == record['sha256'] and
                bool(p.stat().st_mode & 0o111) == record['executable'] and
                (os.readlink(p) if p.is_symlink() else None) == record.get('link'))
        if not same:
            if data['mtime_ceiling_ns'] >= time.time_ns():
                raise RuntimeError('Snapshot is ahead of the host clock; synchronize clocks first')
            os.utime(p, None)
            counts['changed'] += 1
        elif p.stat().st_mtime_ns != record['mtime_ns']:
            st = p.stat()
            os.utime(p, ns=(st.st_atime_ns, record['mtime_ns']))
            counts['restored'] += 1
    write_json(state, {'key': key, 'counts': counts})
    print('incremental workspace: transferred inputs ' + json.dumps(counts), flush=True)


NINJA_LOG_GENERATOR_TARGETS = ('args.gn',)


def restore_generator_timestamps(build):
    """Rewind generator outputs to the mtime Ninja last recorded.

    ``gn gen`` rewrites ``args.gn`` after Ninja has already seen it, so its
    mtime stays ahead of the recorded value and the generator rule fires on
    every invocation. Restoring the recorded mtime keeps the graph stable
    without touching any build output.
    """
    log = build / '.ninja_log'
    if not log.is_file():
        return
    recorded = {}
    for line in log.read_text().splitlines():
        fields = line.split('\t')
        if len(fields) >= 5 and fields[3] in NINJA_LOG_GENERATOR_TARGETS:
            recorded[fields[3]] = int(fields[2])
    restored = 0
    for name, mtime_ns in recorded.items():
        path = build / name
        if path.is_file() and path.stat().st_mtime_ns != mtime_ns:
            st = path.stat()
            os.utime(path, ns=(st.st_atime_ns, mtime_ns))
            restored += 1
    if restored:
        print('incremental workspace: rewound %d generator output mtime(s) from .ninja_log'
              % restored, flush=True)


def portable_hvigor(root):
    destination = root / 'src/out/.incremental-hvigor'
    home = Path.home() / '.hvigor'
    if destination.exists() and home.exists() and os.path.samefile(home, destination):
        return
    project = str(root / 'src/third_party/ohos_nweb_hap')
    key = hashlib.md5(project.encode()).hexdigest()
    candidates = ['wrapper/tools', os.path.join('project_caches', key, 'workspace')]
    for relative in candidates:
        source = home / relative
        target = destination / relative
        if not source.is_dir():
            continue
        if target.exists():
            # Dependencies have their own integrity checks. A complete existing
            # snapshot is reused; the mapped build updates it when config changes.
            continue
        target.parent.mkdir(parents=True, exist_ok=True)
        temporary = target.with_name(target.name + '.%d.tmp' % os.getpid())
        temporary.mkdir()
        for name in ('package.json', 'node_modules'):
            p = source / name
            if p.is_dir():
                shutil.copytree(p, temporary / name, symlinks=True)
            elif p.is_file():
                shutil.copy2(p, temporary / name)
        temporary.replace(target)


def ninja_inputs(ninja, build, targets, paths):
    result = subprocess.run([str(ninja), '-C', str(build), '-t', 'inputs', *targets],
                            capture_output=True, text=True)
    if result.returncode:
        return False
    paths.update(line.strip() for line in result.stdout.splitlines())
    return True


def capture(root, build, entry, targets=None):
    portable_hvigor(root)
    targets = list(targets or HAP_TARGETS + UT_TARGETS)
    manifest = build / NAME
    previous = json.loads(manifest.read_text()) if manifest.exists() else None
    current_graph = graph_identity(build)
    if previous and previous['graph'] == current_graph and \
            previous.get('targets') == targets:
        unchanged = all((root / name).exists() and
                        (root / name).stat().st_mtime_ns == record['mtime_ns'] and
                        bool((root / name).stat().st_mode & 0o111) == record['executable'] and
                        (os.readlink(root / name) if (root / name).is_symlink() else None)
                        == record.get('link')
                        for name, record in previous['files'].items())
        if unchanged:
            if previous.get('origin_instance') != identity(root):
                previous['origin_instance'] = identity(root)
                write_json(manifest, previous)
            print('incremental workspace: successful baseline unchanged', flush=True)
            return
    ninja = root / 'src/third_party/ninja/ninja'
    paths = set()
    if not ninja_inputs(ninja, build, targets, paths):
        # An older graph may not define the unit-test group; capture the
        # targets this graph actually has instead of failing the whole seal.
        for name in targets:
            if not ninja_inputs(ninja, build, [name], paths) and name in HAP_TARGETS:
                raise RuntimeError('Cannot capture Ninja inputs: %s' % name)
    # Stream the dependency listing: it is much larger than the input list.
    with subprocess.Popen([str(ninja), '-C', str(build), '-t', 'deps'],
                          stdout=subprocess.PIPE, text=True,
                          stderr=subprocess.PIPE) as child:
        for line in child.stdout:
            if line.startswith('    '):
                paths.add(line.strip())
        error = child.stderr.read()
        if child.wait():
            raise RuntimeError('Cannot capture Ninja deps: %s' % error)
    depfile = build / 'build.ninja.d'
    paths.update(shlex.split(depfile.read_text().replace('\\\n', '').split(': ', 1)[1]))
    paths.add(str(root / SCRIPT))
    paths.add(str(root / 'src/arkweb/build/prepare_sdk.py'))
    paths.add(str(root / 'src/arkweb/build/incremental_gn.py'))
    paths.add(str(root / 'src/arkweb/build/sync_hap_dependencies.py'))
    paths.add(str(root / 'src/arkweb/build' / entry))
    records, hashes, parents = {}, {}, {}
    for name in sorted(paths):
        p = Path(os.path.abspath(build / name))
        if not p.is_relative_to(root):
            continue
        relative = p.relative_to(root)
        if relative.parts[:2] == ('src', 'out') or not p.exists():
            continue
        try:
            checked_path(root, str(relative), parents)
        except ValueError:
            continue  # External system dependencies are pinned separately.
        st = p.stat()
        kind = 'directory' if p.is_dir() else 'file'
        cache_key = (st.st_dev, st.st_ino, st.st_size, st.st_mtime_ns)
        if kind == 'directory':
            hashed = directory_digest(p)
        else:
            if cache_key not in hashes:
                hashes[cache_key] = digest(p)
            hashed = hashes[cache_key]
        records[str(relative)] = {'kind': kind, 'sha256': hashed,
                                  'mtime_ns': st.st_mtime_ns,
                                  'executable': bool(st.st_mode & 0o111),
                                  'link': os.readlink(p) if p.is_symlink() else None}
        if len(records) % 25000 == 0:
            print('incremental workspace: fingerprinted %d inputs' % len(records), flush=True)
    ceiling = 0
    for line in (build / '.ninja_log').read_text().splitlines():
        fields = line.split('\t')
        if len(fields) > 3 and fields[2].isdigit():
            ceiling = max(ceiling, int(fields[2]))
    data = {'version': 1, 'canonical_root': str(root),
            'build_dir': str(build.relative_to(root)), 'files': records,
            'tools': tool_identities(root), 'graph': current_graph,
            'targets': targets,
            'origin_instance': identity(root), 'mtime_ceiling_ns': ceiling,
            'baseline_id': hashlib.sha256(os.urandom(32)).hexdigest()}
    write_json(manifest, data)
    print('incremental workspace: sealed %d inputs from both Ninja stages' % len(records), flush=True)


def private_mountpoint(path):
    replace_symlink = False
    try:
        replace_symlink = path.is_symlink()
        exists = path.is_dir()
    except PermissionError:
        exists = False
    if exists and not replace_symlink:
        return []  # The private bind can safely cover an occupied host path.
    ancestor = path.parent
    while True:
        try:
            if ancestor.exists():
                break
        except PermissionError:
            pass
        ancestor = ancestor.parent
    args = ['--tmpfs', str(ancestor)]
    try:
        children = list(ancestor.iterdir())
    except PermissionError:
        children = []
    for child in children:
        if replace_symlink and child == path:
            # Recreate a retained job alias as a directory only in this private
            # parent. Keep the host symlink and its previous-job target intact.
            continue
        if child.is_symlink():
            args += ['--symlink', os.readlink(child), str(child)]
        elif child.is_file() and child.stat().st_size <= 16 * 1024 * 1024:
            fd = os.open(child, os.O_RDONLY)
            os.set_inheritable(fd, True)
            args += ['--perms', format(child.stat().st_mode & 0o777, '04o'),
                     '--file', str(fd), str(child)]
        else:
            args += ['--bind', str(child), str(child)]
    return args + ['--dir', str(path)]


def usable_bwrap():
    """Return a bwrap that can really create a namespace, or None.

    ``--version`` succeeds even where unprivileged user namespaces are
    disabled, so probe with a real namespace instead of deferring the
    failure to the build.
    """
    path = shutil.which('bwrap')
    if not path:
        return None
    try:
        subprocess.run([path, '--die-with-parent', '--bind', '/', '/',
                        '--', '/bin/true'], check=True, timeout=10,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    except (OSError, subprocess.SubprocessError):
        return None
    return path


def enter(root, data, command, entry='build_tpc.sh'):
    canonical = Path(data['canonical_root'])
    if not canonical.is_absolute() or canonical == Path('/'):
        raise ValueError('Invalid canonical workspace root')
    env = os.environ.copy()
    env['ARKWEB_INCREMENTAL_ENTERED'] = str(canonical)
    env['PWD'] = str(canonical)
    cache = root / 'src/out/.incremental-hvigor'
    if root == canonical and not cache.is_dir():
        restore(root, data)
        os.chdir(root)
        os.execvpe(command[0], command, env)
    bwrap = usable_bwrap()
    if not bwrap:
        print('incremental workspace: bubblewrap cannot create a namespace; '
              'falling back to a full build', flush=True)
        env.pop('ARKWEB_INCREMENTAL_ENTERED', None)
        env['PWD'] = str(root)
        os.chdir(root)
        os.execvpe(command[0], command + ['-no-incremental'], env)
    args = [bwrap, '--die-with-parent', '--bind', '/', '/', '--proc', '/proc',
            '--dev-bind', '/dev', '/dev']
    if root != canonical:
        args += private_mountpoint(canonical) + ['--bind', str(root), str(canonical)]
    if cache.is_dir():
        home = Path.home() / '.hvigor'
        args += private_mountpoint(home) + ['--bind', str(cache), str(home)]
    checked = ['python3', SCRIPT, '--root', str(canonical), 'restore-enter',
               '--build-dir', data['build_dir'], '--entry', entry, '--', *command]
    args += ['--chdir', str(canonical), '--', *checked]
    os.execvpe(args[0], args, env)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.cwd())
    sub = parser.add_subparsers(dest='mode', required=True)
    for mode in ('prepare', 'finish'):
        p = sub.add_parser(mode)
        p.add_argument('--entry', default='build_tpc.sh', choices=['build_tpc.sh', 'build.sh'])
        p.add_argument('arguments', nargs=argparse.REMAINDER)
    for mode in ('enter', 'restore-enter'):
        p = sub.add_parser(mode)
        p.add_argument('--build-dir', default='src/out/rk3568_64')
        p.add_argument('--entry', default='build_tpc.sh', choices=['build_tpc.sh', 'build.sh'])
        p.add_argument('command', nargs=argparse.REMAINDER)
    options = parser.parse_args()
    root = options.root.absolute()
    if options.mode in ('prepare', 'finish'):
        arguments = options.arguments[1:] if options.arguments[:1] == ['--'] else options.arguments
        build_relative, target = request(arguments)
        build = root / build_relative if build_relative else None
        if options.mode == 'finish':
            # A unit-test build seals the same union as a HAP build so that a
            # transferred workspace can reuse either command, in any order.
            if build and (target in CAPTURE_TARGETS or target in CAPTURE_UT_TARGETS) \
                    and (build / 'build.ninja').is_file():
                capture(root, build, options.entry)
            return 0
        command = ['bash', 'src/arkweb/build/' + options.entry, *arguments]
        if build and not (build / NAME).exists():
            legacy = legacy_workspace(root, build)
            if legacy:
                write_json(build / NAME, legacy)
        if build and (build / NAME).is_file():
            data = json.loads((build / NAME).read_text())
            if data.get('version') != 1:
                raise ValueError('Unsupported incremental workspace version')
            print('incremental workspace: logical root ' + data['canonical_root'], flush=True)
            enter(root, data, command, options.entry)
        env = os.environ.copy()
        env['ARKWEB_INCREMENTAL_ENTERED'] = str(root)
        os.chdir(root)
        os.execvpe(command[0], command, env)
    else:
        build = checked_path(root, options.build_dir)
        data = json.loads((build / NAME).read_text())
        command = options.command[1:] if options.command[:1] == ['--'] else options.command
        if not command:
            raise ValueError('A build command is required')
        if options.mode == 'enter':
            enter(root, data, command, options.entry)
            return 0
        sdk_helper = root / 'src/arkweb/build/prepare_sdk.py'
        if sdk_helper.is_file() and (root / 'src/out/.sdk-install-identity.json').is_file():
            # Initialize missing SDK directories before restoring the warmed
            # input timestamps. Identical archive content preserves its identity.
            subprocess.run(['python3', str(sdk_helper), str(root / 'src'),
                            '--entry', options.entry], check=True)
        restore(root, data)
        restore_generator_timestamps(build)
        os.chdir(root)
        os.execvp(command[0], command)
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        print('incremental workspace: ' + str(error), file=sys.stderr)
        sys.exit(1)
