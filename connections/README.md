# Connections

Programs that cannot load ROC reach the ROS graph through one bridge:

```
roc osc
```

It speaks Open Sound Control (OSC) over UDP, on this computer only, and turns
OSC messages into ROS messages and back. Ableton Live, Grasshopper, Blender
and Unreal Engine are connected this way; so is anything else that can send
a UDP packet.

```
Ableton Live   <- AbletonOSC ->  \
Grasshopper    <- ROC plugin ->   \
                                   roc osc  <- DDS ->  ROS 2 nodes
Blender        <- ROC add-on ->   /
Unreal Engine  <- ROC plugin ->  /
```

| Part | Where | Checked |
|------|-------|---------|
| The bridge, `roc osc` | `src/roc_tool/` | tests on Windows and Linux, see below |
| Ableton Live | AbletonOSC, not part of this repository | in CI against AbletonOSC's own code; by hand with Live 12.1 on Windows |
| Grasshopper | `connections/grasshopper/` | in CI its network code against the bridge; by hand inside Rhino 6.13 on Windows |
| Blender | `connections/blender/` | in CI inside Blender 4.2 and 5.3 without a window; on one Windows PC in a Blender 5.3 window |
| Unreal Engine | `connections/unreal/` | on one Windows PC inside Unreal Engine 5.9 without a window; not in CI; the component has not been placed by hand |

## The bridge

```
roc osc             the bridge
roc osc --live      the bridge, and Ableton Live as a peer
roc osc -v          log every message, for finding out why nothing arrives
roc osc --help      all options
```

An application sends OSC to UDP port 11010. **The OSC address is the topic.**

```
/my/topic 1 2.5 3                                  publish
/roc/pub /cmd_vel geometry_msgs/msg/Twist 0.1 0 0 0 0 0.5   publish with a type
/roc/sub /my/topic                                 send me this topic
/roc/unsub /my/topic                               stop
```

A `/roc/sub` lasts six seconds; an application repeats it every two. The
messages arrive at the address the request came from, with the topic as OSC
address and the fields of the ROS message as arguments. `/roc/sub` takes an
optional port (send there instead) and an optional type.

Which message type a topic gets:

| The application sends | The topic is |
|-----------------------|--------------|
| `/roc/pub <topic> <type> ...`, or the topic was given with `--type` | that type |
| to a topic other nodes already use | the type they use |
| to a topic an application asked for with `/roc/sub <topic> <type>` | that type |
| only numbers, or nothing | `std_msgs/msg/Float64MultiArray` |
| one text | `std_msgs/msg/String` |
| numbers and texts together | `roc_interfaces/msg/Osc` |
| anything, under the prefix of a peer such as `/live` | `roc_interfaces/msg/Osc` |

For a stated type the values fill the fields of the message in the order the
type declares them: six numbers fill a `geometry_msgs/msg/Twist`, seven a
`geometry_msgs/msg/Pose`. A `std_msgs/Header` takes no values and is stamped
with the current time. Whole-number fields take the nearest whole number
within their range. A type whose first variable-length field is not its last
field, such as `sensor_msgs/msg/JointState`, cannot be filled this way. The
rules are in `src/roc_tool/fields.hpp`.

What the bridge cannot use it says: the application gets `/roc/error <text>`
and the same line appears once in the bridge's output. That goes for a topic
it cannot send as well: a `/roc/sub` with a type the topic does not have is
refused, and a topic whose type this ROC does not know is tried again every
five seconds.

A topic keeps the type of its first message. A message sent before any
subscriber exists waits for one, for at most two seconds.

Other commands: `/roc/ping` is answered with `/roc/pong <version> <domain>`,
`/roc/topics` with `/roc/topics <name> <type> <name> <type> ...`.

### Local only

The bridge listens on `127.0.0.1`. Programs on other machines cannot reach
it. `--any-interface` opens it to the network; there is no authentication,
so every machine that can reach the port can then publish on the graph.

On Windows, antivirus software may remove `roc.exe` the first time it runs,
because it is a new, unsigned program. Restore it and exclude it, or exclude
the folder.

## Ableton Live

Live gets its OSC interface from
[AbletonOSC](https://github.com/ideoforms/AbletonOSC) (MIT licence, by Daniel
Jones), a remote script for Live 11 and later.

1. Copy the whole AbletonOSC folder, the one that contains `manager.py`, to
   `Remote Scripts\AbletonOSC` in Live's User Library. That library is often
   `Documents\Ableton\User Library`, but not always: Settings → Library in
   Live shows where it is.
2. Start Live again; it only finds a new script when it starts. Then
   Settings → Link, Tempo & MIDI → Control Surface → AbletonOSC. Live shows
   "AbletonOSC: Listening for OSC on port 11000", and keeps the choice.
3. `roc osc --live`

Every topic under `/live` now goes to Live, and what Live sends back is
published. The addresses are AbletonOSC's; its README lists them all.

| Topic | Values | What happens |
|-------|--------|--------------|
| `/live/song/set/tempo` | 128 | sets the tempo |
| `/live/song/start_playing`, `/live/song/stop_playing` | none | transport |
| `/live/clip/fire` | track, clip | starts a clip |
| `/live/track/set/volume` | track, 0..1 | sets a track's volume |
| `/live/device/set/parameter/value` | track, device, parameter, value | sets a device parameter |
| `/live/song/get/tempo` | none | Live answers on the same topic |
| `/live/song/start_listen/tempo` | none | from now on Live sends `/live/song/get/tempo` when it changes |
| `/live/song/start_listen/beat` | none | Live sends `/live/song/get/beat` on every beat |
| `/live/track/get/name` | track | Live answers with the track and its name |

From Grasshopper, Blender or any OSC program these are plain messages to the
bridge. From a ROS node, publish `roc_interfaces/msg/Osc`, or
`std_msgs/msg/Float64MultiArray` when the values are all numbers. Whole
numbers reach Live as integers, which AbletonOSC needs for track, clip and
parameter indices.

Under `/live` an application that asked for a topic gets what Live says
there, not the questions other programs ask on the same address. A ROS node
subscribed to such a topic sees both; a question is a message without the
value.

Know this:

- AbletonOSC handles incoming messages every 100 ms. That is fine for
  parameters and for starting clips, not for playing notes in time.
- AbletonOSC itself listens on every network interface, so while it is the
  selected control surface, other machines on the network can control Live.
  That is AbletonOSC's behaviour and the bridge does not change it.
- Ports 11000 and 11001 are AbletonOSC's. Only one program can listen for
  its answers on 11001; `roc osc --live` fails to start if another one does.

Checked: `test/interop/abletonosc.py` runs AbletonOSC's real OSC server and
its real song, track and device handlers, with a stand-in for Live's song,
against the bridge: setting and reading properties, listeners, methods,
names, the beat, and that no answer travels back to Live. CI runs it on
Windows and Linux.

Checked by hand, once, with Live 12.1 Suite on Windows 11 and AbletonOSC at
commit `0ca6821` (27 December 2026): `/live/test`; the version; the tempo
read, set with a decimal number and with a whole one, and reported by Live
after `start_listen`; a track's name; the parameters of an Operator read,
and five of them set and read back; a clip created, given a note and fired;
Live stopped. A query was answered within about 0.1 s. Live took a whole
number where it expects a decimal one. On Windows AbletonOSC writes
"Non-fatal socket error" to its log whenever it answers and nobody listens
on port 11001; that is harmless.

## Grasshopper

For Rhino 6 and later. Copy `RocGrasshopper.gha` to Grasshopper's Libraries
folder (`%APPDATA%\Grasshopper\Libraries`) and restart Rhino. If the file
came through a browser, open its Properties first and tick Unblock. The
components are under the tab ROC.

**ROC Receive** gives the latest message of a topic.

| Input | |
|-------|-|
| Topic | like `/chatter` or `/live/song/get/tempo` |
| Active | false stops listening |
| Interval | least time between two updates, in milliseconds (50) |
| Port | the bridge's port (11010) |

| Output | |
|--------|-|
| Numbers | the numbers of the message, in order |
| Texts | the texts of the message, in order |
| Count | how many messages have arrived |

**ROC Send** publishes each time it is solved. An input that is wired but
has no values yet holds the message back, so a ROC Send behind a ROC Receive
waits for the first message. With nothing wired to Numbers and Texts it sends
an empty message, which is what `/live/song/start_playing` needs.

| Input | |
|-------|-|
| Topic | like `/my/topic` or `/live/song/set/tempo` |
| Numbers | the numbers to send; whole numbers go out as integers |
| Texts | the texts to send, after the numbers |
| Type | optional, like `geometry_msgs/msg/Twist` |
| Send | false sends nothing |
| Port | the bridge's port (11010) |

A slider into Numbers of a ROC Send with topic `/live/song/set/tempo` sets
Live's tempo. For the beat: one ROC Send with topic
`/live/song/start_listen/beat`, and a ROC Receive on `/live/song/get/beat`.

A component shows a warning when the bridge does not answer, and what the
bridge refused. Neither makes it solve again: a refused message is not sent a
second time, and nothing is sent again when the bridge comes back. A ROC
Receive listens to one topic; given a list it takes the first. A ROC Receive
wired into a ROC Send on the same topic is a loop; outside `/live` an
application hears its own messages.

Build: `dotnet build -c Release connections/grasshopper/RocGrasshopper`
gives `bin/RocGrasshopper.gha`. It compiles against the Grasshopper SDK of
Rhino 6.0 and needs no Rhino to build.

Checked: the OSC code and the UDP client of the plugin, against the bridge,
on Windows and Linux (`connections/grasshopper/tests`).

Checked by hand inside Rhino 6.13 with Grasshopper 1.0.0007 on Windows 11
(27 December 2026), with a definition built by a script and watched from
outside through the bridge: numbers from an OSC program through a ROC
Receive into a ROC Send and back, in about 0.1 s; the same topic seen by a
ROS node; a text from a ROS node through both components to a ROS node; a
refused message sent once and shown as a warning; the bridge going and
coming back without anything being sent again; and sliders and buttons
driving Ableton Live. Three faults of the plugin showed up there and not in
CI, and are fixed: a refused message was sent again without end, a Send
behind a Receive sent an empty message too early, and updates stopped for
good once the Grasshopper window had been closed.

Know this about Grasshopper itself: while its window is closed it solves
nothing, so a ROC Receive shows nothing new. The connection stays, and the
newest message shows when the window opens again. A minimized window is not
a closed one.

### Grasshopper to Ableton Live

With `roc osc --live` running, a slider sets a parameter of a device in
Live. `/live/device/set/parameter/value` takes track, device, parameter and
value. Wire a number parameter holding the first three (`0 0 25` is track 1,
its first device, parameter 25) into Numbers of a ROC Send, then the slider
into the same input: Grasshopper joins the two wires in the order they were
made. `/live/device/get/parameters/name` with track and device answers with
the names in order, which gives the numbers; for Operator in Live 12.1, 25
is the waveform of oscillator A, 2 is Transpose, 170 and 171 are the
filter's frequency and resonance, 4 is Volume.

A button wired into Send of a ROC Send makes it publish once per press. With
topic `/live/clip/fire` and Numbers `0 0` that starts the first clip of
track 1. With topic `/live/song/stop_playing`, and Numbers and Texts left
unwired, it stops Live.

## Blender

For Blender 4.2 and later. Preferences → Get Extensions → the arrow at the
top right → Install from Disk → `roc_blender-0.3.1.zip`. The panel is in the
sidebar of the 3D Viewport (press N), tab ROC. Press Connect.

The add-on is under the GNU General Public License, version 3 or later, as
Blender asks of add-ons; the rest of ROC is under its own licence.

**Topics that set properties.** Add makes a binding for the active object:

| Field | |
|-------|-|
| Topic | like `/my/topic` |
| Object | the object to change |
| Sets | Property, or Pose |
| Property | as Copy Data Path gives it: `location`, `scale`, `["my_prop"]`, `modifiers["Array"].count` |
| Element | for a property with several elements: 0 1 2 are X Y Z |
| Number | which number of the message, counted from 0 |
| Multiply, Add | the property becomes number × Multiply + Add |

Pose takes the first three numbers as location and the next four as rotation
(a quaternion x y z w), which is the order of `geometry_msgs/msg/Pose`. A
property is only written when a message arrives, so it can still be moved by
hand in between. A message with a value that is not a number (NaN, infinity)
is not applied, and a rotation of four zeros is left out; the panel says so.

**Publish pose.** Tick it for an object and the object publishes its location
and rotation as `geometry_msgs/msg/Pose` whenever it moves, at most Rate
times a second; the last position always goes out. The topic is
`/blender/<name>` unless you type another one in Topic.
Blender and ROS agree on the axes (Z up, right-handed). One Blender unit is
one metre unless the scene says otherwise.

A file that was connected when it was saved connects again when it is opened.

Build: `python3 connections/blender/build.py` gives
`dist/roc_blender-0.3.1.zip`.

Checked with Blender 4.2.0 and 5.3.1 as a Python module, without a window
(`connections/blender/tests`): the archive installs through Install from
Disk; bindings set properties, custom properties, modifier properties and
poses; objects publish their pose; the file reconnects after loading. There
the panel is only drawn into a stand-in that checks its properties and
buttons exist. The same tests pass in Blender 5.3.1 itself on Windows
(the Microsoft Store build), without a window.

Tried in a window of that Blender, on one PC, in a profile of its own:

- The archive was installed with the operator behind Install from Disk and
  was still there, and on, after Blender was started again.
- The tab ROC, Connect, Add and the Publish pose box were pressed through
  Blender's event simulation (`--enable-event-simulate`), which sends clicks
  through Blender's own event queue; the panel was looked at in each state.
- A number sent by another program moved the cube and the viewport showed
  it; with Publish pose ticked, `roc topic echo /blender/Cube` printed each
  new pose.
- A file saved while connected connected again when it was opened. This is
  where the window found what the tests could not: the panel went on saying
  "No answer from roc osc" after the answer had come, until the pointer
  crossed it. The add-on now asks Blender to draw the panel again when that
  changes, and the tests check that it asks.

Not checked: a hand on the mouse and the keyboard, typing into the panel's
fields (they were set from a script), the file browser of Install from
Disk, and Blender windows on macOS and Linux.

One thing about 4.2.0 as a Python module: once a property with an `update`
callback has been registered, the interpreter crashes when it ends. One such
property in an otherwise empty script is enough; 5.3.1 does not do it. The
add-on had one and has none now. An object you tick Publish pose for starts
publishing within half a second.

## Unreal Engine

A plugin, as source, in `connections/unreal/RocUnreal`: the component
**ROC Topic** for actors and the **ROC subsystem** for Blueprints and C++.
For Unreal Engine 5.9 on Windows.

**Build.** Unreal compiles the plugin, so the computer needs what Unreal asks
for to compile C++: Visual Studio 2022 or its Build Tools, with the C++
workload. With an engine from the Epic Games Launcher (put your own paths in):

```
"C:\Program Files\Epic Games\UE_5.9\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin -Plugin="C:\roc\connections\unreal\RocUnreal\RocUnreal.uplugin" -Package="C:\roc-unreal" -TargetPlatforms=Win64 -Rocket
```

It takes a few minutes and ends with `BUILD SUCCESSFUL`. Copy the result,
the folder `C:\roc-unreal`, into your project as `Plugins\RocUnreal` and
open the project. The plugin is called ROC (Edit > Plugins) and is on
without being named in the project file. A project without C++ of its own
can use it this way. The usual shortcut, the source folder straight into
`Plugins` for the editor to compile, has not been tried.

Start `roc osc` before you press Play.

**ROC Topic.** Add the component to an actor and fill in:

| Field | |
|-------|-|
| Topic | like `/chatter` |
| Receive | on: ask for the topic for as long as the actor plays |
| Type | only for publishing with a ROS type, like `geometry_msgs/msg/Twist` |

- The event **On Message** fires for every message of the topic, with its
  numbers and its texts, each in the order of the message. Last Numbers,
  Last Texts and Count keep the latest message and how many came.
- **Publish** takes an array of numbers. Publish Number, Publish Vector
  (X, Y, Z) and Publish Text are the same for one value.
- Receiving starts when the actor begins play and stops when it ends play.
  Start Receiving and Stop Receiving do it by hand, for a topic that is set
  later.

**ROC subsystem**, for what is not tied to an actor (Get Engine Subsystem,
class ROC Subsystem): Publish with a topic, numbers, texts and a type;
Subscribe and Unsubscribe; On Message with the topic, numbers and texts of
every topic that was asked for; On Error with what `roc osc` could not do;
Is Connected, which is true if `roc osc` answered in the last three seconds
and false until something was published or asked for; Set Bridge for a
bridge on another port. In C++ it is
`GEngine->GetEngineSubsystem<URocSubsystem>()`, with `RocUnreal` in the
module's dependencies.

Which message type a topic gets is the bridge's rule, the same as for every
program: see [The bridge](#the-bridge). With Type filled in, the values
fill the fields of that type in the order it declares them.

Things to know:

- **Units and axes are not converted.** Publish Vector sends X, Y and Z as
  Unreal has them: centimetres, with Y to the right. ROS counts in metres
  with Y to the left. For a position that a robot will act on, divide by 100
  and negate Y before publishing, and do the reverse with what arrives.
- **Messages arrive once per frame**, on the game thread: an event fires up
  to one frame after the bridge sent the message, at most 512 messages a
  frame, the rest in the next frame. At 60 frames a second that is up to
  17 ms of delay. Use it to show and to steer, not to close a control loop.
- **A message has to fit one UDP packet**, 65,507 bytes. Images and point
  clouds do not.
- **This computer only.** The plugin talks to 127.0.0.1, port 11010, from a
  socket that only this computer can reach. Set Bridge with the address of
  another computer changes that: the socket is then open to the network.
  That has not been tried.
- The subsystem exists in the editor as well as in a game. It is not made
  in commandlets, so not while a project is cooked.

Checked on one PC with Windows 11, Unreal Engine 5.9.0 from the Epic Games
Launcher and the Build Tools for Visual Studio 2022 (MSVC 14.44):

- The command above compiles the plugin without warnings, for the editor
  and for Win64 games, Development and Shipping.
- In the editor, without a window, the plugin's three tests pass against a
  running `roc osc`: the OSC codec; a round trip for the client, the
  subsystem and a component, each publishing on a topic of its own and
  getting the message back; and a ROC Topic component on an actor in a
  world that plays, whose event fires with what it published and whose
  topic stops coming once the actor has ended play.

  ```
  UnrealEditor-Cmd.exe <project>.uproject -ExecCmds="Automation RunTests RocUnreal; Quit" -unattended -nullrhi -RocRequireBridge
  ```

Not checked: the component placed by hand and wired in a Blueprint, a
packaged game, other engine versions, Mac and Linux. CI does not build the
plugin; there is no Unreal Engine on GitHub's machines.

## Any other OSC program

```
roc osc --peer /td=127.0.0.1:7000,7001
```

makes a program with fixed ports a peer: topics under `/td` go to port 7000
with the topic as OSC address, and what the program sends to port 7001 is
published. The program has to use addresses under the prefix. Max,
TouchDesigner, a lighting desk or a phone app that speaks OSC fits here.
None of these has been tried; what the tests cover is the bridge's side,
with a stand-in for the program.

### Unreal Engine without the plugin

Unreal has its own OSC plugin (Edit > Plugins, search for OSC), with
Blueprint nodes for a client that sends and a server that listens. It needs no compiler,
which the ROC plugin does. **This has not been run inside Unreal.** The steps
follow Epic's documentation of that plugin.

As a peer with fixed ports:

```
roc osc --peer /unreal=127.0.0.1:11020,11021
```

- In Unreal, Create OSC Server on 127.0.0.1, port 11020, and bind its
  message event. A ROS topic under `/unreal`, such as `/unreal/light`, now
  arrives there with the topic as OSC address.
- Create OSC Client to 127.0.0.1, port 11021. A message it sends with an
  address under `/unreal` is published on the topic of that name, as
  `roc_interfaces/msg/Osc`.

For a topic outside the prefix, or one with a ROS type such as
`geometry_msgs/msg/Twist`, Unreal is an application like any other: its
client sends to port 11010 with the topic as address and the values in
order, and to receive a topic it sends `/roc/sub <topic> 11020` every two
seconds, from a looping timer.

## A 3D printer

```
roc printer --simulate
```

prints a path that is still being made. Another program sends points; they
wait in a buffer of about 1.5 seconds and go to the printer as G-code for
Marlin. **The printer is simulated**: it lives in the memory of `roc.exe`,
heats in seconds, and reports at the end what it did to the part. There is no
way to connect a real one yet.

| Topic | Values | Meaning |
|-------|--------|---------|
| `/printer/start` | none | home and heat |
| `/printer/path` | `x y z area speed`, repeated | the next points |
| `/printer/finish` | none | print what is buffered, then lift, park, heaters off |
| `/printer/stop` | none | drop everything and end now |
| `/printer/state` | text | `idle`, `heating`, `ready`, `printing`, `holding`, `ending`, `fault` |
| `/printer/message` | text | why, and why points were refused |
| `/printer/status` | 9 numbers | state (0 to 6), x, y, z of the nozzle, nozzle and bed temperature, seconds buffered, points accepted, points refused |

The numbers are `std_msgs/msg/Float64MultiArray`, what `roc osc` makes of a
message with only numbers or nothing. With both programs running, anything
that speaks OSC can print: send `/printer/start`, wait for the state
`ready`, then send `/printer/path` with five numbers for every point.

`x`, `y` and `z` are millimetres from the front left corner of the bed.
`area` is the cross-section of the line on its way to the point, in mm²: a
line 0.4 wide and 0.2 high is 0.08. An `area` of 0 moves without plastic.
`speed` is in mm/s.

What it does with a stream that is not perfect:

- **The points stop coming.** The nozzle lifts right after the last move,
  so that it does not rest on the part and melt it. It goes on when 1.5
  seconds of path have arrived again, and ends the print after 20 seconds
  without (`--lead`, `--hold`).
- **A point is outside the printer, below the part, more than 1 mm above it,
  too thick, or not a number.** It is refused. The next good point is reached
  without plastic.
- **More than the hot end can melt** (3 mm³/s) is slowed down.
- **The program or the cable dies.** The printer's own inactivity timer
  (M85) switches the heaters off within 30 seconds or so after its last
  move. It does not lift the nozzle.
- **Stop** halts the printer with M410. Marlin then takes no move for one
  second, so the nozzle rests on the part that long before it lifts.
  `finish` has no such pause.

The limits are those of an Ultimaker 2 Go: 120 x 120 x 115 mm, 2.85 mm
filament, at most 260 °C for the nozzle and 110 °C for the bed.

Checked: the program against the simulated printer, on Windows and Linux; and
once by hand on Linux with the points sent as OSC through `roc osc`.
The simulation follows the source of Marlin 2.1.x where the two talk to each
other. It knows nothing about acceleration, oozing, or how plastic sticks and
cools. Not checked: any real printer, and Live, Grasshopper, Blender or
Unreal as the program that sends the points.
