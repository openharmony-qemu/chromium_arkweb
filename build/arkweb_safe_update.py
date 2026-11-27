#!/usr/bin/env python3
# Copyright (c) 2026 Huawei Device Co., Ltd.
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
"""Update an unattended ArkWeb build workspace without cleaning its outputs.
All tracked/index changes are assumed to be build pollution, per this tool's
contract. Backups precede cleanup. No stash-all, reset-hard, or git-clean.

Usage: python3 src/arkweb/build/arkweb_safe_update.py check && python3 src/arkweb/build/arkweb_safe_update.py update
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager, nullcontext
from datetime import datetime, timezone
import fcntl
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import stat
import subprocess
import sys
import tempfile
import uuid
import xml.etree.ElementTree as ET


STATE = '.arkweb-safe-update'
VECTOR_SCRIPT = 'src/arkweb/build/include_vector_patch.py'
# Identifies an audited algorithm, rather than a server or workspace identity.
VECTOR_SHA = '5b570cd2eb4f81be788e74098833f1251ecf5fb42dd3d901ac0c0517e65fed43'
DEFAULT_BUILD = ['./build_arkweb.sh', 'musl_64', '-t', 'p', '-A']


class Refused(RuntimeError):
    pass


def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()


def save(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_suffix('.tmp')
    with temporary.open('w') as stream:
        json.dump(data, stream, ensure_ascii=False, indent=2)
        stream.write('\n')
        stream.flush()
        os.fsync(stream.fileno())
    os.replace(temporary, path)


def inside(root, relative):
    name = PurePosixPath(relative)
    if name.is_absolute() or not name.parts or '..' in name.parts:
        raise Refused('不安全的相对路径: ' + relative)
    return root.joinpath(*name.parts)


def is_output(relative):
    return relative == 'src/out' or relative.startswith('src/out/')


def run(command, cwd, data=None, required=True, extra_env=None):
    env = dict(os.environ, GIT_OPTIONAL_LOCKS='0', GIT_TERMINAL_PROMPT='0')
    env.update(extra_env or {})
    result = subprocess.run(command, cwd=cwd, env=env, input=data,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if required and result.returncode:
        raise Refused('命令失败: %s\n%s' %
                      (' '.join(map(str, command)),
                       os.fsdecode(result.stderr[-6000:])))
    return result


def git(repo, *arguments, data=None, required=True, index=None):
    return run(['git', '--no-optional-locks', '--literal-pathspecs',
                '-c', 'submodule.recurse=false', *arguments], repo,
               data=data, required=required,
               extra_env={'GIT_INDEX_FILE': str(index)} if index else None)


def text(result):
    return os.fsdecode(result.stdout).strip()


def manifest(root, repo_command):
    result = run([repo_command, 'manifest', '-o', '-'], root)
    payload = result.stdout
    start = payload.find(b'<?xml')
    if start < 0:
        start = payload.find(b'<manifest')
    tree = ET.fromstring(payload[start:])
    if tree.find('submanifest') is not None or tree.find('repo-hooks') is not None:
        raise Refused('含 submanifest/repo-hooks 的工作区需要单独核对；未执行更新')
    default = tree.find('default')
    defaults = default.attrib if default is not None else {}
    remotes = {x.get('name'): x.attrib for x in tree.findall('remote')}
    projects = {}
    for element in tree.iter('project'):
        path = element.get('path', element.get('name'))
        inside(root, path)
        remote_name = element.get('remote', defaults.get('remote'))
        remote = remotes.get(remote_name, {})
        projects[path] = {
            'path': path, 'name': element.get('name'),
            'remote': remote.get('alias', remote_name),
            'revision': element.get('revision', remote.get('revision',
                                   defaults.get('revision'))),
            'links': [ET.tostring(x, encoding='unicode') for x in element
                      if x.tag in ('copyfile', 'linkfile')],
        }
    if not projects:
        raise Refused('manifest 没有可检查的项目')
    return projects


def topology(projects):
    return {p: {k: item[k] for k in ('path', 'name', 'remote', 'links')}
            for p, item in projects.items()}


def signature(path):
    try:
        s = path.lstat()
        return [s.st_dev, s.st_ino, s.st_size, s.st_mtime_ns, s.st_ctime_ns, s.st_mode]
    except FileNotFoundError:
        return None


def index_path(repo):
    value = Path(text(git(repo, 'rev-parse', '--git-path', 'index')))
    return value if value.is_absolute() else repo / value


def index_flags(repo):
    rows = git(repo, 'ls-files', '-v', '-z').stdout.split(b'\0')
    return [os.fsdecode(row[2:]) for row in rows
            if row and (row[:1].islower() or row[:1] == b'S')]


def clear_index_flags(repo, paths):
    if paths:
        data = b''.join(os.fsencode(p) + b'\0' for p in paths)
        for flag in ('--no-assume-unchanged', '--no-skip-worktree'):
            git(repo, 'update-index', flag, '-z', '--stdin', data=data)


def dirty(repo):
    if git(repo, 'ls-files', '--unmerged', '-z').stdout:
        raise Refused('存在未解决的 Git 合并冲突: ' + str(repo))
    paths, flags = set(), index_flags(repo)
    # Inspect a private index so check never changes the original flags/index.
    context = tempfile.TemporaryDirectory(prefix='arkweb-safe-index-') if flags else nullcontext()
    with context as folder:
        index = Path(folder) / 'index' if folder else None
        if index:
            # Reconstruct entries without flags/extensions. Copying a split
            # index alone would lose its shared-index dependency.
            entries = git(repo, 'ls-files', '--stage', '-z').stdout
            git(repo, 'update-index', '-z', '--index-info', data=entries, index=index)
        for arguments in [('diff', '--name-only', '-z', '--no-renames'),
                          ('diff', '--cached', '--name-only', '-z', '--no-renames')]:
            paths.update(os.fsdecode(x) for x in git(repo, *arguments, index=index).stdout.split(b'\0') if x)
    return sorted(paths)


def revision(repo, item):
    value = item['revision']
    if not value or value.startswith('-'):
        raise Refused('无法确定目标 revision: ' + item['path'])
    if value.startswith('refs/heads/'):
        candidates = ['refs/remotes/%s/%s' % (item['remote'], value[11:])]
    elif value.startswith('refs/') or len(value) == 40 and all(c in '0123456789abcdef' for c in value):
        candidates = [value]
    else:
        candidates = ['refs/remotes/%s/%s' % (item['remote'], value),
                      'refs/tags/' + value]
    for candidate in candidates:
        result = git(repo, 'rev-parse', '--verify', candidate + '^{commit}', required=False)
        if result.returncode == 0:
            return text(result)
    raise Refused('目标版本尚未下载: %s %s' % (item['path'], value))


def inspect(root, projects, jobs):
    def one(item):
        repo = inside(root, item['path'])
        if not (repo / '.git').exists():
            raise Refused('仓库尚未初始化: ' + item['path'])
        if not repo.resolve().is_relative_to(root):
            raise Refused('仓库链接到了其他工作区: ' + item['path'])
        for argument in ('--absolute-git-dir', '--git-common-dir'):
            directory = Path(text(git(repo, 'rev-parse', argument)))
            if not directory.is_absolute():
                directory = repo / directory
            if not directory.resolve().is_relative_to(root):
                raise Refused('Git 元数据指向其他工作区: ' + str(directory))
        head = text(git(repo, 'rev-parse', '--verify', 'HEAD'))
        branch = text(git(repo, 'symbolic-ref', '--quiet', 'HEAD', required=False))
        all_paths = dirty(repo)
        cached = {os.fsdecode(x) for x in git(repo, 'diff', '--cached', '--name-only',
                                             '-z', '--no-renames').stdout.split(b'\0') if x}
        paths, managed_links, directory_links = set(), [], {}
        for name in all_paths:
            # Build preparation can replace a tracked directory with an SDK
            # alias. Back up the alias itself, never files through its target.
            for parent in reversed(PurePosixPath(name).parents):
                if str(parent) == '.':
                    continue
                candidate = inside(repo, str(parent))
                if not candidate.is_symlink():
                    continue
                relative = item['path'] + '/' + str(parent)
                original = blob(repo, head, str(parent))
                if (not original or original['kind'] != 'tree' or
                        not candidate.resolve().is_relative_to(root) or
                        any(p == relative or p.startswith(relative + '/') for p in projects) or
                        is_output(relative)):
                    raise Refused('不能自动处理跟踪目录的软链接替换: ' + relative)
                directory_links[str(parent)] = original
                name = str(parent)
                break
            entry = blob(repo, head, name)
            if entry and entry['kind'] == 'commit' and item['path'] + '/' + name in projects:
                managed_links.append(name)
                if name not in cached:
                    continue
            paths.add(name)
        paths = sorted(paths)
        return dict(item, old=head, branch=branch, dirty=paths,
                    dirty_all=all_paths, managed_gitlinks=managed_links,
                    directory_links=directory_links,
                    dirty_stats={name: signature(inside(repo, name)) for name in paths},
                    index_stat=signature(index_path(repo)))
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        return {x['path']: x for x in pool.map(one, projects.values())}


def busy(root):
    """Include stopped builds and builds using another bwrap logical root."""
    identity = (root.stat().st_dev, root.stat().st_ino)
    ancestors = set()
    pid = os.getpid()
    while pid > 1:
        ancestors.add(pid)
        try:
            pid = int((Path('/proc') / str(pid) / 'stat').read_text().rsplit(')', 1)[1].split()[1])
        except (OSError, ValueError, IndexError):
            break
    matches = []
    for entry in Path('/proc').iterdir():
        if not entry.name.isdigit() or int(entry.name) in ancestors:
            continue
        try:
            args = (entry / 'cmdline').read_bytes().split(b'\0')
            command = b' '.join(args).decode(errors='replace')
            words = ('ninja', 'clang', 'ld.lld', 'hvigor', 'build_arkweb.sh',
                     'build_tpc.sh', 'arkweb/build/build.sh',
                     ' sync ', ' checkout ', ' read-tree ', ' reset ',
                     'arkweb_safe_update.py')
            if not any(word in command for word in words):
                continue
            paths = [str(entry / 'cwd')]
            for arg in args:
                if arg.startswith(b'/'):
                    paths.append(str(entry / 'root') + os.fsdecode(arg))
            found = False
            for base in paths:
                for depth in range(16):
                    try:
                        s = os.stat(base + '/..' * depth)
                    except OSError:
                        break
                    if (s.st_dev, s.st_ino) == identity:
                        found = True
                        break
                if found:
                    break
            if found:
                matches.append({'pid': int(entry.name), 'command': command[:240]})
        except OSError:
            continue
    return matches


def idle(root):
    matches = busy(root)
    if matches:
        raise Refused('工作区有运行或暂停中的构建/更新，未停止任何进程:\n' +
                      json.dumps(matches, ensure_ascii=False, indent=2))


@contextmanager
def locked(root):
    folder = root / STATE
    if folder.is_symlink():
        raise Refused('状态目录不能是指向其他工作区的软链接')
    folder.mkdir(exist_ok=True)
    with (folder / 'lock').open('a') as stream:
        try:
            fcntl.flock(stream, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            raise Refused('同一工作区已有本脚本启动的构建/更新')
        yield


def no_links(root, relative):
    path = inside(root, relative)
    parent = path.parent
    while parent != root:
        if parent.is_symlink():
            raise Refused('不跟随父目录软链接进行写操作: ' + str(path))
        parent = parent.parent
    return path


def blob(repo, commit, name):
    result = git(repo, 'ls-tree', '-z', commit, '--', name)
    for row in result.stdout.split(b'\0'):
        if row:
            meta, filename = row.split(b'\t', 1)
            if os.fsdecode(filename) == name:
                mode, kind, sha = meta.decode().split()
                return {'mode': mode, 'kind': kind, 'sha': sha}
    return None


def vector_bytes(payload):
    source = payload.decode('utf-8').replace('\r\n', '\n').replace('\r', '\n')
    if 'std::vector' not in source or '#include <vector>' in source:
        return None
    lines = source.split('\n')
    position = next((i for i, line in enumerate(lines) if '#include ' in line), -1)
    output = [] if position >= 0 else ['#include <vector>\n']
    for i, line in enumerate(lines):
        output.append(line + '\n')
        if i == position:
            output.append('#include <vector>\n')
    return ''.join(output).encode()


def copy_file(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    if source.is_symlink():
        target = os.readlink(source)
        if os.path.lexists(destination):
            if not destination.is_symlink() or os.readlink(destination) != target:
                raise Refused('已有不同内容的备份，未覆盖: ' + str(destination))
        else:
            destination.symlink_to(target)
        shutil.copystat(source, destination, follow_symlinks=False)
    else:
        # Copy-on-write when supported; ordinary preserved copy otherwise.
        run(['cp', '--reflink=auto', '--preserve=all', '--no-dereference',
             '--', str(source), str(destination)], source.parent)
        with destination.open('rb') as stream:
            os.fsync(stream.fileno())
    descriptor = os.open(destination.parent, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(descriptor)
    finally:
        os.close(descriptor)


def verify_backups(folder, state):
    for record in state['files']:
        if record['kind'] in ('missing', 'gitlink', 'preserved-output'):
            continue
        path = inside(folder, record['backup'])
        if record['kind'] in ('link', 'directory-link'):
            valid = path.is_symlink() and os.readlink(path) == record['link']
        else:
            valid = path.is_file() and not path.is_symlink() and digest(path) == record['sha256']
        if not valid:
            raise Refused('备份缺失或校验失败，未清理工作区: ' + str(path))
    for relative, expected in state.get('indexes', {}).items():
        path = folder / 'indexes' / relative / 'index'
        if not path.is_file() or digest(path) != expected:
            raise Refused('暂存区备份校验失败: ' + str(path))


def backup(root, transaction, projects, records, jobs):
    known = {(x['project'], x['name']) for x in records}
    tasks = [(item, name) for item in projects.values() for name in item['dirty']
             if (item['path'], name) not in known]
    producer = root / VECTOR_SCRIPT
    producer_ok = producer.is_file() and digest(producer) == VECTOR_SHA

    def one(task):
        item, name = task
        relative = item['path'] + '/' + name
        source = no_links(root, relative)
        original = blob(inside(root, item['path']), item['old'], name)
        if is_output(relative):
            return {'project': item['path'], 'name': name,
                    'original': original, 'kind': 'preserved-output', 'vector': False}
        directory_link = name in item.get('directory_links', {})
        if original and original['kind'] != 'blob' and not directory_link:
            if original['kind'] == 'commit' and relative in projects:
                return {'project': item['path'], 'name': name,
                        'original': original, 'kind': 'gitlink', 'vector': False}
            raise Refused('不自动清理非 manifest 管理的 Git 子模块修改: ' + relative)
        record = {'project': item['path'], 'name': name, 'original': original,
                  'kind': 'missing', 'vector': False}
        if os.path.lexists(source):
            s = source.lstat()
            if not stat.S_ISREG(s.st_mode) and not stat.S_ISLNK(s.st_mode):
                raise Refused('不自动备份特殊文件/目录: ' + relative)
            destination = transaction / 'files' / relative
            copy_file(source, destination)
            record.update(kind='link' if source.is_symlink() else 'file',
                          mtime_ns=s.st_mtime_ns, mode=stat.S_IMODE(s.st_mode),
                          backup=str(destination.relative_to(transaction)))
            if source.is_symlink():
                record['link'] = os.readlink(source)
                if directory_link:
                    record['kind'] = 'directory-link'
            else:
                record['sha256'] = digest(destination)
                if (producer_ok and original and name.startswith('ohos_interface/') and
                        name.endswith('.h') and item['path'] == 'deps_code/webview'):
                    base = git(source.parent, 'cat-file', 'blob', original['sha']).stdout
                    try:
                        record['vector'] = vector_bytes(base) == destination.read_bytes()
                    except UnicodeError:
                        pass
            after = source.lstat()
            if (s.st_ino, s.st_size, s.st_mtime_ns, s.st_ctime_ns) != (
                    after.st_ino, after.st_size, after.st_mtime_ns, after.st_ctime_ns):
                raise Refused('备份时文件发生变化: ' + relative)
        return record

    with ThreadPoolExecutor(max_workers=jobs) as pool:
        records.extend(pool.map(one, tasks))


def clean(root, projects):
    for item in sorted(projects.values(), key=lambda x: x['path'].count('/')):
        if not item['dirty']:
            continue
        repo = inside(root, item['path'])
        clear_index_flags(repo, sorted(set(index_flags(repo)) & set(item['dirty_all'])))
        retained = set()
        for name, original in item.get('directory_links', {}).items():
            if blob(repo, item['target'], name) == original:
                retained.add(name)
            else:
                # Unlink only the alias; git restores the old tracked tree
                # before checkout. The SDK destination is never modified.
                no_links(root, item['path'] + '/' + name).unlink()
        links = [x for x in item['dirty'] if x in retained or x in item.get('managed_gitlinks', []) or
                 is_output(item['path'] + '/' + x)]
        if links:
            git(repo, 'restore', '--source=HEAD', '--staged', '--pathspec-from-file=-',
                '--pathspec-file-nul', data=b''.join(os.fsencode(x) + b'\0' for x in links))
        paths = b''.join(os.fsencode(x) + b'\0' for x in item['dirty']
                         if x not in links and x not in retained)
        if not paths:
            continue
        git(inside(root, item['path']), 'restore', '--source=HEAD', '--staged',
            '--worktree', '--pathspec-from-file=-', '--pathspec-file-nul', data=paths)


def collision_paths(root, projects):
    result = set()
    project_paths = [inside(root, p) for p in projects]
    for item in projects.values():
        repo = inside(root, item['path'])
        current = text(git(repo, 'rev-parse', 'HEAD'))
        changes = git(repo, 'diff', '--name-only', '-z', '--no-renames',
                      '--diff-filter=ACMT', current, item['target']).stdout
        for encoded in changes.split(b'\0'):
            if not encoded:
                continue
            name = os.fsdecode(encoded)
            if is_output(item['path'] + '/' + name):
                raise Refused('上游更新试图版本控制/覆盖编译产物目录: ' + item['path'] + '/' + name)
            entry = blob(repo, item['target'], name)
            if not entry or entry['kind'] != 'blob':
                continue
            candidate = inside(repo, name)
            chain = [candidate, *list(candidate.parents)[:len(PurePosixPath(name).parts) - 1]]
            for path in reversed(chain):
                relative = str(path.relative_to(repo))
                old = blob(repo, current, relative)
                if old and old['kind'] != 'tree':
                    break  # Git owns this path/type transition.
                if not os.path.lexists(path):
                    continue
                if path != candidate and path.is_dir() and not path.is_symlink():
                    continue
                if (path == root / STATE or (root / STATE).is_relative_to(path) or
                        path == root / 'src/out' or path.is_relative_to(root / 'src/out') or
                        any(p == path or p.is_relative_to(path) for p in project_paths)):
                    raise Refused('上游路径与产物根目录/其他仓库冲突: ' + str(path))
                if path.is_dir() and not path.is_symlink():
                    raise Refused('上游文件与生成目录冲突，需要单独处理: ' + str(path))
                result.add(str(path.relative_to(root)))
                break
    return sorted(result)


def sync_command(options, *arguments):
    command = [options.repo_command, 'sync', *arguments]
    if not options.download_artifact:
        command.append('--no-download-artifact')
    return command


def logged(root, command, log):
    print('执行: ' + ' '.join(command), flush=True)
    print('日志: ' + str(log), flush=True)
    with log.open('ab') as stream:
        code = subprocess.call(command, cwd=root, stdout=stream, stderr=subprocess.STDOUT)
    if code:
        raise Refused('命令退出 %d，见日志 %s' % (code, log))


def restore_directory_link(root, folder, state, record):
    relative = record['project'] + '/' + record['name']
    destination = no_links(root, relative)
    if destination.is_symlink() and os.readlink(destination) == record['link']:
        return
    if os.path.lexists(destination):
        # Preserve any checked-out tree rather than deleting its contents.
        saved = folder / 'retained-trees' / uuid.uuid4().hex
        state.setdefault('retained_trees', []).append({
            'path': relative, 'backup': str(saved.relative_to(folder))})
        save(folder / 'state.json', state)
        saved.parent.mkdir(parents=True, exist_ok=True)
        destination.rename(saved)
    copy_file(inside(folder, record['backup']), destination)


def stabilize(root, transaction, state):
    all_same = all(x['old'] == x['target'] for x in state['projects'].values())
    producer = root / VECTOR_SCRIPT
    vector_ok = producer.is_file() and digest(producer) == VECTOR_SHA
    count = 0
    for record in state['files']:
        if record['kind'] in ('gitlink', 'preserved-output'):
            continue
        repo = inside(root, record['project'])
        item = state['projects'][record['project']]
        destination = no_links(root, record['project'] + '/' + record['name'])
        base_same = blob(repo, item['target'], record['name']) == record['original']
        if record['kind'] == 'directory-link':
            if base_same:
                restore_directory_link(root, transaction, state, record)
                count += 1
            continue  # A changed upstream tree must not use the old SDK alias.
        if (all_same or record['vector'] and vector_ok and base_same or
                record['original'] is None and blob(repo, item['target'], record['name']) is None):
            if os.path.lexists(destination):
                if destination.is_dir() and not destination.is_symlink():
                    raise Refused('恢复路径变成目录: ' + str(destination))
                destination.unlink()
            if record['kind'] != 'missing':
                copy_file(inside(transaction, record['backup']), destination)
                count += 1
        elif (record['kind'] == 'file' and destination.is_file() and
              not destination.is_symlink() and digest(destination) == record['sha256']):
            if base_same:
                os.chmod(destination, record['mode'])
            if stat.S_IMODE(destination.stat().st_mode) == record['mode']:
                os.utime(destination, ns=(destination.stat().st_atime_ns, record['mtime_ns']))
                count += 1
    return count


def workspace_identity(root):
    s = root.stat()
    return [s.st_dev, s.st_ino]


def transaction_path(root, name):
    if not name or '/' in name or name in ('.', '..'):
        raise Refused('无效事务编号')
    return root / STATE / 'transactions' / name


def continue_update(root, folder, state, options):
    journal = folder / 'state.json'
    try:
        idle(root)
        verify_backups(folder, state)
        projects = manifest(root, options.repo_command)
        if topology(projects) != topology(state['projects']):
            raise Refused('manifest 仓库布局/链接已变化，未继续修改工作区')
        current = inspect(root, projects, options.jobs)
        for path, item in current.items():
            saved = state['projects'][path]
            if item['old'] not in (saved['old'], saved['target']):
                raise Refused('仓库 HEAD 不属于本事务: ' + path)
            if revision(inside(root, path), item) != saved['target']:
                raise Refused('远端跟踪版本已变化，不能复用旧更新计划: ' + path)
            item['target'] = saved['target']
            index = index_path(inside(root, path))
            backup_index = folder / 'indexes' / path / 'index'
            if not backup_index.exists():
                copy_file(index, backup_index)
            state.setdefault('indexes', {})[path] = digest(backup_index)
            git(inside(root, path), 'update-ref', 'refs/arkweb-safe-update/' + folder.name,
                saved['old'])
        state['phase'] = 'backup'
        save(journal, state)
        backup(root, folder, current, state['files'], options.jobs)
        state['phase'] = 'clean'
        save(journal, state)
        idle(root)
        # Refuse a concurrent edit instead of cleaning paths not in the backup.
        for path, item in current.items():
            repo = inside(root, path)
            if (dirty(repo) != item['dirty_all'] or signature(index_path(repo)) != item['index_stat'] or
                    any(signature(inside(repo, name)) != value
                        for name, value in item['dirty_stats'].items())):
                raise Refused('备份后工作区内容发生变化: ' + path)
        clean(root, current)
        state['phase'] = 'quarantine'
        save(journal, state)
        for relative in collision_paths(root, current):
            source = no_links(root, relative)
            destination = folder / 'collisions' / relative
            if destination.exists() or destination.is_symlink():
                raise Refused('同一冲突路径再次出现，保留现场: ' + relative)
            copy_file(source, destination)
            state['collisions'].append(relative)
            save(journal, state)
            source.unlink()
        state['phase'] = 'sync'
        save(journal, state)
        idle(root)
        logged(root, sync_command(options, '-l', '-c'), folder / 'checkout.log')
        for path, item in state['projects'].items():
            if text(git(inside(root, path), 'rev-parse', 'HEAD')) != item['target']:
                raise Refused('repo 未到达计划版本: ' + path)
        state['phase'] = 'stabilize'
        save(journal, state)
        count = stabilize(root, folder, state)
        state.update(phase='complete', restored_unchanged=count)
        save(journal, state)
        print('代码更新完成；恢复相同内容时间戳/确定性预处理结果 %d 项。' % count)
        print('产物未清理；备份和冲突生成物: ' + str(folder))
    except BaseException as error:
        state['failed_phase'] = state.get('phase')
        state['phase'] = 'failed'
        state['error'] = str(error)
        save(journal, state)
        raise


def update(root, options):
    idle(root)
    before = manifest(root, options.repo_command)
    pending = root / STATE / 'transactions'
    for journal in pending.glob('*/state.json'):
        old = json.loads(journal.read_text())
        if old.get('phase') not in ('complete', 'recovered', 'fetch_failed', 'planning_failed'):
            raise Refused('存在未完成事务，请使用 resume 或 recover: ' + journal.parent.name)
    name = datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%SZ-') + uuid.uuid4().hex[:8]
    folder = transaction_path(root, name)
    folder.mkdir(parents=True)
    try:
        logged(root, sync_command(options, '-n', '-c'), folder / 'fetch.log')
    except BaseException:
        save(folder / 'state.json', {'phase': 'fetch_failed'})
        raise
    try:
        after = manifest(root, options.repo_command)
        if topology(before) != topology(after):
            raise Refused('本次 manifest 增删/移动仓库或改变链接，尚未改动源码工作树；需单独处理')
        projects = inspect(root, after, options.jobs)
        for item in projects.values():
            item['target'] = revision(inside(root, item['path']), item)
        state = {'version': 1, 'identity': workspace_identity(root),
                 'projects': projects, 'files': [], 'collisions': [], 'phase': 'planned'}
        save(folder / 'state.json', state)
    except BaseException:
        save(folder / 'state.json', {'phase': 'planning_failed'})
        raise
    print('事务: ' + name, flush=True)
    continue_update(root, folder, state, options)


def load_state(root, folder):
    state = json.loads((folder / 'state.json').read_text())
    if state.get('version') != 1 or state.get('identity') != workspace_identity(root):
        raise Refused('事务不属于此物理工作区')
    return state


def recover(root, folder):
    idle(root)
    state = load_state(root, folder)
    if state['phase'] in ('complete', 'recovered'):
        raise Refused('只能恢复尚未完成的事务')
    verify_backups(folder, state)
    for path, item in state['projects'].items():
        if text(git(inside(root, path), 'rev-parse', 'HEAD')) != item['old']:
            raise Refused('已有仓库更新，禁止把旧内容覆盖新源码；请用 resume 继续')
    for record in state['files']:
        if record['kind'] in ('gitlink', 'preserved-output'):
            continue
        if record['kind'] == 'directory-link':
            restore_directory_link(root, folder, state, record)
            continue
        destination = no_links(root, record['project'] + '/' + record['name'])
        if os.path.lexists(destination):
            if destination.is_dir() and not destination.is_symlink():
                raise Refused('恢复位置为目录: ' + str(destination))
            destination.unlink()
        if record['kind'] != 'missing':
            copy_file(inside(folder, record['backup']), destination)
    for relative in state['collisions']:
        destination = no_links(root, relative)
        source = folder / 'collisions' / relative
        if os.path.lexists(destination):
            if (destination.is_symlink() and source.is_symlink() and
                    os.readlink(destination) == os.readlink(source)):
                continue
            if (destination.is_file() and source.is_file() and
                    not destination.is_symlink() and digest(destination) == digest(source)):
                continue
            raise Refused('冲突恢复位置已被占用: ' + relative)
        copy_file(source, destination)
    for path in state['projects']:
        source = folder / 'indexes' / path / 'index'
        if source.is_file():
            index = index_path(inside(root, path))
            shutil.copy2(source, index)
    state['phase'] = 'recovered'
    save(folder / 'state.json', state)
    print('已恢复更新前的文件和暂存区；备份仍保留。')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.cwd())
    parser.add_argument('--jobs', type=int, default=8)
    parser.add_argument('--repo-command', default='repo', help=argparse.SUPPRESS)
    parser.add_argument('--download-artifact', action='store_true',
                        help='同步时下载 manifest 中的 prebuilts 二进制（默认跳过）')
    sub = parser.add_subparsers(dest='action', required=True)
    sub.add_parser('check', help='只读检查占用和跟踪文件污染')
    sub.add_parser('update', help='备份、清理构建污染、更新代码，保留编译产物')
    for action in ('resume', 'recover'):
        sub.add_parser(action).add_argument('transaction')
    sub.add_parser('build', help='与更新共用锁，执行原构建命令').add_argument(
        'command', nargs=argparse.REMAINDER)
    options = parser.parse_args()
    root = options.root.resolve()
    if not (root / '.repo').is_dir() or options.jobs < 1:
        raise Refused('需要 repo 工作区，且 jobs 必须为正整数')
    if options.action == 'check':
        projects = inspect(root, manifest(root, options.repo_command), options.jobs)
        matches = busy(root)
        print(json.dumps({'root': str(root), 'busy': matches,
                          'projects': len(projects),
                          'build_pollution': {p: x['dirty'] for p, x in projects.items() if x['dirty']},
                          'manifest_owned_gitlinks': {p: x['managed_gitlinks'] for p, x in projects.items()
                                                     if x['managed_gitlinks']},
                          'contract': '纯构建工作区：所有跟踪文件/暂存修改均按构建污染处理'},
                         ensure_ascii=False, indent=2))
        return 2 if matches else 0
    with locked(root):
        if options.action == 'update':
            update(root, options)
        elif options.action in ('resume', 'recover'):
            folder = transaction_path(root, options.transaction)
            if options.action == 'recover':
                recover(root, folder)
            else:
                state = load_state(root, folder)
                if state['phase'] in ('complete', 'recovered'):
                    raise Refused('事务已经结束')
                continue_update(root, folder, state, options)
        else:
            idle(root)
            command = options.command
            if command[:1] == ['--']:
                command = command[1:]
            command = command or DEFAULT_BUILD
            return subprocess.call(command, cwd=root)
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (Refused, OSError, ValueError, ET.ParseError) as error:
        print('安全更新未完成: ' + str(error), file=sys.stderr)
        sys.exit(2)
