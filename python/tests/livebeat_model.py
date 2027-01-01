"""A made-up model for aubio.livebeat: that of Beat This! Live isn't in this repository.
It has the same shape and noise for weights, so its beats mean nothing. They come at some
places of any sound, which is enough to see that the class works."""

import functools
import struct

import numpy as np

WINDOW, BANDS, BINS_OF_A_BAND = 1024, 128, 4
NETWORK = 2099648
# where the network's last weights are, from its end
BIAS_OF_THE_OUTPUT = 32


@functools.cache
def made_up_model() -> bytes:
    rng = np.random.default_rng(1)
    first = np.arange(BANDS) * BINS_OF_A_BAND
    head = struct.pack(
        "<8s14I", b"LIVEBEAT", 1, NETWORK, BANDS * BINS_OF_A_BAND, *[0] * 11
    )
    floats = [
        np.hanning(WINDOW),
        first,
        np.full(BANDS, BINS_OF_A_BAND),
        np.full(BANDS * BINS_OF_A_BAND, 0.01),
        1 / (1 + np.arange(16.0) ** 2),
    ]
    network = rng.uniform(0.06, 0.12, NETWORK) * rng.choice([-1, 1], NETWORK)
    network[-BIAS_OF_THE_OUTPUT : -BIAS_OF_THE_OUTPUT + 2] = BIAS, 0
    return (
        head
        + np.concatenate(floats).astype("<f4").tobytes()
        + network.astype("<f2").tobytes()
    )


# so that some of its peaks are beats
BIAS = 1.33
