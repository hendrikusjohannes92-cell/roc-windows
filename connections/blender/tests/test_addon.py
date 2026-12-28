#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Studio Drikus
"""
The add-on inside Blender, against a real "roc osc".

Needs Blender's Python module (pip install bpy) or Blender itself:

    python3 connections/blender/tests/test_addon.py --roc <dir with roc>
    blender --background --python connections/blender/tests/test_addon.py -- --roc <dir>

Blender runs without a window here, so the timer of the add-on is called by
hand and the panel is not drawn: what the panel looks like is not checked.
"""

import argparse
import os
import subprocess
import sys
import tempfile
import time

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
import roc_blender                      # noqa: E402
from roc_blender import osc             # noqa: E402

PORT = 47600
failures = 0


class Layout:
    """Stands in for Blender's UI layout: records what a panel draws and
    refuses properties and operators that do not exist."""

    def __init__(self, drawn):
        self.drawn = drawn
        self.enabled = True

    def row(self, **_):
        return Layout(self.drawn)

    box = column = row

    def label(self, text='', **_):
        self.drawn.append(text)

    def prop(self, data, name, placeholder='', **_):
        if not hasattr(data, name):
            raise AttributeError('the panel shows a property that does not exist: ' + name)
        self.drawn.append(name)
        if placeholder:
            self.drawn.append(placeholder)      # the hint an empty field shows

    def operator(self, idname, **_):
        category, _, name = idname.partition('.')
        if not hasattr(bpy.types, '%s_OT_%s' % (category.upper(), name)):
            raise AttributeError('the panel has a button for an operator that does not exist: ' + idname)
        self.drawn.append(idname)
        return type('Properties', (), {})()


def draw_panel():
    drawn = []
    panel = type('Panel', (), {})()
    panel.layout = Layout(drawn)
    roc_blender.VIEW3D_PT_roc.draw(panel, bpy.context)
    return drawn


def check(condition, what):
    global failures
    print('[blender] %-66s %s' % (what, 'ok' if condition else 'FAILED'), flush=True)
    if not condition:
        failures += 1


def main():
    arguments = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument('--roc', required=True, help='the directory with the roc program')
    options = parser.parse_args(arguments)

    print('[blender] Blender %s, Python %s' % (bpy.app.version_string, sys.version.split()[0]))
    roc = os.path.join(options.roc, 'roc.exe' if os.name == 'nt' else 'roc')
    environment = dict(os.environ, ROS_DOMAIN_ID='69', ROS_AUTOMATIC_DISCOVERY_RANGE='LOCALHOST')
    bridge = subprocess.Popen([roc, 'osc', '--port', str(PORT), '--allow-quit'], env=environment)

    other = osc.Client(PORT)            # any other program on the graph
    heard = []

    def pump(seconds):
        end = time.time() + seconds
        while time.time() < end:
            roc_blender.tick()
            heard.extend(other.poll())
            time.sleep(0.005)

    def until(done, again=None, seconds=20):
        end = time.time() + seconds
        while time.time() < end:
            if again:
                again()
            pump(0.1)
            if done():
                return True
        return done()

    try:
        roc_blender.register()
        check(hasattr(bpy.types.Scene, 'roc') and hasattr(bpy.types.Object, 'roc') and
              hasattr(bpy.types, 'VIEW3D_PT_roc'),
              'the add-on registers its properties and its panel')
        # The stand-in layout below takes any argument; the real one has to know this one.
        check('placeholder' in bpy.types.UILayout.bl_rna.functions['prop'].parameters,
              'this Blender can show a hint in an empty field')

        bpy.ops.wm.read_factory_settings(use_empty=True)
        scene = bpy.context.scene
        bpy.ops.mesh.primitive_cube_add()
        cube = bpy.context.active_object
        cube.name = 'Cube'
        scene.roc.port = PORT

        drawn = draw_panel()
        check('roc.connect' in drawn and 'roc.binding_add' in drawn and 'roc.disconnect' not in drawn,
              'the panel, not connected: a Connect button and Add')

        # Blender draws the panel again only when asked to.  Count the asking.
        redraws = []
        redraw_panels = roc_blender._redraw_panels
        roc_blender._redraw_panels = lambda: (redraws.append(len(redraws)), redraw_panels())

        check(bpy.ops.roc.connect() == {'FINISHED'} and roc_blender.running(), 'Connect starts the connection')
        check(until(lambda: roc_blender.runtime.client.connected), 'roc osc answers the add-on')
        pump(0.1)
        check(roc_blender.runtime.shown == (True, ()) and len(redraws) >= 1,
              'and the panel is asked to draw that')
        quiet = len(redraws)
        pump(0.5)
        check(len(redraws) == quiet, 'nothing new to show: the panel is left alone')

        # ---- topics that set properties ----------------------------------
        bpy.ops.roc.binding_add()
        height = scene.roc.bindings[0]
        check(height.target == cube, 'a new binding takes the active object')
        height.topic = '/blender_test/height'
        height.data_path = 'location'
        height.array_index = 2
        height.multiply = 2.0
        height.add = 1.0
        check(until(lambda: abs(cube.location.z - 7.0) < 1e-6,
                    lambda: other.publish('/blender_test/height', [3.0])),
              'a number sets one element of a property (3 x 2 + 1 = 7)')

        bpy.ops.roc.binding_add()
        width = scene.roc.bindings[1]
        width.topic = '/blender_test/three'
        width.data_path = 'scale'
        width.array_index = 0
        width.value_index = 2
        check(until(lambda: abs(cube.scale.x - 30.0) < 1e-6,
                    lambda: other.publish('/blender_test/three', [10.0, 20.0, 30.0])),
              'the third number of a message, chosen by its index')

        cube['level'] = 0
        cube['amount'] = 0.0
        bpy.ops.roc.binding_add()
        level = scene.roc.bindings[2]
        level.topic = '/blender_test/level'
        level.data_path = '["level"]'
        bpy.ops.roc.binding_add()
        amount = scene.roc.bindings[3]
        amount.topic = '/blender_test/level'
        amount.data_path = '["amount"]'
        check(until(lambda: cube['level'] == 5 and abs(cube['amount'] - 4.6) < 1e-6,
                    lambda: other.publish('/blender_test/level', [4.6])),
              'custom properties: a whole-number one is rounded, a float one is not')

        modifier = cube.modifiers.new('Array', 'ARRAY')
        bpy.ops.roc.binding_add()
        count = scene.roc.bindings[4]
        count.topic = '/blender_test/count'
        count.data_path = 'modifiers["Array"].count'
        check(until(lambda: modifier.count == 4, lambda: other.publish('/blender_test/count', [4.0])),
              'a property of a modifier, by its data path')

        bpy.ops.object.empty_add()
        empty = bpy.context.active_object
        empty.name = 'Target'
        bpy.ops.roc.binding_add()
        pose = scene.roc.bindings[5]
        pose.topic = '/blender_test/pose'
        pose.kind = 'POSE'
        pose.target = empty
        sent_pose = [1.0, 2.0, 3.0, 0.0, 0.0, 0.7071067811865476, 0.7071067811865476]
        check(until(lambda: tuple(round(v, 5) for v in empty.location) == (1.0, 2.0, 3.0) and
                    empty.rotation_mode == 'QUATERNION' and
                    abs(empty.rotation_quaternion.w - 0.70711) < 1e-4 and
                    abs(empty.rotation_quaternion.z - 0.70711) < 1e-4,
                    lambda: other.publish('/blender_test/pose', sent_pose, 'geometry_msgs/msg/Pose')),
              'a geometry_msgs/Pose sets location and rotation')

        # What Blender must not be given.  A not-a-number in a transform makes
        # the object vanish; an orientation of zeros flattens it.
        not_a_number = [float('nan'), 5.0, 5.0, 0.0, 0.0, 0.0, 1.0]
        check(until(lambda: any('not a number' in text for text in roc_blender.runtime.problems),
                    lambda: other.publish('/blender_test/pose', not_a_number, 'geometry_msgs/msg/Pose'),
                    seconds=5) and
              tuple(round(v, 5) for v in empty.location) == (1.0, 2.0, 3.0),
              'a pose with a value that is not a number is not applied')
        zeros = [4.0, 5.0, 6.0, 0.0, 0.0, 0.0, 0.0]
        check(until(lambda: tuple(round(v, 5) for v in empty.location) == (4.0, 5.0, 6.0),
                    lambda: other.publish('/blender_test/pose', zeros, 'geometry_msgs/msg/Pose')) and
              abs(empty.rotation_quaternion.w - 0.70711) < 1e-4 and
              abs(empty.rotation_quaternion.z - 0.70711) < 1e-4,
              'an orientation of zeros moves the object and leaves its rotation')
        check(until(lambda: abs(cube.location.z - 7.0) < 1e-6,
                    lambda: other.publish('/blender_test/height', [3.0])) and
              not until(lambda: abs(cube.location.z - 7.0) > 1e-6,
                        lambda: other.publish('/blender_test/height', [float('inf')]), seconds=1),
              'a property is not set to infinity')

        # Nothing arriving means nothing is written: the property stays free.
        cube.location.z = 99.0
        pump(0.5)
        check(cube.location.z == 99.0, 'a property is only written when a message arrives')

        # A binding that cannot work says so and stops nothing.
        bpy.ops.roc.binding_add()
        broken = scene.roc.bindings[6]
        broken.topic = '/blender_test/height'
        broken.data_path = 'no_such_property'
        other.publish('/blender_test/height', [1.0])
        check(until(lambda: any('no_such_property' in text for text in roc_blender.runtime.problems),
                    lambda: other.publish('/blender_test/height', [1.0]), seconds=5),
              'a property that does not exist is reported')
        pump(0.1)
        check(len(redraws) > quiet, 'and the panel is asked to draw the problem')
        check(abs(cube.location.z - 3.0) < 1e-6, 'and the other bindings of that topic still work')
        bpy.ops.roc.binding_remove(index=6)
        check(len(scene.roc.bindings) == 6, 'Remove removes a binding')

        # ---- objects that publish their pose ------------------------------
        check(roc_blender.default_topic('My Object.001') == '/blender/My_Object_001' and
              roc_blender.default_topic('3d') == '/blender/_3d',
              'object names become valid topic names')
        other.subscribe('/blender/Cube')
        pump(0.3)
        del heard[:]
        cube.location = (0.5, -1.5, 2.0)
        bpy.context.view_layer.update()
        cube.roc.publish = True

        def cube_pose():
            poses = [values for address, values in heard if address == '/blender/Cube']
            return poses[-1] if poses else None
        check(until(lambda: cube_pose() is not None and len(cube_pose()) == 7 and
                    [round(v, 5) for v in cube_pose()[:3]] == [0.5, -1.5, 2.0] and
                    abs(cube_pose()[6] - 1.0) < 1e-6),
              'an object that publishes sends its pose: position, then x y z w')

        bpy.context.view_layer.objects.active = cube
        drawn = draw_panel()
        check('roc.disconnect' in drawn and 'Connected to roc osc' in drawn and
              drawn.count('topic') == 7 and 'data_path' in drawn and 'publish' in drawn and
              '/blender/Cube' in drawn and 'rate' in drawn and
              any('no_such_property' in str(item) for item in drawn),
              'the panel, connected: bindings, the object that publishes, the problem')

        pump(0.5)
        count_before = len([1 for address, _ in heard if address == '/blender/Cube'])
        pump(0.5)
        check(len([1 for address, _ in heard if address == '/blender/Cube']) == count_before,
              'an object that does not move sends nothing')

        cube.location.x = 4.0
        bpy.context.view_layer.update()
        check(until(lambda: cube_pose() is not None and abs(cube_pose()[0] - 4.0) < 1e-6),
              'a move sends the new pose')

        # At most `rate` poses a second, and the last position always arrives.
        scene.roc.rate = 10.0
        pump(0.3)
        del heard[:]
        for step in range(40):
            cube.location.x = 5.0 + step * 0.1
            bpy.context.view_layer.update()
            pump(0.01)
        pump(0.5)
        sent = [values for address, values in heard if address == '/blender/Cube']
        check(1 <= len(sent) <= 12, 'forty moves in under a second send at most the rate (%d sent)' % len(sent))
        check(bool(sent) and abs(sent[-1][0] - 8.9) < 1e-5, 'and the last position arrives')

        # ---- the file remembers --------------------------------------------
        path = os.path.join(tempfile.mkdtemp(), 'roc_test.blend')
        bpy.ops.wm.save_as_mainfile(filepath=path)
        bpy.ops.roc.disconnect()
        check(not roc_blender.running(), 'Disconnect ends the connection')
        bpy.ops.wm.open_mainfile(filepath=path)
        scene = bpy.context.scene
        check(roc_blender.running() and len(scene.roc.bindings) == 6 and
              bpy.data.objects['Cube'].roc.publish,
              'a file saved while connected connects again, with its bindings')
        cube = bpy.data.objects['Cube']
        check(until(lambda: abs(cube.location.z - 11.0) < 1e-6,
                    lambda: other.publish('/blender_test/height', [5.0])),
              'and the bindings work after loading')

        bpy.ops.roc.disconnect()
        roc_blender.unregister()
        check(not hasattr(bpy.types.Scene, 'roc'), 'the add-on unregisters')
        roc_blender.register()
        roc_blender.unregister()
        check(True, 'and can be enabled again')
    finally:
        other.send('/roc/quit')
        try:
            bridge.wait(timeout=10)
        except subprocess.TimeoutExpired:
            bridge.kill()
        other.close()

    check(bridge.returncode == 0, 'roc osc ended cleanly')
    if failures:
        print('[blender] %d step(s) failed' % failures)
        return 1
    print('[blender] ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
