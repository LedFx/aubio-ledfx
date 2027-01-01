"""What the errors say: which argument is wrong, what is allowed and what came, with
the names that the caller wrote. test_snapshot.py looks at all errors of every class:
here is a row for each kind."""

from __future__ import annotations

import pickle
import re
import sys
import traceback
import warnings
from collections.abc import Callable

import numpy as np
import pytest
from livebeat_model import made_up_model

import aubio

# with any arguments, for those that the type stub refuses
set_silence: Callable[..., None] = aubio.onset().set_silence

# what the code in ROWS can use
NAMES: dict[str, object] = {
    "aubio": aubio,
    "np": np,
    "nan": float("nan"),
    "pickle": pickle,
    "cvec": aubio.cvec(),
    "dct": aubio.dct(),
    "digital_filter": aubio.digital_filter(3),
    "drums": aubio.drums(),
    "fft": aubio.fft(),
    "filterbank": aubio.filterbank(),
    "livebeat": aubio.livebeat(made_up_model()),
    "mfcc": aubio.mfcc(),
    "onset": aubio.onset(),
    "sections": aubio.sections(),
    "tempo": aubio.tempo(),
    "pvoc": aubio.pvoc(),
    "hop": aubio.fvec(512),
    # a class made where there is no __name__ has no __module__
    "NoModule": eval("type('NoModule', (), {})", {}),
    "other_float": "float32" if aubio.float_type == "float64" else "float64",
}

VECTOR = f"must be a numpy array of {aubio.float_type}"

UNKNOWN_METHOD = (
    "AUBIO ERROR: specdesc: unknown spectral descriptor type 'nope'. Onset novelty"
    " functions: energy, specdiff, hfc, complex, phase, wphase, mkl, kl, specflux,"
    " superflux, default. Spectral shape functions: centroid, spread, skewness,"
    " kurtosis, slope, decrease, rolloff, flatness."
)

ROWS: list[tuple[str, type[Exception], str]] = [
    # the constructor
    (
        "aubio.onset(nope=1)",
        TypeError,
        "onset() got an unexpected keyword argument 'nope'",
    ),
    (
        "aubio.onset('hfc', 1024, 512, 44100, 5)",
        TypeError,
        "onset() takes at most 4 arguments (5 given)",
    ),
    (
        "aubio.onset('hfc', method='hfc')",
        TypeError,
        "onset() got multiple values for argument 'method'",
    ),
    (
        "aubio.onset(1)",
        TypeError,
        "onset() argument 'method' must be a str, not int",
    ),
    (
        "aubio.onset(None)",
        TypeError,
        "onset() argument 'method' must be a str, not None",
    ),
    (
        "aubio.onset('hf\\0c')",
        ValueError,
        "onset() argument 'method' must not contain a null character",
    ),
    (
        "aubio.onset('\\ud800')",
        UnicodeEncodeError,
        "'utf-8' codec can't encode character '\\ud800' in position 0:"
        " surrogates not allowed in onset() argument 'method'",
    ),
    (
        "aubio.onset(NoModule())",
        TypeError,
        "onset() argument 'method' must be a str, not NoModule",
    ),
    (
        "aubio.onset('hfc', 1.5)",
        TypeError,
        "onset() argument 'buf_size' must be an integer, not float",
    ),
    (
        "aubio.onset(hop_size='x')",
        TypeError,
        "onset() argument 'hop_size' must be an integer, not str",
    ),
    (
        "aubio.onset('hfc', 2**40)",
        OverflowError,
        "onset() argument 'buf_size' must be at most 2147483647, got 1099511627776",
    ),
    (
        "aubio.onset(samplerate=2**99999)",
        OverflowError,
        "onset() argument 'samplerate' must be at most 2147483647,"
        " got a much larger number",
    ),
    (
        "aubio.onset(hop_size=-(2**31) - 1)",
        OverflowError,
        "onset() argument 'hop_size' must be at least -2147483648, got -2147483649",
    ),
    (
        "aubio.onset(hop_size=-(2**99))",
        OverflowError,
        "onset() argument 'hop_size' must be at least -2147483648,"
        " got a much smaller number",
    ),
    (
        "aubio.onset('hfc', -1)",
        ValueError,
        "onset() argument 'buf_size' must not be negative, got -1",
    ),
    (
        "aubio.onset('nope')",
        RuntimeError,
        UNKNOWN_METHOD,
    ),
    (
        "aubio.onset('centroid')",
        RuntimeError,
        "AUBIO ERROR: onset: 'centroid' is not an onset method, should be default,"
        " hfc, energy, complex, complexdomain, phase, wphase, specdiff, mkl, kl,"
        " specflux, superflux or old_default",
    ),
    (
        "aubio.onset('hfc', 512, 1024)",
        RuntimeError,
        "AUBIO ERROR: onset: hop size (1024) is larger than win size (512)",
    ),
    # a call
    (
        "onset()",
        TypeError,
        "calling an aubio.onset object takes one argument, input (0 given)",
    ),
    (
        "onset(hop, hop)",
        TypeError,
        "calling an aubio.onset object takes one argument, input (2 given)",
    ),
    (
        "onset(hop, nope=1)",
        TypeError,
        "calling an aubio.onset object takes no keyword arguments, got 'nope'",
    ),
    ("onset([1.0])", ValueError, f"input of onset {VECTOR}, not list"),
    ("onset(None)", ValueError, f"input of onset {VECTOR}, not None"),
    ("onset(hop[0])", ValueError, f"input of onset {VECTOR}, not numpy.{aubio.float_type}"),
    ("onset(aubio.cvec())", ValueError, f"input of onset {VECTOR}, not aubio.cvec"),
    (
        "onset(np.zeros(512, other_float))",
        ValueError,
        f"input of onset {VECTOR}, not of {NAMES['other_float']}",
    ),
    (
        "onset(np.zeros(512, 'int16'))",
        ValueError,
        f"input of onset {VECTOR}, not of int16",
    ),
    (
        "onset(hop.reshape(2, 256))",
        ValueError,
        "input of onset must have one dimension, not 2",
    ),
    ("onset(hop[:0])", ValueError, "input of onset must not be empty"),
    ("onset(hop[:100])", ValueError, "input of onset must have length 512, not 100"),
    # methods
    (
        "onset.set_silence()",
        TypeError,
        "onset.set_silence() takes exactly one argument (0 given)",
    ),
    (
        "onset.set_silence(1, 2)",
        TypeError,
        "onset.set_silence() takes exactly one argument (2 given)",
    ),
    (
        "onset.set_silence(silence=1)",
        TypeError,
        "onset.set_silence() takes no keyword arguments",
    ),
    (
        "onset.get_last(1)",
        TypeError,
        "onset.get_last() takes no arguments (1 given)",
    ),
    (
        "onset.set_silence('x')",
        TypeError,
        "onset.set_silence() argument 'silence' must be a real number, not str",
    ),
    (
        "onset.set_silence(hop)",
        TypeError,
        "onset.set_silence() argument 'silence' must be a real number, not numpy.ndarray",
    ),
    (
        "onset.set_silence(10**400)",
        OverflowError,
        "onset.set_silence() argument 'silence' is out of the range of a float",
    ),
    (
        "onset.set_silence(nan)",
        ValueError,
        "AUBIO ERROR: onset: silence threshold should be finite, got nan",
    ),
    (
        "onset.set_minioi(1.5)",
        TypeError,
        "onset.set_minioi() argument 'minioi' must be an integer, not float",
    ),
    (
        "onset.set_minioi(-1)",
        ValueError,
        "onset.set_minioi() argument 'minioi' must not be negative, got -1",
    ),
    (
        "onset.set_minioi_s(-1)",
        ValueError,
        "AUBIO ERROR: onset: minioi should be 0 s or more and finite, got -1 s",
    ),
    (
        "onset.set_minioi_ms(-1)",
        ValueError,
        "AUBIO ERROR: onset: minioi should be 0 ms or more and finite, got -1 ms",
    ),
    (
        "onset.set_delay_ms(-2.5)",
        ValueError,
        "AUBIO ERROR: onset: delay should be 0 ms or more and finite, got -2.5 ms",
    ),
    (
        "onset.set_delay_ms(1e30)",
        ValueError,
        "AUBIO ERROR: onset: delay should fit in 32 bits as samples, got 1e+30 ms",
    ),
    # the reason comes from the object inside that couldn't be made
    (
        "aubio.notes('nope')",
        RuntimeError,
        UNKNOWN_METHOD,
    ),
    (
        "aubio.notes('hfc', 512, 1024)",
        RuntimeError,
        "AUBIO ERROR: onset: hop size (1024) is larger than win size (512)",
    ),
    (
        "aubio.tempo('nope')",
        RuntimeError,
        UNKNOWN_METHOD,
    ),
    (
        "aubio.tempo('beatnn', samplerate=1)",
        RuntimeError,
        "AUBIO ERROR: filterbank: fmin (30) should be lower than fmax (0.5)",
    ),
    (
        "aubio.notes().set_minioi_ms(-1)",
        ValueError,
        "AUBIO ERROR: onset: minioi should be 0 ms or more and finite, got -1 ms",
    ),
    (
        "aubio.tempo().set_delay_ms(1e30)",
        ValueError,
        "AUBIO ERROR: tempo: delay should be finite and fit in 32 bits as samples,"
        " got 1e+30 ms",
    ),
    (
        "aubio.tempo().set_phase_advance_ms(-1)",
        ValueError,
        "AUBIO ERROR: tempo: phase advance -1 ms is not between 0 and 200 ms",
    ),
    (
        "aubio.tempo().set_phase_advance_s(0.5)",
        ValueError,
        "AUBIO ERROR: tempo: phase advance 0.5 s is not between 0 and 0.2 s",
    ),
    (
        "aubio.tempo().set_hold_s(-1)",
        ValueError,
        "AUBIO ERROR: tempo: hold should be from 0 to 10 s, got -1",
    ),
    (
        "aubio.livebeat()",
        TypeError,
        "livebeat() missing argument 'model'",
    ),
    (
        "aubio.livebeat('nope')",
        TypeError,
        "livebeat() argument 'model' must be bytes, not str",
    ),
    (
        "aubio.livebeat(b'nope')",
        RuntimeError,
        "AUBIO ERROR: livebeat: this is not a model",
    ),
    (
        "livebeat.set_hold_s(11)",
        ValueError,
        "AUBIO ERROR: livebeat: hold should be from 0 to 10 s, got 11",
    ),
    (
        "livebeat(hop[:3])",
        ValueError,
        "input of livebeat must have length 512, not 3",
    ),
    (
        "onset.set_default_parameters('nope')",
        ValueError,
        "AUBIO ERROR: onset: 'nope' is not an onset method, should be default, hfc,"
        " energy, complex, complexdomain, phase, wphase, specdiff, mkl, kl, specflux,"
        " superflux or old_default",
    ),
    (
        "aubio.pitch().set_unit('nope')",
        ValueError,
        "AUBIO ERROR: pitch: unknown pitch detection unit 'nope', should be Hz,"
        " midi, cent or bin",
    ),
    (
        "onset.set_default_parameters(1)",
        TypeError,
        "onset.set_default_parameters() argument 'onset_mode' must be a str, not int",
    ),
    # the object and the class
    (
        "onset.buf_size = 1",
        AttributeError,
        "attribute 'buf_size' of 'aubio.onset' objects is not writable",
    ),
    (
        "del onset.buf_size",
        AttributeError,
        "attribute 'buf_size' of 'aubio.onset' objects is not writable",
    ),
    (
        "onset.nope = 1",
        AttributeError,
        "'aubio.onset' object has no attribute 'nope'"
        + " and no __dict__ for setting new attributes" * (sys.version_info >= (3, 13)),
    ),
    (
        "class Subclass(aubio.onset): pass",
        TypeError,
        "type 'aubio.onset' is not an acceptable base type",
    ),
    ("pickle.dumps(onset)", TypeError, "cannot pickle 'aubio.onset' object"),
    (
        "onset.__init__()",
        RuntimeError,
        "an aubio.onset can't be set up again: make a new one",
    ),
    (
        "aubio.onset.get_last(3)",
        TypeError,
        "descriptor 'get_last' for 'aubio.onset' objects doesn't apply to a 'int' object",
    ),
    # cvec
    ("aubio.cvec(8, 8)", TypeError, "cvec() takes at most 1 argument (2 given)"),
    (
        "aubio.cvec(1.5)",
        TypeError,
        "cvec() argument 'length' must be an integer, not float",
    ),
    (
        "aubio.cvec(-1)",
        ValueError,
        "cvec() argument 'length' must not be negative, got -1",
    ),
    ("cvec.norm = [1.0]", ValueError, f"cvec.norm {VECTOR}, not list"),
    ("cvec.phas = hop[0]", ValueError, f"cvec.phas {VECTOR}, not numpy.{aubio.float_type}"),
    ("cvec.phas = hop", ValueError, "cvec.phas must have length 513, not 512"),
    ("del cvec.norm", ValueError, "cvec.norm can't be deleted"),
    (
        "cvec.length = 1",
        AttributeError,
        "attribute 'length' of 'aubio.cvec' objects is not writable",
    ),
    ("pickle.dumps(cvec)", TypeError, "cannot pickle 'aubio.cvec' object"),
    # fft
    (
        "aubio.fft('x')",
        TypeError,
        "fft() argument 'win_s' must be an integer, not str",
    ),
    ("aubio.fft(-1)", ValueError, "fft() argument 'win_s' must not be negative, got -1"),
    ("fft()", TypeError, "calling an aubio.fft object takes one argument, input (0 given)"),
    ("fft(cvec)", ValueError, f"input of fft {VECTOR}, not aubio.cvec"),
    ("fft(hop)", ValueError, "input of fft must have length 1024, not 512"),
    ("fft.rdo()", TypeError, "fft.rdo() takes exactly one argument (0 given)"),
    (
        "fft.rdo(hop)",
        ValueError,
        "fft.rdo() argument 'fftgrain' must be an aubio.cvec, not numpy.ndarray",
    ),
    (
        "fft.rdo(aubio.cvec(8))",
        ValueError,
        "fft.rdo() argument 'fftgrain' must have length 513, not 5",
    ),
    # dct
    ("dct(hop)", ValueError, "input of dct must have length 1024, not 512"),
    (
        "dct.rdo(hop)",
        ValueError,
        "dct.rdo() argument 'input' must have length 1024, not 512",
    ),
    # mfcc
    (
        "aubio.mfcc(1024, 20, 30)",
        RuntimeError,
        "AUBIO ERROR: mfcc: n_coeffs (30) is larger than n_filters (20)",
    ),
    ("mfcc(hop)", ValueError, "input of mfcc must be an aubio.cvec, not numpy.ndarray"),
    ("mfcc(aubio.cvec(8))", ValueError, "input of mfcc must have length 513, not 5"),
    (
        "mfcc.set_mel_coeffs(100)",
        TypeError,
        "set_mel_coeffs() takes exactly 2 positional arguments (1 given)",
    ),
    (
        "mfcc.set_mel_coeffs(100, fmax=1000)",
        TypeError,
        "set_mel_coeffs() got an unexpected keyword argument 'fmax'",
    ),
    (
        "mfcc.set_mel_coeffs(100, 'x')",
        TypeError,
        "mfcc.set_mel_coeffs() argument 'fmax' must be a real number, not str",
    ),
    # filterbank
    ("filterbank(None)", ValueError, "input of filterbank must be an aubio.cvec, not None"),
    (
        "filterbank.set_mel_coeffs(44100, 'x', 0)",
        TypeError,
        "filterbank.set_mel_coeffs() argument 'fmin' must be a real number, not str",
    ),
    (
        "filterbank.set_mel_coeffs(44100, 300, 200)",
        ValueError,
        "AUBIO ERROR: filterbank: fmin (300) should be lower than fmax (200)",
    ),
    (
        "filterbank.set_triangle_bands(hop[:0], 44100)",
        ValueError,
        "filterbank.set_triangle_bands() argument 'freqs' must not be empty",
    ),
    (
        "filterbank.set_coeffs([[1.0]])",
        ValueError,
        f"filterbank.set_coeffs() argument 'coeffs' {VECTOR}, not list",
    ),
    (
        "filterbank.set_coeffs(hop)",
        ValueError,
        "filterbank.set_coeffs() argument 'coeffs' must have two dimensions, not 1",
    ),
    (
        "filterbank.set_coeffs(hop.reshape(4, 128))",
        ValueError,
        "filterbank.set_coeffs() argument 'coeffs' must have shape (40, 513),"
        " not (4, 128)",
    ),
    # digital_filter
    (
        "aubio.digital_filter(513)",
        RuntimeError,
        "AUBIO ERROR: filter: order 513 is unrealistic (max 512), aborting",
    ),
    (
        "digital_filter.set_biquad(1, 0, 0, None, 0)",
        TypeError,
        "digital_filter.set_biquad() argument 'a1' must be a real number, not None",
    ),
    (
        "digital_filter.set_biquad(1, 0, 0)",
        TypeError,
        "set_biquad() takes exactly 5 positional arguments (3 given)",
    ),
    (
        "digital_filter.set_a_weighting(44100)",
        ValueError,
        "AUBIO ERROR: aubio_filter: order of A-weighting filter must be 7, not 3",
    ),
    # drums
    (
        "aubio.drums(1)",
        RuntimeError,
        "AUBIO ERROR: drums: got buf_size 1, but can not be < 2",
    ),
    (
        "drums.do_kick(cvec, hop[:3])",
        ValueError,
        "drums.do_kick() argument 'samples' must have length 512, not 3",
    ),
    (
        "drums.do_kick(hop, cvec)",
        ValueError,
        "drums.do_kick() argument 'spectrum' must be an aubio.cvec, not numpy.ndarray",
    ),
    # sections
    (
        "sections(hop)",
        TypeError,
        "calling an aubio.sections object takes two arguments, input and tempo (1 given)",
    ),
    (
        "sections(hop, tempo=tempo)",
        TypeError,
        "calling an aubio.sections object takes no keyword arguments, got 'tempo'",
    ),
    (
        "sections(None, onset)",
        TypeError,
        "tempo of sections must be an aubio.tempo, not aubio.onset",
    ),
    (
        "sections(hop, aubio.tempo(hop_size=256))",
        ValueError,
        "tempo of sections must have hop_size 512 and samplerate 44100, not 256 and 44100",
    ),
    (
        "sections(hop, aubio.tempo(samplerate=48000))",
        ValueError,
        "tempo of sections must have hop_size 512 and samplerate 44100, not 512 and 48000",
    ),
    ("sections(hop[:3], tempo)", ValueError, "input of sections must have length 512, not 3"),
    (
        "sections.do_features(hop)",
        ValueError,
        "sections.do_features() argument 'features' must have length 144, not 512",
    ),
    (
        "sections.get_probability(4)",
        ValueError,
        "sections.get_probability() argument 'section' must be from 0 to 3, got 4",
    ),
    # pvoc
    (
        "aubio.pvoc(1024, 1.5)",
        TypeError,
        "pvoc() argument 'hop_s' must be an integer, not float",
    ),
    (
        "aubio.pvoc(512, -1)",
        ValueError,
        "pvoc() argument 'hop_s' must not be negative, got -1",
    ),
    (
        "aubio.pvoc(1)",
        RuntimeError,
        "AUBIO ERROR: pvoc: got win_s 1, but can not be < 2",
    ),
    (
        "aubio.pvoc(512, 1024)",
        RuntimeError,
        "AUBIO ERROR: pvoc: hop_s (1024) is larger than win_s (512)",
    ),
    (
        "pvoc(hop, nope=1)",
        TypeError,
        "calling an aubio.pvoc object takes no keyword arguments, got 'nope'",
    ),
    ("pvoc(hop[:3])", ValueError, "input of pvoc must have length 512, not 3"),
    (
        "pvoc.rdo(None)",
        ValueError,
        "pvoc.rdo() argument 'fftgrain' must be an aubio.cvec, not None",
    ),
    (
        "pvoc.set_window(1)",
        TypeError,
        "pvoc.set_window() argument 'window_type' must be a str, not int",
    ),
    (
        "pvoc.set_window('nope')",
        ValueError,
        "AUBIO ERROR: window: unknown window type 'nope', should be default, ones,"
        " rectangle, hamming, hanning, hanningz, blackman, blackman_harris, gaussian,"
        " welch or parzen",
    ),
]


@pytest.mark.parametrize(
    ("code", "error", "text"), ROWS, ids=[code for code, *_ in ROWS]
)
def test_text(code: str, error: type[Exception], text: str) -> None:
    with pytest.raises(error) as raised:
        exec(code, dict(NAMES))
    assert raised.type is error
    assert str(raised.value) == text


@pytest.mark.skipif(aubio.float_type == "float64", reason="a float64 holds it")
def test_number_that_only_a_float64_holds() -> None:
    """aubio would get infinity, and say that"""
    with pytest.raises(ValueError) as raised:
        set_silence(-1e300)
    assert str(raised.value) == (
        "onset.set_silence() argument 'silence' is out of the range of float32,"
        " got -1e+300"
    )


# A caller has the arrays of a cvec, and those that calls return, and can change them.


def told(call: Callable[..., object], argument: object) -> str:
    with pytest.raises(ValueError) as raised:
        call(argument)
    return str(raised.value)


def test_changed_argument() -> None:
    # Accelerate, the FFT of the wheels for macOS, takes no size below 16
    fft = aubio.fft(16)
    spectrum = aubio.cvec(16)
    spectrum.norm.resize(8, refcheck=False)
    assert told(fft.rdo, spectrum) == (
        "fft.rdo() argument 'fftgrain' was resized: its norm has length 8,"
        " but should have length 9"
    )
    spectrum = aubio.cvec(16)
    # setattr: the numpy stubs call dtype read-only
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", DeprecationWarning)
        setattr(spectrum.phas, "dtype", "int8")
    assert told(fft.rdo, spectrum) == (
        "fft.rdo() argument 'fftgrain' was changed: its phas is of int8,"
        f" but should be of {aubio.float_type}"
    )


def test_changed_output() -> None:
    fft = aubio.fft(16)
    samples, spectrum = aubio.fvec(16), aubio.cvec(16)
    out = fft(samples)
    out.phas.resize(10, refcheck=False)
    assert told(fft, samples) == (
        "output cvec was resized: its phas has length 10, but should have length 9"
    )
    out.phas.resize(9, refcheck=False)
    out.norm.flags.writeable = False
    assert told(fft, samples) == (
        "norm of output cvec is read-only, but aubio writes its result into it"
    )
    signal = fft.rdo(spectrum)
    signal.flags.writeable = False
    assert told(fft.rdo, spectrum) == (
        "output array is read-only, but aubio writes its result into it"
    )


def test_traceback_names_the_source_file() -> None:
    """and not where it lay when aubio was built"""
    with pytest.raises(TypeError) as raised:
        exec("aubio.onset(nope=1)", dict(NAMES))
    inside = traceback.extract_tb(raised.tb)[2:]
    assert inside, "Cython gives its lines"
    for frame in inside:
        assert re.fullmatch(r"python/\w+\.(pyx|pxi)", frame.filename)
        assert frame.name.startswith("aubio.") and "_aubio" not in frame.name


def test_own_error_of_a_number_stays_the_cause() -> None:
    class Number:
        def __float__(self) -> float:
            raise TypeError("not today")

    with pytest.raises(TypeError, match=r"a real number, not \S+[.]Number$") as raised:
        set_silence(Number())
    assert str(raised.value.__cause__) == "not today"


def test_plain_mistake_has_no_cause() -> None:
    with pytest.raises(TypeError) as raised:
        set_silence("x")
    assert raised.value.__cause__ is None and raised.value.__suppress_context__


def test_own_overflow_of_a_number_stays() -> None:
    class Overflow(OverflowError):
        pass

    class Number:
        def __float__(self) -> float:
            raise Overflow("not today")

    with pytest.raises(Overflow, match="^not today$"):
        set_silence(Number())
