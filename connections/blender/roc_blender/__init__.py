# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Studio Drikus
#
# ROC for Blender - ROS topics in Blender, through the "roc osc" bridge.
#
#   Receive   a binding takes one number of a topic's messages and writes it
#             to a property of an object (or a whole pose to an object)
#   Send      an object publishes its pose as geometry_msgs/msg/Pose whenever
#             it moves
#
# Everything is in the sidebar of the 3D Viewport, tab "ROC".  The add-on
# talks UDP to roc osc on this computer only; start that first:
#
#     roc osc
#
# No threads: a timer reads the socket sixty times a second, which is the
# only safe way to touch Blender's data from the network.

bl_info = {
    "name": "ROC",
    "author": "Studio Drikus",
    "version": (0, 3, 0),
    "blender": (4, 2, 0),
    "location": "3D Viewport > Sidebar > ROC",
    "description": "ROS topics in Blender, through the roc osc bridge of ROC",
    "category": "System",
}

import math
import re
import time

import bpy
from bpy.app.handlers import persistent
from bpy.props import (
    BoolProperty, CollectionProperty, EnumProperty, FloatProperty, IntProperty,
    PointerProperty, StringProperty,
)

from . import osc

TICK_SECONDS = 1.0 / 60.0
POSE_TYPE = 'geometry_msgs/msg/Pose'


# -- what lives only while Blender runs -------------------------------------

class Runtime:
    def __init__(self):
        self.client = None
        self.subscribed = set()     # topics asked for
        self.latest = {}            # topic -> values of its newest message
        self.sent = {}              # object name -> (pose values, time sent)
        self.publishers = None      # [(object name, 1 / rate)], None: look again
        self.publishers_at = 0.0
        self.problems = []          # newest last, for the panel
        self.shown = None           # what the panel showed last: (answers, problems)
        self.received = 0
        self.published = 0

    def problem(self, text):
        if text in self.problems:
            self.problems.remove(text)
        self.problems.append(text)
        del self.problems[:-5]


runtime = Runtime()


# -- properties stored in the .blend file -------------------------------------

class RocBinding(bpy.types.PropertyGroup):
    enabled: BoolProperty(name="Enabled", default=True)
    topic: StringProperty(
        name="Topic", default="/my/topic",
        description="The ROS topic, like /chatter or /live/song/get/tempo")
    kind: EnumProperty(
        name="Sets",
        items=[
            ('PROPERTY', "Property", "One number of the message sets one property"),
            ('POSE', "Pose", "The first three numbers set the location, the next four "
                             "(a quaternion x y z w) the rotation"),
        ],
        default='PROPERTY')
    target: PointerProperty(name="Object", type=bpy.types.Object)
    data_path: StringProperty(
        name="Property", default="location",
        description="The property, as 'Copy Data Path' gives it relative to the object: "
                    "location, scale, [\"my_prop\"], modifiers[\"Array\"].count")
    array_index: IntProperty(
        name="Element", default=0, min=0,
        description="For a property with several elements, which one: 0 1 2 are X Y Z")
    value_index: IntProperty(
        name="Number", default=0, min=0,
        description="Which number of the message, counted from 0")
    multiply: FloatProperty(name="Multiply", default=1.0)
    add: FloatProperty(name="Add", default=0.0)


class RocSceneSettings(bpy.types.PropertyGroup):
    port: IntProperty(
        name="Port", default=osc.DEFAULT_PORT, min=1, max=65535,
        description="The UDP port roc osc listens on")
    autostart: BoolProperty(
        name="Connect when the file opens", default=False,
        description="Set by Connect and cleared by Disconnect")
    rate: FloatProperty(
        name="Rate", default=30.0, min=1.0, max=240.0,
        description="The most poses per second one object publishes")
    bindings: CollectionProperty(type=RocBinding)


class RocObjectSettings(bpy.types.PropertyGroup):
    # No update callback here, or on any other property of the add-on: once a
    # property with one has been registered, Blender 4.2 as a Python module
    # crashes when the interpreter ends.  The timer finds the objects that
    # publish by itself, twice a second.
    publish: BoolProperty(
        name="Publish pose", default=False,
        description="Publish this object's location and rotation as geometry_msgs/msg/Pose "
                    "whenever it moves")
    topic: StringProperty(
        name="Topic", default="",
        description="Leave empty for /blender/<name of the object>")


# -- topic names --------------------------------------------------------------

def valid_topic(topic):
    return bool(re.fullmatch(r'(/[A-Za-z_][A-Za-z0-9_]*)+', topic))


def default_topic(name):
    """/blender/<name>, with what a ROS name cannot hold replaced by '_'."""
    cleaned = re.sub(r'[^A-Za-z0-9_]', '_', name)
    if not cleaned or not (cleaned[0].isalpha() or cleaned[0] == '_'):
        cleaned = '_' + cleaned
    return '/blender/' + cleaned


def publish_topic(obj):
    topic = obj.roc.topic.strip()
    return topic if topic else default_topic(obj.name)


# -- writing a value to a property --------------------------------------------

def _split(path):
    """'modifiers["A"].count' -> ('modifiers["A"]', 'count', None)
       'modifiers["A"]["Socket_2"]' -> ('modifiers["A"]', None, 'Socket_2')"""
    path = path.strip()
    if path.endswith(']'):
        opening = path.rfind('[')
        key = path[opening + 1:-1].strip() if opening >= 0 else ''
        if len(key) >= 2 and key[0] in '"\'' and key[-1] == key[0]:
            return path[:opening], None, key[1:-1]
    owner, _, attribute = path.rpartition('.')
    return owner, attribute, None


def _like(current, value):
    """`value` as the kind of thing `current` is."""
    if isinstance(current, bool):
        return bool(value)
    if isinstance(current, int):
        return int(round(value))
    return float(value)


def set_property(obj, path, element, value):
    """Sets obj.<path> (or one element of it).  Returns '' or what went wrong."""
    try:
        owner_path, attribute, key = _split(path)
        owner = obj.path_resolve(owner_path) if owner_path else obj
        if key is not None:                         # a custom property
            current = owner[key] if key in owner.keys() else 0.0
            if hasattr(current, '__len__') and not isinstance(current, str):
                if element >= len(current):
                    return '%s has %d elements, not %d' % (path, len(current), element + 1)
                if current[element] != _like(current[element], value):
                    current[element] = _like(current[element], value)
                    obj.update_tag()
            elif isinstance(current, str):
                return '%s is a text' % path
            elif current != _like(current, value) or key not in owner.keys():
                owner[key] = _like(current, value)
                obj.update_tag()
            return ''
        if not attribute:
            return 'no property given'
        current = getattr(owner, attribute)
        if isinstance(current, str):
            return '%s is a text' % path
        if hasattr(current, '__len__'):
            if element >= len(current):
                return '%s has %d elements, not %d' % (path, len(current), element + 1)
            wanted = _like(current[element], value)
            if current[element] != wanted:
                current[element] = wanted
        else:
            wanted = _like(current, value)
            if current != wanted:
                setattr(owner, attribute, wanted)
        return ''
    except Exception as error:                      # whatever Blender says about the path
        return '%s: %s' % (path, error)


def apply_binding(binding, values):
    obj = binding.target
    if obj is None:
        return 'no object chosen'
    numbers = [float(v) for v in values if isinstance(v, (int, float))]
    if binding.kind == 'POSE':
        if len(numbers) < 3:
            return 'a pose needs at least 3 numbers, %s has %d' % (binding.topic, len(numbers))
        # Blender takes whatever it is given: a not-a-number in a transform
        # makes the object vanish, so such a message is not applied at all.
        if not all(math.isfinite(n) for n in numbers[0:7 if len(numbers) >= 7 else 3]):
            return '%s carries a value that is not a number; not applied' % binding.topic
        location = tuple(numbers[0:3])
        if tuple(obj.location) != location:
            obj.location = location
        if len(numbers) >= 7:
            x, y, z, w = numbers[3:7]
            if x * x + y * y + z * z + w * w < 1e-12:
                # No rotation at all, which would flatten the object.
                return 'the orientation in %s is all zeros; only the position was applied' % binding.topic
            if obj.rotation_mode != 'QUATERNION':
                obj.rotation_mode = 'QUATERNION'
            if tuple(obj.rotation_quaternion) != (w, x, y, z):
                obj.rotation_quaternion = (w, x, y, z)
        return ''
    if binding.value_index >= len(numbers):
        return '%s has %d numbers, not %d' % (binding.topic, len(numbers), binding.value_index + 1)
    value = numbers[binding.value_index] * binding.multiply + binding.add
    if not math.isfinite(value):
        return '%s carries a value that is not a number; not applied' % binding.topic
    return set_property(obj, binding.data_path, binding.array_index, value)


# -- the pose of an object ----------------------------------------------------

def pose_values(obj):
    """Position x y z and orientation x y z w, as geometry_msgs/msg/Pose has them."""
    location = obj.matrix_world.to_translation()
    rotation = obj.matrix_world.to_quaternion()
    return (location.x, location.y, location.z, rotation.x, rotation.y, rotation.z, rotation.w)


# -- connection ---------------------------------------------------------------

def start(port):
    stop()
    try:
        runtime.client = osc.Client(port)
    except OSError as error:
        runtime.problem('cannot open a UDP socket: %s' % error)
        return False
    runtime.subscribed = set()
    runtime.latest = {}
    runtime.sent = {}
    runtime.publishers = None
    runtime.shown = None
    if not bpy.app.timers.is_registered(tick):
        bpy.app.timers.register(tick, first_interval=0.0, persistent=True)
    return True


def stop():
    if runtime.client is not None:
        runtime.client.close()
        runtime.client = None
    runtime.subscribed = set()


def running():
    return runtime.client is not None


def tick():
    """The timer: network in, bindings applied, moved objects out."""
    client = runtime.client
    if client is None:
        return None                                 # ends the timer
    try:
        _tick(client)
    except Exception as error:                      # a timer that raises is removed by Blender
        runtime.problem(str(error))
    # The panel shows whether roc osc answers and what went wrong.  Blender
    # draws a panel again only when it is asked to, so ask when either changes:
    # without this a file that connects when it opens goes on saying
    # "No answer" until the pointer happens to cross the panel.
    shown = (client.connected, tuple(runtime.problems))
    if shown != runtime.shown:
        runtime.shown = shown
        _redraw_panels()
    return TICK_SECONDS


def _redraw_panels():
    manager = getattr(bpy.context, 'window_manager', None)
    if manager is None:
        return
    for window in manager.windows:
        for area in window.screen.areas:
            if area.type == 'VIEW_3D':
                for region in area.regions:
                    if region.type == 'UI':
                        region.tag_redraw()


def _tick(client):
    # In: the newest message of each topic.
    fresh = set()
    for address, values in client.poll():
        runtime.latest[address] = values
        runtime.received += 1
        fresh.add(address)
    for text in client.errors:
        runtime.problem(text)
    del client.errors[:]

    # The topics the bindings of all scenes want.
    wanted = set()
    bindings = []
    for scene in bpy.data.scenes:
        for binding in scene.roc.bindings:
            if not binding.enabled:
                continue
            topic = binding.topic.strip()
            if not valid_topic(topic):
                runtime.problem("'%s' cannot be a topic name" % topic)
                continue
            wanted.add(topic)
            bindings.append((topic, binding))
    for topic in wanted - runtime.subscribed:
        client.subscribe(topic)
    for topic in runtime.subscribed - wanted:
        client.unsubscribe(topic)
        runtime.latest.pop(topic, None)
    runtime.subscribed = wanted

    # Apply what is new.  A property nothing arrives for is left alone, so it
    # can still be changed by hand.
    for topic, binding in bindings:
        if topic in fresh:
            problem = apply_binding(binding, runtime.latest[topic])
            if problem:
                runtime.problem(problem)

    # Out: objects that moved, each at most `rate` times a second.  Which
    # objects publish is looked up twice a second, not sixty times: a scene
    # can hold many thousands of objects.
    now = time.monotonic()
    if runtime.publishers is None or now - runtime.publishers_at > 0.5:
        found = {}
        for scene in bpy.data.scenes:
            interval = 1.0 / scene.roc.rate
            for obj in scene.objects:
                if obj.roc.publish and obj.name not in found:
                    found[obj.name] = interval
        runtime.publishers = list(found.items())
        runtime.publishers_at = now
        for name in set(runtime.sent) - set(found):
            del runtime.sent[name]
    for name, interval in runtime.publishers:
        obj = bpy.data.objects.get(name)
        if obj is None or not obj.roc.publish:
            continue
        topic = publish_topic(obj)
        if not valid_topic(topic):
            runtime.problem("'%s' cannot be a topic name" % topic)
            continue
        values = pose_values(obj)
        previous = runtime.sent.get(name)
        if previous is not None and (previous[0] == values or now - previous[1] < interval):
            continue
        client.publish(topic, [float(v) for v in values], POSE_TYPE)
        runtime.sent[name] = (values, now)
        runtime.published += 1


# -- operators ----------------------------------------------------------------

class ROC_OT_connect(bpy.types.Operator):
    bl_idname = "roc.connect"
    bl_label = "Connect"
    bl_description = "Start talking to roc osc on this computer"

    def execute(self, context):
        if not start(context.scene.roc.port):
            self.report({'ERROR'}, runtime.problems[-1])
            return {'CANCELLED'}
        context.scene.roc.autostart = True
        return {'FINISHED'}


class ROC_OT_disconnect(bpy.types.Operator):
    bl_idname = "roc.disconnect"
    bl_label = "Disconnect"
    bl_description = "Stop talking to roc osc"

    def execute(self, context):
        stop()
        context.scene.roc.autostart = False
        return {'FINISHED'}


class ROC_OT_binding_add(bpy.types.Operator):
    bl_idname = "roc.binding_add"
    bl_label = "Add"
    bl_description = "Let a topic set a property of the active object"

    def execute(self, context):
        binding = context.scene.roc.bindings.add()
        binding.target = context.active_object
        return {'FINISHED'}


class ROC_OT_binding_remove(bpy.types.Operator):
    bl_idname = "roc.binding_remove"
    bl_label = "Remove"
    bl_description = "Remove this binding"

    index: IntProperty()

    def execute(self, context):
        bindings = context.scene.roc.bindings
        if 0 <= self.index < len(bindings):
            bindings.remove(self.index)
        return {'FINISHED'}


# -- the panel ----------------------------------------------------------------

class VIEW3D_PT_roc(bpy.types.Panel):
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "ROC"
    bl_label = "ROC"

    def draw(self, context):
        layout = self.layout
        settings = context.scene.roc

        row = layout.row(align=True)
        if running():
            row.operator("roc.disconnect", icon='CANCEL')
        else:
            row.operator("roc.connect", icon='PLAY')
        port = row.row(align=True)
        port.enabled = not running()
        port.prop(settings, "port", text="")
        if running():
            if runtime.client.connected:
                layout.label(text="Connected to roc osc", icon='CHECKMARK')
            else:
                layout.label(text="No answer from roc osc", icon='ERROR')
                layout.label(text="Start it with:  roc osc")

        layout.label(text="Topics that set properties")
        for index, binding in enumerate(settings.bindings):
            box = layout.box()
            row = box.row(align=True)
            row.prop(binding, "enabled", text="")
            row.prop(binding, "topic", text="")
            row.operator("roc.binding_remove", text="", icon='X').index = index
            column = box.column(align=True)
            column.prop(binding, "target")
            column.prop(binding, "kind")
            if binding.kind == 'PROPERTY':
                column.prop(binding, "data_path")
                row = column.row(align=True)
                row.prop(binding, "array_index")
                row.prop(binding, "value_index")
                row = column.row(align=True)
                row.prop(binding, "multiply")
                row.prop(binding, "add")
        layout.operator("roc.binding_add", icon='ADD')

        obj = context.active_object
        if obj is not None:
            box = layout.box()
            box.label(text=obj.name, icon='OBJECT_DATA')
            box.prop(obj.roc, "publish")
            if obj.roc.publish:
                # Empty means /blender/<name>: the field shows that as its hint.
                box.prop(obj.roc, "topic", placeholder=default_topic(obj.name))
                box.prop(settings, "rate")

        if runtime.problems:
            box = layout.box()
            for text in runtime.problems:
                box.label(text=text, icon='ERROR')


# -- registration -------------------------------------------------------------

@persistent
def _file_loaded(_dummy):
    """A file that was connected when it was saved connects again."""
    stop()
    for scene in bpy.data.scenes:
        if scene.roc.autostart:
            start(scene.roc.port)
            break


classes = (
    RocBinding, RocSceneSettings, RocObjectSettings,
    ROC_OT_connect, ROC_OT_disconnect, ROC_OT_binding_add, ROC_OT_binding_remove,
    VIEW3D_PT_roc,
)


def register():
    for cls in classes:
        bpy.utils.register_class(cls)
    bpy.types.Scene.roc = PointerProperty(type=RocSceneSettings)
    bpy.types.Object.roc = PointerProperty(type=RocObjectSettings)
    bpy.app.handlers.load_post.append(_file_loaded)


def unregister():
    stop()
    if bpy.app.timers.is_registered(tick):
        bpy.app.timers.unregister(tick)
    if _file_loaded in bpy.app.handlers.load_post:
        bpy.app.handlers.load_post.remove(_file_loaded)
    del bpy.types.Object.roc
    del bpy.types.Scene.roc
    for cls in reversed(classes):
        bpy.utils.unregister_class(cls)
