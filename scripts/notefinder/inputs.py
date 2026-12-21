"""The network's inputs from the note finder's FFT frames, in numpy (src/notes/notefinder.c computes the same).

lin: 389 bins on a fixed grid of 44100 / 4096 = 10.77 Hz up to 4.19 kHz, each the power under a triangle of
that half-width over the FFT bins (weights summing to 1), in relative dB: 0 at 80 dB below the loudest bin of
the hop, 1 at it; then the level, the loudest bin in dB (a full-scale sine reads about 0).
"""
import numpy as np
import numpy.typing as npt

F32 = npt.NDArray[np.float32]
F64 = npt.NDArray[np.float64]
NLIN = 389
DLIN = 44100 / 4096


def lin_weights(sr: int, win: int) -> F64:
    """(FFT bins, NLIN) weights"""
    f = np.arange(win // 2 + 1) * sr / win
    fc = (np.arange(NLIN) + 1) * DLIN
    w = np.clip(1 - np.abs(f[:, None] - fc[None, :]) / DLIN, 0, None)
    return w / np.maximum(w.sum(0, keepdims=True), 1e-12)


def rel_db(p: F64, win: int) -> F32:
    """(n, bins) powers -> (n, bins + 1): relative dB scaled to 0..1, then the level in dB"""
    p = p / (win * win / 16.0)
    pmax = p.max(1, keepdims=True)
    level = 10 * np.log10(pmax + 1e-30)
    rel = np.clip((10 * np.log10(p + 1e-30) - level + 80) / 80, 0, 1) * (pmax > 0)
    return np.concatenate([rel, np.maximum(level, -200)], 1).astype(np.float32)


def lin_inputs(spec: F32, sr: int, win: int) -> F32:
    """(n, NLIN + 1) inputs from (n, win / 2 + 1) FFT magnitudes"""
    return rel_db(spec.astype(np.float64) ** 2 @ lin_weights(sr, win), win)
