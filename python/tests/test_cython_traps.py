"""What Cython, or a class written in it, easily does wrong without anybody
noticing: numbers that are cut, arguments that run Python code, objects that are
never freed, and messages of aubio that end up in another call."""

import subprocess
import sys
import threading
import warnings
from collections.abc import Callable
from concurrent.futures import ThreadPoolExecutor
from typing import Literal

import numpy as np
import pytest

import aubio

# with any arguments, for those that the type stub refuses
new_onset: Callable[..., aubio.onset] = aubio.onset


def test_float_is_no_size() -> None:
    with pytest.raises(TypeError, match="must be an integer, not float"):
        new_onset(buf_size=1024.0)


@pytest.mark.parametrize(
    ("method", "error"),
    [(None, TypeError), (b"hfc", TypeError), ("hf\0c", ValueError)],
)
def test_method_must_be_plain_text(method: object, error: type[Exception]) -> None:
    with pytest.raises(error):
        new_onset(method)


def test_unknown_keyword_of_a_call() -> None:
    call: Callable[..., object] = aubio.onset()
    with pytest.raises(TypeError):
        call(aubio.fvec(512), nope=1)


def test_float_keeps_its_precision() -> None:
    """In a double precision build, which is the only one that can lose some."""
    onset = aubio.onset()
    onset.set_threshold(0.1)
    assert onset.get_threshold() == float(np.dtype(aubio.float_type).type(0.1))


class Meddler:
    """A number that does something when it is converted."""

    def __init__(self, value: float, do: Callable[[], object]) -> None:
        self.value = value
        self.do = do

    def __float__(self) -> float:
        self.do()
        return self.value


def test_argument_may_use_the_object() -> None:
    """and what aubio says then doesn't end up in the outer call, or the reverse"""
    onset = aubio.onset()
    set_threshold: Callable[..., None] = onset.set_threshold

    def refused() -> None:
        with pytest.raises(ValueError, match="silence threshold .* got nan"):
            onset.set_silence(float("nan"))

    with pytest.raises(ValueError, match="peak-picking threshold .* got inf"):
        set_threshold(Meddler(float("inf"), refused))
    set_threshold(Meddler(0.5, refused))
    assert onset.get_threshold() == 0.5


@pytest.mark.skipif(sys.platform != "linux", reason="needs memory that isn't used")
def test_huge_array_is_not_cut_to_32_bits() -> None:
    try:
        huge = np.zeros(2**32 + 512, aubio.float_type)
    except (MemoryError, ValueError):
        pytest.skip("not enough address space")
    with pytest.raises(ValueError, match="must have length 512, not 4294967808"):
        aubio.onset()(huge)
    any_length = "must have length 4294967295 or less, not 4294967808"
    with pytest.raises(ValueError, match=f"^input of digital_filter {any_length}$"):
        aubio.digital_filter()(huge)
    with pytest.raises(ValueError, match=f"argument 'freqs' {any_length}$"):
        aubio.filterbank().set_triangle_bands(huge, 44100)
    for function in (aubio.level_lin, aubio.min_removal):
        name = f"{function.__name__}\\(\\)"
        with pytest.raises(ValueError, match=f"^{name} argument '.*' {any_length}$"):
            function(huge)


def test_copy_of_an_array_runs_no_python_code() -> None:
    """aubio copies strided input. numpy can call this method for a copy, in
    the middle of the call."""
    seen: list[object] = []

    def finalize(self: object, obj: object) -> None:
        seen.append(obj)

    subclass = type("Subclass", (np.ndarray,), {"__array_finalize__": finalize})
    strided = aubio.fvec(1024).view(subclass)[::2]
    seen.clear()
    aubio.onset()(strided)
    assert seen == []


# Everything in a process of its own, so that no other test changes the memory
# in use.
GROWTH = """
import aubio

def resident_kb():
    with open("/proc/self/status") as status:
        for line in status:
            if line.startswith("VmRSS:"):
                return int(line.split()[1])

{setup}
for _ in range(50):
    {call}
grown = []
for _ in range(3):
    before = resident_kb()
    for _ in range({times}):
        {call}
    grown.append(resident_kb() - before)
print(min(grown))
"""


def grown_kb(setup: str, call: str, times: int) -> int:
    """By how much these calls make the process grow, after 50 others: the least of three
    rounds. A leak grows in each. The system can add megabytes once, whatever is called:
    a free-threaded Python has 12 to 16 MB of holes that huge pages would fill."""
    script = GROWTH.format(setup=setup, call=call, times=times)
    run = subprocess.run(
        [sys.executable, "-c", script], capture_output=True, text=True, timeout=120
    )
    assert run.returncode == 0, run.stderr[-2000:]
    return int(run.stdout)


@pytest.mark.skipif(sys.platform != "linux", reason="reads /proc")
@pytest.mark.parametrize(
    "made",
    [
        "chroma(4096)",
        "dct(4096)",
        "digital_filter(512)",
        "drums(4096, 512, 44100)",
        "fft(4096)",
        # the pointers to its rows are 8 MB, and the values of a call 4
        "filterbank(2048, 16)",
        "mfcc(16, 2048, 2048)",
        "notefinder(4096, 44100)",
        "notes('default', 1024, 512, 44100)",
        "onset('default', 4096, 512, 44100)",
        "pcen(4096)",
        "pitch('yinfft', 4096, 512, 44100)",
        "pvoc(4096, 2048)",
        "sections(2048, 512, 44100)",
        "specdesc('complex', 4096)",
        "tempo('default', 4096, 512, 44100)",
        "tss(4096)",
    ],
)
def test_objects_are_freed(made: str) -> None:
    """and their arrays: the smallest are 4 MB for the 500"""
    assert grown_kb("", f"aubio.{made}", times=500) < 2 * 1024


# aubio logs the reason
REFUSED = """
def refused():
    try:
        o.set_default_parameters("nope")
    except ValueError:
        pass

o = aubio.onset()
"""


@pytest.mark.skipif(sys.platform != "linux", reason="reads /proc")
def test_warning_with_the_reason_is_freed() -> None:
    assert grown_kb(REFUSED, "refused()", times=20_000) < 4 * 1024


# set_mel_coeffs_slaney() takes 42 frequencies up to 6854 Hz. An mfcc with 20 filters and
# for 8000 Hz works too: aubio warns that 20 aren't enough, and of those above 4000 Hz.


def test_warning_may_use_the_object() -> None:
    """The warnings of a call that succeeds run Python code: it calls the same object,
    and gets a refusal of its own, which doesn't end up in the outer call."""
    mfcc = aubio.mfcc(samplerate=8000, n_filters=20)
    set_slaney: Callable[[], None] = mfcc.set_mel_coeffs_slaney
    seen: list[str] = []

    def show(message: Warning | str, *rest: object, **more: object) -> None:
        mfcc(aubio.cvec())
        with pytest.raises(ValueError, match="scale should be finite"):
            mfcc.set_scale(float("nan"))
        seen.append(str(message))

    with warnings.catch_warnings():
        warnings.simplefilter("always")
        warnings.showwarning = show
        set_slaney()
    assert len(seen) == 2
    assert "not enough filters" in seen[0] and "samplerate / 2" in seen[1]


# warnings that end their call with an exception, one of them no Exception
INTERRUPTED = """
import warnings

def interrupted():
    for call in (mfcc.set_mel_coeffs_slaney, lambda: aubio.mfcc(16, samplerate=8000)):
        try:
            call()
        except (UserWarning, ValueError, KeyboardInterrupt):
            pass
        else:
            raise SystemExit("no exception")

def interrupt(*args, **kwargs):
    raise KeyboardInterrupt

warnings.simplefilter("ignore")
mfcc = aubio.mfcc(16, 20, samplerate=8000)
"""


@pytest.mark.skipif(sys.platform != "linux", reason="reads /proc")
@pytest.mark.parametrize(
    "how",
    [
        "warnings.simplefilter('error')",
        "warnings.simplefilter('always'); warnings.showwarning = interrupt",
    ],
)
def test_warnings_are_freed_when_one_raises(how: str) -> None:
    assert grown_kb(INTERRUPTED + how, "interrupted()", times=2_000) < 4 * 1024


def test_message_of_a_refused_call_stays_there() -> None:
    onset = aubio.onset()
    with pytest.raises(ValueError):
        onset.set_threshold(float("nan"))
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        onset(aubio.fvec(512))
        aubio.fft(1024)(aubio.fvec(1024))


@pytest.mark.parametrize("action", ["always", "error"])
def test_logged_reason_becomes_the_error(
    action: Literal["always", "error"],
) -> None:
    """aubio logs why it refuses this, and the caller gets it once."""
    onset = aubio.onset()
    with warnings.catch_warnings(record=True) as caught:
        warnings.simplefilter(action)
        with pytest.raises(ValueError, match="'nope' is not an onset method"):
            onset.set_default_parameters("nope")
        onset(aubio.fvec(512))
        aubio.onset()
    assert caught == []


def test_each_thread_gets_its_own_messages() -> None:
    count = 8
    # with a timeout: a thread that fails before it would hang the others
    barrier = threading.Barrier(count, timeout=60)

    def work(number: int) -> None:
        onset = aubio.onset()
        barrier.wait()
        for _ in range(200):
            with pytest.raises(ValueError, match=f"got -{number} s$"):
                onset.set_minioi_s(-number)
            onset.set_minioi_s(number)

    with ThreadPoolExecutor(count) as pool:
        # list: it raises what a thread raised
        list(pool.map(work, range(1, count + 1)))
