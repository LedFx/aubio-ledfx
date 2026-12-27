"""Creating an object without the memory for it raises, and doesn't crash."""

import platform
import subprocess
import sys

import pytest

# Creates an object again and again, each time with a little more memory left,
# until there is enough: every one of its large allocations fails in turn. In
# a process of its own, as the limit also holds for the caller.
#
# A free-threaded Python reserves a gigabyte when it starts, and hands it out
# whatever the limit is. From 3.15 on, numpy's arrays come out of it too: cvec,
# which is two arrays, was always created. So that gigabyte is used up first.
SCRIPT = """
import mmap, resource, sys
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
hard = resource.getrlimit(resource.RLIMIT_AS)[1]


def leave(megabytes):
    with open("/proc/self/statm") as statm:
        used = int(statm.read().split()[0]) * resource.getpagesize()
    resource.setrlimit(resource.RLIMIT_AS, (used + (megabytes << 20), hard))


make()  # what is allocated once, is allocated now
leave(1)
try:
    mmap.mmap(-1, 1 << 26)  # asks the system, not Python's own reserve
except OSError:
    pass
else:
    sys.exit(77)  # qemu ignores the limit
reserve = []
for size in 1 << 24, 1 << 20:
    try:
        while True:
            reserve.append(np.empty(size, np.uint8))
    except MemoryError:
        pass
raised = set()
for megabytes in range(1, 1000, 2):
    leave(megabytes)
    try:
        make()
    except MemoryError:  # numpy has one of its own
        raised.add("MemoryError")
    except Exception as error:
        raised.add(type(error).__name__)
    else:
        break
else:
    raise SystemExit("never created")
print(*sorted(raised))
"""

# most say that they failed, as they do for a parameter they can't use
RAISES = {
    "cvec": "MemoryError",
    "fft": "MemoryError",
    "pvoc": "MemoryError",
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
    run = subprocess.run([sys.executable, "-c", SCRIPT, name],
                         capture_output=True, text=True, timeout=300)
    # only where the tests run under qemu, as they do for armv7l: a skip
    # anywhere else would hide that nothing is tested
    if run.returncode == 77 and platform.machine() not in NATIVE:
        pytest.skip("the memory can't be limited here")
    assert run.returncode != 77, "RLIMIT_AS isn't enforced here"
    assert run.returncode == 0, run.stderr
    expected = RAISES.get(name, "MemoryError RuntimeError").split()
    raised = run.stdout.split()
    assert raised and set(raised) <= set(expected)
