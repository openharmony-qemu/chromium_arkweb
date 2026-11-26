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
"""Reuse a verified SDK installation by archive content, independently of ctime.

The original installer remains responsible for initialization and upgrades.
Its ctime markers cannot survive copying. SHA-256 identities avoid re-extracting
identical archives without editing the installer or SDK payloads.

The yellow-zone ``.install`` differs from the blue-zone ``.install_tpc``:
llvm/rust archives are assigned inside an ``if [ -d ../../prebuilts ]; then
... else ... fi`` block, so a single regex over the installer text would
capture both branches. The effective branch is selected by testing the
``-d`` condition against the workspace, and only that branch's assignments
are taken.

``prebuilts/ohos-sdk/linux/24`` is not part of the checkout: the installer
extracts it from the SDK archives on the first build. It is therefore never
required by the completeness check, and the version directory consumed by
``build_hap.py`` is created here when the installer named it differently.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

from incremental_io import parallel_map

COMPONENTS = ('ets', 'js', 'toolchains', 'previewer')


def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()


def write_json(path, data):
    text = json.dumps(data, sort_keys=True, indent=2) + '\n'
    if path.exists() and path.read_text() == text:
        return
    temporary = path.with_name(path.name + '.%d.tmp' % os.getpid())
    temporary.write_text(text)
    temporary.replace(path)


def installed(sdk):
    directories = ['openharmony/ets', 'openharmony/js', 'openharmony/previewer',
                   'openharmony/toolchains', 'ohos-sdk/linux']
    files = ['llvm/bin/clang', 'openharmony/native/llvm/bin/clang',
             'rust-toolchain/bin/rustc', 'rust-toolchain/bin/bindgen',
             'openharmony/ets/oh-uni-package.json']
    if not (all((sdk / p).is_dir() for p in directories) and
            all((sdk / p).is_file() for p in files)):
        return False
    # The yellow-zone .install names the version directory after the largest
    # numeric dir under ../../prebuilts/ohos-sdk/linux (max_api_version), not
    # after the apiVersion declared inside the package, so the two can differ.
    # Treat the SDK as complete when any numeric version directory carries all
    # four component subdirectories. The numeric directory is a build product,
    # so requiring a specific name would make the first build reinstall forever.
    for entry in sdk.iterdir():
        if entry.is_dir() and entry.name.isdigit():
            if all((entry / p).is_dir() for p in COMPONENTS):
                return True
    return False


_ASSIGN = re.compile(r'^\s*(prebuilts_\w+_path)="([^"]*)"\s*$')
_IF = re.compile(r'^\s*if\s+\[\s*-d\s+"([^"]+)"\s*\]\s*;\s*then\s*$')
_ELSE = re.compile(r'^\s*else\s*$')
_FI = re.compile(r'^\s*fi\s*$')


def archive_names(installer, sdk):
    """Return the effective prebuilts_*_path values from the installer.

    Top-level assignments are taken directly. Inside an ``if [ -d X ]; then
    ... else ... fi`` block, only the branch whose ``-d`` test holds against
    ``sdk`` is taken, mirroring what bash would actually execute. Any other
    lines (cd, find, function definitions, function calls) are ignored.
    """
    values = {}
    lines = installer.read_text().splitlines()
    index = 0
    while index < len(lines):
        line = lines[index]
        match = _ASSIGN.match(line)
        if match:
            values[match.group(1)] = match.group(2)
            index += 1
            continue
        match = _IF.match(line)
        if match:
            condition_path = (sdk / match.group(1)).resolve()
            active = condition_path.is_dir()
            index += 1
            while index < len(lines) and not _FI.match(lines[index]):
                if _ELSE.match(lines[index]):
                    active = not active
                    index += 1
                    continue
                assign = _ASSIGN.match(lines[index])
                if assign and active:
                    values[assign.group(1)] = assign.group(2)
                index += 1
            index += 1  # skip `fi`
            continue
        index += 1
    return values


def supplement_version_directory(sdk):
    """Create the apiVersion directory consumed by build_hap.py if missing.

    The installer computes ``max_api_version`` before it extracts the new SDK,
    so on a fresh checkout it names the directory after the previously present
    version. Copy the components under the version the package actually
    declares, exactly as the installer does for its own directory.
    """
    try:
        version = str(json.loads(
            (sdk / 'openharmony/ets/oh-uni-package.json').read_text())['apiVersion'])
    except (OSError, KeyError, ValueError):
        return
    target = sdk / version
    if all((target / p).is_dir() for p in COMPONENTS):
        return
    target.mkdir(parents=True, exist_ok=True)
    for name in COMPONENTS:
        shutil.copytree(sdk / 'openharmony' / name, target / name, dirs_exist_ok=True)


def prepare(src, entry='build_tpc.sh'):
    started = time.monotonic()
    sdk = src / 'ohos_sdk'
    installer = sdk / ('.install' if entry == 'build.sh' else '.install_tpc')
    out = src / 'out'
    out.mkdir(exist_ok=True)
    identity_path = out / '.sdk-install-identity.json'
    cache_path = out / '.sdk-archive-hashes.json'
    old = json.loads(cache_path.read_text()) if cache_path.exists() else {}
    archives = archive_names(installer, sdk)
    if not archives:
        raise RuntimeError('Cannot determine the SDK archives selected by the installer')
    hashes, cache = {}, {}
    print('incremental SDK: checking %d archive paths in parallel' % len(archives), flush=True)
    def check_archive(name):
        path = (sdk / archives[name]).resolve()
        if not path.is_file():
            return None  # prebuilts_sdk_path points at a directory, not an archive
        st = path.stat()
        key = [st.st_dev, st.st_ino, st.st_size, st.st_mtime_ns, st.st_ctime_ns]
        previous = old.get(name, {})
        value = previous['sha256'] if previous.get('stat') == key else digest(path)
        return name, value, key

    for result in parallel_map(check_archive, sorted(archives)):
        if result is not None:
            name, value, key = result
            hashes[name] = value
            cache[name] = {'stat': key, 'sha256': value}
    identity = {'version': 1, 'installer_sha256': digest(installer), 'archives': hashes}
    reusable = (identity_path.exists() and
                json.loads(identity_path.read_text()) == identity and installed(sdk))
    if not reusable:
        subprocess.run(['bash', str(installer)], check=True)
        if not installed(sdk):
            raise RuntimeError('SDK installer did not produce all required SDK components')
    supplement_version_directory(sdk)
    alias = src / 'third_party/rust-toolchain'
    relative = '../ohos_sdk/rust-toolchain'
    if alias.is_symlink() and os.readlink(alias) != relative:
        alias.unlink()
        alias.symlink_to(relative)
    elif not alias.exists():
        alias.symlink_to(relative)
    write_json(identity_path, identity)
    write_json(cache_path, cache)
    print('incremental SDK: archive content verified; ' +
          ('reusing installed SDK' if reusable else 'installer completed') +
          '; elapsed_s=%.3f' % (time.monotonic() - started), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('src', type=Path)
    parser.add_argument('--entry', default='build_tpc.sh',
                        choices=['build_tpc.sh', 'build.sh'])
    options = parser.parse_args()
    try:
        prepare(options.src.absolute(), options.entry)
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        print('incremental SDK: ' + str(error), file=sys.stderr)
        sys.exit(1)
