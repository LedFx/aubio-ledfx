"""The typed example (python/tests/typecheck/typed_usage.py) runs, and what
its getters read matches the arrays. mypy --strict checks the same file in
pre-commit and in CI's Typing job, with stubtest on the stubs."""

import os
import sys

import numpy as np

import aubio

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "typecheck"))
import typed_usage  # noqa: E402


def test_typed_usage_runs():
    t = np.arange(typed_usage.SR * 4) / typed_usage.SR
    tb = np.mod(t, 0.5)
    x = 0.6 * np.exp(-tb / 0.06) * np.sin(2 * np.pi * 55 * tb)
    x += 0.2 * np.exp(-tb / 0.3) * np.sin(2 * np.pi * 330 * t)
    found = typed_usage.analyse(x.astype(aubio.float_type))
    assert len(found) == len(x) // typed_usage.HOP
    assert any(h.beat for h in found) and any(h.onset for h in found)
    assert any(h.kick > 0 for h in found) and any(h.pitch > 0 for h in found)
    for h in found:
        assert abs(sum(h.probabilities) - 1) < 1e-5
        assert isinstance(h.drop_start, bool) and isinstance(h.section, int)
