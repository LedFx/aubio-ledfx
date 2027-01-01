"""The Python module keeps its names, its default values, and what it refuses
and accepts.

snapshot.json holds them, as this writes them from the installed aubio:

    python python/tests/test_snapshot.py --update

The calls in it are made by loops over the type stub (_aubio.pyi): every
argument of every constructor, method and function gets values that don't fit.
It has to be right on every platform, for every Python and numpy and in double
precision, so it leaves out what differs there: the texts that Python and numpy
write, digits past the sixth, sizes that only some FFTs take, and the value of
__version__. float_type and "{float_type}" stand for each other.
"""

from __future__ import annotations

import ast
import copy
import functools
import json
import math
import pickle
import re
import sys
import warnings
import weakref
from collections import Counter
from collections.abc import Iterator
from pathlib import Path
from typing import NamedTuple, TypeAlias, TypedDict

import numpy as np
import pytest

import aubio
from aubio import _aubio

SNAPSHOT = Path(__file__).with_name("snapshot.json")

# Calls that give something else than snapshot.json says: what now, and why.
# --update keeps what the file says about them, so that it goes on telling what
# changed.
CHANGED: dict[str, tuple[str, str]] = {}
# what the C library says
UNKNOWN_DESCRIPTOR = (
    "specdesc: unknown spectral descriptor type 'nope'. Onset novelty functions:"
    " energy, specdiff, hfc, complex, phase, wphase, mkl, kl, specflux, superflux,"
    " default. Spectral shape functions: centroid, spread, skewness, kurtosis, slope,"
    " decrease, rolloff, flatness."
)
CHANGED |= {
    case: (
        f"RuntimeError: AUBIO ERROR: {said}",
        "says what is wrong with which argument",
    )
    for case, said in {
        "fft(win_s=1)": "fft: got size 1, but can not be < 2",
        "fft(win_s=True)": "fft: got size 1, but can not be < 2",
        "mfcc(n_filters=1)": "mfcc: n_coeffs (13) is larger than n_filters (1)",
        "notes(buf_size=1)": "onset: got buffer_size 1, but can not be < 2",
        "pvoc(win_s=1)": "pvoc: got win_s 1, but can not be < 2",
        "notes(method='nope')": UNKNOWN_DESCRIPTOR,
        "onset(method='nope')": UNKNOWN_DESCRIPTOR,
        "specdesc(method='nope')": UNKNOWN_DESCRIPTOR,
        "tempo(method='nope')": UNKNOWN_DESCRIPTOR,
    }.items()
}
CHANGED |= {
    f"{setter}({value})": (
        f"ValueError: AUBIO ERROR: {what} should be finite, got {value}",
        "it spoiled every later result",
    )
    for setter, what in {
        "filterbank().set_power": "filterbank: power",
        "mfcc().set_power": "mfcc: power",
        "mfcc().set_scale": "mfcc: scale",
        "tss().set_threshold": "tss: threshold",
        "tss().set_alpha": "tss: alpha",
        "tss().set_beta": "tss: beta",
    }.items()
    for value in ("inf", "nan")
}

CHANGED |= {
    f"sections()({given})": ("TypeError", "says what came")
    for given in ("zeros(512), None", "zeros(512), onset()", "[1.0], None")
}
# what no error may show
INSIDE = re.compile(r"__\w+__\(|\b_aubio\b|\baubio_\w+")

# So these say something else than snapshot.json too, and those of better_texts().
BETTER_TEXTS = {
    "onset().set_default_parameters('nope')": (
        "AUBIO ERROR: onset: 'nope' is not an onset method, should be default, hfc,"
        " energy, complex, complexdomain, phase, wphase, specdiff, mkl, kl, specflux,"
        " superflux or old_default"
    ),
    "sections().get_probability(-1)": (
        "sections.get_probability() argument 'section' must be from 0 to 3, got -1"
    ),
    "delattr(cvec(), 'norm')": "cvec.norm can't be deleted",
    "delattr(cvec(), 'phas')": "cvec.phas can't be deleted",
}
# aubio's own, which say a time in the unit that it came in
TIMES = ("-1", "inf", "nan")
RATE = "samplerate should be > 0 and finite"
BETTER_TEXTS |= {
    f"{setter}_{unit}({time})": (
        f"AUBIO ERROR: onset: {name} should be 0 {unit} or more and finite,"
        f" got {time} {unit}"
    )
    for setter, name, units in (
        ("onset().set_minioi", "minioi", ("s", "ms")),
        ("onset().set_delay", "delay", ("s", "ms")),
        ("notes().set_minioi", "minioi", ("ms",)),
    )
    for unit in units
    for time in TIMES
}
# and which values it takes
WINDOWS = (
    "AUBIO ERROR: window: unknown window type 'nope', should be default, ones,"
    " rectangle, hamming, hanning, hanningz, blackman, blackman_harris, gaussian,"
    " welch or parzen"
)
PRIOR = "AUBIO ERROR: tempo: the prior"
PRIORS = f"{PRIOR} should be from 41.1 to 2583.9 bpm with this hop size and samplerate"
CHANGED |= {
    call: ("TypeError", "both arguments are needed")
    for call in ("window()", "window('hanning')")
}
BETTER_TEXTS |= {
    "window('nope', 2)": WINDOWS,
    "pvoc().set_window('nope')": WINDOWS,
    "notefinder().set_frontend('nope')": (
        "AUBIO ERROR: notefinder: unknown front end 'nope', should be dsp or nn"
    ),
    "tempo().set_prior(inf, 0.5)": f"{PRIORS}, got inf",
    "tempo().set_prior(0.5, inf)": f"{PRIORS}, got 0.5",
}
BETTER_TEXTS |= {
    f"tempo().set_prior({bpm}, {width})": (
        f"{PRIOR}'s tempo and width should be > 0, got {bpm} bpm and {width}"
    )
    for bpm, width in (("-1", 0.5), ("nan", 0.5), (0.5, "-1"), (0.5, "nan"))
}
BETTER_TEXTS |= {
    f"{name}().set_silence({value})": (
        f"AUBIO ERROR: pitch: silence should be from -200 to 0 dB, got {value}"
    )
    for name in ("pitch", "notes")
    for value in ("inf", "nan")
}
for value in TIMES:
    BETTER_TEXTS |= {
        f"notefinder().set_{name}({value})": (
            f"AUBIO ERROR: notefinder: {name} should be {allowed}, got {value}"
        )
        for name, allowed in {
            "threshold": ">= 0 and <= 1",
            "release": ">= 0 and <= 1",
            "attack": "> 0 and <= 1",
            "smoothing": ">= 0 and <= 0.99",
            "blur": ">= 0 and <= 1",
            "contrast": "> 1 and <= 100",
            "exponent": ">= 0.25 and <= 2",
            "jump": ">= 0.1 and <= 3",
            "silence": ">= -150 and <= 0",
            "tuning": "from 400 to 480 Hz",
        }.items()
        if (name, value) != ("silence", "-1")
    }
    BETTER_TEXTS |= {
        f"notefinder().set_range({given})": (
            "AUBIO ERROR: notefinder: range should be 30 <= fmin < fmax <= 4200 Hz,"
            f" got {got}"
        )
        for given, got in (
            (f"{value}, 1000.0", f"{value} and 1000"),
            (f"100.0, {value}", f"100 and {value}"),
        )
    }
CHANGED["pitch(method='nope')"] = (
    "RuntimeError: AUBIO ERROR: pitch: unknown pitch detection method 'nope', should be"
    " default, yinfft, yin, yinfast, pyinfft, mcomb, fcomb, schmitt or specacf",
    "says which there are",
)
CHANGED |= {
    call: (
        "returns float; 1 x UserWarning: AUBIO WARNING: meltohz_htk: input mel should be"
        " >= 0",
        "it is no frequency",
    )
    for call in ("meltohz(-1, True)", "meltohz_htk(-1)")
}
BETTER_TEXTS |= {
    f"tempo().set_delay_{unit}({time})": (
        "AUBIO ERROR: tempo: delay should be finite and fit in 32 bits as samples,"
        f" got {time} {unit}"
    )
    for unit in ("s", "ms")
    for time in ("inf", "nan")
}
BETTER_TEXTS |= {
    f"tempo().set_phase_advance_{unit}({time})": (
        f"AUBIO ERROR: tempo: phase advance {time} {unit} is not between 0 and"
        f" {most} {unit}"
    )
    for unit, most in (("s", "0.2"), ("ms", "200"))
    for time in TIMES
}
# and which values it takes
BETTER_TEXTS["pcen().set_smoothing(-1)"] = (
    "AUBIO ERROR: pcen: smoothing should be > 0 and <= 1, got -1"
)
BETTER_TEXTS |= {
    f"pcen().set_{name}({value})": (
        f"AUBIO ERROR: pcen: {name} should be {least} 0 and finite, got {value}"
    )
    for name, least in {
        "time_constant": ">",
        "gain": ">=",
        "bias": ">=",
        "power": ">=",
        "eps": ">",
    }.items()
    for value in TIMES
}
for value in TIMES:
    BETTER_TEXTS |= {
        f"chroma().set_range({given})": (
            "AUBIO ERROR: chroma: range should be 0 < fmin < fmax <= 22050 Hz,"
            f" got {got}"
        )
        for given, got in (
            (f"{value}, 1000.0", f"{value} and 1000"),
            (f"100.0, {value}", f"100 and {value}"),
        )
    }
BETTER_TEXTS |= {
    f"{call})": f"AUBIO ERROR: filterbank: {said}, got {value}"
    for value in TIMES
    for call, said in (
        (f"filterbank().set_triangle_bands(ramp(42), {value}", RATE),
        (f"filterbank().set_mel_coeffs_slaney({value}", RATE),
        (f"filterbank().set_mel_coeffs({value}, 100.0, 1000.0", RATE),
        (f"filterbank().set_mel_coeffs_htk({value}, 100.0, 1000.0", RATE),
        (f"filterbank().set_norm({value}", "norm should be 0 or 1"),
    )
}
BETTER_TEXTS |= {
    f"{setter}{scale}({first}{given})": (
        f"AUBIO ERROR: filterbank: {name} should be >= 0 and finite, got {value}"
    )
    for value in TIMES
    for setter, first in (
        ("filterbank().set_mel_coeffs", "44100, "),
        ("mfcc().set_mel_coeffs", ""),
    )
    for scale in ("", "_htk")
    for name, given in (("fmin", f"{value}, 1000.0"), ("fmax", f"100.0, {value}"))
}
CHANGED["mfcc(samplerate=1)"] = (
    "returns mfcc; 1 x UserWarning: AUBIO WARNING: filterbank: 42 of the 42 band edges"
    " are above samplerate / 2, 0.5 Hz: the highest is at 6853.84 Hz",
    "one warning for all of them",
)
CHANGED |= {
    "digital_filter(3).set_biquad({}, {}, {}, {}, {})".format(*given): (
        "ValueError: AUBIO ERROR: biquad: the coefficients should be finite,"
        " got b0 {}, b1 {}, b2 {}, a1 {}, a2 {}".format(*given),
        "it spoiled every later result",
    )
    for value in ("inf", "nan")
    for i in range(5)
    for given in [[value if j == i else "0.5" for j in range(5)]]
}
Value: TypeAlias = float | bool | str | None


class ClassSnapshot(TypedDict):
    attributes: dict[str, Value]
    constants: dict[str, Value]
    methods: dict[str, Value]
    other_methods: list[str]


class Snapshot(TypedDict):
    functions: list[str]
    ufuncs: list[str]
    others: list[str]
    classes: dict[str, ClassSnapshot]
    # what happens, and in which calls
    calls: dict[str, list[str]]


# ------------------------------------------------------------- what aubio has

PUBLIC = {name: x for name, x in vars(_aubio).items() if not name.startswith("_")}
# can't be made without a file that isn't here: test_livebeat.py has its calls
NEEDS_A_MODEL = "livebeat"
CLASSES = {
    name: x
    for name, x in sorted(PUBLIC.items())
    if isinstance(x, type) and name != NEEDS_A_MODEL
}
UFUNCS = sorted(name for name, x in PUBLIC.items() if isinstance(x, np.ufunc))
FUNCTIONS = sorted(
    name
    for name, x in PUBLIC.items()
    if callable(x) and name not in (*CLASSES, *UFUNCS, NEEDS_A_MODEL)
)


def members(name: str) -> dict[str, object]:
    found = vars(CLASSES[name]).items()
    return {member: x for member, x in sorted(found) if not member.startswith("_")}


def constants(name: str) -> dict[str, Value]:
    return {member: x for member, x in members(name).items() if isinstance(x, int)}


def methods(name: str) -> list[str]:
    return [member for member, x in members(name).items() if callable(x)]


def attributes(name: str) -> list[str]:
    known = {*constants(name), *methods(name)}
    return [member for member in members(name) if member not in known]


class Parameter(NamedTuple):
    name: str
    kind: str


def signature(function: ast.FunctionDef) -> list[Parameter]:
    every = [*function.args.posonlyargs, *function.args.args]
    return [
        Parameter(a.arg, ast.unparse(a.annotation))
        for a in every
        if a.annotation is not None  # self and cls have none
    ]


@functools.cache
def overloads() -> dict[str, list[list[Parameter]]]:
    """Of "onset" (the constructor), "onset()" (a call), "onset().get_last" and
    "window", as the stub beside the module gives them."""
    stub = Path(aubio.__file__).with_name("_aubio.pyi").read_text(encoding="utf-8")
    found: dict[str, list[list[Parameter]]] = {}
    for node in ast.parse(stub).body:
        if isinstance(node, ast.FunctionDef):
            found.setdefault(node.name, []).append(signature(node))
        elif isinstance(node, ast.ClassDef):
            for method in node.body:
                # the attributes are properties in the stub
                if not isinstance(method, ast.FunctionDef) or method.decorator_list:
                    continue
                form = {
                    "__init__": node.name,
                    "__call__": f"{node.name}()",
                }.get(method.name, f"{node.name}().{method.name}")
                found[form] = [signature(method)]
    return found


def signatures() -> dict[str, list[Parameter]]:
    """The first of overloads(): for the functions that take a number or an array, the
    one with a number."""
    return {form: every[0] for form, every in overloads().items()}


# ------------------------------------------------------------------ the calls

FLOAT = aubio.float_type
OTHER_FLOAT = "float32" if FLOAT == "float64" else "float64"


def zeros(shape: int | tuple[int, ...], dtype: str = FLOAT) -> np.ndarray:
    return np.zeros(shape, dtype)


def ramp(length: int) -> np.ndarray:
    return np.arange(length, dtype=FLOAT)


def readonly(array: np.ndarray) -> np.ndarray:
    array.flags.writeable = False
    return array


NAMES: dict[str, object] = {
    **PUBLIC,
    "float32": np.float32,
    "inf": math.inf,
    "int64": np.int64,
    "nan": math.nan,
    "other_float": OTHER_FLOAT,
    "ramp": ramp,
    "readonly": readonly,
    "zeros": zeros,
}

# arguments that fit: by the call and the argument, by the argument, by the type
FITTING = {
    "dct() input": "zeros(1024)",
    "dct().rdo input": "zeros(1024)",
    "drums().kick_probability features": "zeros(183)",
    "fft() input": "zeros(1024)",
    "pvoc().set_window window_type": "'hanning'",
    "sections().do_features features": "zeros(144)",
    "window window_type": "'hanning'",
    "activations": "zeros(12)",
    "energies": "zeros(40)",
    "fftsize": "1024.0",
    "fmax": "1000.0",
    "fmin": "100.0",
    "freqs": "ramp(42)",
    "samplerate": "44100",
    "_FMat": "zeros((40, 513))",
    "_FVec": "zeros(512)",
    "bool": "True",
    "cvec": "cvec()",
    "float": "0.5",
    "int": "2",
    "str": "'default'",
    "tempo": "tempo()",
}

# arguments that don't, by the type
ODD = {
    "_FMat": [
        "[1.0]",
        "None",
        "zeros((40, 513), other_float)",
        "zeros((40, 513), 'int32')",
        "zeros(())",
        "zeros(513)",
        "zeros((0, 513))",
        "zeros((40, 0))",
        "zeros((3, 3))",
    ],
    "bool": ["None", "2"],
    "cvec": ["[1.0]", "None", "zeros(513)", "cvec(8)"],
    "float": ["'x'", "None", "nan", "inf", "-1"],
    "int": ["'x'", "None", "1.5", "2**31", "-1"],
    "str": ["1", "None", "b'default'", "'a\\0b'", "'nope'"],
    "tempo": ["None", "onset()"],
}

# methods that a default object refuses whatever the argument
OBJECTS = {
    "digital_filter().set_biquad": "digital_filter(3).set_biquad",
    "digital_filter().set_c_weighting": "digital_filter(5).set_c_weighting",
}


def fitting(called: str, parameter: Parameter) -> str:
    keys = (f"{called} {parameter.name}", parameter.name, parameter.kind)
    return next(FITTING[key] for key in keys if key in FITTING)


def odd_vectors(length: int) -> list[str]:
    return [
        "[1.0]",
        "None",
        f"zeros({length}, other_float)",
        f"zeros({length}, 'int32')",
        "zeros(())",
        f"zeros((1, {length}))",
        "zeros(0)",
        "zeros(3)",
        f"readonly(zeros({length}))",
        f"zeros({2 * length})[::2]",
    ]


def odd(fits: str, parameter: Parameter) -> list[str]:
    if parameter.kind == "_FVec":
        return odd_vectors(int(fits.partition("(")[2].rstrip(")")))
    return ODD[parameter.kind]


def twice_wrong(fits: list[str], parameters: list[Parameter]) -> list[str]:
    """The last argument has a wrong type, which is noticed before the wrong
    value of the first one is."""
    first, last = parameters[0], parameters[-1]
    value = "[1.0]" if first.kind in ("_FVec", "cvec") else ODD[first.kind][-1]
    wrong_type = "'x'" if last.kind in ("float", "int") else "None"
    return [value, *fits[1:-1], wrong_type]


def constructor_cases(name: str, parameters: list[Parameter]) -> Iterator[str]:
    for parameter in parameters:
        for value in odd("", parameter):
            yield f"{name}({parameter.name}={value})"
        if parameter.kind == "int":
            yield f"{name}({parameter.name}=1)"
    if len(parameters) > 1:
        fits = [fitting(name, parameter) for parameter in parameters]
        yield f"{name}({', '.join(twice_wrong(fits, parameters))})"
        negative = [p.name for p in parameters if p.kind == "int"]
        yield f"{name}({', '.join(f'{name}=-1' for name in negative)})"
    yield f"{name}(nope=1)"


def call_cases(name: str, parameters: list[Parameter]) -> Iterator[str]:
    called = OBJECTS.get(name, name)
    fits = [fitting(name, parameter) for parameter in parameters]
    if not fits:
        return
    yield f"{called}()"
    for i, parameter in enumerate(parameters):
        for value in odd(fits[i], parameter):
            yield f"{called}({', '.join([*fits[:i], value, *fits[i + 1 :]])})"
    if len(parameters) > 1:
        yield f"{called}({', '.join(twice_wrong(fits, parameters))})"
    if name.endswith("()"):
        yield f"{called}({', '.join([*fits, 'nope=1'])})"
    else:
        pairs = zip(parameters, fits, strict=True)
        yield f"{called}({', '.join(f'{p.name}={value}' for p, value in pairs)})"


def attribute_cases(name: str) -> Iterator[str]:
    for attribute in attributes(name):
        values = ["1"]
        if attribute in ("norm", "phas"):
            values = odd_vectors(513)
        for value in values:
            yield f"setattr({name}(), '{attribute}', {value})"
        yield f"delattr({name}(), '{attribute}')"
    yield f"setattr({name}(), 'nope', 1)"
    yield f"setattr({name}, '_nope', 1)"
    yield f"{name}().__init__(1, nope=2)"


@functools.cache
def cases() -> list[str]:
    found = [
        "fft(win_s=True)",
        "fft(win_s=int64(2048))",
        "fft(1024, 1024)",
        "fft(1024, win_s=1024)",
        "onset().set_threshold(1)",
        "onset().set_threshold(float32(0.5))",
        "window('hanning')",
    ]
    for name, parameters in signatures().items():
        if name.startswith(NEEDS_A_MODEL):
            continue
        if name in CLASSES:
            found += constructor_cases(name, parameters)
            found += attribute_cases(name)
        else:
            found += call_cases(name, parameters)
    return found


def refusals(parameter: Parameter, fits: str) -> dict[str, str]:
    """What a class says to the odd arguments that Python lets through."""
    if parameter.kind == "int":
        return {"-1": "must not be negative, got -1"}
    if parameter.kind == "str":
        return {"'a\\0b'": "must not contain a null character"}
    if parameter.kind == "cvec":
        return {
            "[1.0]": "must be an aubio.cvec, not list",
            "None": "must be an aubio.cvec, not None",
            "zeros(513)": "must be an aubio.cvec, not numpy.ndarray",
            "cvec(8)": "must have length 513, not 5",
        }
    if parameter.kind == "_FVec":
        length = fits.partition("(")[2].rstrip(")")
        array = "must be a numpy array of {float_type}, not"
        return {
            "[1.0]": f"{array} list",
            "None": f"{array} None",
            f"zeros({length}, other_float)": f"{array} of {{other_float}}",
            f"zeros({length}, 'int32')": f"{array} of int32",
            "zeros(())": "must have one dimension, not 0",
            f"zeros((1, {length}))": "must have one dimension, not 2",
            "zeros(0)": "must not be empty",
            "zeros(3)": f"must have length {length}, not 3",
        }
    if parameter.kind == "_FMat":
        array = "must be a numpy array of {float_type}, not"
        return {
            "[1.0]": f"{array} list",
            "None": f"{array} None",
            "zeros((40, 513), other_float)": f"{array} of {{other_float}}",
            "zeros((40, 513), 'int32')": f"{array} of int32",
            "zeros(())": "must have two dimensions, not 0",
            "zeros(513)": "must have two dimensions, not 1",
            "zeros((0, 513))": "must not be empty",
            "zeros((40, 0))": "must not be empty",
            "zeros((3, 3))": "must have shape (40, 513), not (3, 3)",
        }
    return {}


class Place(NamedTuple):
    """An argument of a call: before + its value + after is the call, and `told` is what
    an error calls it."""

    parameter: Parameter
    fits: str
    told: str
    before: str
    after: str


def places(name: str) -> Iterator[Place]:
    """Every argument of a function, or of a class and its methods, with others that
    fit."""
    for form, parameters in signatures().items():
        if form.partition("()")[0] != name:
            continue
        fits = [fitting(form, parameter) for parameter in parameters]
        for i, parameter in enumerate(parameters):
            before, after = ", ".join([*fits[:i], ""]), ", ".join(["", *fits[i + 1 :]])
            told = f"{form.replace('()', '')}() argument '{parameter.name}'"
            if form in CLASSES:
                before, after = f"{parameter.name}=", ""
            elif form == f"{name}()":
                told = f"{parameter.name if i else 'input'} of {name}"
            called = OBJECTS.get(form, form)
            yield Place(parameter, fits[i], told, f"{called}({before}", f"{after})")


# -1 is a number like any other for the first, and has its own text in the second
NOT_COUNTS = (
    "tempo.set_delay() argument 'delay'",
    "sections.get_probability() argument 'section'",
)
# arrays that can have another length than the one that fits, as those of the functions
ANY_LENGTH = (
    "input of digital_filter",
    "filterbank.set_triangle_bands() argument 'freqs'",
)
# functions that write into their argument
IN_PLACE = ("ishift", "min_removal", "shift")
# newer than the texts in snapshot.json that are told apart here: it has theirs as they are
NEW = ("mel_frequencies",)


def better_texts() -> Iterator[tuple[str, str]]:
    """The cases of refusals() for every argument of the classes and functions."""
    for name in [*CLASSES, *sorted(set(FUNCTIONS) - set(NEW))]:
        for place in places(name):
            if place.told in NOT_COUNTS:
                continue
            any_length = place.told in ANY_LENGTH or name in FUNCTIONS
            for value, said in refusals(place.parameter, place.fits).items():
                if value == "zeros(3)" and any_length:
                    continue
                yield f"{place.before}{value}{place.after}", f"{place.told} {said}"
    for name in IN_PLACE:
        yield (
            f"{name}(readonly(zeros(512)))",
            f"{name}() argument 'vec' is read-only, but aubio writes its result into it",
        )
        yield (
            f"{name}(zeros(1024)[::2])",
            f"{name}() argument 'vec' must be C-contiguous, aligned and in native byte"
            " order, as aubio writes its result into it",
        )
    for name in CLASSES:
        # with all of them negative, the first one is told
        sizes = [p.name for p in signatures()[name] if p.kind == "int"]
        given = ", ".join(f"{size}=-1" for size in sizes)
        said = f"{name}() argument '{sizes[0]}' must not be negative, got -1"
        yield f"{name}({given})", said


BETTER_TEXTS |= dict(better_texts())
BETTER_TEXTS |= {
    f"setattr(cvec(), '{part}', {value})": f"cvec.{part} {said}"
    for part in ("norm", "phas")
    for value, said in refusals(Parameter(part, "_FVec"), "zeros(513)").items()
}
# with both of them wrong, the first one is told
BETTER_TEXTS |= {
    f"{method}([1.0], None)": f"{told}() argument 'spectrum' must be an aubio.cvec, not list"
    for method, told in (
        ("drums().do_kick", "drums.do_kick"),
        ("notefinder().do_activations", "notefinder.do_activations"),
    )
}
CHANGED |= {
    case: (f"ValueError: {said}", "says what is wrong with which argument")
    for case, said in BETTER_TEXTS.items()
}
CHANGED |= {
    f"{name}()({', '.join(fitting(f'{name}()', p) for p in parameters)}, nope=1)": (
        "TypeError",
        "unknown keywords are refused",
    )
    for name in CLASSES
    if (parameters := signatures().get(f"{name}()"))
}
CHANGED |= {
    f"{name}().__init__(1, nope=2)": (
        f"RuntimeError: an aubio.{name} can't be set up again: make a new one",
        "it would have no effect",
    )
    for name in CLASSES
}
CHANGED |= {
    f"setattr({name}, '_nope', 1)": ("returns None", "a class of the stable ABI")
    for name in CLASSES
}


# These types of error are Python's, and so are most of their texts.
PYTHONS = (AttributeError, OverflowError, TypeError)
# and this text is Python's, although the type is one that aubio uses
PYTHONS_VALUE_ERROR = "embedded null character"


def text(message: object) -> str:
    # Windows writes "-nan(ind)" and Linux "-nan" for some
    plain = re.sub(r"-?nan(\(\w+\))?", "nan", str(message))
    return plain.replace(FLOAT, "{float_type}").replace(OTHER_FLOAT, "{other_float}")


def outcome(case: str) -> str:
    """What a call gives: the type of its result, or an error, with its text if
    aubio wrote it. Then the warnings on the way."""
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter("always")
        try:
            result = eval(case, dict(NAMES))
            end = f"returns {'None' if result is None else type(result).__name__}"
        except Exception as error:
            end, message = type(error).__name__, str(error)
            if not (isinstance(error, PYTHONS) or message == PYTHONS_VALUE_ERROR):
                end += f": {text(message)}"
    told = Counter(f"{w.category.__name__}: {text(w.message)}" for w in caught)
    return "; ".join([end, *(f"{count} x {what}" for what, count in told.items())])


# --------------------------------------------------------------- the snapshot


def described(value: object) -> Value:
    if isinstance(value, np.ndarray):
        if (value == value.flat[0]).all():
            return f"{value.shape} of {value.flat[0]}, {text(value.dtype)}"
        return str(value.tolist())
    if isinstance(value, float):
        return float(f"{value:.6g}")
    assert value is None or isinstance(value, int | str)
    return value


def takes_nothing(name: str, method: str) -> bool:
    return not signatures()[f"{name}().{method}"]


def class_snapshot(name: str) -> ClassSnapshot:
    return {
        "attributes": {
            attribute: described(getattr(CLASSES[name](), attribute))
            for attribute in attributes(name)
        },
        "constants": constants(name),
        # of those without arguments, with what a new object returns
        "methods": {
            method: described(getattr(CLASSES[name](), method)())
            for method in methods(name)
            if takes_nothing(name, method)
        },
        "other_methods": [m for m in methods(name) if not takes_nothing(name, m)],
    }


def dumped(value: object, before: int = 0, indent: str = "") -> str:
    """JSON that people can read, with as much in each line as fits after the
    text before it."""
    if isinstance(value, dict):
        items = [f"{dumped(key)}: " for key in value]
        deeper = len(indent) + 2
        items = [
            key + dumped(entry, deeper + len(key), indent + "  ")
            for key, entry in zip(items, value.values(), strict=True)
        ]
        opening, closing = "{", "}"
    elif isinstance(value, list):
        items = [dumped(item) for item in value]
        opening, closing = "[", "]"
    else:
        return json.dumps(value, ensure_ascii=False)
    short = opening + ", ".join(items) + closing
    if len(items) < 2 or "\n" not in short and before + len(short) <= 88:
        return short
    lines = [items[0]]
    for item in items[1:]:
        fits = len(f"{indent}  {lines[-1]}, {item},") <= 88
        if isinstance(value, list) and fits:
            lines[-1] += f", {item}"
        else:
            lines.append(item)
    body = f",\n{indent}  ".join(lines)
    return f"{opening}\n{indent}  {body}\n{indent}{closing}"


def update() -> None:
    before = outcomes() if CHANGED else {}
    calls: dict[str, list[str]] = {}
    for case in cases():
        told = before[case] if case in CHANGED else outcome(case)
        calls.setdefault(told, []).append(case)
    found: Snapshot = {
        "functions": FUNCTIONS,
        "ufuncs": UFUNCS,
        "others": sorted(set(PUBLIC) - {*CLASSES, *FUNCTIONS, *UFUNCS}),
        "classes": {name: class_snapshot(name) for name in CLASSES},
        "calls": dict(sorted(calls.items())),
    }
    SNAPSHOT.write_text(dumped(found) + "\n", encoding="utf-8", newline="\n")


@functools.cache
def snapshot() -> Snapshot:
    if not SNAPSHOT.exists():
        pytest.fail("snapshot.json is missing: run --update")
    found: Snapshot = json.loads(SNAPSHOT.read_text(encoding="utf-8"))
    return found


@functools.cache
def outcomes() -> dict[str, str]:
    """What happens in each call, as snapshot.json says."""
    calls = snapshot()["calls"].items()
    return {case: told for told, every in calls for case in every}


# ------------------------------------------------------------------ the tests

each_class = pytest.mark.parametrize("name", CLASSES)


def alike(now: Value, recorded: Value) -> bool:
    if isinstance(now, float) and isinstance(recorded, float):
        return math.isclose(now, recorded, rel_tol=1e-5)
    return type(now) is type(recorded) and now == recorded


def assert_alike(now: dict[str, Value], recorded: dict[str, Value]) -> None:
    assert list(now) == list(recorded)
    different = {
        name: (value, recorded[name])
        for name, value in now.items()
        if not alike(value, recorded[name])
    }
    assert not different, "now, and in snapshot.json"


def test_public_names() -> None:
    recorded = snapshot()
    assert list(CLASSES) == list(recorded["classes"])
    assert FUNCTIONS == recorded["functions"]
    assert UFUNCS == recorded["ufuncs"]
    others = set(PUBLIC) - {*CLASSES, *FUNCTIONS, *UFUNCS}
    assert sorted(others) == recorded["others"]
    # what the texts and values are compared by, so not among them
    assert aubio.float_type in ("float32", "float64")


@each_class
def test_methods(name: str) -> None:
    assert repr(CLASSES[name]) == f"<class 'aubio.{name}'>"
    now, recorded = class_snapshot(name), snapshot()["classes"][name]
    assert_alike(now["methods"], recorded["methods"])
    assert now["other_methods"] == recorded["other_methods"]


@each_class
def test_default_attributes(name: str) -> None:
    now, recorded = class_snapshot(name), snapshot()["classes"][name]
    assert_alike(now["attributes"], recorded["attributes"])


@each_class
def test_constants(name: str) -> None:
    assert_alike(constants(name), snapshot()["classes"][name]["constants"])


def test_every_call_is_recorded() -> None:
    """A new argument or method needs an --update, and a removed one too."""
    recorded = sorted(case for every in snapshot()["calls"].values() for case in every)
    assert recorded == sorted(cases())
    assert set(CHANGED) <= set(recorded)


@pytest.mark.parametrize("case", cases())
def test_refusals(case: str) -> None:
    if case in CHANGED:
        now, _ = CHANGED[case]
        assert outcome(case) == now != outcomes()[case]
    else:
        assert outcome(case) == outcomes()[case]


@pytest.mark.parametrize("name", [*CLASSES, *FUNCTIONS])
def test_errors_name_what_the_caller_wrote(name: str) -> None:
    for case in cases():
        if not re.match(rf"(setattr\(|delattr\()?{name}\b", case):
            continue
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")
            try:
                eval(case, dict(NAMES))
            except Exception as error:
                told = str(error)
                assert not INSIDE.search(told), case
                # Cython's own for a method with several arguments, set_range() takes
                # exactly 2 positional arguments (0 given), leaves the class out
                method = re.search(r"\)\.(\w+)\(", case)
                known = ("AUBIO ERROR: ", f"{method[1]}() " if method else "() ")
                assert name in told or told.startswith(known), case


# snapshot.json has only the type of these errors
WRONG_TYPES = {
    "int": ("'x'", "None", "1.5", "2**31"),
    "float": ("'x'", "None", "10**400"),
    "str": ("1", "None", "b'default'"),
    "tempo": ("onset()", "None", "zeros(512)"),
}


@pytest.mark.parametrize("name", [*CLASSES, *FUNCTIONS])
def test_type_errors_name_the_argument(name: str) -> None:
    for place in places(name):
        for value in WRONG_TYPES.get(place.parameter.kind, ()):
            case = f"{place.before}{value}{place.after}"
            with pytest.raises((TypeError, OverflowError)) as raised:
                eval(case, dict(NAMES))
            assert str(raised.value).startswith(f"{place.told} "), case


def test_classes_and_functions_have_docstrings() -> None:
    names = [*CLASSES, *FUNCTIONS, *UFUNCS]
    assert [name for name in names if not getattr(_aubio, name).__doc__] == []


@each_class
def test_methods_and_attributes_have_docstrings(name: str) -> None:
    every = [*methods(name), *attributes(name)]
    assert [m for m in every if not getattr(CLASSES[name], m).__doc__] == []


@each_class
def test_size_of_zero_means_the_default(name: str) -> None:
    default = CLASSES[name]()
    for parameter in signatures()[name]:
        if parameter.kind == "int":
            made = CLASSES[name](**{parameter.name: 0})
            for attribute in set(attributes(name)) - {"norm", "phas"}:
                assert getattr(made, attribute) == getattr(default, attribute)


# twice the samplerate makes the window of sections shorter than it should be
@pytest.mark.filterwarnings("ignore:AUBIO WARNING. sections")
# not cvec, whose length is that of its arrays
@pytest.mark.parametrize("name", sorted(set(CLASSES) - {"cvec"}))
def test_constructor_takes_its_arguments_in_order(name: str) -> None:
    default = CLASSES[name]()
    names = [parameter.name for parameter in signatures()[name]]
    method = "yin" if name == "pitch" else "energy"
    values = [method if n == "method" else 2 * getattr(default, n) for n in names]
    for count in range(len(names) + 1):  # so many by position, the others by name
        named = dict(zip(names[count:], values[count:], strict=True))
        made = CLASSES[name](*values[:count], **named)
        assert [getattr(made, n) for n in names] == values
    for given, value in zip(names, values, strict=True):  # the others by default
        made = CLASSES[name](**{given: value})
        for n in names:
            assert getattr(made, n) == (value if n == given else getattr(default, n))


@each_class
def test_object_is_complete_without_init(name: str) -> None:
    """made with __new__ only"""
    made = eval(f"{name}.__new__({name})", dict(NAMES))
    for attribute in attributes(name):
        found = described(getattr(made, attribute))
        assert found == described(getattr(CLASSES[name](), attribute))
    for form in signatures():
        if form.startswith(f"{name}()"):
            fits = ", ".join(fitting(form, p) for p in signatures()[form])
            bare = form.replace(f"{name}()", f"{name}.__new__({name})", 1)
            assert outcome(f"{bare}({fits})") == outcome(f"{form}({fits})")
            assert not outcome(f"{bare}({fits})").startswith("RuntimeError")


@each_class
def test_object_is_set_up_once(name: str) -> None:
    bare = eval(f"{name}.__new__({name})", dict(NAMES))
    bare.__init__()
    for made in (CLASSES[name](), bare):
        with pytest.raises(RuntimeError, match="can't be set up again: make a new one"):
            made.__init__()


# settings that change others too
TOGETHER = {
    ("onset", "low_latency"): {"threshold", "delay"},
    ("tempo", "delay"): {"last_tatum"},
    ("tempo", "phase_advance"): {"last", "last_tatum"},
    ("pcen", "time_constant"): {"smoothing"},
    ("pcen", "smoothing"): {"time_constant"},
}


def settings(made: object, name: str) -> dict[str, Value]:
    return {
        method.removeprefix("get_"): described(getattr(made, method)())
        for method in methods(name)
        if method.startswith("get_") and takes_nothing(name, method)
    }


@each_class
def test_a_setter_changes_its_own_setting(name: str) -> None:
    """Many functions of the C library have the same types: the compiler can't tell when
    a method calls the wrong one."""
    default = settings(CLASSES[name](), name)
    for setting, value in default.items():
        parameters = signatures().get(f"{name}().set_{setting}", [])
        if [p.kind for p in parameters] not in (["int"], ["float"]):
            continue
        assert isinstance(value, float | int)
        number = int if parameters[0].kind == "int" else float
        changed = {setting}
        for given in (value / 2, value * 1.05, value - 1, value + 1, 0.05):
            made = CLASSES[name]()
            try:
                getattr(made, f"set_{setting}")(number(given))
            except ValueError:
                continue
            now = settings(made, name)
            if now[setting] != value:
                changed = {other for other in now if now[other] != default[other]}
                break
        else:
            pytest.fail(f"no other value for {setting}")
        # the same one in samples, s and ms
        plain = {re.sub("_m?s$", "", other) for other in changed}
        setting = re.sub("_m?s$", "", setting)
        assert plain == {setting} | TOGETHER.get((name, setting), set())


@each_class
def test_no_pickle_copy_subclass_weakref(name: str) -> None:
    cls = CLASSES[name]
    assert pickle.loads(pickle.dumps(cls)) is cls
    for refused in (pickle.dumps, copy.copy, copy.deepcopy, weakref.ref):
        with pytest.raises(TypeError):
            refused(cls())
    with pytest.raises(TypeError):
        type("Subclass", (cls,), {})


def test_filter_makes_a_new_output_for_a_new_length() -> None:
    digital_filter = aubio.digital_filter()
    first = digital_filter(zeros(8))
    assert digital_filter(zeros(8)) is first
    assert digital_filter(zeros(9)) is not first
    assert first.shape == (8,)


if __name__ == "__main__":
    if sys.argv[1:] != ["--update"]:
        raise SystemExit("usage: python python/tests/test_snapshot.py --update")
    update()
