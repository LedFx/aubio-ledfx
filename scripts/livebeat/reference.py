"""What the Python original of Beat This! Live gives with the made-up model of
tests/src/tempo/livebeat_model.h, for test-livebeat.c to compare with.

usage: PYTHONPATH=beat_this_live python reference.py CHECKPOINT > livebeat_reference.h

The checkpoint only gives the network's shape. All but the network itself is written
here a second time, straight from its definition, and not taken from the C code.
"""

import sys

import layout
import numpy as np
import torch
from beat_this.model import roformer
from export_livebeat import load

NETWORK, HOP, BLOCKS = 2099648, 500, 390
BIAS = 0.8125  # MODEL_BIAS_HALF


class Noise:
    def __init__(self, seed: int) -> None:
        self.seed = seed

    def __call__(self) -> int:
        self.seed = (self.seed * 1664525 + 1013904223) % 2**32
        return self.seed


def made_up_weights() -> np.ndarray:
    noise = Noise(1)
    halves = [0x2C00 + (noise() >> 16 & 0x87FF) for _ in range(NETWORK)]
    w = np.array(halves, np.uint16).view(np.float16).astype(np.float32)
    w[-32] = BIAS
    w[-16:] = 0.5 ** np.arange(16)
    return w


def sound() -> np.ndarray:
    noise = Noise(7)
    return np.array(
        [
            ((noise() >> 8) / 2**24 - 0.5) * (1.0 if k % 30 < 3 else 0.0625)
            for k in range(BLOCKS)
            for _ in range(HOP)
        ]
    )


def resample(x: np.ndarray, rate: int) -> np.ndarray:
    """to 22050 Hz: a sinc at 0.94 of half the lower rate, under a Blackman window, of
    48 samples up to 30000 Hz, of 96 up to 60000 Hz. aubio has it in steps of 1/147 of
    a sample at 30000 Hz, of a whole one at 44100 Hz, half a step late."""
    taps = 48 * -(-rate // 30000)
    step = np.gcd(rate, 22050) / 22050
    cut = 0.94 * 22050 / rate
    out: list[float] = []
    for n in range(int((len(x) - taps / 2) * 22050 / rate)):
        at = n * rate / 22050 + step / 2
        k = np.arange(int(at) - taps // 2 + 1, int(at) + taps // 2 + 1)
        u = (k - at) / ((taps - step) / 2)
        window = 0.42 + 0.5 * np.cos(np.pi * u) + 0.08 * np.cos(2 * np.pi * u)
        inside = k >= 0
        out.append(
            float(
                np.sum(
                    (x[k * inside] * inside) * cut * np.sinc(cut * (k - at)) * window
                )
            )
        )
    return np.array(out)


def mel(y: np.ndarray) -> np.ndarray:
    """frames of 1024 samples around each multiple of 441, 128 bands of 4 bins"""
    window = 1 - np.abs(np.arange(1024) - 512) / 512
    y = np.concatenate([np.zeros(512), y])
    frames = np.stack([y[i : i + 1024] for i in range(0, len(y) - 1023, 441)])
    power = np.abs(np.fft.rfft(frames * window))[:, :512]
    bands = power.reshape(len(frames), 128, 4).sum(2) * 0.0078125
    return np.log1p(1000 * bands)


def attend(q: torch.Tensor, k: torch.Tensor, v: torch.Tensor, block_mask: object):
    """The original's window over time: each frame, and the 256 before it. Its own mask
    only runs on a GPU."""
    del block_mask
    n = torch.arange(q.shape[2])
    back = n[:, None] - n[None]
    return torch.nn.functional.scaled_dot_product_attention(
        q, k, v, attn_mask=(back >= 0) & (back <= 256)
    )


def no_mask(*args: object) -> None:
    """attend() has its own."""


def beats(logits: np.ndarray, shift: int) -> list[float]:
    """The original's: the highest of three frames, 1 or more, and 5 apart at least.
    The model's output is that of shift frames before."""
    found: list[int] = []
    for t in range(2, len(logits)):
        before, peak, after = logits[t - 2 : t + 1]
        if peak >= max(1, before, after) and (not found or t - found[-1] >= 5):
            found.append(t)
    return [(t - 1 + shift) / 50 for t in found]


def rows(values: list[str], across: int) -> str:
    lines = [values[i : i + across] for i in range(0, len(values), across)]
    return ",\n".join("    " + ", ".join(line) for line in lines)


def main() -> None:
    model, shift = load(sys.argv[1])
    w = torch.from_numpy(made_up_weights())
    layout.write(model, w, w[-16:])
    roformer.flex_attention_compiled = attend
    roformer.Attend._get_block_mask = no_mask
    print(
        "/* made by scripts/livebeat/reference.py: the outputs of the Python original"
    )
    print(" * for livebeat_model.h, frame by frame, and the times of its beats, in")
    print(" * seconds, for each samplerate */")
    print("/* clang-format off */")
    for rate in (30000, 44100):
        spectrum = torch.from_numpy(mel(resample(sound(), rate)).astype(np.float32))
        with torch.inference_mode():
            logits = model(spectrum[None])["beat"][0].numpy()
        times = beats(logits, shift)
        # how near a rounding error would come to moving a beat
        a, b, c = logits[:-2], logits[1:-1], logits[2:]
        margin = np.abs(np.minimum(b - 1, np.minimum(b - a, b - c))).min()
        print(f"{rate} Hz: margin {margin:.6f}", file=sys.stderr)
        print(f"static const float outputs_{rate}[{len(logits)}] = {{")
        print(rows([f"{v:.5f}f" for v in logits], 8) + "};")
        print(f"static const double beats_{rate}[{len(times)}] = {{")
        print(rows([f"{v:.2f}" for v in times], 12) + "};")
    print("/* clang-format on */")


if __name__ == "__main__":
    main()
