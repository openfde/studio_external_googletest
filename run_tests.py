#!/usr/bin/env python
#
# Copyright (C) 2016 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#
from __future__ import print_function

import argparse
import os
import subprocess


def parse_args():
    parser = argparse.ArgumentParser()
    parser.add_argument('--host', action='store_true')
    return parser.parse_args()


def main():
    args = parse_args()

    if args.host:
        test_location = os.path.join(os.environ['ANDROID_HOST_OUT'], 'bin')
    else:
        data_dir = os.path.join(os.environ['OUT'], 'data')
        test_location = os.path.join(data_dir, 'nativetest64')
        if not os.path.exists(test_location):
            test_location = os.path.join(data_dir, 'nativetest')

    failures = []
    for test in os.listdir(test_location):
        if not test.startswith('gtest') and not test.startswith('gmock'):
            continue

        if args.host:
            cmd = [os.path.join(test_location, test)]
            if subprocess.call(cmd) != 0:
                failures.append(test)
        else:
            device_dir = test_location.replace(os.environ['OUT'], '')
            device_path = os.path.join(device_dir, test)
            cmd = ['adb', 'shell', device_path]
            subprocess.call(cmd)

    if len(failures) > 0:
        print('Failures:')
        for test in failures:
            print(test)
    else:
        print('All tests passed!')


if __name__ == '__main__':
    main()
