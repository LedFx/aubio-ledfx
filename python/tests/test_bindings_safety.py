"""Error paths and misuse of the C bindings: leaks, crashes, stale state."""

import gc
import subprocess
import sys
import tracemalloc

import numpy as np
import pytest

import aubio

FLOAT = aubio.float_type


def noise(n, seed=0):
    rng = np.random.default_rng(seed)
    return (0.3 * rng.uniform(-1, 1, n)).astype(FLOAT)


# constructors that fail after the object was allocated (aubio#363)
FAILING_CONSTRUCTORS = {
    "cvec(-1)": lambda: aubio.cvec(-1),
    "filterbank(-1, 1024)": lambda: aubio.filterbank(-1, 1024),
    "filterbank(40, -1)": lambda: aubio.filterbank(40, -1),
    "pvoc(-1, 512)": lambda: aubio.pvoc(-1, 512),
    "pvoc(1024, -1)": lambda: aubio.pvoc(1024, -1),
    "fft(-1)": lambda: aubio.fft(-1),
    "tempo(buf_size=-1)": lambda: aubio.tempo("default", -1, 512, 44100),
    "onset(hop_size=-1)": lambda: aubio.onset("default", 1024, -1, 44100),
    "pitch(samplerate=-1)": lambda: aubio.pitch("default", 1024, 512, -1),
    "specdesc(buf_size=-1)": lambda: aubio.specdesc("default", -1),
    "notes(hop_size=-1)": lambda: aubio.notes("default", 1024, -1, 44100),
}


@pytest.mark.parametrize("name", sorted(FAILING_CONSTRUCTORS))
def test_failed_constructor_does_not_leak(name):
    make = FAILING_CONSTRUCTORS[name]

    def attempt():
        try:
            make()
        except ValueError:
            pass
        else:
            pytest.fail(name + " did not raise ValueError")

    for _ in range(200):
        attempt()
    gc.collect()
    tracemalloc.start()
    try:
        before = tracemalloc.get_traced_memory()[0]
        for _ in range(20000):
            attempt()
        gc.collect()
        growth = tracemalloc.get_traced_memory()[0] - before
    finally:
        tracemalloc.stop()
    # a leaked object is at least 32 bytes: 20000 of them would be 640 kB
    assert growth < 64 * 1024, f"{name}: {growth} bytes kept after 20000 calls"


# X.__new__(X) without __init__: each call must raise, not crash
UNINITIALISED_CALLS = {
    "cvec": ["obj.norm.shape == (513,) or fail()",
             "obj.phas.shape == (513,) or fail()",
             "aubio.fft(1024).rdo(obj).shape == (1024,) or fail()"],
    "filterbank": ["obj(aubio.cvec(1024))",
                   "obj.set_mel_coeffs(44100, 20, 20000)",
                   "obj.set_triangle_bands(aubio.fvec(42), 44100)",
                   "obj.set_coeffs(np.zeros((40, 513), dtype=aubio.float_type))",
                   "obj.get_coeffs()", "obj.set_power(2)", "obj.get_power()",
                   "obj.set_norm(0)", "obj.get_norm()"],
    "pvoc": ["obj(aubio.fvec(256))", "obj.rdo(aubio.cvec(512))",
             "obj.set_window('hanning')"],
    "fft": ["obj(aubio.fvec(1024))", "obj.rdo(aubio.cvec(1024))"],
    "digital_filter": ["obj(aubio.fvec(512))",
                       "obj.set_biquad(1, 0, 0, 0, 0)",
                       "obj.set_a_weighting(44100)", "obj.reset()"],
    "tempo": ["obj(aubio.fvec(512))", "obj.get_bpm()",
              "obj.set_threshold(0.3)"],
    "onset": ["obj(aubio.fvec(512))", "obj.get_threshold()",
              "obj.set_minioi(10)"],
    "pitch": ["obj(aubio.fvec(512))", "obj.get_confidence()",
              "obj.set_unit('midi')"],
    "notes": ["obj(aubio.fvec(512))", "obj.get_silence()"],
    "specdesc": ["obj(aubio.cvec(1024))"],
    "mfcc": ["obj(aubio.cvec(1024))"],
}

UNINITIALISED_SCRIPT = """
import sys
import numpy as np
import aubio

def fail():
    raise SystemExit("unexpected value")

kind, calls = sys.argv[1], sys.argv[2:]
cls = getattr(aubio, kind)
obj = cls.__new__(cls)
for call in calls:
    try:
        eval(call)
    except RuntimeError as e:
        assert "not initialised" in str(e), (call, e)
    else:
        if kind != "cvec":
            raise SystemExit(call + " did not raise")
del obj
print("ok")
"""


@pytest.mark.parametrize("kind", sorted(UNINITIALISED_CALLS))
def test_uninitialised_object_raises(kind):
    run = subprocess.run(
        [sys.executable, "-c", UNINITIALISED_SCRIPT, kind]
        + UNINITIALISED_CALLS[kind],
        capture_output=True, text=True, timeout=120)
    assert run.returncode == 0 and run.stdout.strip() == "ok", \
        f"rc={run.returncode}\n{run.stdout}\n{run.stderr[-2000:]}"


# 64 windows of 2 ** 20 values need 256 MB together (512 in double precision).
# In a process of its own, so that no other test changes the memory in use.
WINDOW_SCRIPT = """
import aubio

def resident_mb():
    with open("/proc/self/status") as status:
        for line in status:
            if line.startswith("VmRSS:"):
                return int(line.split()[1]) // 1024

for _ in range(4):
    aubio.window("ones", 2 ** 20)
before = resident_mb()
for _ in range(64):
    aubio.window("ones", 2 ** 20)
print(resident_mb() - before)
"""


@pytest.mark.skipif(sys.platform != "linux", reason="reads /proc")
def test_windows_are_freed():
    run = subprocess.run([sys.executable, "-c", WINDOW_SCRIPT],
                         capture_output=True, text=True, timeout=120)
    assert run.returncode == 0, run.stderr[-2000:]
    assert int(run.stdout) < 64, f"memory grew by {run.stdout.strip()} MB"


@pytest.mark.parametrize("kind, parts", [
    ("tempo", ["spec", "flux"]),
    ("onset", ["spec", "flux"]),
    ("pitch", ["yin", "fft"]),
    ("notes", ["def", "ault"]),
    ("specdesc", ["spec", "flux"]),
])
def test_method_outlives_its_argument(kind, parts):
    method = "".join(parts)          # a str no one else holds
    if kind == "specdesc":
        obj = aubio.specdesc(method, 1024)
    else:
        obj = getattr(aubio, kind)(method, 1024, 512, 44100)
    expected = "".join(parts)
    del method
    gc.collect()
    # reuse the freed memory with strings of the same size
    junk = ["".join(["#"] * len(expected)) for _ in range(1000)]
    assert obj.method == expected
    del junk


def preemphasis():
    f = aubio.digital_filter(3)
    # LedFx's pre-emphasis biquad
    f.set_biquad(0.8268, -1.6536, 0.8268, -1.6536, 0.6536)
    return f


def test_set_biquad_coefficients() -> None:
    """set_biquad's coefficients reach the filter at the build's precision:
    in double-precision builds it read them as doubles into long doubles,
    and the filter gave NaN, even on silence."""
    f = aubio.digital_filter(3)
    # y[n] = x[n] / 2 + x[n - 1] / 4 + x[n - 2] / 8 + y[n - 1] / 2
    f.set_biquad(0.5, 0.25, 0.125, -0.5, 0.0)
    impulse = np.zeros(8, dtype=FLOAT)
    impulse[0] = 1.0
    want = [0.5, 0.5, 0.375, 0.1875, 0.09375, 0.046875, 0.0234375, 0.01171875]
    np.testing.assert_array_equal(f(impulse), np.array(want, dtype=FLOAT))
    silent = aubio.digital_filter(3)
    silent.set_biquad(0.5, 0.25, 0.125, -0.5, 0.0)
    np.testing.assert_array_equal(silent(np.zeros(8, dtype=FLOAT)), np.zeros(8, dtype=FLOAT))


@pytest.mark.parametrize("bad", [np.nan, np.inf, -np.inf])
def test_filter_recovers_after_non_finite_input(bad):
    f = preemphasis()
    f(noise(500))
    frame = noise(500, 1)
    frame[100] = bad
    f(frame)
    # the next frame is clean: the NaN must not stay in the recursion
    assert np.isfinite(f(noise(500, 2))).all()
    for seed in range(3, 10):
        assert np.isfinite(f(noise(500, seed))).all()


def test_filter_reset():
    f, fresh = preemphasis(), preemphasis()
    f(noise(500))
    f.reset()
    x = noise(500, 1)
    np.testing.assert_array_equal(f(x).copy(), fresh(x).copy())


def test_filter_input_length_can_change():
    a, b = noise(500), noise(512, 1)
    f = preemphasis()
    ya = f(a).copy()
    yb = f(b).copy()
    assert yb.shape == (512,)
    # the memory carries over: same output as one call on both frames
    y = preemphasis()(np.concatenate([a, b])).copy()
    np.testing.assert_allclose(ya, y[:500], rtol=1e-6, atol=1e-6)
    np.testing.assert_allclose(yb, y[500:], rtol=1e-5, atol=1e-6)


@pytest.mark.parametrize("shape", [(40, 512), (41, 513), (39, 513), (40, 514)])
def test_filterbank_set_coeffs_wrong_shape(shape):
    f = aubio.filterbank(40, 1024)
    with pytest.raises(ValueError, match="shape"):
        f.set_coeffs(np.ones(shape, dtype=FLOAT))
    f.set_coeffs(np.ones((40, 513), dtype=FLOAT))


def test_filterbank_set_norm_error_names_set_norm():
    f = aubio.filterbank(40, 1024)
    with pytest.raises(ValueError) as e:
        f.set_norm(2.)
    assert "set_power" not in str(e.value)


@pytest.mark.parametrize("call", [
    "set_minioi(-1)", "set_delay(-1)", "set_awhitening(-1)",
    "set_threshold(float('nan'))", "set_threshold(float('inf'))",
    "set_silence(float('nan'))", "set_silence(float('-inf'))",
    "set_minioi_s(-1.)", "set_minioi_s(float('nan'))",
    "set_minioi_ms(float('inf'))", "set_delay_s(-1.)",
    "set_delay_ms(float('nan'))",
])
def test_onset_setters_refuse_bad_values(call):
    o = aubio.onset("hfc", 1024, 512, 44100)
    before = (o.get_minioi(), o.get_delay(), o.get_threshold(),
              o.get_silence(), o.get_awhitening())
    with pytest.raises(ValueError):
        eval("o." + call)
    after = (o.get_minioi(), o.get_delay(), o.get_threshold(),
             o.get_silence(), o.get_awhitening())
    assert after == before


def test_onset_setters_keep_good_values():
    o = aubio.onset("hfc", 1024, 512, 44100)
    o.set_minioi(0)
    assert o.get_minioi() == 0
    o.set_minioi(256)
    assert o.get_minioi() == 256
    o.set_threshold(0.5)
    assert o.get_threshold() == pytest.approx(0.5)
    o.set_silence(-50.)
    assert o.get_silence() == pytest.approx(-50.)
    o.set_minioi_ms(20.)
    assert o.get_minioi_ms() == pytest.approx(20., abs=0.05)
    o.set_delay_s(0.)
    assert o.get_delay() == 0
