"""What Cython, or a class written in it, easily does wrong without anybody
noticing: numbers that are cut, arguments that run Python code, objects that are
made twice, and messages of aubio that end up in another call."""

import subprocess
import sys
import threading
import warnings
from collections.abc import Callable
from typing import TextIO

import numpy as np
import pytest

import aubio

# with any arguments, for those that the type stub refuses
new_onset: Callable[..., aubio.onset] = aubio.onset


def test_float_is_no_size() -> None:
    with pytest.raises(TypeError, match="cannot be interpreted as an integer"):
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

    def __init__(self, value: int, do: Callable[[], object]) -> None:
        self.value = value
        self.do = do

    def __index__(self) -> int:
        self.do()
        return self.value

    def __float__(self) -> float:
        return float(self.__index__())


@pytest.mark.parametrize("name", ["minioi", "silence"])
def test_argument_may_make_the_object_again(name: str) -> None:
    onset = aubio.onset()
    getattr(onset, f"set_{name}")(Meddler(5, lambda: onset.__init__()))
    assert getattr(onset, f"get_{name}")() == 5


def test_array_may_make_the_object_again() -> None:
    onset = aubio.onset()

    def finalize(self: object, obj: object) -> None:
        onset.__init__()

    # numpy calls that when aubio makes a copy
    copied = type("Copied", (np.ndarray,), {"__array_finalize__": finalize})
    strided = aubio.fvec(1024).view(copied)[::2]
    first = onset(strided)
    assert onset(strided) is not first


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
before = resident_kb()
for _ in range({times}):
    {call}
print(resident_kb() - before)
"""


def grown_kb(setup: str, call: str, times: int) -> int:
    """By how much these calls make the process grow, after 50 others."""
    script = GROWTH.format(setup=setup, call=call, times=times)
    run = subprocess.run(
        [sys.executable, "-c", script], capture_output=True, text=True, timeout=120
    )
    assert run.returncode == 0, run.stderr[-2000:]
    return int(run.stdout)


@pytest.mark.skipif(sys.platform != "linux", reason="reads /proc")
def test_second_init_frees_the_first() -> None:
    setup = "o = aubio.onset('default', 4096, 512, 44100)"
    assert grown_kb(setup, "o.__init__()", times=500) < 8 * 1024


# a warning that ends its call with an exception, one of them no Exception
INTERRUPTED = """
import warnings

def refused():
    try:
        o.set_default_parameters("nope")
    except (ValueError, KeyboardInterrupt):
        pass

def interrupt(*args):
    raise KeyboardInterrupt

o = aubio.onset()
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
    assert grown_kb(INTERRUPTED + how, "refused()", times=20_000) < 4 * 1024


# with no memory left for what aubio allocates, which is far more than Python
# and numpy may still have in reserve
FAILING_INIT = """
import sys
from resource import RLIMIT_AS, getpagesize, getrlimit, setrlimit
import aubio

onset = aubio.onset("default", 2 ** 22, 512, 44100)
onset.set_threshold(0.5)
output = onset(aubio.fvec(512))
hard = getrlimit(RLIMIT_AS)[1]
with open("/proc/self/statm") as statm:
    used = int(statm.read().split()[0]) * getpagesize()
setrlimit(RLIMIT_AS, (used + 2 ** 20, hard))
try:
    aubio.onset("default", 2 ** 22, 512, 44100)
except (MemoryError, RuntimeError):
    pass
else:
    sys.exit("no limit")
try:
    onset.__init__()
except (MemoryError, RuntimeError):
    pass
else:
    sys.exit("made, as if the first object was freed before")
setrlimit(RLIMIT_AS, (hard, hard))
assert onset.get_threshold() == 0.5
assert onset(aubio.fvec(512)) is output
"""


@pytest.mark.skipif(sys.platform != "linux", reason="limits the memory")
def test_second_init_failing_keeps_the_object() -> None:
    run = subprocess.run(
        [sys.executable, "-c", FAILING_INIT], capture_output=True, text=True, timeout=120
    )
    if run.stderr == "no limit\n":
        pytest.skip("QEMU ignores the limit")
    assert run.returncode == 0, run.stderr[-2000:]


def test_message_of_a_refused_call_stays_there() -> None:
    onset = aubio.onset()
    with pytest.raises(ValueError):
        onset.set_threshold(float("nan"))
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        onset(aubio.fvec(512))
        aubio.fft(1024)(aubio.fvec(1024))


def test_warning_may_use_the_object() -> None:
    """The warning of a refused method runs Python code, which makes the object
    again, calls it, and gets a refusal of its own."""
    onset = aubio.onset()
    seen: list[str] = []

    def show(
        message: Warning | str,
        category: type[Warning],
        filename: str,
        lineno: int,
        file: TextIO | None = None,
        line: str | None = None,
    ) -> None:
        onset.__init__()
        onset(aubio.fvec(512))
        with pytest.raises(ValueError, match="silence threshold"):
            onset.set_silence(float("nan"))
        seen.append(str(message))

    with warnings.catch_warnings():
        warnings.simplefilter("always")
        warnings.showwarning = show
        with pytest.raises(ValueError, match="^error running aubio_onset_set_default"):
            onset.set_default_parameters("nope")
    assert len(seen) == 1 and "unknown spectral descriptor type nope" in seen[0]


def test_warning_as_error_is_the_reason() -> None:
    onset = aubio.onset()
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        with pytest.raises(ValueError, match="unknown spectral descriptor type nope"):
            onset.set_default_parameters("nope")
        onset(aubio.fvec(512))
    # and it isn't given again
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        aubio.onset()


def test_each_thread_gets_its_own_messages() -> None:
    wrong: list[str] = []

    def work(number: int) -> None:
        onset = aubio.onset()
        for _ in range(200):
            try:
                onset.set_minioi_s(-number)
            except ValueError as error:
                if f"got -{number}.0" not in str(error):
                    wrong.append(str(error))
            else:
                wrong.append("not refused")
            onset.set_minioi_s(number)

    threads = [threading.Thread(target=work, args=(i,)) for i in range(1, 9)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()
    assert wrong == []
