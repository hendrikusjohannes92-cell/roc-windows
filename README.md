# ROC — Robot Operations and Connections on Windows

ROC connects programs on Windows over ROS 2. It is ROS 2 without the
installation: one folder with a command line tool, the ROS 2 Jazzy libraries
as DLLs, and adapters for programs that were never meant to talk to robots.

- **`roc osc` connects programs.** It is a bridge between Open Sound Control
  (OSC) and ROS 2 topics. Ableton Live, Grasshopper, Blender and Unreal
  Engine are connected this way, and so is any other program that can send
  OSC. A slider in Grasshopper sets a synthesizer in Live, and a ROS 2 node
  can listen to both.
- **The DLLs are ROS 2.** rcl, rclc and rclcpp with actions and lifecycle, on
  Cyclone DDS, built with plain CMake: no colcon, no ament tool chain, no
  Python at build time. A program of yours links against them and is an
  ordinary ROS 2 node.
- **It is on the same graph as stock ROS 2.** ROC speaks DDS on the wire, so
  stock ROS 2 Jazzy nodes and tools see ROC programs and talk to them.

For Windows 10 and later, 64-bit. It has run on Windows 11 and on GitHub's
Windows Server 2022 machines. Linux builds from source and is where half of
the testing happens; there is no Linux package.

ROC is free for noncommercial use; see [Licence](#licence).

## Get it

Download `roc-<version>-Windows-AMD64.zip` from the
[Releases](../../releases) page and unpack it, for example to `C:\roc`.
Nothing is installed and nothing is added to `PATH`.

```
C:\roc\bin          roc.exe and the DLLs
C:\roc\lib          import libraries, lib\cmake\roc
C:\roc\include      headers
C:\roc\connections  RocGrasshopper.gha, the Blender add-on, the Unreal plugin as source, the guide
C:\roc\licenses     the licences of everything in the package
```

`roc.exe` is new and not signed. Windows SmartScreen may ask before it runs
it, and antivirus software may remove it after its first run: Norton 360 did
that to an earlier build, on a guess from its behaviour and not on a match
with known malware. If it happens, restore the file and exclude it, or
exclude the folder. Every release lists the SHA-256 of its ZIP.

## Try it

In `C:\roc\bin`:

```
roc doctor
```

prints the settings and runs a self test; expect `self test  ok`. Then, in
two terminals:

```
roc topic pub /chatter "hello"      publishes the text once a second
roc topic echo /chatter             prints it as it arrives
```

`roc node list`, `roc topic list` and `roc service list` show the graph.
`roc topic echo` prints any message type from the interface packages listed
under [What is in it](#what-is-in-it).

## Connect a program

```
roc osc
```

starts the bridge. It listens for OSC on UDP port 11010, on this computer
only. **The OSC address is the topic**: a program that sends
`/my/topic 1 2.5 3` publishes three numbers on the ROS topic `/my/topic`, and
a program that asks for a topic gets its messages as OSC.

| Program | How | State |
|---------|-----|-------|
| Ableton Live 11 and later | `roc osc --live`, and AbletonOSC, the script that gives Live an OSC interface | tried with Live 12.1 |
| Grasshopper, Rhino 6 and later | `RocGrasshopper.gha`: the components ROC Send and ROC Receive | tried inside Rhino 6.13 |
| Blender 4.2 and later | the add-on `roc_blender` | tested inside Blender 4.2 and 5.3 without a window; tried in a Blender 5.3 window |
| Unreal Engine 5.9 | the plugin `RocUnreal`, as source: the component ROC Topic for actors and Blueprints | its tests pass inside Unreal Engine 5.9 without a window, on one PC; nobody has placed the component by hand yet |
| TouchDesigner, Max and anything else with OSC | the program's own OSC support | the bridge's side is tested; none of these programs has been tried |

[connections/README.md](connections/README.md) says how to set each one up,
which message type a topic gets, and what was tried in each program.

The bridge carries topics. Services, actions and parameters do not cross it.

## Print a path while it is being made

```
roc printer --simulate
```

takes a path from a topic, point by point, and prints it while more points
are still coming: a vase wall that follows a slider or a piece of music. **Only
a simulated printer so far**; the program has no way to reach a real one.
[connections/README.md](connections/README.md#a-3d-printer) has the topics
and the rules.

## Your own node

A C++ program against the package:

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_node CXX)
set(CMAKE_CXX_STANDARD 17)

find_package(roc CONFIG REQUIRED)

add_executable(my_node my_node.cpp)
target_link_libraries(my_node PRIVATE ros2::rclcpp ros2::std_msgs)
```

```powershell
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:\roc
cmake --build build
$env:PATH = "C:\roc\bin;$env:PATH"
build\my_node.exe
```

`examples/hello_roc` is such a project. Targets are named `ros2::<library>`:
`ros2::rcl`, `ros2::rclc`, `ros2::rclcpp`, `ros2::rclcpp_action`,
`ros2::rclcpp_lifecycle`, and one per interface package
(`ros2::sensor_msgs`, ...).

The package is a Release build made with clang-cl. Build your program in
Release (or RelWithDebInfo) too; a Debug build uses a different C++ runtime
and must not be mixed with these DLLs.

## What is in it

| Part | Source |
|------|--------|
| Eclipse Cyclone DDS 0.10.5 | upstream; one patched file, see [Patches](#patches) |
| `rmw_cyclonedds_cpp` | upstream Jazzy, unmodified |
| `rcl`, `rcl_action`, `rcl_lifecycle`, `rclc` | upstream Jazzy, unmodified |
| `rclcpp`, `rclcpp_action`, `rclcpp_lifecycle` | upstream Jazzy, unmodified |
| Type support for 25 interface packages, 236 interfaces | written by the upstream rosidl generators, checked in under `interfaces/` |
| `roc`, a command line tool for the graph, with `roc osc`, the bridge between Open Sound Control and topics, and `roc printer`, a live path to a simulated 3D printer | `src/roc_tool/` |
| A Grasshopper plugin, a Blender add-on and an Unreal Engine plugin that use the bridge | `connections/` |

Interface packages: `action_msgs`, `actionlib_msgs`, `builtin_interfaces`,
`composition_interfaces`, `diagnostic_msgs`, `example_interfaces`,
`geometry_msgs`, `lifecycle_msgs`, `nav_msgs`, `rcl_interfaces`,
`rmw_dds_common`, `roc_interfaces`, `rosgraph_msgs`, `sensor_msgs`,
`service_msgs`, `shape_msgs`, `statistics_msgs`, `std_msgs`, `std_srvs`,
`stereo_msgs`, `tf2_msgs`, `trajectory_msgs`, `type_description_interfaces`,
`unique_identifier_msgs`, `visualization_msgs`.

## What has been checked, and where

| Check | Windows (clang-cl, CI) | Linux (gcc, CI) |
|-------|:---:|:---:|
| Build of everything | yes | yes |
| Topics, services, actions, parameters and lifecycle between two processes | yes | yes |
| A talker and a listener started with no configuration in the environment | yes | yes |
| A service call with every socket on the loopback interface | yes | yes |
| The DDS ports are closed for other addresses in that configuration | yes | yes |
| rclc publish and subscribe (C API) | yes | yes |
| `roc doctor`, and `roc topic echo` of a topic another program publishes | yes | yes |
| `roc osc`: the OSC codec and the mapping of values to message fields, malformed packets included | yes | yes |
| `roc osc` between an OSC application, an OSC program with a fixed port and a ROS node | yes | yes |
| `roc osc` against AbletonOSC's own OSC server and handlers, without Live | yes | yes |
| The network code of the Grasshopper plugin and of the Blender add-on against `roc osc` | yes | yes |
| The Blender add-on inside Blender 4.2 and 5.3, without a window | no | yes |
| `roc printer` against a simulated Marlin: points that stop coming, a stop at any moment, bad points, a noisy and a cut connection | yes | yes |
| Install, then build and run `examples/hello_roc` against the installed tree | yes | yes |
| ZIP package | yes | no |

CI is `.github/workflows/ci.yml`; every push runs it. The tests are in
`test/full/`, `test/interop/` and `connections/*/tests`.

Checked on Linux against a stock ROS 2 Jazzy install (RoboStack packages),
both sides on one machine, with `test/interop/stock_ros2.sh`:

- Stock side on `rmw_cyclonedds_cpp`: `ros2 node list`, `ros2 topic list`,
  `ros2 topic echo`, a stock talker heard by ROC, `ros2 service call` in both
  directions, `ros2 param get/set/list`, `ros2 action send_goal` and
  `ros2 lifecycle set/get` all work against ROC nodes.
- Stock side on `rmw_fastrtps_cpp` (the stock default): the graph and topics
  work in both directions. Services, actions and parameters do not. Stock
  Cyclone DDS and stock Fast DDS fail against each other in the same way, so
  this is the known cross-vendor limit and not something ROC adds.
- The stock install ships type descriptions for 235 of the 236 interfaces in
  `interfaces/`, all but ROC's own. The type hashes are identical in all 235.

Tried by hand on one Windows 11 PC, with an earlier build of this version:
`roc doctor`, `roc topic echo`, the lists, and `roc osc` with Ableton Live
12.1 and with Grasshopper in Rhino 6.13. On the same PC, with this version:
the Blender add-on in a Blender 5.3 window, its buttons pressed through
Blender's event simulation; and the Unreal plugin, compiled against Unreal
Engine 5.9 for the editor and for Win64 games, with its tests run inside
the editor without a window. CI does not build the Unreal plugin.
[connections/README.md](connections/README.md) says what exactly.

Not checked:

- Against a stock ROS 2 install on Windows, and between two machines.
- RViz, rosbag2, Nav2 and other stock tools. They are used from a stock
  install; ROC does not rebuild them.
- Every OSC program other than Live, Grasshopper and Blender.
- The Blender add-on with a hand on the mouse: typing into its fields, and
  the file browser of Install from Disk.
- The Unreal plugin placed by hand in a level, in a packaged game, and with
  any engine version other than 5.9.
- `roc printer` with a real printer. It cannot connect to one yet.
- Windows 10.

## Build it yourself

Windows needs Visual Studio 2022 (or its Build Tools) with the C++ workload,
LLVM (clang-cl, lld-link), CMake 3.25 or newer, Ninja and Git. Run this from
an "x64 Native Tools Command Prompt for VS 2022":

```powershell
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_LINKER=lld-link -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure -j 1
cmake --install build --prefix C:\roc
```

Linux needs gcc, CMake 3.25 or newer, Ninja and Git:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure -j 1
cmake --install build --prefix ~/roc
```

The first configure downloads the upstream sources, at fixed commits. The
build is about 1900 compile and link steps.

Options:

| Option | Default | Meaning |
|--------|---------|---------|
| `ROC_DEFAULT_DISCOVERY_RANGE` | `LOCALHOST` | range used when `ROS_AUTOMATIC_DISCOVERY_RANGE` is not set |
| `ROC_BUILD_TESTS` | `ON` | build the tests |
| `ROC_BUILD_RCLC` | `ON` | build rclc |
| `ROC_BUILD_RCLCPP` | `ON` | build rclcpp, rclcpp_action, rclcpp_lifecycle |
| `ROC_ROS_TAG` | `pinned` | `pinned` builds the commits listed in `cmake/roc_upstream.cmake`; a branch or tag such as `jazzy` follows that instead |
| `ROC_CYCLONEDDS_TAG` | `0.10.5` | tag of Cyclone DDS |

A tag `v<version>` makes CI publish the package it built and tested as a
release.

## Discovery and the network

A stock ROS 2 process announces itself on the local network as soon as it
starts, and accepts what the network publishes. ROC does not: with nothing
set, discovery is limited to the machine the process runs on (`LOCALHOST`).
A node that drives hardware is therefore not reachable from the LAN unless
you ask for that.

| You want | Set |
|----------|-----|
| ROC programs on one machine talking to each other | nothing |
| A stock ROS 2 shell on the same machine to see them | `ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST` in that shell |
| Other machines on the LAN | `ROS_AUTOMATIC_DISCOVERY_RANGE=SUBNET` on every side |

Both sides also need the same `ROS_DOMAIN_ID` (0 when unset).

What this is and is not:

- `SUBNET` has no authentication. DDS Security is not built. Anything on the
  LAN that uses the same domain can read your topics and publish to them,
  including command topics.
- `LOCALHOST` is not a firewall. The process does not announce itself and
  does not look for others, but its UDP ports are still open on every network
  interface. The firewall of the machine is the boundary.
- Nothing between a publisher and a subscriber checks or limits a message. A
  node that moves something has to check its own commands.
- `roc osc` listens on `127.0.0.1` only. `--any-interface` opens it to the
  network, again without authentication.

The build default comes from rcl's own option `RCL_DEFAULT_DISCOVERY_RANGE`;
`-DROC_DEFAULT_DISCOVERY_RANGE=SUBNET` gives the stock behaviour.

### One machine, no dependence on the network card

Nodes on one machine reach each other through the address of the network
card, as in stock ROS 2. Cyclone DDS does not follow a card that goes down
or changes its address while nodes run (ros2/rmw_cyclonedds issue 483). For
a graph that lives on one machine and has to survive that, put every socket
on the loopback interface, in the environment of every process:

```
CYCLONEDDS_URI=<CycloneDDS><Domain><General><Interfaces><NetworkInterface address='127.0.0.1'/></Interfaces></General></Domain></CycloneDDS>
```

Stock ROS 2 nodes in their default configuration do not see nodes started
this way. It is also the way to keep a graph closed for the network: every
port then listens on 127.0.0.1 only. Without it, the DDS ports of a node
listen on all addresses of the computer, as in stock ROS 2, and the firewall
is what keeps others out.

## Interfaces

`interfaces/` holds the generated code for all 25 packages, so a build needs
no Python and no generators. `interfaces/SOURCES.txt` records the upstream
commits it was generated from, and CI regenerates it and fails on any
difference.

To change or add an interface, for example a message in
`src/roc_interfaces/msg/`:

```sh
sudo apt install python3-empy python3-lark      # empy 3.3.x
python3 tools/fetch_interface_sources.py /tmp/deps
python3 tools/generate_interfaces.py --deps /tmp/deps
```

Then commit the changes under `interfaces/`. The generator runs on Linux;
its output is the same for both platforms.

## Patches

Upstream sources are compiled as they are, with one file excepted. It is
defined in `cmake/roc_patches.cmake`, applied to a copy in the build tree at
configure time, and configure fails if upstream no longer contains the
replaced lines.

- `cyclonedds/src/core/ddsi/src/ddsi_udp.c`, active on Windows only. With
  multicast off, which is what the `LOCALHOST` range asks for, Cyclone DDS
  binds its sending socket to the address of the network card, and the
  middleware announces itself to 127.0.0.1. Windows refuses to send from a
  socket bound that way to 127.0.0.1
  (`ddsi_udp_conn_write ... failed with retcode -3`), so two processes on one
  Windows machine never find each other. The patch binds that socket to the
  wildcard address when one network interface is in use. Addresses, ports
  and everything on the wire stay as upstream has them.
  `ROC_XMIT_UC_BIND_ANY=ON` compiles the same in on Linux, which is how CI
  runs that code path there.
- The same file, on every system. Upstream opens the ports a node receives on
  for all addresses of the computer, also when `CYCLONEDDS_URI` names the
  loopback interface alone. With loopback as the only interface they now
  listen on 127.0.0.1 and nothing from the network reaches them. Any other
  configuration is as upstream has it.

## Limits

- No DDS Security and no shared-memory transport.
- No log files. Console output and `/rosout` work; the file logger
  (`rcl_logging_spdlog`) is not built.
- The middleware is linked in. `RMW_IMPLEMENTATION` has no effect.
- No ament resource index. Anything that finds packages at run time does not
  work: `rclcpp_components` (not built), pluginlib, and generic publishers
  and subscriptions that look a type up by name.
- No Python client library (`rclpy`).
- `roc osc` carries topics. Services, actions and parameters do not cross it.
- `ROS_STATIC_PEERS` has not been tried.
- Services, actions and parameters between Cyclone DDS and Fast DDS do not
  work, in stock ROS 2 as in ROC. Put the stock side on
  `RMW_IMPLEMENTATION=rmw_cyclonedds_cpp` when you need them.
- Only x64 has been built.
- The programs are not signed.

## Repository layout

```
CMakeLists.txt              options, compiler flags, the upstream sources
cmake/roc_full.cmake        the libraries, the roc tool, install and package
cmake/roc_interfaces.cmake  one set of libraries per interface package
cmake/roc_patches.cmake     the one patched upstream file
cmake/roc_upstream.cmake    the upstream commits that get built
interfaces/                 generated type support (do not edit by hand)
include/pregenerated/       three sets of headers a stock build generates
tools/                      the generators for both
src/roc_tool/               the roc command line tool, roc osc and roc printer included
src/roc_interfaces/         the message type of roc osc (.msg)
connections/                Grasshopper plugin, Blender add-on, Unreal plugin, the guide
examples/hello_roc/         a project that uses an installed ROC
test/full/                  cross-process tests
test/interop/               checks against a stock ROS 2 install and against AbletonOSC
licenses/                   licence texts of the upstream code in interfaces/
```

## Licence

ROC is free to use for **noncommercial** purposes: personal use, study,
hobby and research, and use by noncommercial organisations. Commercial use
needs permission from Studio Drikus first; open an issue in this repository
to ask. The terms are the PolyForm Noncommercial License 1.0.0 in
[LICENSE](LICENSE).

That licence covers what Studio Drikus wrote: the `roc` tool with `roc osc`,
`roc_interfaces`, the Grasshopper plugin, the Unreal Engine plugin, the build
and test code and the documentation. Three things are under other terms:

- The Blender add-on in `connections/blender` is under the GNU General
  Public License, version 3 or later. Blender asks that of add-ons that use
  its Python interface.
- The code in `interfaces/` and `include/pregenerated/` is generated from
  ROS 2 sources and stays under their licences, Apache-2.0 for most and
  BSD-3-Clause for two packages.
- The libraries in a ROC package are builds of ROS 2, Cyclone DDS and
  libyaml. They stay under the licences of those projects, which are in the
  `licenses` folder of the package.

[THIRD-PARTY.md](THIRD-PARTY.md) lists every source, its version and its
licence.

## Names

ROS is a trademark of Open Source Robotics Foundation, Inc. ROC is an
independent project. It is not affiliated with or endorsed by Open Robotics,
Ableton, Robert McNeel & Associates, the Blender Foundation, Epic Games or
any other maker of the programs named here.
