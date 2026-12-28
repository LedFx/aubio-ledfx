#!/usr/bin/env python3
"""How fast is aubio, and did a change make it slower?

    python tools/bench.py run
        Time the aubio that this Python has installed: one JSON object, case
        name to nanoseconds per call.

    python tools/bench.py compare BASE_PYTHON HEAD_PYTHON [--rounds 12]
        Run "run" in turns with two interpreters, each with its own build of
        aubio, and print a Markdown table of the differences.
"""

from __future__ import annotations

import argparse
import json
import math
import statistics
import subprocess
import time
from collections.abc import Callable, Sequence
from functools import partial
from typing import TYPE_CHECKING, NamedTuple

# numpy and aubio are imported where they are used, so that "compare" runs
# under a Python that has neither.
if TYPE_CHECKING:
    import numpy as np
    from numpy.typing import NDArray

    Block = NDArray[np.float32]
    Process = Callable[[Block], object]

SECONDS = 8
# samplerate, hop, window, onset window
SETTINGS = (
    (30000, 500, 4096, 1024),  # as LedFx runs aubio
    (44100, 512, 2048, 2048),  # the usual
)


def make_sound(samplerate: int) -> Block:
    """A tone for pitch to find, a noise burst every half second for onset
    and tempo to find, and quiet noise. The same on every run."""
    import aubio
    import numpy as np

    rng = np.random.default_rng(188)
    length = SECONDS * samplerate
    sound = 0.3 * np.sin(2 * np.pi * 220 * np.arange(length) / samplerate)
    sound += rng.normal(0, 0.002, length)
    burst = samplerate // 100
    decay = np.exp(-np.linspace(0, 5, burst))
    for start in range(0, length - burst, samplerate // 2):
        sound[start : start + burst] += 0.6 * decay * rng.uniform(-1, 1, burst)
    return sound.astype(aubio.float_type)


def cut(sound: Block, size: int) -> list[Block]:
    return [sound[i : i + size] for i in range(0, len(sound) - size + 1, size)]


class Case(NamedTuple):
    name: str
    make: Callable[[], Process]
    blocks: list[Block]


def cases() -> list[Case]:
    import aubio

    found: list[Case] = []
    for samplerate, hop, window, onset_window in SETTINGS:
        sound = make_sound(samplerate)
        hops = cut(sound, hop)
        rate = f"{samplerate} Hz"
        framing = f"{rate}, hop {hop}, window"
        # Not pitch "default": it is yinfft.
        found += [
            Case(
                f"fft, {rate}, window {window}",
                partial(aubio.fft, window),
                cut(sound, window),
            ),
            Case(
                f"onset, {framing} {onset_window}",
                partial(aubio.onset, "default", onset_window, hop, samplerate),
                hops,
            ),
            Case(
                f"pitch yinfft, {framing} {window}",
                partial(aubio.pitch, "yinfft", window, hop, samplerate),
                hops,
            ),
            Case(
                f"pitch yinfast, {framing} {window}",
                partial(aubio.pitch, "yinfast", window, hop, samplerate),
                hops,
            ),
            Case(
                f"tempo, {framing} {window}",
                partial(aubio.tempo, "default", window, hop, samplerate),
                hops,
            ),
        ]
    return found


def time_pass(case: Case) -> int:
    """Nanoseconds for one pass of the sound through a new object."""
    # A new object each time: tempo runs its beat tracker about once per
    # second of sound, so on one long-lived object the repeats would do
    # different work.
    process = case.make()
    start = time.perf_counter_ns()
    for block in case.blocks:
        process(block)
    return time.perf_counter_ns() - start


def measure(repeats: int = 20) -> dict[str, float]:
    """Time every case: case name to nanoseconds per call."""
    timed = cases()
    best = {case.name: math.inf for case in timed}
    # The repeats outside, the cases inside: a case's repeats are then spread
    # over the whole run, and one burst of load can't cover all of them.
    for _ in range(repeats):
        for case in timed:
            # The best repeat: other work on the machine only ever adds time.
            best[case.name] = min(best[case.name], time_pass(case))
    return {case.name: best[case.name] / len(case.blocks) for case in timed}


def run_once(python: str) -> dict[str, float]:
    """One "run" under another interpreter."""
    # -I: it imports the aubio installed for it, not one from PYTHONPATH or
    # the current directory. Its stderr is left alone, to show why it failed.
    done = subprocess.run(
        [python, "-I", __file__, "run"],
        stdout=subprocess.PIPE,
        text=True,
        check=True,
    )
    results: dict[str, float] = json.loads(done.stdout)
    return results


def microseconds(nanoseconds: Sequence[float]) -> str:
    median, low, high = (
        value / 1000
        for value in (
            statistics.median(nanoseconds),
            min(nanoseconds),
            max(nanoseconds),
        )
    )
    return f"{median:.2f} ({low:.2f} to {high:.2f})"


def report(
    base_rounds: Sequence[dict[str, float]], head_rounds: Sequence[dict[str, float]]
) -> str:
    """The Markdown for the rounds of both sides."""
    lines = [
        "| Case | Base | Head | Change | Notable |",
        "| --- | ---: | ---: | ---: | --- |",
    ]
    notable: list[str] = []
    for case in base_rounds[0]:
        base = [results[case] for results in base_rounds]
        head = [results[case] for results in head_rounds]
        change = (statistics.median(head) / statistics.median(base) - 1) * 100
        # Only ranges that don't overlap count: medians alone move too much.
        verdict = ""
        if min(head) > max(base):
            verdict = "slower"
        elif max(head) < min(base):
            verdict = "faster"
        if verdict:
            notable.append(f"{case} ({verdict})")
        lines.append(
            f"| {case} | {microseconds(base)} | {microseconds(head)} "
            f"| {change:+.1f} % | {verdict} |"
        )
    summary = (
        f"Notable: {'; '.join(notable)}." if notable else "Nothing notable changed."
    )
    explanation = (
        "Times are microseconds per call, median and range of "
        f"{len(base_rounds)} rounds. A change is notable only when the two ranges "
        "don't overlap, because timings of the same code on a shared machine "
        "easily differ by 10 %. A real change smaller than the ranges stays unmarked."
    )
    return "\n".join([*lines, "", summary, "", explanation])


def compare(base_python: str, head_python: str, rounds: int) -> str:
    base: list[dict[str, float]] = []
    head: list[dict[str, float]] = []
    sides = [(base_python, base), (head_python, head)]
    for number in range(rounds):
        # Take turns at going first, so that a machine that gets slower over
        # time doesn't favor one side.
        for python, results in sides if number % 2 == 0 else reversed(sides):
            results.append(run_once(python))
    return report(base, head)


class Arguments(argparse.Namespace):
    command: str = ""
    base_python: str = ""
    head_python: str = ""
    rounds: int = 0


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Time aubio, or compare two builds.")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("run", help="time the installed aubio, print JSON")
    comparison = commands.add_parser("compare", help="compare two builds of aubio")
    comparison.add_argument("base_python", help="Python with the build to compare to")
    comparison.add_argument("head_python", help="Python with the changed build")
    comparison.add_argument("--rounds", type=int, default=12, help="at least 8")
    arguments = parser.parse_args(argv, namespace=Arguments())
    if arguments.command == "run":
        print(json.dumps(measure(), indent=2))
        return 0
    # Two ranges of the same code can miss each other by chance: with 5
    # independent rounds in about one ten-row table of 13, with 8 in one of 600.
    if arguments.rounds < 8:
        comparison.error("--rounds must be at least 8")
    print(compare(arguments.base_python, arguments.head_python, arguments.rounds))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
