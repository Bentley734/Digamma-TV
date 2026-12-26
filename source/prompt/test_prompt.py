# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline VISE prompt ABI test. Optional --plex points at a built Plex6TV.asi."""
import argparse
import ctypes as C
import mmap
import os
from pathlib import Path
import struct
import subprocess
import sys
import time

build = Path(__file__).resolve().parent / 'build'
kernel = C.WinDLL("kernel32.dll")
kernel.GetTickCount64.restype = C.c_uint64
kernel.OpenFileMappingW.argtypes = C.c_uint32, C.c_int, C.c_wchar_p
kernel.OpenFileMappingW.restype = C.c_void_p
kernel.CloseHandle.argtypes = C.c_void_p,
stamp = kernel.GetTickCount64
PROMPT_MAGIC = 0x31504744


class Mail:
    def __init__(self, owner):
        self.name = f'Local\\{owner}.TV.2.{os.getpid()}'

    def exists(self):
        handle = kernel.OpenFileMappingW(4, False, self.name)
        if not handle:
            return False
        kernel.CloseHandle(handle)
        return True

    def open(self, extended=False):
        assert self.exists()
        self.data = mmap.mmap(-1, 32 if extended else 24, tagname=self.name)
        if extended:
            assert struct.unpack_from('<II', self.data, 24) == (PROMPT_MAGIC, 0)
        assert not self.pressed() and struct.unpack_from('<Q', self.data, 0)[0] == 0

    def enable(self, when=None):
        struct.pack_into('<Q', self.data, 0, stamp() if when is None else when)

    def pressed(self):
        return struct.unpack_from('<Q', self.data, 8)[0]

    def busy(self):
        return struct.unpack_from('<Q', self.data, 16)[0] > stamp()

    def close(self):
        assert self.data[:16] == bytes(16)
        if len(self.data) == 32:
            assert self.data[24:] == bytes(8)
        self.data.close()
        assert not self.exists()


def motion_test(host, sample):
    link = Mail('Digamma')
    link.name = f'Local\\Digamma.Motion.1.{os.getpid()}'
    assert link.exists()
    stat = host.fixtureMotion
    stat.argtypes = C.c_uint,
    stat.restype = C.c_uint
    rect = (.50, .375, .625, .5)
    with mmap.mmap(-1, 64 + 960*540*4, tagname=link.name) as buf:
        def frame(seq, area=rect, when=None, width=16, height=9, lock=0):
            struct.pack_into('<IIQQII4f', buf, 0, lock, 0, stamp() if when is None else when,
                             seq, width, height, *area)
            if 0 < width <= 960 and 0 < height <= 540:
                buf[64:64+width*height*4] = bytes([seq, 41, 97, 255])*(width*height)

        def skip(**kw):
            before = stat(0), stat(1)
            assert sample(**kw) == 0
            assert (stat(0), stat(1)) == before

        skip()
        frame(1, lock=1)
        skip()
        assert struct.unpack_from('<I', buf, 0)[0] == 1
        for bad in (dict(width=0), dict(height=0), dict(width=961), dict(height=541),
                    dict(when=0), dict(when=stamp()-130), dict(when=stamp()+10000),
                    dict(area=(float('nan'), .5, .5, .5)), dict(area=(.5, .5, .5, float('inf'))),
                    dict(area=(.1, .5, .5, .5)), dict(area=(.5, .5, .5, 0.))):
            frame(1, **bad)
            skip()
            assert struct.unpack_from('<I', buf, 0)[0] == 0
        frame(0)
        skip()
        frame(1)
        skip(fg=False)
        for occupied in (2, 4, 16):
            skip(native=occupied)
        skip(native=32)  # picture registration failed
        assert stat(0) == stat(1) == 0
        for seq in range(1, 20):
            frame(seq)
            assert sample() == 0
            assert stat(0) == seq and stat(1) == seq-1 and stat(4) == seq-1
        assert stat(3) == 255  # eight live names with multiple wraps
        assert struct.pack('<4I', *(stat(i) for i in range(6, 10))) == struct.pack('<4f', *rect)
        moved = (.6, .5, .6, .4)
        frame(19, area=moved)
        assert sample() == 0 and stat(0) == 19 and stat(1) == 19 and stat(4) == 19
        assert struct.pack('<4I', *(stat(i) for i in range(6, 10))) == struct.pack('<4f', *moved)
        skip(native=64)  # could not select the default HUD target
        frame(20, width=960, height=540)
        assert sample() == 0 and stat(0) == 20 and stat(1) == 19
        assert sample() == 0 and stat(4) == 20
        skip(native=2)
        frame(21, when=0)
        skip()
        frame(22)
        assert sample() == 0 and stat(1) == 20  # no picture carried over from before the menu
        assert sample() == 0 and stat(4) == 22
        assert stat(5) == stat(1)
        frame(22, when=stamp()-150)
        skip()
        frame(22, when=0)
    print('PASS VISE gameplay sprite, priming, rotation, RGBA, position, bounds, expiry, contention and menu handoff')
    return link


def test(plex):
    host = C.WinDLL(str(build / 'test' / 'vise_core.dll'))
    plugin = C.WinDLL(str(build / 'DigammaTV.asi'))
    assert not hasattr(plugin, 'fixtureController')
    tick = host.fixture
    digamma, other = Mail('Digamma'), Mail('Plex6')
    assert not digamma.exists() and not other.exists()
    for unsupported in (101, 102):
        assert tick(unsupported) == 0
        assert not digamma.exists()
        assert tick(200) == 0
    # A receiver can retain the original mailbox during a plugin reload.
    # Only a new mapping may advertise the extended contract.
    with mmap.mmap(-1, 24, tagname=digamma.name) as old:
        assert tick(100) == 0
        struct.pack_into('<Q', old, 0, stamp())
        assert tick(0) == 1 and host.fixtureLabel() == 1
        assert tick(200) == 0 and old[:16] == bytes(16)
    assert not digamma.exists()
    assert tick(100) == 0
    digamma.open(extended=True)
    assert not other.exists()
    if plex:
        second = C.WinDLL(str(plex.resolve(strict=True)))
        tick_plex = host.fixturePlex
        assert tick_plex(100) == 0
        other.open()
    digamma.enable()
    assert tick(0) == 1
    assert host.fixtureLabel() == 1
    before = host.fixtureRegistrations()
    # A receiver that owns X requests the combined label on the existing A
    # action. No separate Plex6 registration or A event on the transition.
    for flag, expected in ((2, 1), (1, 2), (1, 2), (0, 1), (0, 1)):
        struct.pack_into('<I', digamma.data, 28, flag)
        assert tick(0) == 1 and host.fixtureLabel() == expected
        assert not digamma.pressed()
        if plex:
            assert tick_plex(0) == 0 and not other.pressed()
    assert host.fixtureRegistrations() == before + 2
    print('PASS original 24-byte mailbox, DGP1 negotiation, combined row, withdrawal and no duplicates')
    assert tick(1) == 1 and not digamma.pressed()
    if plex:
        assert tick_plex(0) == 0
        other.enable()
        assert tick_plex(0) == 1
    for occupied in (3, 5, 17):
        assert tick(occupied) == 0
        assert digamma.busy() and not digamma.pressed()
        time.sleep(.325)
        assert not digamma.busy()
        digamma.enable()
        assert tick(0) == 1
    assert tick(8) == 0
    time.sleep(.235)
    digamma.enable(stamp() - 810)
    assert tick(0) == 0
    digamma.enable(stamp() + 10000)
    assert tick(0) == 0
    digamma.enable()
    assert tick(0) == 1
    if plex:
        other.enable()
        assert tick_plex(0) == 1
    time.sleep(.17)
    assert tick(1) == 0
    press = digamma.pressed()
    assert stamp() - 500 <= press <= stamp()
    if plex:
        assert tick_plex(0) == 1 and not other.pressed()
        assert tick_plex(1) == 0 and other.pressed()
        assert digamma.pressed() == press
    assert tick(1) == 0 and digamma.pressed() == press
    time.sleep(1.05)
    assert tick(0) == 0
    digamma.enable()
    assert tick(0) == 1
    assert tick(200) >= 2
    digamma.close()
    if plex:
        assert tick_plex(200) >= 2
        other.close()
        print('PASS separate A and X prompts, independent selection and lifetime')
    print('PASS ABI, build, label, binding, occupancy, stale events, carry-in, teardown')


def controller_test():
    host = C.WinDLL(str(build / 'test' / 'vise_core.dll'))
    plugin = C.WinDLL(str(build / 'test' / 'DigammaTV.asi'))
    tick = host.fixture
    pad = plugin.fixtureController
    pad.argtypes = C.c_uint32, C.c_uint16, C.c_int16, C.c_uint8, C.c_uint8, C.c_int
    pad.restype = None
    a = 0x1000

    def sample(buttons=0, *, slot=2, x=0, lt=0, rt=0, fg=True, native=0):
        pad(slot, buttons, x, lt, rt, fg)
        return tick(native)

    m = Mail('Digamma')
    assert tick(100) == 0
    m.open(extended=True)
    motion = motion_test(host, sample)
    assert sample(a) == 0
    m.enable()
    assert sample(a) == 1
    time.sleep(.16)
    assert sample(a) == 1 and not m.pressed()
    for modifiers in ({'x': 19000}, {'lt': 100}, {'rt': 150}, {'fg': False}):
        assert sample() == 1
        assert sample(a, **modifiers) == 1
        assert sample(a) == 1 and not m.pressed()
    assert sample() == 1 and sample(a | 0x4000) == 1 and sample(a) == 1
    assert sample() == 1 and sample(slot=4) == 1
    time.sleep(.52)
    m.enable()
    assert sample(a, slot=0) == 1 and not m.pressed()
    for busy in (2, 4, 16):
        assert sample(slot=0) == 1
        assert sample(a, slot=0, native=busy) == 0 and m.busy() and not m.pressed()
        time.sleep(.32)
        m.enable()
        assert sample(a, slot=0) == 1
        time.sleep(.16)
        assert sample(a, slot=0) == 1 and not m.pressed()
    assert sample(slot=0) == 1
    m.enable(stamp() - 820)
    assert sample(a, slot=0) == 0 and not m.pressed()
    struct.pack_into('<I', m.data, 28, 1)
    m.enable()
    assert sample(slot=0) == 1 and host.fixtureLabel() == 2
    time.sleep(.16)
    assert sample(0x4000, slot=0) == 1 and not m.pressed()  # X belongs to the receiver
    assert sample(slot=0) == 1
    # The game never reports a native button event while seated.
    assert sample(a, slot=0, native=0) == 0 and host.fixtureLabel() == 0
    first = m.pressed()
    assert first and sample(a, slot=0, native=1) == 0 and m.pressed() == first
    struct.pack_into('<Q', m.data, 8, 0)
    time.sleep(1.05)
    m.enable()
    assert sample(a, slot=0) == 1
    time.sleep(.16)
    assert sample(a, slot=0) == 1 and not m.pressed()
    assert sample(slot=0) == 1
    assert sample(a, slot=0, native=1) == 0 and m.pressed() > first
    assert tick(200) > 0
    m.close()
    assert not motion.exists() and host.fixtureMotion(2) == 8 and host.fixtureMotion(3) == 0
    print('PASS controller-only A, held input, movement, chords, focus, hotplug, phone, menu, stale prompt, duplicate event')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--plex', type=Path)
    parser.add_argument('--controller-fixture', action='store_true', help=argparse.SUPPRESS)
    if not __debug__:
        raise RuntimeError('Run with Python assertions enabled')
    args = parser.parse_args()
    if args.controller_fixture:
        controller_test()
    else:
        test(args.plex)
        subprocess.run([sys.executable, '-I', __file__, '--controller-fixture'], check=True)
