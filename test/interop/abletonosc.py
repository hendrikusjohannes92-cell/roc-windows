#!/usr/bin/env python3
"""
abletonosc.py - "roc osc --live" against AbletonOSC's own code, without Live.

AbletonOSC is the remote script that gives Ableton Live an OSC interface.
This check loads its real OSC server and its real song, track and device
handlers from a checkout, and puts a small stand-in where Live's song
object would be.  Everything between a ROS topic and that stand-in is the
real thing: roc osc, the UDP packets, AbletonOSC's parser, its handlers, its
replies and its listeners.

What it cannot show is Live itself: that Live loads the script, and what
Live does with the values.

    python3 test/interop/abletonosc.py --abletonosc <checkout> --roc <bin dir>

<checkout> is a clone of https://github.com/ideoforms/AbletonOSC.  <bin dir>
holds the roc program of a ROC build.  Exit code 0 if every step passed.
"""

import argparse
import importlib
import os
import socket
import struct
import subprocess
import sys
import time
import types

LIVE_PORT = 47400          # where the stand-in "Live" listens (11000 in a real set-up)
REPLY_PORT = 47401         # where roc osc listens for it (11001)
BRIDGE_PORT = 47402        # roc osc itself (11010)
DOMAIN = '72'


# --- a minimal OSC client, for the application side -------------------------

def _pad(data):
    return data + b'\0' * (4 - len(data) % 4)


def osc_encode(address, *args):
    tags, data = ',', b''
    for arg in args:
        if isinstance(arg, int):
            tags += 'i'
            data += struct.pack('>i', arg)
        elif isinstance(arg, float):
            tags += 'f'
            data += struct.pack('>f', arg)
        else:
            tags += 's'
            data += _pad(arg.encode())
    return _pad(address.encode()) + _pad(tags.encode()) + data


def osc_decode(data):
    def text(pos):
        end = data.index(b'\0', pos)
        return data[pos:end].decode(), (end + 4) & ~3
    address, pos = text(0)
    tags, pos = text(pos)
    values = []
    for tag in tags[1:]:
        if tag == 'i':
            values.append(struct.unpack('>i', data[pos:pos + 4])[0])
            pos += 4
        elif tag == 'f':
            values.append(struct.unpack('>f', data[pos:pos + 4])[0])
            pos += 4
        elif tag == 'd':
            values.append(struct.unpack('>d', data[pos:pos + 8])[0])
            pos += 8
        elif tag == 'h':
            values.append(struct.unpack('>q', data[pos:pos + 8])[0])
            pos += 8
        elif tag == 's':
            value, pos = text(pos)
            values.append(value)
    return address, values


# --- the stand-in for Live's objects ----------------------------------------

class Listenable:
    """add_<property>_listener / remove_<property>_listener, as Live's objects have."""

    def __init__(self):
        self.__dict__['_listeners'] = {}

    def __getattr__(self, name):
        if name.startswith('add_') and name.endswith('_listener'):
            prop = name[4:-9]
            return lambda callback: self._listeners.setdefault(prop, []).append(callback)
        if name.startswith('remove_') and name.endswith('_listener'):
            prop = name[7:-9]
            return lambda callback: self._listeners.get(prop, []).remove(callback)
        raise AttributeError(name)

    def __setattr__(self, name, value):
        changed = self.__dict__.get(name) != value
        self.__dict__[name] = value
        if changed:
            for callback in list(self._listeners.get(name, [])):
                callback()


class Parameter(Listenable):
    def __init__(self, name, value, low, high):
        super().__init__()
        self.__dict__.update(name=name, value=value, min=low, max=high, is_quantized=False)

    def str_for_value(self, value):
        return '%g Hz' % value


class Device(Listenable):
    def __init__(self):
        super().__init__()
        self.__dict__.update(
            name='Auto Filter', class_name='AutoFilter', type=2,
            parameters=[Parameter('Device On', 1.0, 0.0, 1.0),
                        Parameter('Frequency', 1000.0, 20.0, 20000.0)])


class Mixer:
    def __init__(self):
        self.volume = Parameter('Volume', 0.85, 0.0, 1.0)
        self.panning = Parameter('Pan', 0.0, -1.0, 1.0)
        self.sends = []


class Track(Listenable):
    def __init__(self, name):
        super().__init__()
        self.__dict__.update(name=name, mute=False, solo=False, arm=False,
                             devices=[Device()], mixer_device=Mixer(), clip_slots=[])


class Song(Listenable):
    def __init__(self):
        super().__init__()
        self.__dict__.update(tempo=120.0, is_playing=False, metronome=False,
                             current_song_time=0.0, tracks=[Track('Bass'), Track('Drums')],
                             calls=[])

    def start_playing(self):
        self.calls.append('start_playing')
        self.is_playing = True

    def stop_playing(self):
        self.calls.append('stop_playing')
        self.is_playing = False


def load_abletonosc(checkout, song):
    """Imports AbletonOSC's package with Live's own modules replaced by stubs."""
    class Component:                       # ableton.v2.control_surface.component.Component
        def __init__(self, *args, **kwargs):
            pass
    Component.song = song

    stubs = {
        'ableton': {}, 'ableton.v2': {},
        'ableton.v2.control_surface': {'ControlSurface': object},
        'ableton.v2.control_surface.component': {'Component': Component},
        '_Framework': {}, '_Framework.EncoderElement': {'EncoderElement': object},
        'Live': {},
    }
    for name, members in stubs.items():
        module = types.ModuleType(name)
        module.__dict__.update(members)
        sys.modules[name] = module

    checkout = os.path.abspath(checkout)
    sys.path.insert(0, os.path.dirname(checkout))
    package = os.path.basename(checkout)
    importlib.import_module(package)
    return importlib.import_module(package + '.abletonosc')


# --- the check ---------------------------------------------------------------

class Check:
    def __init__(self):
        self.failures = 0

    def __call__(self, condition, what):
        print('[abletonosc] %-62s %s' % (what, 'ok' if condition else 'FAILED'), flush=True)
        if not condition:
            self.failures += 1


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[1])
    parser.add_argument('--abletonosc', required=True, help='a checkout of ideoforms/AbletonOSC')
    parser.add_argument('--roc', required=True, help='the directory with the roc program')
    arguments = parser.parse_args()

    song = Song()
    abletonosc = load_abletonosc(arguments.abletonosc, song)

    # AbletonOSC as Live runs it, but on loopback test ports.
    class Manager:
        pass
    manager = Manager()
    manager.osc_server = abletonosc.OSCServer(
        local_addr=('127.0.0.1', LIVE_PORT), remote_addr=('127.0.0.1', REPLY_PORT))
    handlers = [abletonosc.SongHandler(manager), abletonosc.TrackHandler(manager),
                abletonosc.DeviceHandler(manager)]
    manager.osc_server.add_handler(
        '/live/test', lambda params: manager.osc_server.send('/live/test', ('ok',)))
    # Listener updates go to this module constant, not to remote_addr.
    abletonosc.osc_server.OSC_RESPONSE_PORT = REPLY_PORT

    handled = []           # every address AbletonOSC was sent
    process_message = manager.osc_server.process_message

    def counting(message, remote_addr):
        handled.append(message.address)
        return process_message(message, remote_addr)
    manager.osc_server.process_message = counting

    environment = dict(os.environ, ROS_DOMAIN_ID=DOMAIN, ROS_AUTOMATIC_DISCOVERY_RANGE='LOCALHOST')
    roc = os.path.join(arguments.roc, 'roc.exe' if os.name == 'nt' else 'roc')
    bridge = subprocess.Popen(
        [roc, 'osc', '--port', str(BRIDGE_PORT), '--allow-quit',
         '--peer', '/live=127.0.0.1:%d,%d' % (LIVE_PORT, REPLY_PORT)],
        env=environment)

    app = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    app.bind(('127.0.0.1', 0))
    app.setblocking(False)
    to_bridge = ('127.0.0.1', BRIDGE_PORT)
    received = []          # everything the application got, as (address, values)

    def pump(seconds):
        """Lets time pass: AbletonOSC handles its input every 100 ms, like in Live."""
        end = time.time() + seconds
        while time.time() < end:
            manager.osc_server.process()
            while True:
                try:
                    received.append(osc_decode(app.recv(65536)))
                except BlockingIOError:
                    break
                except ConnectionResetError:
                    continue    # Windows: an earlier send found nobody listening yet
            time.sleep(0.1)

    def until(condition, again=None, seconds=20):
        end = time.time() + seconds
        while time.time() < end:
            if again:
                again()
            pump(0.2)
            if condition():
                return True
        return condition()

    def last(address):
        for got_address, values in reversed(received):
            if got_address == address:
                return values
        return None

    def answered(question, expected, *values):
        """Asks until the application has received `expected` on that address."""
        received.clear()
        return until(lambda: (question, expected) in received,
                     lambda: (listen(question), send(question, *values)))

    def send(address, *values):
        app.sendto(osc_encode(address, *values), to_bridge)

    def listen(*topics):
        for topic in topics:
            send('/roc/sub', topic)

    check = Check()
    try:
        check(until(lambda: last('/roc/pong') is not None, lambda: send('/roc/ping')),
              'roc osc is running')

        # Live says hello.
        check(answered('/live/test', ['ok']), '/live/test is answered with "ok"')

        # A property: set, read back, and follow.
        check(until(lambda: song.tempo == 128, lambda: send('/live/song/set/tempo', 128.0)),
              '/live/song/set/tempo 128 sets the tempo in Live')
        check(answered('/live/song/get/tempo', [128.0]),
              '/live/song/get/tempo is answered with the tempo')
        listen('/live/song/get/tempo')
        send('/live/song/start_listen/tempo')
        pump(0.5)
        received.clear()
        song.tempo = 97.5              # somebody turns the knob in Live
        check(until(lambda: last('/live/song/get/tempo') == [97.5]),
              'after start_listen a change in Live arrives by itself')

        # A method without arguments.
        check(until(lambda: song.is_playing, lambda: send('/live/song/start_playing')),
              '/live/song/start_playing starts playback')
        check(until(lambda: not song.is_playing, lambda: send('/live/song/stop_playing')),
              '/live/song/stop_playing stops it')

        # Indices must arrive as whole numbers: AbletonOSC uses them as list indices.
        check(until(lambda: abs(song.tracks[1].mixer_device.volume.value - 0.5) < 1e-6,
                    lambda: send('/live/track/set/volume', 1, 0.5)),
              '/live/track/set/volume 1 0.5 sets the second track')
        check(until(lambda: song.tracks[0].devices[0].parameters[1].value == 440,
                    lambda: send('/live/device/set/parameter/value', 0, 0, 1, 440.0)),
              '/live/device/set/parameter/value 0 0 1 440 sets the parameter')
        listen('/live/device/get/parameter/value')
        send('/live/device/start_listen/parameter/value', 0, 0, 1)
        pump(0.5)
        received.clear()
        song.tracks[0].devices[0].parameters[1].value = 880.0
        check(until(lambda: last('/live/device/get/parameter/value') == [0.0, 0.0, 1.0, 880.0]),
              'a device parameter that changes in Live arrives with its indices')

        # Answers that mix numbers and texts.
        check(answered('/live/track/get/name', [1, 'Drums'], 1),
              '/live/track/get/name 1 is answered with 1 "Drums"')
        check(answered('/live/song/get/track_names', ['Bass', 'Drums']),
              '/live/song/get/track_names is answered with every name')
        check(answered('/live/device/get/parameter/value_string', [0, 0, 1, '880 Hz'], 0, 0, 1),
              'a parameter as text: 0 0 1 "880 Hz"')
        check(not any(address.startswith('/live/') and address.count('/get/') and
                      values in ([], [1], [0, 0, 1]) for address, values in received),
              'the application does not hear its own questions')

        # The beat, as Live reports it while it plays.
        listen('/live/song/get/beat')
        send('/live/song/start_listen/beat')
        pump(0.5)
        received.clear()
        song.current_song_time = 4.02
        check(until(lambda: last('/live/song/get/beat') == [4.0]),
              'after start_listen/beat each beat arrives')

        # What AbletonOSC sends must not come back to it: an answer on
        # /live/song/get/tempo would be taken for a new question, forever.
        listen('/live/song/get/tempo')
        pump(0.5)
        before = len(handled)
        received.clear()
        song.tempo = 111.0             # one more update goes out to the listeners
        pump(1.5)
        check(last('/live/song/get/tempo') == [111.0], 'the update arrived')
        check(len(handled) == before, 'and nothing travelled back to Live')
    finally:
        send('/roc/quit')
        try:
            bridge.wait(timeout=10)
        except subprocess.TimeoutExpired:
            bridge.kill()
        manager.osc_server.shutdown()
        del handlers

    check(bridge.returncode == 0, 'roc osc ended cleanly')
    if check.failures:
        print('[abletonosc] %d step(s) failed' % check.failures)
        return 1
    print('[abletonosc] ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
