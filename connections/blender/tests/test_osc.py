#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Studio Drikus
"""
The Blender-free part of the add-on: the OSC codec and the UDP client.

    python3 connections/blender/tests/test_osc.py
        the codec on its own
    python3 connections/blender/tests/test_osc.py --roc <dir with roc>
        also the client against a real "roc osc", started from there
"""

import argparse
import importlib.util
import os
import random
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
# osc.py is loaded on its own: importing the package would need Blender.
_spec = importlib.util.spec_from_file_location(
    'roc_osc', os.path.join(HERE, '..', 'roc_blender', 'osc.py'))
osc = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(osc)

failures = 0


def check(condition, what):
    global failures
    print('[blender osc] %-62s %s' % (what, 'ok' if condition else 'FAILED'), flush=True)
    if not condition:
        failures += 1


def codec():
    spec = bytes([
        0x2f, 0x6f, 0x73, 0x63, 0x69, 0x6c, 0x6c, 0x61, 0x74, 0x6f, 0x72, 0x2f, 0x34, 0x2f, 0x66, 0x72,
        0x65, 0x71, 0x75, 0x65, 0x6e, 0x63, 0x79, 0x00, 0x2c, 0x66, 0x00, 0x00, 0x43, 0xdc, 0x00, 0x00])
    check(osc.decode(spec) == [('/oscillator/4/frequency', [440.0])],
          'decodes the example of the OSC specification')

    second = bytes([
        0x2f, 0x66, 0x6f, 0x6f, 0x00, 0x00, 0x00, 0x00, 0x2c, 0x69, 0x69, 0x73, 0x66, 0x66, 0x00, 0x00,
        0x00, 0x00, 0x03, 0xe8, 0xff, 0xff, 0xff, 0xff, 0x68, 0x65, 0x6c, 0x6c, 0x6f, 0x00, 0x00, 0x00,
        0x3f, 0x9d, 0xf3, 0xb6, 0x40, 0xb5, 0xb2, 0x2d])
    address, values = osc.decode(second)[0]
    check(address == '/foo' and values[:3] == [1000, -1, 'hello'] and abs(values[3] - 1.234) < 1e-6,
          'decodes whole numbers, texts and floats in one message')

    original = [7, 5000000000, 0.1, 'h\u00e9llo \u20ac', True, False]
    check(osc.decode(osc.encode('/round/trip', original)) == [('/round/trip', original)],
          'encode and decode agree, 64 bit values and UTF-8 included')
    check(osc.encode('/a', [1, 'b']) == bytes([0x2f, 0x61, 0, 0, 0x2c, 0x69, 0x73, 0, 0, 0, 0, 1, 0x62, 0, 0, 0]),
          'encodes /a 1 "b" byte for byte')
    check(osc.number(3.0) == 3 and isinstance(osc.number(3.0), int) and
          isinstance(osc.number(2.5), float) and isinstance(osc.number(1e12), float) and
          isinstance(osc.number(float('nan')), float),
          'whole numbers are sent as integers, others as they are')

    bundle = (b'#bundle\0' + bytes(8) +
              len(osc.encode('/a', [1])).to_bytes(4, 'big') + osc.encode('/a', [1]) +
              len(osc.encode('/b', ['x'])).to_bytes(4, 'big') + osc.encode('/b', ['x']))
    check(osc.decode(bundle) == [('/a', [1]), ('/b', ['x'])], 'unpacks a bundle')

    # Malformed input raises OscError and nothing else.
    valid = osc.encode('/some/address', [1, 2.5, 'a text of some length', 1 << 40])
    only_osc_errors = True
    try:
        for length in range(len(valid)):
            try:
                osc.decode(valid[:length])
            except osc.OscError:
                pass
        generator = random.Random(12345)
        for round_ in range(100000):
            if round_ % 2 == 0:
                data = bytearray(generator.randrange(256) for _ in range(generator.randrange(96)))
                if data and round_ % 4 == 0:
                    data[0] = ord('/')
            else:
                data = bytearray(valid)
                for _ in range(generator.randrange(1, 5)):
                    data[generator.randrange(len(data))] = generator.randrange(256)
            try:
                osc.decode(bytes(data))
            except osc.OscError:
                pass
    except Exception as error:
        only_osc_errors = False
        print('   ', type(error).__name__, error)
    check(only_osc_errors, 'truncated and random packets raise OscError and nothing else')


def until(done, again=None, seconds=20, clients=()):
    end = time.time() + seconds
    while time.time() < end:
        if again:
            again()
        for _ in range(10):
            for client, received in clients:
                received.extend(client.poll())
            if done():
                return True
            time.sleep(0.01)
    return done()


def bridge(directory):
    port = 47550
    roc = os.path.join(directory, 'roc.exe' if os.name == 'nt' else 'roc')
    environment = dict(os.environ, ROS_DOMAIN_ID='70', ROS_AUTOMATIC_DISCOVERY_RANGE='LOCALHOST')
    process = subprocess.Popen(
        [roc, 'osc', '--port', str(port), '--allow-quit', '--lease', '2'], env=environment)
    listener, sender = osc.Client(port), osc.Client(port)
    heard, back = [], []
    clients = ((listener, heard), (sender, back))
    try:
        check(until(lambda: listener.connected and sender.connected, clients=clients),
              'roc osc answers both clients')

        listener.subscribe('/blender_osc/numbers')
        check(until(lambda: ('/blender_osc/numbers', [1.0, 2.5, 3.0]) in heard,
                    lambda: sender.publish('/blender_osc/numbers', [1, 2.5, 3]), clients=clients),
              'numbers published by one client arrive at the other')

        listener.subscribe('/blender_osc/pose')
        pose = [1.0, 2.0, 3.0, 0.0, 0.0, 0.0, 1.0]
        check(until(lambda: ('/blender_osc/pose', pose) in heard,
                    lambda: sender.publish('/blender_osc/pose', pose, 'geometry_msgs/msg/Pose'),
                    clients=clients),
              'a typed topic: seven values fill a geometry_msgs/Pose and come back')

        sender.publish('/blender_osc/pose', pose + [8.0], 'geometry_msgs/msg/Pose')
        check(until(lambda: any('8 values' in text for text in sender.errors), seconds=5, clients=clients),
              'too many values: the client is told with /roc/error')

        listener.unsubscribe('/blender_osc/numbers')
        until(lambda: False, seconds=0.4, clients=clients)
        del heard[:]
        until(lambda: False, lambda: sender.publish('/blender_osc/numbers', [9]), seconds=0.4,
              clients=clients)
        check(not any(address == '/blender_osc/numbers' for address, _ in heard),
              'after unsubscribe the topic stops')

        until(lambda: False, seconds=5, clients=clients)     # two leases long
        del heard[:]
        check(until(lambda: ('/blender_osc/pose', pose) in heard,
                    lambda: sender.publish('/blender_osc/pose', pose, 'geometry_msgs/msg/Pose'),
                    seconds=5, clients=clients),
              'a request is renewed and outlives its lease')
    finally:
        sender.send('/roc/quit')
        try:
            process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.kill()
        listener.close()
        sender.close()
    check(process.returncode == 0, 'roc osc ended cleanly')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--roc', help='the directory with the roc program')
    arguments = parser.parse_args()
    codec()
    if arguments.roc:
        bridge(arguments.roc)
    else:
        print('[blender osc] (no --roc given: the bridge part was skipped)')
    if failures:
        print('[blender osc] %d step(s) failed' % failures)
        return 1
    print('[blender osc] ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
