#!/usr/bin/env python
# -*- coding: utf-8 -*-

#
# Copyright (c) 2025 Huawei Device Co., Ltd.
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
#

import sys
import os
import json
import argparse

def load_without_line_comments(input_path):
    with open(input_path, 'r', encoding='utf-8') as infile:
        return json.loads(''.join(
            line for line in infile if not line.lstrip().startswith('//')))


def traverse_and_modify(obj):
    if isinstance(obj, dict):
        for key, value in obj.items():
            if "_url" in key and isinstance(value, str):
                obj[key] = "https://***/"
            if "_url" in key and isinstance(value, list):
                obj[key] = ["https://***/"]
            else:
                traverse_and_modify(value)
    elif isinstance(obj, list):
        for item in obj:
            traverse_and_modify(item)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--input', required=True)
    parser.add_argument('--output', required=True)
    args = parser.parse_args()

    data = load_without_line_comments(args.input)
    traverse_and_modify(data)

    os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
    with open(args.output, 'w', encoding='utf-8') as ofile:
        json.dump(data, ofile, indent=4, ensure_ascii=False)


if __name__ == '__main__':
    sys.exit(main())
