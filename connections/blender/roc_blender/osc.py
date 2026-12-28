# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Studio Drikus
#
# osc.py - Open Sound Control 1.0 over UDP, the part "roc osc" speaks.
#
# Nothing of Blender is used here; the tests run this file with plain Python.
#
#   encode   int as  i  (or  h  beyond 32 bits), float as  d , str as  s ,
#            bool as  T / F
#   decode   messages and bundles.  i h c r m  become int,  f d  float,
#            s S  str,  T F  bool.  b t N I [ ]  are skipped.
#
# Every length comes from the network: decode() refuses what does not fit
# the packet instead of trusting it.

import socket
import struct
import time

MAX_PACKET = 65507          # the largest UDP payload
MAX_ARGUMENTS = 8192
MAX_MESSAGES_PER_PACKET = 256
MAX_BUNDLE_DEPTH = 4

DEFAULT_PORT = 11010        # where "roc osc" listens


class OscError(ValueError):
    """A packet that is not well-formed OSC."""


def number(value):
    """A number as roc osc should see it: a whole number stays whole."""
    value = float(value)
    if value == value and abs(value) < 2147483648.0 and value == int(value):
        return int(value)
    return value


def _pad(data):
    return data + b'\0' * (4 - len(data) % 4)


def _text(text):
    data = text.encode('utf-8')
    end = data.find(b'\0')              # a text ends at its first zero byte
    return _pad(data if end < 0 else data[:end])


def encode(address, values=()):
    tags = ','
    body = b''
    for value in values:
        if isinstance(value, bool):
            tags += 'T' if value else 'F'
        elif isinstance(value, int):
            if -2147483648 <= value <= 2147483647:
                tags += 'i'
                body += struct.pack('>i', value)
            else:
                tags += 'h'
                body += struct.pack('>q', value)
        elif isinstance(value, float):
            tags += 'd'
            body += struct.pack('>d', value)
        elif isinstance(value, str):
            tags += 's'
            body += _text(value)
        else:
            raise TypeError('cannot send a %s over OSC' % type(value).__name__)
    return _text(address) + _text(tags) + body


def _get_text(data, position, end):
    stop = data.find(b'\0', position, end)
    if stop < 0:
        raise OscError('a text without an end')
    text = data[position:stop].decode('utf-8', 'replace')
    position = (stop + 4) & ~3          # the terminator and the padding
    if position > end:
        raise OscError('a text runs past the end')
    return text, position


def _get(data, position, end, form, size):
    if end - position < size:
        raise OscError('a value runs past the end')
    return struct.unpack_from(form, data, position)[0], position + size


def _decode_message(data, start, end):
    address, position = _get_text(data, start, end)
    if not address.startswith('/'):
        raise OscError('an address without a slash')
    values = []
    if position >= end:
        return address, values          # an address and nothing else
    tags, position = _get_text(data, position, end)
    if not tags.startswith(','):
        raise OscError('no type tags')
    if len(tags) - 1 > MAX_ARGUMENTS:
        raise OscError('too many arguments')
    for tag in tags[1:]:
        if tag == 'i':
            value, position = _get(data, position, end, '>i', 4)
            values.append(value)
        elif tag == 'h':
            value, position = _get(data, position, end, '>q', 8)
            values.append(value)
        elif tag == 'f':
            value, position = _get(data, position, end, '>f', 4)
            values.append(value)
        elif tag == 'd':
            value, position = _get(data, position, end, '>d', 8)
            values.append(value)
        elif tag in 'sS':
            value, position = _get_text(data, position, end)
            values.append(value)
        elif tag == 'T':
            values.append(True)
        elif tag == 'F':
            values.append(False)
        elif tag in 'crm':
            value, position = _get(data, position, end, '>I', 4)
            values.append(value)
        elif tag == 't':
            _, position = _get(data, position, end, '>Q', 8)
        elif tag == 'b':
            size, position = _get(data, position, end, '>I', 4)
            padded = (size + 3) & ~3
            if size > end - position or padded > end - position:
                raise OscError('a blob runs past the end')
            position += padded
        elif tag in 'NI[]':
            pass
        else:
            raise OscError('an unknown argument type')
    return address, values


def _decode_packet(data, start, end, messages, depth):
    if end - start >= 16 and data[start:start + 8] == b'#bundle\0':
        if depth >= MAX_BUNDLE_DEPTH:
            raise OscError('bundles nested too deep')
        position = start + 16           # "#bundle" and the time tag
        while position < end:
            size, position = _get(data, position, end, '>I', 4)
            if size == 0 or size % 4 != 0 or size > end - position:
                raise OscError('a bundle element of impossible size')
            _decode_packet(data, position, position + size, messages, depth + 1)
            position += size
        return
    if len(messages) >= MAX_MESSAGES_PER_PACKET:
        raise OscError('too many messages in one packet')
    messages.append(_decode_message(data, start, end))


def decode(data):
    """One datagram as a list of (address, values).  Raises OscError."""
    messages = []
    try:
        _decode_packet(data, 0, len(data), messages, 0)
    except (struct.error, UnicodeError, IndexError) as error:
        raise OscError(str(error))
    return messages


class Client:
    """One UDP socket that talks to roc osc, for a program without threads.

    Call poll() regularly: it returns the messages that arrived and keeps
    the requests for topics alive.
    """

    RENEW_SECONDS = 2.0

    def __init__(self, port=DEFAULT_PORT):
        self.bridge = ('127.0.0.1', port)
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.socket.bind(('127.0.0.1', 0))
        self.socket.setblocking(False)
        self.topics = set()
        self.last_pong = 0.0
        self.next_renewal = 0.0
        self.errors = []                # what roc osc refused, newest last

    @property
    def port(self):
        return self.bridge[1]

    @property
    def connected(self):
        """True if roc osc answered within the last three seconds."""
        return self.last_pong != 0.0 and time.monotonic() - self.last_pong < 3.0

    def send(self, address, values=()):
        data = encode(address, values)
        if len(data) > MAX_PACKET:
            raise ValueError('the message does not fit a UDP packet')
        try:
            self.socket.sendto(data, self.bridge)
        except OSError:
            pass                        # nobody there; connected says so

    def publish(self, topic, values=(), type=''):
        if type:
            self.send('/roc/pub', [topic, type] + list(values))
        else:
            self.send(topic, values)

    def subscribe(self, topic):
        if topic not in self.topics:
            self.topics.add(topic)
            self.send('/roc/sub', [topic])

    def unsubscribe(self, topic):
        if topic in self.topics:
            self.topics.discard(topic)
            self.send('/roc/unsub', [topic])

    def poll(self):
        """Returns [(address, values), ...] received since the last call."""
        now = time.monotonic()
        if now >= self.next_renewal:
            self.next_renewal = now + self.RENEW_SECONDS
            self.send('/roc/ping')
            for topic in self.topics:
                self.send('/roc/sub', [topic])
        received = []
        for _ in range(512):            # at most this many packets per call
            try:
                data = self.socket.recv(MAX_PACKET + 1)
            except BlockingIOError:
                break
            except ConnectionResetError:
                continue                # Windows: an earlier send found nobody listening
            except OSError:
                break
            try:
                messages = decode(data)
            except OscError:
                continue
            for address, values in messages:
                if address == '/roc/pong':
                    self.last_pong = now
                elif address == '/roc/error':
                    self.errors.append(str(values[0]) if values else 'roc osc refused a message')
                    del self.errors[:-20]
                else:
                    received.append((address, values))
        return received

    def close(self):
        for topic in list(self.topics):
            self.send('/roc/unsub', [topic])
        self.topics.clear()
        try:
            self.socket.close()
        except OSError:
            pass
