#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Studio Drikus
"""
Packs the add-on as roc_blender-<version>.zip, the file Blender installs with
Preferences > Get Extensions > Install from Disk (Blender 4.2 and later).

    python3 connections/blender/build.py [output directory]

The archive is the same as  blender --command extension build  makes: the
manifest, the Python files and the licence at the top level.  Needs no
Blender.
"""

import os
import re
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE, 'roc_blender')
FILES = ('blender_manifest.toml', '__init__.py', 'osc.py', 'LICENSE')


def version():
    with open(os.path.join(SOURCE, 'blender_manifest.toml'), encoding='utf-8') as manifest:
        return re.search(r'^version\s*=\s*"([^"]+)"', manifest.read(), re.MULTILINE).group(1)


def main():
    output = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'dist')
    os.makedirs(output, exist_ok=True)
    path = os.path.join(output, 'roc_blender-%s.zip' % version())
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as archive:
        for name in FILES:
            # A fixed date, so the same sources give the same archive.
            info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            with open(os.path.join(SOURCE, name), 'rb') as source:
                archive.writestr(info, source.read())
    print(path)
    return 0


if __name__ == '__main__':
    sys.exit(main())
