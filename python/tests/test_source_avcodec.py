#! /usr/bin/env python

"""source_avcodec on corrupt mp3 streams (aubio#388)

data/sine440_1s_mono_64k.mp3 is one second of a 440 Hz sine, mono, 44100 Hz,
64 kbit/s CBR, without ID3 or Xing headers (40 frames of 1152 samples):

    ffmpeg -f lavfi -i sine=frequency=440:duration=1 -ac 1 -ar 44100 \\
        -c:a libmp3lame -b:a 64k -write_xing 0 -id3v2_version 0 \\
        -map_metadata -1 -fflags +bitexact -flags:a +bitexact out.mp3

Each test corrupts a copy of it and reads it with aubio.source.
"""

import os
import warnings

import pytest

import aubio
from aubio import source

FIXTURE = os.path.join(os.path.dirname(__file__), 'data',
                       'sine440_1s_mono_64k.mp3')
HOP_SIZE = 512
SAMPLES_PER_FRAME = 1152  # MPEG-1 layer III


def has_avcodec():
    # the extension links libaubio statically, and only a build with libav
    # compiles source_avcodec.c and its messages in
    with open(aubio._aubio.__file__, 'rb') as f:
        return b'source_avcodec:' in f.read()


pytestmark = pytest.mark.skipif(not has_avcodec(),
                                reason='aubio was built without libav')


def frame_offsets(data):
    """ byte offset of each frame header (MPEG-1 layer III only) """
    bitrates = [0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256,
                320]
    samplerates = [44100, 48000, 32000]
    offsets = []
    i = 0
    while i + 4 <= len(data):
        if data[i] != 0xff or data[i + 1] & 0xfe != 0xfa:
            i += 1
            continue
        bitrate_index = data[i + 2] >> 4
        samplerate_index = (data[i + 2] >> 2) & 3
        if bitrate_index in (0, 15) or samplerate_index == 3:
            i += 1
            continue
        bitrate = bitrates[bitrate_index] * 1000
        samplerate = samplerates[samplerate_index]
        padding = (data[i + 2] >> 1) & 1
        offsets.append(i)
        i += 144 * bitrate // samplerate + padding
    return offsets


def read_all(path):
    """ read path to its end; returns (samples, warnings, calls) """
    f = source(path, 0, HOP_SIZE)
    total = calls = 0
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter('always')
        while True:
            _, read = f()
            total += read
            calls += 1
            # a read that never ends fails here instead of hanging
            assert calls <= 1000
            if read < HOP_SIZE:
                break
        # the end of the file stays the end
        assert f()[1] == 0
    return total, [str(w.message) for w in caught], calls


@pytest.fixture
def clean():
    with open(FIXTURE, 'rb') as f:
        data = f.read()
    total, logged, _ = read_all(FIXTURE)
    assert total == 40 * SAMPLES_PER_FRAME
    assert logged == []
    return data, total


def test_corrupt_frames_are_skipped(clean, tmp_path):
    """ a corrupt frame costs its own samples, not the rest of the file """
    data, clean_total = clean
    offsets = frame_offsets(data)
    assert len(offsets) == 40
    corrupt = bytearray(data)
    corrupted = [13, 26]
    for k in corrupted:
        # zero the frame's header: the parser drops the frame, and the next
        # one, whose bit reservoir starts in it, is an invalid packet
        corrupt[offsets[k]:offsets[k] + 4] = bytes(4)
    path = str(tmp_path / 'corrupt.mp3')
    with open(path, 'wb') as f:
        f.write(corrupt)
    total, logged, _ = read_all(path)
    # each corruption loses the zeroed frame and the next one; the ffmpeg
    # CLI decodes the same 36 frames (41472 samples) from this file
    expected = clean_total - len(corrupted) * 2 * SAMPLES_PER_FRAME
    assert expected - 0.01 * clean_total <= total <= clean_total
    assert any('invalid packet' in m for m in logged)


def test_only_invalid_packets_ends(clean, tmp_path):
    """ a stream whose every packet is invalid reads nothing, and ends """
    data, _ = clean
    offsets = frame_offsets(data)
    corrupt = bytearray(data)
    for start, end in zip(offsets, offsets[1:] + [len(data)]):
        # keep the header, fill the side information and data with ones:
        # main_data_begin then points before the stream, on every frame
        corrupt[start + 4:end] = b'\xff' * (end - start - 4)
    path = str(tmp_path / 'all_invalid.mp3')
    with open(path, 'wb') as f:
        f.write(corrupt)
    total, logged, _ = read_all(path)
    assert total == 0
    assert any('invalid packet' in m for m in logged)
