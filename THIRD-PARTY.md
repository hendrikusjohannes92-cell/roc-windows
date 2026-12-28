# Third-party software

ROC is mostly other people's work, put together. This file says whose, and
under which licence each part stays. The PolyForm Noncommercial licence in
`LICENSE` covers what Studio Drikus wrote and nothing in the tables below.

## Compiled into the libraries

The build downloads these sources and compiles them. A ROC package (the
Windows ZIP, or the tree `cmake --install` makes) contains the resulting
libraries and their headers, and under `licenses/` the licence and notice
files of each source. Nothing of them is in this repository.

| Source | Version | Licence | Libraries |
|--------|---------|---------|-----------|
| [libyaml](https://github.com/yaml/libyaml) | tag 0.2.5 | MIT | `yaml` |
| [rcutils](https://github.com/ros2/rcutils) | `29324273bf33` | Apache-2.0 | `rcutils` |
| [rcpputils](https://github.com/ros2/rcpputils) | `67590324311c` | Apache-2.0, parts BSD-3-Clause | `rcpputils` |
| [ament_index](https://github.com/ament/ament_index) | `2ccdcb8fd19a` | Apache-2.0 | `ament_index_cpp` |
| [rosidl](https://github.com/ros2/rosidl) | `74d03fe78bcd` | Apache-2.0 | the `rosidl_runtime_*` and `rosidl_typesupport_introspection_*` libraries |
| [rosidl_typesupport](https://github.com/ros2/rosidl_typesupport) | `9fcbb58b797b` | Apache-2.0 | `rosidl_typesupport_c`, `rosidl_typesupport_cpp` |
| [rosidl_dynamic_typesupport](https://github.com/ros2/rosidl_dynamic_typesupport) | `cb8c54d12c67` | Apache-2.0 | `rosidl_dynamic_typesupport` |
| [rmw](https://github.com/ros2/rmw) | `8cb94a87cf3f` | Apache-2.0 | `rmw` |
| [rmw_dds_common](https://github.com/ros2/rmw_dds_common) | `2e3ebf31850a` | Apache-2.0 | `rmw_dds_common` |
| [rmw_cyclonedds](https://github.com/ros2/rmw_cyclonedds) | `b70b71b0816f` | Apache-2.0 | `rmw_cyclonedds_cpp` |
| [Eclipse Cyclone DDS](https://github.com/eclipse-cyclonedds/cyclonedds) | tag 0.10.5 | EPL-2.0 OR BSD-3-Clause (Eclipse Distribution License 1.0) | `ddsc`; one file is compiled from a patched copy, see README.md, Patches |
| [rcl_logging](https://github.com/ros2/rcl_logging) | `727920c2592b` | Apache-2.0 | `rcl_logging_interface`, `rcl_logging_noop` |
| [rcl](https://github.com/ros2/rcl) | `a8c02c9b5143` | Apache-2.0 | `rcl`, `rcl_action`, `rcl_lifecycle`, `rcl_yaml_param_parser` |
| [rclc](https://github.com/ros2/rclc) | `45ef3de56758` | Apache-2.0 | `rclc` |
| [libstatistics_collector](https://github.com/ros-tooling/libstatistics_collector) | `150e1b0e1fbf` | Apache-2.0 | `libstatistics_collector` |
| [rclcpp](https://github.com/ros2/rclcpp) | `7c1ae1907a37` | Apache-2.0 | `rclcpp`, `rclcpp_action`, `rclcpp_lifecycle` |

Versions are the commits in `cmake/roc_upstream.cmake`; a build with
`-DROC_ROS_TAG=<branch>` takes others.

## Generated code in this repository

`interfaces/` is written by the generators of rosidl (`74d03fe78bcd`) and
rosidl_typesupport (`9fcbb58b797b`), both Apache-2.0, from the interface
definitions of the packages below. The generated code of a package stays
under the licence of that package. `interfaces/SOURCES.txt` records the
commits.

| Source | Version | Licence | Interface packages |
|--------|---------|---------|--------------------|
| [rcl_interfaces](https://github.com/ros2/rcl_interfaces) | `7aa3caf43377` | Apache-2.0 | `action_msgs`, `builtin_interfaces`, `composition_interfaces`, `lifecycle_msgs`, `rcl_interfaces`, `rosgraph_msgs`, `service_msgs`, `statistics_msgs`, `type_description_interfaces` |
| [common_interfaces](https://github.com/ros2/common_interfaces) | `a941f14bb318` | Apache-2.0 | `actionlib_msgs`, `diagnostic_msgs`, `geometry_msgs`, `nav_msgs`, `sensor_msgs`, `shape_msgs`, `std_msgs`, `std_srvs`, `stereo_msgs`, `trajectory_msgs`, `visualization_msgs` |
| [example_interfaces](https://github.com/ros2/example_interfaces) | `4ed406d1277d` | Apache-2.0 | `example_interfaces` |
| [rmw_dds_common](https://github.com/ros2/rmw_dds_common) | `2e3ebf31850a` | Apache-2.0 | `rmw_dds_common` |
| [unique_identifier_msgs](https://github.com/ros2/unique_identifier_msgs) | `901599ee92c2` | BSD-3-Clause | `unique_identifier_msgs` |
| [geometry2](https://github.com/ros2/geometry2) | `1e031f4af5c3` | BSD-3-Clause | `tf2_msgs` |

The texts are in `licenses/`: `Apache-2.0.txt`,
`BSD-3-Clause-unique_identifier_msgs.txt` and `BSD-3-Clause-geometry2.txt`.

`roc_interfaces` is ROC's own package (`src/roc_interfaces`); its generated
code is under ROC's licence.

`include/pregenerated/` holds headers that a stock build generates at build
time, written here by `tools/gen_*.py`:

| Headers | From | Licence |
|---------|------|---------|
| `rcutils/logging_macros.h` | the template of the same name in rcutils | Apache-2.0 |
| `rclcpp/logging.hpp`, `rclcpp/node_interfaces/*` | the templates of the same names in rclcpp | Apache-2.0 |
| `tracetools/*` | stand-ins for the headers of [ros2_tracing](https://github.com/ros2/ros2_tracing) with tracing compiled out | Apache-2.0 |

## In the Windows package only

The Microsoft Visual C++ runtime libraries (`vcruntime140.dll`,
`vcruntime140_1.dll`, `msvcp140*.dll`, `concrt140.dll`), so that the programs
run on a Windows without Visual Studio. Microsoft allows distributing them
with programs built with Visual Studio; they remain Microsoft's.

## Used by the tests and the adapters, not distributed

| Software | Licence | Used for |
|----------|---------|----------|
| [AbletonOSC](https://github.com/ideoforms/AbletonOSC) | MIT | `test/interop/abletonosc.py` runs its OSC server and handlers against `roc osc`; CI fetches it |
| Blender as a Python module (`bpy`) | GPL-3.0-or-later | the tests of the Blender add-on; CI installs it from PyPI |
| The Grasshopper SDK (NuGet package `Grasshopper`) | McNeel's SDK terms | compiling the Grasshopper plugin; referenced, not copied |
| Unreal Engine | Epic's licence agreement | compiling and running the Unreal plugin; nothing of the engine is in this repository or in a package |

## The Blender add-on

`connections/blender` is under the GNU General Public License, version 3 or
later, because Blender asks that of add-ons that use its Python interface.
The licence text is in `connections/blender/roc_blender/LICENSE` and inside
the add-on's archive.
