#!/usr/bin/env python3
"""
generate_interfaces.py
======================
Runs the upstream rosidl generators over a set of interface packages and
writes the result to  interfaces/  so the ROC build needs no Python.

For every package it produces exactly what a stock ROS 2 build produces:

  rosidl_adapter/<pkg>/                 .idl files
  rosidl_generator_type_description/    type description .json (RIHS01 hashes)
  rosidl_generator_c/<pkg>/             C structs, functions, descriptions
  rosidl_generator_cpp/<pkg>/           C++ structs, traits, builders
  rosidl_typesupport_introspection_c/   introspection type support (C)
  rosidl_typesupport_introspection_cpp/ introspection type support (C++)
  rosidl_typesupport_c/<pkg>/           rosidl_typesupport_c entry points
  rosidl_typesupport_cpp/<pkg>/         rosidl_typesupport_cpp entry points

Introspection is the only concrete type support, so the rosidl_typesupport_c
and _cpp entry points resolve to it at link time (the generators' own
single-typesupport path).  No runtime library lookup is involved.

It also writes  interfaces/manifest.cmake , which lists the packages in
dependency order for cmake/roc_interfaces.cmake.

Requirements (generation time only): Python 3, empy 3.3.x, lark.

Usage:
    python tools/generate_interfaces.py --deps <dir with upstream checkouts>
    python tools/generate_interfaces.py --deps <dir> --check   # CI drift check

<deps> must contain checkouts named:
    rosidl  rosidl_typesupport  rcl_interfaces  unique_identifier_msgs
    common_interfaces  example_interfaces  geometry2  rmw_dds_common
"""

import argparse
import filecmp
import json
import os
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent

# package name -> path of the package directory, relative to the deps dir.
# Packages that live in this repository use a path starting with "@repo/".
PACKAGES = {
    # rcl_interfaces
    'builtin_interfaces': 'rcl_interfaces/builtin_interfaces',
    'service_msgs': 'rcl_interfaces/service_msgs',
    'type_description_interfaces': 'rcl_interfaces/type_description_interfaces',
    'rcl_interfaces': 'rcl_interfaces/rcl_interfaces',
    'rosgraph_msgs': 'rcl_interfaces/rosgraph_msgs',
    'action_msgs': 'rcl_interfaces/action_msgs',
    'lifecycle_msgs': 'rcl_interfaces/lifecycle_msgs',
    'composition_interfaces': 'rcl_interfaces/composition_interfaces',
    'statistics_msgs': 'rcl_interfaces/statistics_msgs',
    'unique_identifier_msgs': 'unique_identifier_msgs',
    # DDS graph discovery
    'rmw_dds_common': 'rmw_dds_common/rmw_dds_common',
    # common_interfaces
    'std_msgs': 'common_interfaces/std_msgs',
    'std_srvs': 'common_interfaces/std_srvs',
    'geometry_msgs': 'common_interfaces/geometry_msgs',
    'sensor_msgs': 'common_interfaces/sensor_msgs',
    'nav_msgs': 'common_interfaces/nav_msgs',
    'diagnostic_msgs': 'common_interfaces/diagnostic_msgs',
    'trajectory_msgs': 'common_interfaces/trajectory_msgs',
    'visualization_msgs': 'common_interfaces/visualization_msgs',
    'shape_msgs': 'common_interfaces/shape_msgs',
    'stereo_msgs': 'common_interfaces/stereo_msgs',
    'actionlib_msgs': 'common_interfaces/actionlib_msgs',
    # extras
    'example_interfaces': 'example_interfaces',
    'tf2_msgs': 'geometry2/tf2_msgs',
    # ROC
    'roc_interfaces': '@repo/src/roc_interfaces',
}

GENERATOR_SOURCE_DIRS = [
    'rosidl/rosidl_adapter',
    'rosidl/rosidl_parser',
    'rosidl/rosidl_pycommon',
    'rosidl/rosidl_generator_type_description',
    'rosidl/rosidl_generator_c',
    'rosidl/rosidl_generator_cpp',
    'rosidl/rosidl_typesupport_introspection_c',
    'rosidl/rosidl_typesupport_introspection_cpp',
    'rosidl_typesupport/rosidl_typesupport_c',
    'rosidl_typesupport/rosidl_typesupport_cpp',
]

DEPENDENCY_TAGS = (
    'depend', 'build_depend', 'build_export_depend', 'exec_depend',
)


def package_dir(deps: Path, name: str) -> Path:
    rel = PACKAGES[name]
    if rel.startswith('@repo/'):
        return REPO_ROOT / rel[len('@repo/'):]
    return deps / rel


def interface_files(pkg_dir: Path):
    """Return the interface files of a package, relative to its directory."""
    found = []
    for sub, patterns in (('msg', ('*.msg', '*.idl')),
                          ('srv', ('*.srv', '*.idl')),
                          ('action', ('*.action', '*.idl'))):
        directory = pkg_dir / sub
        if not directory.is_dir():
            continue
        for pattern in patterns:
            found.extend(sorted(p.relative_to(pkg_dir)
                                for p in directory.glob(pattern)))
    return found


def declared_dependencies(pkg_dir: Path, name: str, files):
    """Dependencies on other interface packages, including the implicit ones."""
    deps = set()
    manifest = pkg_dir / 'package.xml'
    if manifest.is_file():
        root = ET.parse(manifest).getroot()
        for tag in DEPENDENCY_TAGS:
            for element in root.findall(tag):
                if element.text and element.text.strip() in PACKAGES:
                    deps.add(element.text.strip())
    has_srv = any(f.parts[0] == 'srv' for f in files)
    has_action = any(f.parts[0] == 'action' for f in files)
    # rosidl_generate_interfaces() adds these implicitly in a stock build.
    if has_srv or has_action:
        deps.add('service_msgs')
    if has_action:
        deps.update(('action_msgs', 'unique_identifier_msgs',
                     'builtin_interfaces'))
    deps.discard(name)
    return deps


def dependency_order(graph):
    """Topological order of {package: set(dependencies)}; stable by name."""
    order, done = [], set()

    def visit(node, trail):
        if node in done:
            return
        if node in trail:
            raise RuntimeError('dependency cycle at ' + node)
        for dep in sorted(graph[node]):
            visit(dep, trail | {node})
        done.add(node)
        order.append(node)

    for node in sorted(graph):
        visit(node, frozenset())
    return order


def transitive(graph, name):
    seen, stack = set(), list(graph[name])
    while stack:
        dep = stack.pop()
        if dep not in seen:
            seen.add(dep)
            stack.extend(graph[dep])
    return seen


def configure_template(template: Path, output: Path, name: str):
    text = template.read_text(encoding='utf-8')
    text = text.replace('@PROJECT_NAME_UPPER@', name.upper())
    text = text.replace('@PROJECT_NAME@', name)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(text, encoding='utf-8', newline='\n')


def write_arguments(path: Path, **fields):
    path.write_text(json.dumps(fields, indent=2), encoding='utf-8')
    return str(path)


def generate_package(name, deps: Path, out: Path, graph, scratch: Path):
    from rosidl_adapter import convert_to_idl
    from rosidl_generator_c import generate_c
    from rosidl_generator_cpp import generate_cpp
    from rosidl_generator_type_description import generate_type_hash
    from rosidl_typesupport_c import generate_c as generate_typesupport_c
    from rosidl_typesupport_cpp import generate_cpp as generate_typesupport_cpp
    from rosidl_typesupport_introspection_c import (
        generate_c as generate_introspection_c)
    from rosidl_typesupport_introspection_cpp import (
        generate_cpp as generate_introspection_cpp)

    # The adapter reports every file it reads and writes.  empy owns
    # sys.stdout while it runs, so silence the modules instead of the stream.
    import rosidl_adapter.action
    import rosidl_adapter.msg
    import rosidl_adapter.srv
    for module in (rosidl_adapter.msg, rosidl_adapter.srv,
                   rosidl_adapter.action):
        module.print = lambda *args, **kwargs: None

    pkg_dir = package_dir(deps, name)
    files = interface_files(pkg_dir)
    if not files:
        raise RuntimeError('no interface files found in ' + str(pkg_dir))

    # 1. .msg / .srv / .action  ->  .idl
    idl_root = out / 'rosidl_adapter' / name
    idl_rel = []
    for rel in files:
        if rel.suffix == '.idl':
            target = idl_root / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(pkg_dir / rel, target)
            idl_rel.append(rel)
        else:
            # convert_to_idl() appends the msg/ srv/ action/ directory itself.
            produced = convert_to_idl(pkg_dir, name, rel, idl_root)
            idl_rel.append(Path(produced).relative_to(idl_root))
    # A package may ship both Foo.msg and Foo.idl; keep each file once.
    idl_rel = sorted(set(idl_rel))
    idl_tuples = ['{}:{}'.format(idl_root, rel.as_posix()) for rel in idl_rel]
    idl_paths = [str(idl_root / rel) for rel in idl_rel]

    # 2. type descriptions and RIHS01 hashes
    description_root = out / 'rosidl_generator_type_description' / name
    include_paths = [
        '{}:{}'.format(dep, out / 'rosidl_generator_type_description' / dep)
        for dep in sorted(transitive(graph, name))]
    generate_type_hash(write_arguments(
        scratch / (name + '__type_description.json'),
        package_name=name,
        output_dir=str(description_root),
        idl_tuples=idl_tuples,
        include_paths=include_paths))
    description_tuples = [
        '{}:{}'.format(rel.as_posix(),
                       (description_root / rel).with_suffix('.json'))
        for rel in idl_rel]

    def arguments(generator, source_root):
        return write_arguments(
            scratch / '{}__{}.json'.format(name, generator),
            package_name=name,
            output_dir=str(out / generator / name),
            template_dir=str(deps / source_root / generator / 'resource'),
            idl_tuples=idl_tuples,
            ros_interface_files=[],
            ros_interface_dependencies=[],
            target_dependencies=idl_paths,
            type_description_tuples=description_tuples)

    # 3. the six generators
    generate_c(arguments('rosidl_generator_c', 'rosidl'))
    generate_cpp(arguments('rosidl_generator_cpp', 'rosidl'))
    generate_introspection_c(
        arguments('rosidl_typesupport_introspection_c', 'rosidl'))
    generate_introspection_cpp(
        arguments('rosidl_typesupport_introspection_cpp', 'rosidl'))
    generate_typesupport_c(
        arguments('rosidl_typesupport_c', 'rosidl_typesupport'),
        ['rosidl_typesupport_introspection_c'])
    generate_typesupport_cpp(
        arguments('rosidl_typesupport_cpp', 'rosidl_typesupport'),
        ['rosidl_typesupport_introspection_cpp'])

    # 4. per-package export headers (configure_file() in a stock build)
    resource = deps / 'rosidl'
    configure_template(
        resource / 'rosidl_generator_c' / 'resource'
        / 'rosidl_generator_c__visibility_control.h.in',
        out / 'rosidl_generator_c' / name / 'msg'
        / 'rosidl_generator_c__visibility_control.h', name)
    configure_template(
        resource / 'rosidl_generator_cpp' / 'resource'
        / 'rosidl_generator_cpp__visibility_control.hpp.in',
        out / 'rosidl_generator_cpp' / name / 'msg'
        / 'rosidl_generator_cpp__visibility_control.hpp', name)
    configure_template(
        resource / 'rosidl_typesupport_introspection_c' / 'resource'
        / 'rosidl_typesupport_introspection_c__visibility_control.h.in',
        out / 'rosidl_typesupport_introspection_c' / name / 'msg'
        / 'rosidl_typesupport_introspection_c__visibility_control.h', name)
    return len(idl_rel)


def write_manifest(out: Path, order, graph):
    lines = [
        '# Generated by tools/generate_interfaces.py - do not edit.',
        '# Interface packages in dependency order.',
        'set(ROC_INTERFACE_PACKAGES',
    ]
    lines += ['  ' + name for name in order]
    lines.append(')')
    for name in order:
        lines.append('set(ROC_INTERFACE_DEPENDS_{} {})'.format(
            name, ' '.join(sorted(graph[name]))).replace(' )', ')'))
    (out / 'manifest.cmake').write_text(
        '\n'.join(lines) + '\n', encoding='utf-8', newline='\n')


SOURCE_CHECKOUTS = (
    'rosidl', 'rosidl_typesupport', 'rcl_interfaces', 'unique_identifier_msgs',
    'common_interfaces', 'example_interfaces', 'geometry2', 'rmw_dds_common',
)
SOURCES_FILE = 'SOURCES.txt'


def write_sources(out: Path, deps: Path):
    """Record the upstream commits used.  Not part of the --check comparison."""
    lines = ['# Upstream commits interfaces/ was generated from.']
    for name in SOURCE_CHECKOUTS:
        commit = 'unknown'
        try:
            commit = subprocess.check_output(
                ['git', '-C', str(deps / name), 'rev-parse', 'HEAD'],
                stderr=subprocess.DEVNULL, text=True).strip()
        except (OSError, subprocess.CalledProcessError):
            pass
        lines.append('{:28s} {}'.format(name, commit))
    (out / SOURCES_FILE).write_text(
        '\n'.join(lines) + '\n', encoding='utf-8', newline='\n')


def normalise(root: Path, scrub):
    """Make the tree reproducible: LF endings, no absolute build paths."""
    for path in root.rglob('*'):
        if not path.is_file():
            continue
        data = path.read_bytes()
        fixed = data.replace(b'\r\n', b'\n')
        for needle in scrub:
            fixed = fixed.replace(needle.encode(), b'')
        if fixed != data:
            path.write_bytes(fixed)


def trees_differ(left: Path, right: Path):
    comparison = filecmp.dircmp(left, right, ignore=[SOURCES_FILE])
    stack, problems = [comparison], []
    while stack:
        node = stack.pop()
        problems += [str(Path(node.left) / n) for n in node.left_only]
        problems += [str(Path(node.right) / n) for n in node.right_only]
        _, mismatch, errors = filecmp.cmpfiles(
            node.left, node.right, node.common_files, shallow=False)
        problems += [str(Path(node.left) / n) for n in mismatch + errors]
        stack.extend(node.subdirs.values())
    return sorted(problems)


def main():
    # The generators emit some #include lists straight from Python sets.
    # A fixed hash seed makes that order, and so the whole tree, repeatable.
    if os.environ.get('PYTHONHASHSEED') != '0':
        environment = dict(os.environ, PYTHONHASHSEED='0')
        return subprocess.call([sys.executable] + sys.argv, env=environment)

    parser = argparse.ArgumentParser(description=__doc__.split('\n')[2])
    parser.add_argument('--deps', required=True, type=Path,
                        help='directory holding the upstream checkouts')
    parser.add_argument('--out', type=Path, default=REPO_ROOT / 'interfaces',
                        help='output directory (default: interfaces/)')
    parser.add_argument('--check', action='store_true',
                        help='regenerate to a temp dir and compare with --out')
    args = parser.parse_args()

    deps = args.deps.resolve()
    for rel in GENERATOR_SOURCE_DIRS:
        if not (deps / rel).is_dir():
            sys.exit('missing generator sources: ' + str(deps / rel))
        sys.path.insert(0, str(deps / rel))

    graph = {}
    for name in PACKAGES:
        pkg_dir = package_dir(deps, name)
        if not pkg_dir.is_dir():
            sys.exit('missing package sources: ' + str(pkg_dir))
        graph[name] = declared_dependencies(
            pkg_dir, name, interface_files(pkg_dir))
    order = dependency_order(graph)

    final = args.out.resolve()
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp) / 'interfaces'
        scratch = Path(tmp) / 'arguments'
        stage.mkdir()
        scratch.mkdir()
        total = 0
        for name in order:
            count = generate_package(name, deps, stage, graph, scratch)
            total += count
            print('  {:32s} {:3d} interface files'.format(name, count))
        write_manifest(stage, order, graph)
        normalise(stage, [str(stage) + os.sep, str(stage) + '/'])

        if args.check:
            problems = trees_differ(stage, final) if final.is_dir() else [
                str(final) + ' does not exist']
            if problems:
                print('interfaces/ is out of date ({} differences):'.format(
                    len(problems)), file=sys.stderr)
                for line in problems[:40]:
                    print('  ' + line, file=sys.stderr)
                return 1
            print('interfaces/ is up to date ({} packages, {} files)'.format(
                len(order), total))
            return 0

        write_sources(stage, deps)
        if final.exists():
            shutil.rmtree(final)
        shutil.copytree(stage, final)
    print('wrote {} packages ({} interface files) to {}'.format(
        len(order), total, final))
    return 0


if __name__ == '__main__':
    sys.exit(main())
