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
"""Mirror the two generated HAP dependency directories without touching identical files."""
from pathlib import Path
import shutil
import sys


def sync(source, destination):
    destination.mkdir(parents=True, exist_ok=True)
    for existing in destination.iterdir():
        if not (source / existing.name).exists():
            if existing.is_dir() and not existing.is_symlink():
                shutil.rmtree(existing)
            else:
                existing.unlink()
    for item in source.iterdir():
        target = destination / item.name
        if item.is_dir():
            sync(item, target)
        elif not target.is_file() or item.read_bytes() != target.read_bytes():
            shutil.copy2(item, target)


if __name__ == '__main__':
    source, destination = map(Path, sys.argv[1:])
    for directory in ('hvigor', 'signature'):
        sync(source / directory, destination / directory)
