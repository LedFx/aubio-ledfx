"""Creating an object without the memory for it raises, and doesn't crash."""

import platform
import subprocess
import sys

import pytest

# Creates an object again and again, each time with a little more memory left,
# until there is enough: every one of its large allocations fails in turn. In
# a process of its own, that makes another one for each attempt and never has a
# limit itself.
#
# Python needs memory too: opening a file takes 128 KB from 3.14 on. So an
# attempt has all it needs before the limit is set, and ends with an exit code
# at once, without the memory to say more.
#
# A free-threaded Python reserves a gigabyte when it starts, and hands it out
# whatever the limit is. From 3.15 on, numpy's arrays come out of it too: cvec,
# which is two arrays, was always created. So that gigabyte is used up first.
SCRIPT = """
import mmap, os, sys
from resource import RLIMIT_AS, getpagesize, getrlimit, setrlimit
import aubio
import numpy as np

N = 2 ** 20
MAKE = {
    "chroma": lambda: aubio.chroma(N, 44100),
    "cvec": lambda: aubio.cvec(N),
    "dct": lambda: aubio.dct(N),
    "drums": lambda: aubio.drums(N, N // 2, 44100),
    "fft": lambda: aubio.fft(N),
    "filterbank": lambda: aubio.filterbank(2, N),
    "mfcc": lambda: aubio.mfcc(N, 2, 2, 44100),
    "notefinder": lambda: aubio.notefinder(N, 44100),
    "notes": lambda: aubio.notes("default", N // 4, N // 8, 44100),
    "onset": lambda: aubio.onset("default", N, N // 2, 44100),
    "pitch": lambda: aubio.pitch("yinfft", N, N // 2, 44100),
    "pvoc": lambda: aubio.pvoc(N, N // 2),
    "sections": lambda: aubio.sections(N, N // 2, 44100),
    "specdesc": lambda: aubio.specdesc("complex", N),
    "tempo": lambda: aubio.tempo("default", N, N // 2, 44100),
    "tss": lambda: aubio.tss(N, N // 2),
    "window": lambda: aubio.window("hanning", N),
}
make = MAKE[sys.argv[1]]
hard = getrlimit(RLIMIT_AS)[1]


def attempt(megabytes):
    with open("/proc/self/statm") as statm:
        used = int(statm.read().split()[0]) * getpagesize()
    none_left = (used, hard)
    some_left = (used + (megabytes << 20), hard)
    reserve = [None] * 4096
    i = 0
    setrlimit(RLIMIT_AS, none_left)
    try:
        mmap.mmap(-1, 1 << 26)  # asks the system, not Python's own reserve
    except OSError:
        pass
    else:
        os._exit(77)  # qemu ignores the limit
    for size in 1 << 24, 1 << 20:
        try:
            while True:
                reserve[i] = np.empty(size, np.uint8)
                i += 1
        except MemoryError:
            pass
    setrlimit(RLIMIT_AS, some_left)
    try:
        make()
    except MemoryError:  # numpy has one of its own
        os._exit(1)
    except RuntimeError:
        os._exit(2)
    except ValueError:
        os._exit(3)
    os._exit(0)


make()  # what is allocated once, is allocated now
raised = set()
for megabytes in range(1, 1000, 2):
    child = os.fork()
    if child == 0:
        try:
            attempt(megabytes)
        finally:
            os._exit(4)
    code = os.waitstatus_to_exitcode(os.waitpid(child, 0)[1])
    if code == 0:
        break
    if code == 77:
        sys.exit(77)
    if code not in (1, 2, 3):  # 4: another error, below 0: the signal
        sys.exit(f"ended with {code}, with {megabytes} MB left")
    raised.add(("MemoryError", "RuntimeError", "ValueError")[code - 1])
else:
    sys.exit("never created")
print(*sorted(raised))
"""

# most say that they failed, as they do for a parameter they can't use
RAISES = {
    "chroma": "MemoryError",
    "cvec": "MemoryError",
    "dct": "MemoryError",
    "fft": "MemoryError",
    "mfcc": "MemoryError",
    "notes": "MemoryError",
    "onset": "MemoryError",
    "pitch": "MemoryError",
    "pvoc": "MemoryError",
    "sections": "MemoryError",
    "specdesc": "MemoryError",
    "tempo": "MemoryError",
    "tss": "MemoryError",
    "window": "MemoryError ValueError",
}
NATIVE = ("x86_64", "aarch64")
NAMES = [
    "chroma", "cvec", "dct", "drums", "fft", "filterbank", "mfcc",
    "notefinder", "notes", "onset", "pitch", "pvoc", "sections", "specdesc",
    "tempo", "tss", "window",
]


@pytest.mark.skipif(sys.platform != "linux", reason="needs RLIMIT_AS")
@pytest.mark.parametrize("name", NAMES)
def test_out_of_memory_raises(name: str) -> None:
    run = subprocess.run([sys.executable, "-W", "ignore", "-c", SCRIPT, name],
                         capture_output=True, text=True, timeout=300)
    # only where the tests run under qemu, as some of armv7l do: a skip
    # anywhere else would hide that nothing is tested
    if run.returncode == 77 and platform.machine() not in NATIVE:
        pytest.skip("the memory can't be limited here")
    assert run.returncode != 77, "RLIMIT_AS isn't enforced here"
    assert run.returncode == 0, run.stderr
    expected = RAISES.get(name, "MemoryError RuntimeError").split()
    raised = run.stdout.split()
    assert raised and set(raised) <= set(expected)
