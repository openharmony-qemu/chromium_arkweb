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
"""Content checks shared by workspace restoration and build preparation."""
from concurrent.futures import Future, ProcessPoolExecutor, ThreadPoolExecutor
import hashlib
from itertools import islice
import json
import os
from pathlib import Path
import re
import shutil
import stat
import sys
from threading import Lock


def digest(path):
    value = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            value.update(block)
    return value.hexdigest()


class DigestCache:
    """Deduplicate aliases during one content-verification pass, never across hosts."""

    def __init__(self, hash_file=digest):
        self.hash_file = hash_file
        self.values = {}
        self.lock = Lock()

    def __call__(self, path):
        info = path.stat()
        key = (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns)
        with self.lock:
            owner = key not in self.values
            future = self.values.setdefault(key, Future())
        if owner:
            try:
                future.set_result(self.hash_file(path))
            except BaseException as error:
                future.set_exception(error)
                raise
        return future.result()


def parallel_map(function, values, batch_size=1):
    """Bound Future overhead for large inventories, using the standard pool size."""
    iterator = iter(values)

    def batches():
        while True:
            batch = tuple(islice(iterator, batch_size))
            if not batch:
                return
            yield batch

    def apply(batch):
        return [function(value) for value in batch]

    with ThreadPoolExecutor() as pool:
        for batch in pool.map(apply, batches()):
            yield from batch


def process_batches(function, values, batch_size=512):
    """Run Python-heavy path checks in separate processes, in bounded batches."""
    if not values:
        return
    iterator = iter(values)
    workers = min(32, os.cpu_count() or 1, (len(values) + batch_size - 1) // batch_size)

    def batches():
        while True:
            batch = tuple(islice(iterator, batch_size))
            if not batch:
                return
            yield batch

    with ProcessPoolExecutor(max_workers=workers) as pool:
        for batch in pool.map(function, batches()):
            yield from batch


def copy_if_changed(source, destination):
    source, destination = Path(source), Path(destination)
    if (destination.is_file() and
            stat.S_IMODE(source.stat().st_mode) == stat.S_IMODE(destination.stat().st_mode) and
            source.stat().st_size == destination.stat().st_size and
            digest(source) == digest(destination)):
        return False
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, destination)
    # A changed checkout input can retain its old time during transfer. Do not
    # let copy2 hide that change from Ninja after the destination was restored.
    os.utime(destination, None)
    return True


def fingerprint(path):
    info = path.stat()
    return {'sha256': digest(path), 'mode': stat.S_IMODE(info.st_mode),
            'link': os.readlink(path) if path.is_symlink() else None,
            'mtime_ns': info.st_mtime_ns}


def save_timestamps(state, roots):
    paths = sorted({p for root in roots if root.is_dir()
                    for p in root.rglob('*') if p.is_file()})
    records = dict(parallel_map(lambda p: (str(p), fingerprint(p)), paths, 64))
    state.write_text(json.dumps(records) + '\n')


def restore_timestamps(state):
    """Keep final, byte-identical generated files stable after all formatters."""
    records = json.loads(state.read_text())

    def restore(item):
        name, expected = item
        path = Path(name)
        if not path.is_file():
            return 0
        actual = fingerprint(path)
        if all(actual[key] == expected[key] for key in ('sha256', 'mode', 'link')):
            if actual['mtime_ns'] != expected['mtime_ns']:
                info = path.stat()
                os.utime(path, ns=(info.st_atime_ns, expected['mtime_ns']))
                return 1
        else:
            os.utime(path, None)
        return 0

    restored = sum(parallel_map(restore, records.items(), 64))
    state.unlink()
    print('incremental preparation: preserved %d unchanged file timestamps' % restored,
          flush=True)


def update_glue_dependencies(path, add_missing=True):
    """Keep cached and freshly generated glue GN declarations identical."""
    if not path.is_file():
        return
    text = path.read_text()
    match = re.search(r'(^component\("ohos_nweb_glue_source"\) \{\n)(.*?)(^\})',
                      text, re.M | re.S)
    if not match:
        return
    body = match[2]
    dependency = '"//ohos_nweb:nweb_api_headers"'
    if not add_missing and dependency not in body:
        return
    legacy = re.search(r'\n[ \t]*public_deps = \[ ' + re.escape(dependency) +
                       r' \][ \t]*\n\s*$', body)
    if legacy:
        body = body[:legacy.start()]
    elif dependency in body:
        return
    body = body.rstrip() + '''
  if (!defined(public_deps)) {
    public_deps = []
  }
  public_deps += [ "//ohos_nweb:nweb_api_headers" ]
'''
    updated = text[:match.start(2)] + body + text[match.end(2):]
    if updated != text:
        path.write_text(updated)


if __name__ == '__main__':
    mode, *arguments = sys.argv[1:]
    if mode == 'copy':
        destination = Path(arguments[-1])
        for name in arguments[:-1]:
            copy_if_changed(Path(name), destination / Path(name).name)
    elif mode == 'save':
        save_timestamps(Path(arguments[0]), list(map(Path, arguments[1:])))
    elif mode == 'restore':
        restore_timestamps(Path(arguments[0]))
    elif mode == 'glue-deps':
        update_glue_dependencies(Path(arguments[0]), add_missing='--existing-only' not in arguments)
    else:
        raise ValueError('Unknown preparation mode: ' + mode)
