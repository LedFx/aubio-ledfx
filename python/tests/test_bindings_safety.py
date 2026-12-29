"""Error paths and misuse of the C bindings: leaks, crashes, stale state."""

import gc
import subprocess
import sys
import tracemalloc
import warnings
from collections.abc import Callable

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


# An object returns the same output array on every call, and a caller can
# resize or retype it in place: the next call must refuse it.

HOP = 512
BUF = 1024


def signal(k: int):
    return noise(HOP, k)


def spectrum(k: int):
    spec = aubio.cvec(BUF)
    spec.norm[:] = np.abs(noise(BUF // 2 + 1, k))
    spec.phas[:] = noise(BUF // 2 + 1, k + 1)
    return spec


def takes_signal(make: Callable[[], object], method: str = "__call__"):
    def build():
        obj = make()
        return obj, lambda k=0: getattr(obj, method)(signal(k))

    return build


def takes_spectrum(make: Callable[[], object], method: str = "__call__"):
    def build():
        obj = make()
        return obj, lambda k=0: getattr(obj, method)(spectrum(k))

    return build


def takes_values(make: Callable[[], object], n: int, method: str = "__call__"):
    def build():
        obj = make()
        return obj, lambda k=0: getattr(obj, method)(np.abs(noise(n, k)))

    return build


def drums_do_kick():
    drums = aubio.drums(BUF, HOP, 44100)
    return drums, lambda k=0: drums.do_kick(spectrum(k), signal(k))


def notefinder_do_activations():
    finder = aubio.notefinder(BUF, 44100)
    return finder, lambda k=0: finder.do_activations(
        spectrum(k), np.abs(noise(12, k))
    )


def sections_call():
    sections = aubio.sections(BUF, HOP, 44100)
    tempo = aubio.tempo("default", BUF, HOP, 44100)
    return sections, lambda k=0: sections(signal(k), tempo)


# every method that returns an array its object keeps, and that array's length
KEPT_OUTPUTS = {
    "fft.rdo": (takes_spectrum(lambda: aubio.fft(BUF), "rdo"), BUF),
    "pvoc.rdo": (takes_spectrum(lambda: aubio.pvoc(BUF, HOP), "rdo"), HOP),
    "filterbank": (takes_spectrum(lambda: aubio.filterbank(40, BUF)), 40),
    "mfcc": (takes_spectrum(lambda: aubio.mfcc(BUF, 40, 13, 44100)), 13),
    "specdesc": (takes_spectrum(lambda: aubio.specdesc("default", BUF)), 1),
    "chroma": (takes_spectrum(lambda: aubio.chroma(BUF, 44100)), 12),
    "notes": (
        takes_signal(lambda: aubio.notes("default", BUF, HOP, 44100)),
        3,
    ),
    "onset": (
        takes_signal(lambda: aubio.onset("default", BUF, HOP, 44100)),
        1,
    ),
    "pitch": (
        takes_signal(lambda: aubio.pitch("default", BUF, HOP, 44100)),
        1,
    ),
    "tempo": (
        takes_signal(lambda: aubio.tempo("default", BUF, HOP, 44100)),
        1,
    ),
    "dct": (takes_values(lambda: aubio.dct(16), 16), 16),
    "dct.rdo": (takes_values(lambda: aubio.dct(16), 16, "rdo"), 16),
    "pcen": (takes_values(lambda: aubio.pcen(40), 40), 40),
    "drums": (takes_spectrum(lambda: aubio.drums(BUF, HOP, 44100)), 6),
    "drums.do_kick": (drums_do_kick, 8),
    "notefinder": (
        takes_spectrum(lambda: aubio.notefinder(BUF, 44100)),
        12,
    ),
    "notefinder.do_activations": (notefinder_do_activations, 12),
    "sections": (sections_call, 8),
    "sections.do_features": (
        takes_values(
            lambda: aubio.sections(BUF, HOP, 44100), 144, "do_features"
        ),
        8,
    ),
}


def set_dtype(array: np.ndarray, dtype: str):
    """Change an array's type in place, which newer numpy deprecates."""
    with warnings.catch_warnings():
        warnings.filterwarnings(
            "ignore", "Setting the dtype", DeprecationWarning
        )
        # setattr: the numpy stubs call dtype read-only
        setattr(array, "dtype", dtype)


@pytest.mark.parametrize("name", sorted(KEPT_OUTPUTS))
def test_resized_output_is_refused(name: str):
    build, length = KEPT_OUTPUTS[name]
    _, call = build()
    out = call(0)
    assert out.shape == (length,)
    assert call(1) is out
    for wrong in (length - 1, length + 1, 4 * length):
        out.resize(wrong, refcheck=False)
        # an empty array has a message of its own
        match = "resized" if wrong else "greater than 0"
        with pytest.raises(ValueError, match=match):
            call(2)
    out.resize(length, refcheck=False)
    assert call(3) is out


@pytest.mark.parametrize("name", sorted(KEPT_OUTPUTS))
def test_unusable_output_is_refused(name: str):
    build, length = KEPT_OUTPUTS[name]
    _, call = build()
    out = call(0)

    out.flags.writeable = False
    with pytest.raises(ValueError, match="read-only"):
        call(1)
    out.flags.writeable = True

    # as many values of another type, then as many bytes
    for dtype in ("i%d" % out.itemsize, "i1"):
        set_dtype(out, dtype)
        with pytest.raises(ValueError):
            call(1)
        set_dtype(out, FLOAT)

    out.resize((1, length), refcheck=False)
    with pytest.raises(ValueError):
        call(1)
    out.resize(length, refcheck=False)
    assert call(2) is out


@pytest.mark.parametrize("name", ["pvoc.rdo", "notes"])
def test_refused_call_leaves_the_object_as_it_was(name: str):
    build, length = KEPT_OUTPUTS[name]
    _, call = build()
    _, twin = build()
    for k in range(20):
        out = call(k)
        np.testing.assert_array_equal(out, twin(k))
        out.resize(length + 1, refcheck=False)
        with pytest.raises(ValueError):
            call(100 + k)
        out.resize(length, refcheck=False)


# calls that return a spectrum the object keeps
CVEC_OUTPUTS = {
    "fft": lambda: takes_values(lambda: aubio.fft(BUF), BUF)(),
    "pvoc": lambda: takes_signal(lambda: aubio.pvoc(BUF, HOP))(),
    "tss": lambda: takes_spectrum(lambda: aubio.tss(BUF, HOP))(),
}


def spoil(array: np.ndarray, how: str):
    """Leave the array of a cvec with fewer bytes, or values of another type."""
    length = array.size
    if how == "shrunk":
        array.resize(length - 1, refcheck=False)
        return
    set_dtype(array, "i1")
    if how == "retyped and shrunk":
        # as many elements as before, in fewer bytes
        array.resize(length, refcheck=False)


SPOILS = ["shrunk", "retyped", "retyped and shrunk"]


@pytest.mark.parametrize("how", SPOILS)
@pytest.mark.parametrize("part", ["norm", "phas"])
@pytest.mark.parametrize("name", sorted(CVEC_OUTPUTS))
def test_spoiled_cvec_output_is_refused(name: str, part: str, how: str):
    _, call = CVEC_OUTPUTS[name]()
    out = call(0)
    for cvec in out if isinstance(out, tuple) else (out,):
        array = getattr(cvec, part)
        saved = array.copy()
        spoil(array, how)
        with pytest.raises(ValueError, match="cvec"):
            call(1)
        array.resize(saved.nbytes // array.itemsize, refcheck=False)
        set_dtype(array, FLOAT)
        call(2)


@pytest.mark.parametrize("part", ["norm", "phas"])
@pytest.mark.parametrize("name", sorted(CVEC_OUTPUTS))
def test_grown_or_read_only_cvec_output_is_refused(name: str, part: str):
    _, call = CVEC_OUTPUTS[name]()
    out = call(0)
    for cvec in out if isinstance(out, tuple) else (out,):
        array = getattr(cvec, part)
        length = array.size
        array.resize(length + 1, refcheck=False)
        with pytest.raises(ValueError, match="resized"):
            call(1)
        array.resize(length, refcheck=False)

        array.flags.writeable = False
        before = array.copy()
        with pytest.raises(ValueError, match="read-only"):
            call(1)
        np.testing.assert_array_equal(array, before)
        array.flags.writeable = True
        call(2)


def test_read_only_cvec_input_is_accepted():
    spec = spectrum(0)
    expected = aubio.fft(BUF).rdo(spec)
    spec.norm.flags.writeable = False
    spec.phas.flags.writeable = False
    np.testing.assert_array_equal(aubio.fft(BUF).rdo(spec), expected)


@pytest.mark.parametrize("how", SPOILS)
@pytest.mark.parametrize("part", ["norm", "phas"])
@pytest.mark.parametrize(
    "name", ["fft.rdo", "pvoc.rdo", "filterbank", "mfcc", "specdesc", "drums"]
)
def test_spoiled_cvec_input_is_refused(name: str, part: str, how: str):
    obj = KEPT_OUTPUTS[name][0]()[0]
    method = getattr(obj, "rdo" if name.endswith(".rdo") else "__call__")
    spec = spectrum(0)
    spoil(getattr(spec, part), how)
    with pytest.raises(ValueError, match="cvec"):
        method(spec)


# aubio is imported once per process, so each case runs in its own
@pytest.mark.parametrize("name", ["_ARRAY_API", "_UFUNC_API"])
def test_import_without_numpy_c_api_raises_import_error(name: str):
    code = f"""
import sys
import numpy

umath = sys.modules.get("numpy._core._multiarray_umath")
if umath is None:  # numpy 1
    umath = sys.modules["numpy.core._multiarray_umath"]
del umath.{name}
try:
    import aubio
except ImportError as e:
    print(e)
else:
    sys.exit("aubio was imported")
"""
    result = subprocess.run(
        [sys.executable, "-c", code], capture_output=True, text=True
    )
    assert result.returncode == 0, result.stderr
    assert "numpy's C API" in result.stdout
    assert name in result.stdout
    assert result.stderr == ""
