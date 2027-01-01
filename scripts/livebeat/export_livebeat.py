"""Write the model file of aubio.livebeat from the checkpoint of Beat This! Live Zero.

usage: PYTHONPATH=beat_this_live python export_livebeat.py CHECKPOINT OUT.bin

beat_this_live is a clone of github.com/CPJKU/beat_this_live, with what it requires.
"""

import inspect
import pathlib
import struct
import sys

import layout
import numpy as np
import torch
from beat_this.model.beat_tracker import BeatThis
from beat_this.preprocessing import LogMelSpect


def load(path: str) -> tuple[BeatThis, int]:
    """The model, and by how many frames its output is late."""
    with torch.serialization.safe_globals([pathlib.PosixPath]):
        saved = torch.load(path, map_location="cpu", weights_only=True)
    known = inspect.signature(BeatThis).parameters
    model = BeatThis(
        **{k: v for k, v in saved["hyper_parameters"].items() if k in known}
    )
    model.load_state_dict(
        {
            k.removeprefix("model.").replace("_orig_mod.", ""): v
            for k, v in saved["state_dict"].items()
            if k.startswith("model.")
        }
    )
    return model.eval(), -saved["hyper_parameters"]["label_shift"]


def main() -> None:
    model, late = load(sys.argv[1])
    if late != 3:  # AHEAD in src/tempo/livebeat.c, and the frame after a peak
        sys.exit(f"aubio's beats would be wrong by {(late - 3) * 20} ms: not Live Zero")
    layout.fold_norms(model)
    w = layout.read(model).numpy().astype("<f4")
    spectrum = LogMelSpect().spect_class
    window = spectrum.spectrogram.window.numpy()
    scale = np.float32(1024**0.5)  # normalized="frame_length"
    fb = spectrum.mel_scale.fb.numpy() / scale
    first: list[int] = []
    many: list[int] = []
    bands: list[np.ndarray] = []
    for band in fb.T:
        k = np.flatnonzero(band)
        a, b = (int(k[0]), int(k[-1]) + 1) if len(k) else (0, 0)
        first.append(a)
        many.append(b - a)
        bands.append(band[a:b])
    coefs = np.concatenate(bands)
    head = struct.pack("<8s14I", b"LIVEBEAT", 1, len(w), len(coefs), *[0] * 11)
    floats = np.concatenate([window, first, many, coefs, w[-16:]]).astype("<f4")
    with open(sys.argv[2], "wb") as f:
        f.write(head + floats.tobytes() + w.astype("<f2").tobytes())


if __name__ == "__main__":
    main()
