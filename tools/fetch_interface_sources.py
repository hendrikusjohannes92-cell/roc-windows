#!/usr/bin/env python3
"""
fetch_interface_sources.py
==========================
Checks out the upstream repositories that tools/generate_interfaces.py
needs, at the exact commits recorded in interfaces/SOURCES.txt.

Usage:
    python tools/fetch_interface_sources.py <deps dir>
    python tools/generate_interfaces.py --deps <deps dir> [--check]

To move to newer upstream sources, check the repositories out yourself
(for example with `git clone -b jazzy`), run generate_interfaces.py, and
commit the new interfaces/ tree including SOURCES.txt.
"""

import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent

REPOSITORIES = {
    'rosidl': 'https://github.com/ros2/rosidl.git',
    'rosidl_typesupport': 'https://github.com/ros2/rosidl_typesupport.git',
    'rcl_interfaces': 'https://github.com/ros2/rcl_interfaces.git',
    'unique_identifier_msgs':
        'https://github.com/ros2/unique_identifier_msgs.git',
    'common_interfaces': 'https://github.com/ros2/common_interfaces.git',
    'example_interfaces': 'https://github.com/ros2/example_interfaces.git',
    'geometry2': 'https://github.com/ros2/geometry2.git',
    'rmw_dds_common': 'https://github.com/ros2/rmw_dds_common.git',
}


def git(directory: Path, *arguments):
    subprocess.check_call(['git', '-C', str(directory), *arguments])


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    deps = Path(sys.argv[1]).resolve()
    deps.mkdir(parents=True, exist_ok=True)

    recorded = {}
    for line in (REPO_ROOT / 'interfaces' / 'SOURCES.txt').read_text().splitlines():
        parts = line.split()
        if len(parts) == 2 and not line.startswith('#'):
            recorded[parts[0]] = parts[1]

    for name, url in REPOSITORIES.items():
        commit = recorded.get(name)
        if not commit or commit == 'unknown':
            sys.exit('no commit recorded for ' + name)
        target = deps / name
        if not (target / '.git').is_dir():
            target.mkdir(parents=True, exist_ok=True)
            git(target, 'init', '-q')
            git(target, 'remote', 'add', 'origin', url)
        git(target, 'fetch', '-q', '--depth', '1', 'origin', commit)
        git(target, 'checkout', '-q', '--detach', 'FETCH_HEAD')
        print('{:28s} {}'.format(name, commit))
    return 0


if __name__ == '__main__':
    sys.exit(main())
