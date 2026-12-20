#! /usr/bin/env python

import os
import struct
import numpy as np

def is32bit():
    return struct.calcsize("P") * 8 == 32

def array_from_text_file(filename, dtype = 'float'):
    realpathname = os.path.join(os.path.dirname(__file__), filename)
    return np.loadtxt(realpathname, dtype = dtype)

def sound_path(name):
    """The path of a test sound in python/tests/sounds."""
    return os.path.join(os.path.dirname(__file__), 'sounds', name)

def array_from_yaml_file(filename):
    import yaml
    f = open(filename)
    yaml_data = yaml.safe_load(f)
    f.close()
    return yaml_data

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
