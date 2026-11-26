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
"""Reuse GN output only while arguments and GN's own recorded inputs are fresh."""
from pathlib import Path
from datetime import date
import hashlib
import json
import os
import shlex
import subprocess
import sys


def current_context(src):
    revisions = {}
    for name in ('.', 'arkweb', 'cef'):
        result = subprocess.run(['/usr/bin/git', '-C', str(src / name),
                                 'rev-parse', 'HEAD'], capture_output=True, text=True)
        revisions[name] = result.stdout.strip() if result.returncode == 0 else None
    keys = ('CC', 'CXX', 'AR', 'NM', 'CFLAGS', 'CXXFLAGS', 'LDFLAGS',
            'SOURCE_DATE_EPOCH', 'TZ')
    environment = {key: os.environ.get(key) for key in keys}
    return {'version': 1, 'git_revisions': revisions, 'date': date.today().isoformat(),
            'environment_sha256': hashlib.sha256(
                json.dumps(environment, sort_keys=True).encode()).hexdigest()}


def formatted(gn, text):
    return subprocess.check_output([str(gn), 'format', '--stdin'],
                                   input=text, text=True).strip()


def is_current(build, arguments, gn):
    required = ['args.gn', 'build.ninja', 'build.ninja.stamp', 'build.ninja.d']
    if not all((build / name).is_file() for name in required):
        return False
    if formatted(gn, arguments) != formatted(gn, (build / 'args.gn').read_text()):
        return False
    stamp = (build / 'build.ninja.stamp').stat().st_mtime_ns
    contents = (build / 'build.ninja.d').read_text().replace('\\\n', '')
    _, separator, dependencies = contents.partition(': ')
    if not separator:
        return False
    paths = [build / p for p in shlex.split(dependencies)]
    paths.extend([gn, build / 'args.gn'])
    return all(p.exists() and p.stat().st_mtime_ns <= stamp for p in paths)


def main():
    check_only = sys.argv[1:2] == ['--check']
    arguments_list = sys.argv[2:] if check_only else sys.argv[1:]
    build = Path(arguments_list[0])
    arguments = arguments_list[1]
    gn = Path('buildtools/linux64/gn').absolute()
    context = current_context(Path.cwd())
    state = build / '.arkweb-gn-context.json'
    try:
        old_context = json.loads(state.read_text())
    except (OSError, ValueError):
        old_context = None
    if old_context == context and is_current(build, arguments, gn):
        print('incremental GN: arguments and recorded inputs unchanged', flush=True)
        return 0
    if check_only:
        return 1
    code = subprocess.call([str(gn), 'gen', str(build),
                            '--export-compile-commands', '--args=' + arguments])
    if code == 0:
        state.write_text(json.dumps(context, indent=2) + '\n')
    return code


if __name__ == '__main__':
    sys.exit(main())
