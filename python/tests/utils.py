#! /usr/bin/env python

import os
import struct
import subprocess
import sys
import numpy as np

def is32bit():
    return struct.calcsize("P") * 8 == 32

def array_from_text_file(filename, dtype = 'float'):
    realpathname = os.path.join(os.path.dirname(__file__), filename)
    return np.loadtxt(realpathname, dtype = dtype)

def sound_path(name):
    """The path of a test sound in python/tests/sounds."""
    return os.path.join(os.path.dirname(__file__), 'sounds', name)

def read_wav(path):
    """The samples of a PCM WAV file as a mono float_type array, and its
    samplerate: the test sounds, read with the standard library's wave module
    (aubio-ledfx has no file input since 1.0)."""
    import wave
    from aubio import float_type
    with wave.open(path, 'rb') as w:
        width, channels = w.getsampwidth(), w.getnchannels()
        samplerate, raw = w.getframerate(), w.readframes(w.getnframes())
    if width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
        ints = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8)
                | (b[:, 2].astype(np.int8).astype(np.int32) << 16))
        x = ints / float(1 << 23)
    elif width == 1:
        x = (np.frombuffer(raw, dtype=np.uint8).astype(np.float64) - 128) / 128.
    else:
        dtype = {2: '<i2', 4: '<i4'}[width]
        x = np.frombuffer(raw, dtype=dtype) / float(1 << (8 * width - 1))
    x = x.reshape(-1, channels).mean(axis=1)
    return x.astype(float_type), samplerate

def hops(samples, hop_size):
    """(block, read) pairs, as aubio.source gave them: hop_size samples at a
    time, the last block zero-padded, read the number of real samples in it.
    A signal that is a whole number of hops ends with an empty block, read 0."""
    for start in range(0, len(samples) + 1, hop_size):
        block = samples[start:start + hop_size]
        read = len(block)
        if read < hop_size:
            block = np.concatenate([block, np.zeros(hop_size - read, dtype=samples.dtype)])
        yield np.ascontiguousarray(block), read
        if read < hop_size:
            break

# Everything in a process of its own, so that no other test changes the memory
# in use.
GROWTH = """
import aubio

def resident_kb():
    with open("/proc/self/status") as status:
        for line in status:
            if line.startswith("VmRSS:"):
                return int(line.split()[1])

{setup}
for _ in range(50):
    {call}
grown = []
for _ in range(3):
    before = resident_kb()
    for _ in range({times}):
        {call}
    grown.append(resident_kb() - before)
print(min(grown))
"""


def grown_kb(setup: str, call: str, times: int) -> int:
    """By how much these calls make the process grow, after 50 others: the least of three
    rounds. A leak grows in each. The system can add megabytes once, whatever is called:
    a free-threaded Python has 12 to 16 MB of holes that huge pages would fill."""
    script = GROWTH.format(setup=setup, call=call, times=times)
    run = subprocess.run(
        [sys.executable, "-c", script], capture_output=True, text=True, timeout=120
    )
    assert run.returncode == 0, run.stderr[-2000:]
    return int(run.stdout)
