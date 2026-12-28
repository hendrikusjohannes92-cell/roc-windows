#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Studio Drikus
"""
The packed add-on, installed the way a user installs it.

    python3 connections/blender/build.py <dir>
    python3 connections/blender/tests/test_extension.py <dir>/roc_blender-<version>.zip

Needs Blender's Python module (pip install bpy), which gets a temporary user
folder, or Blender itself, started with a user folder to throw away:

    BLENDER_USER_RESOURCES=<empty dir> blender --background --factory-startup \
        --python connections/blender/tests/test_extension.py -- <dir>/roc_blender-<version>.zip
"""

import os
import sys
import tempfile

if 'bpy' in sys.modules:
    # Inside Blender itself.  Its profile was chosen when it started, and this
    # test installs the add-on there, so it has to be a profile to throw away.
    if not os.environ.get('BLENDER_USER_RESOURCES'):
        sys.exit('set BLENDER_USER_RESOURCES to an empty folder before starting Blender: '
                 'this test installs the add-on')
else:
    # As a Python module, Blender starts with the import: an empty profile.
    os.environ['BLENDER_USER_RESOURCES'] = tempfile.mkdtemp()

import bpy                              # noqa: E402
import addon_utils                      # noqa: E402  (importable once bpy is)

failures = 0


def check(condition, what):
    global failures
    print('[blender extension] %-56s %s' % (what, 'ok' if condition else 'FAILED'), flush=True)
    if not condition:
        failures += 1


def main():
    archive = os.path.abspath(sys.argv[-1])
    print('[blender extension] Blender %s, %s' % (bpy.app.version_string, os.path.basename(archive)))
    result = bpy.ops.extensions.package_install_files(
        filepath=archive, repo='user_default', enable_on_install=True)
    check(result == {'FINISHED'}, 'Install from Disk accepts the archive')
    module = 'bl_ext.user_default.roc_blender'
    check(any(m.__name__ == module for m in addon_utils.modules()), 'Blender lists the add-on')
    check(addon_utils.check(module)[1], 'it is enabled')
    check(hasattr(bpy.types.Scene, 'roc') and hasattr(bpy.types, 'VIEW3D_PT_roc'),
          'its properties and its panel are there')
    check(bpy.ops.roc.connect() == {'FINISHED'} and bpy.ops.roc.disconnect() == {'FINISHED'},
          'Connect and Disconnect run')
    addon_utils.disable(module)
    check(not hasattr(bpy.types.Scene, 'roc'), 'disabling removes them')
    if failures:
        print('[blender extension] %d step(s) failed' % failures)
        return 1
    print('[blender extension] ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
