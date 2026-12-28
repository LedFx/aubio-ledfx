"""tools/bench.py: what it measures, and when it calls a change notable."""

import json
import math
import subprocess
import sys
from collections.abc import Callable
from pathlib import Path

import numpy as np
import pytest
from numpy.typing import NDArray

import aubio

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import bench

CASE = "onset, 30000 Hz, hop 500, window 1024"


def rounds(*nanoseconds: float) -> list[dict[str, float]]:
    return [{CASE: value} for value in nanoseconds]


def row(markdown: str) -> list[str]:
    (line,) = [line for line in markdown.splitlines() if line.startswith(f"| {CASE} ")]
    return [cell.strip() for cell in line.strip("|").split("|")]


def test_numbers_are_medians_and_ranges_in_microseconds() -> None:
    markdown = bench.report(rounds(3350, 2710, 3860), rounds(3600, 3490, 3000))
    assert row(markdown) == [
        CASE,
        "3.35 (2.71 to 3.86)",
        "3.49 (3.00 to 3.60)",
        "+4.2 %",
        "",
    ]
    assert "median and range of 3 rounds" in markdown


def test_overlapping_ranges_are_not_notable() -> None:
    markdown = bench.report(rounds(1000, 1100, 3000), rounds(2900, 4000, 5000))
    assert row(markdown)[3:] == ["+263.6 %", ""]
    assert "Nothing notable changed." in markdown


@pytest.mark.parametrize(
    ("head", "verdict"),
    [((2001, 2100, 2200), "slower"), ((500, 600, 999), "faster")],
)
def test_separate_ranges_are_notable(
    head: tuple[int, int, int], verdict: str
) -> None:
    markdown = bench.report(rounds(1000, 1500, 2000), rounds(*head))
    assert row(markdown)[4] == verdict
    assert f"Notable: {CASE} ({verdict})." in markdown


@pytest.mark.parametrize("head", [(2000, 2100, 2200), (500, 600, 1000)])
def test_touching_ranges_overlap(head: tuple[int, int, int]) -> None:
    markdown = bench.report(rounds(1000, 1500, 2000), rounds(*head))
    assert row(markdown)[4] == ""
    assert "Nothing notable changed." in markdown


def test_measure_times_every_case() -> None:
    results = bench.measure(repeats=1)
    assert sorted(results) == sorted(
        f"{name}, {setting}"
        for name, setting in [
            ("fft", "30000 Hz, window 4096"),
            ("onset", "30000 Hz, hop 500, window 1024"),
            ("pitch yinfft", "30000 Hz, hop 500, window 4096"),
            ("pitch yinfast", "30000 Hz, hop 500, window 4096"),
            ("tempo", "30000 Hz, hop 500, window 4096"),
            ("fft", "44100 Hz, window 2048"),
            ("onset", "44100 Hz, hop 512, window 2048"),
            ("pitch yinfft", "44100 Hz, hop 512, window 2048"),
            ("pitch yinfast", "44100 Hz, hop 512, window 2048"),
            ("tempo", "44100 Hz, hop 512, window 2048"),
        ]
    )
    assert all(math.isfinite(value) and value > 0 for value in results.values())


@pytest.mark.parametrize(("options", "count"), [([], 12), (["--rounds", "8"], 8)])
def test_compare_alternates_which_side_goes_first(
    monkeypatch: pytest.MonkeyPatch,
    capsys: pytest.CaptureFixture[str],
    options: list[str],
    count: int,
) -> None:
    calls: list[str] = []

    def run_once(python: str) -> dict[str, float]:
        calls.append(python)
        return {CASE: 1000.0 if python == "old" else 2000.0}

    monkeypatch.setattr(bench, "run_once", run_once)
    assert bench.main(["compare", "old", "new", *options]) == 0
    expected: list[str] = []
    for number in range(count):
        expected += ["old", "new"] if number % 2 == 0 else ["new", "old"]
    assert calls == expected
    assert row(capsys.readouterr().out)[3:] == ["+100.0 %", "slower"]


def test_compare_refuses_too_few_rounds(
    monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    def run_once(python: str) -> dict[str, float]:
        raise AssertionError(f"measured {python}")

    monkeypatch.setattr(bench, "run_once", run_once)
    with pytest.raises(SystemExit) as refused:
        bench.main(["compare", "old", "new", "--rounds", "7"])
    assert refused.value.code == 2
    assert "--rounds" in capsys.readouterr().err


@pytest.mark.parametrize("repeats", [1, 3])
def test_measure_takes_the_best_pass_of_new_objects(
    monkeypatch: pytest.MonkeyPatch, repeats: int
) -> None:
    now = 0
    log: list[str] = []

    def case(name: str, per_block: list[int]) -> bench.Case:
        durations = iter(per_block)

        def make() -> Callable[[NDArray[np.float32]], None]:
            nonlocal now
            now += 1_000_000  # must stay outside the clock
            log.append(name)
            duration = next(durations)
            used = False

            def process(block: NDArray[np.float32]) -> None:
                nonlocal now, used
                if not used:
                    log.append("new")
                    used = True
                now += duration

            return process

        blocks = [np.zeros(1, dtype=np.float32)] * 4
        return bench.Case(name, make, blocks)

    fakes = [case("a", [5, 2, 9]), case("b", [70, 80, 90])]
    monkeypatch.setattr(bench, "cases", lambda: fakes)
    monkeypatch.setattr(bench.time, "perf_counter_ns", lambda: now)
    expected = {"a": 5.0, "b": 70.0} if repeats == 1 else {"a": 2.0, "b": 70.0}
    assert bench.measure(repeats=repeats) == expected
    # Each pass has its own object, and the cases take turns.
    assert log == ["a", "new", "b", "new"] * repeats


def test_run_once_runs_this_file_under_the_given_python(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    def run(args: list[str], **options: object) -> subprocess.CompletedProcess[str]:
        assert args == ["some-python", "-I", bench.__file__, "run"]
        assert options["check"] is True
        return subprocess.CompletedProcess(args, 0, stdout=json.dumps({CASE: 12.5}))

    monkeypatch.setattr(bench.subprocess, "run", run)
    assert bench.run_once("some-python") == {CASE: 12.5}


@pytest.mark.parametrize(("first", "second"), [(False, True), (True, True), (True, False)])
def test_report_marks_and_names_each_notable_case(first: bool, second: bool) -> None:
    other = "fft, 30000 Hz, window 4096"
    head = {CASE: 3000.0 if first else 1000.0, other: 3000.0 if second else 1000.0}
    markdown = bench.report([{CASE: 1000.0, other: 1000.0}], [head])
    (other_row,) = [x for x in markdown.splitlines() if x.startswith(f"| {other} |")]
    assert row(markdown)[4] == ("slower" if first else "")
    assert other_row.endswith("| slower |") == second
    named = [f"{name} (slower)" for name in head if head[name] > 1000]
    assert f"Notable: {'; '.join(named)}." in markdown


def test_the_sound_is_fixed_and_has_onsets() -> None:
    sound = bench.make_sound(30000)
    assert np.array_equal(sound, bench.make_sound(30000))
    onset = aubio.onset("default", 1024, 500, 30000)
    assert sum(bool(onset(block)[0]) for block in bench.cut(sound, 500)) >= 10


def test_run_prints_the_measurements(
    monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    monkeypatch.setattr(bench, "measure", lambda: {CASE: 12.5})
    assert bench.main(["run"]) == 0
    assert json.loads(capsys.readouterr().out) == {CASE: 12.5}
