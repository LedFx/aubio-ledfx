"""When "CI passed" lets a run through (ci/ci_passed.py)."""

import copy
import json
import os
import subprocess
import sys
from pathlib import Path
from typing import TypedDict

from ci_passed import Job, Need, ci_passed

ROOT = Path(__file__).resolve().parents[1]


class Run(TypedDict):
    needs: dict[str, Need]
    jobs: list[Job]


# Two pull requests of 2026-12-30 that got no Mac, with the fields that matter:
# what GitHub said about the jobs, and "needs" in the newest attempt listed.
RECORDED: dict[str, Run] = json.loads(
    (ROOT / "ci/no-mac-runs.json").read_text(encoding="utf-8")
)
ONE_ATTEMPT = RECORDED["52721572239"]  # #281
TWO_ATTEMPTS = RECORDED["52716555139"]  # #277

ARM_MAC = "Wheels (macos-latest arm64)"
INTEL_MAC = "Wheels (macos-15-intel x86_64)"
LINUX = "Wheels (ubuntu-latest x86_64)"
WINDOWS = "Wheels (windows-latest AMD64)"
RELEASE = "release-please--branches--main--components--aubio-ledfx"


def passes(
    run: Run, *, event: str = "pull_request", head_ref: str = "fix/x", attempt: int = 1
) -> bool:
    jobs = json.dumps([{"jobs": run["jobs"]}])
    return ci_passed(
        run["needs"], jobs, event=event, head_ref=head_ref, attempt=attempt
    )[0]


def with_job(
    name: str, conclusion: str | None, runner_id: int | None, run: Run = ONE_ATTEMPT
) -> Run:
    """The run with another end of a job in its first attempt."""
    changed = copy.deepcopy(run)
    (job,) = (j for j in changed["jobs"] if (j["name"], j["run_attempt"]) == (name, 1))
    job["conclusion"], job["runner_id"] = conclusion, runner_id
    return changed


def with_result(name: str, result: str) -> Run:
    changed = copy.deepcopy(ONE_ATTEMPT)
    changed["needs"][name]["result"] = result
    return changed


def test_a_pull_request_passes_without_a_mac() -> None:
    assert passes(ONE_ATTEMPT)
    assert passes(TWO_ATTEMPTS, attempt=2)
    # One of the two Macs came.
    assert passes(with_job(ARM_MAC, "success", 7))


def test_nothing_else_passes_without_a_mac() -> None:
    assert not passes(ONE_ATTEMPT, head_ref=RELEASE)
    for event in ("push", "workflow_dispatch", "schedule", "merge_group"):
        assert not passes(ONE_ATTEMPT, event=event, head_ref=""), event


def test_a_mac_job_that_had_a_runner_has_to_succeed() -> None:
    for conclusion in ("failure", "cancelled", "timed_out", "skipped", None):
        assert not passes(with_job(ARM_MAC, conclusion, 7)), conclusion
    # GitHub doesn't say whether it had one.
    assert not passes(with_job(ARM_MAC, "cancelled", None))
    assert not passes(with_job(ARM_MAC, "failure", 0))


def test_a_failure_in_an_earlier_attempt_is_not_forgotten() -> None:
    for conclusion in ("failure", "cancelled"):
        earlier = with_job(ARM_MAC, conclusion, 7, TWO_ATTEMPTS)
        assert not passes(earlier, attempt=2), conclusion


def test_linux_and_windows_wheels_are_never_missing() -> None:
    for name in (LINUX, WINDOWS):
        assert not passes(with_job(name, "cancelled", 0)), name
        assert not passes(with_job(name, "failure", 7)), name


def test_every_other_job_has_to_end_as_planned() -> None:
    for name in ONE_ATTEMPT["needs"]:
        if name == "build-wheels":
            continue
        for result in ("failure", "cancelled", "abandoned", "skipped"):
            assert not passes(with_result(name, result)), (name, result)


def test_only_the_result_for_no_runner_is_looked_into() -> None:
    for result in ("failure", "cancelled", "skipped"):
        assert not passes(with_result("build-wheels", result)), result


def test_without_an_answer_it_fails() -> None:
    def answers(jobs: str) -> bool:
        needs = ONE_ATTEMPT["needs"]
        return ci_passed(
            needs, jobs, event="pull_request", head_ref="fix/x", attempt=1
        )[0]

    for jobs in ("", "[]", "{}", "[1]", '[{"message": "Server Error"}]', '[{"jobs": []}]'):
        assert not answers(jobs), jobs
    # A job is not listed, or not yet for this attempt.
    for name in (ARM_MAC, WINDOWS):
        run = copy.deepcopy(ONE_ATTEMPT)
        run["jobs"] = [job for job in run["jobs"] if job["name"] != name]
        assert not passes(run), name
    assert not passes(ONE_ATTEMPT, attempt=2)
    # All that is listed succeeded, but the job as a whole didn't.
    run = with_job(INTEL_MAC, "success", 7, with_job(ARM_MAC, "success", 7))
    assert not passes(run)


def test_a_run_with_every_job_passes_for_every_event() -> None:
    run = with_result("build-wheels", "success")
    left_out = copy.deepcopy(run)
    left_out["needs"]["docs"]["result"] = "skipped"
    left_out["needs"]["plan"]["outputs"]["docs"] = "false"
    for event in ("pull_request", "push", "merge_group"):
        assert passes(run, event=event)
        assert passes(left_out, event=event)
    # A job that the plan left out ran all the same.
    left_out["needs"]["docs"]["result"] = "success"
    assert not passes(left_out)


def test_a_plan_that_failed_excuses_nothing() -> None:
    run = copy.deepcopy(ONE_ATTEMPT)
    for need in run["needs"].values():
        need["result"] = "skipped"
    run["needs"]["plan"]["result"] = "failure"
    run["needs"]["plan"]["outputs"].clear()
    assert not passes(run)


def test_the_exit_code_is_the_answer() -> None:
    for event, code in (("pull_request", 0), ("push", 1)):
        done = subprocess.run(
            [sys.executable, "ci/ci_passed.py", "/dev/stdin"],
            cwd=ROOT,
            env={
                **os.environ,
                "NEEDS": json.dumps(ONE_ATTEMPT["needs"]),
                "EVENT": event,
                "HEAD_REF": "fix/x",
                "ATTEMPT": "1",
            },
            input=json.dumps([{"jobs": ONE_ATTEMPT["jobs"]}]),
            capture_output=True,
            check=False,
            text=True,
        )
        assert done.returncode == code, done.stdout + done.stderr
        assert (f"GitHub had no Mac free for {INTEL_MAC}, {ARM_MAC}" in done.stdout) == (
            code == 0
        )


if __name__ == "__main__":
    tests = [test for name, test in list(globals().items()) if name.startswith("test_")]
    for test in tests:
        test()
    print(f"{len(tests)} CI passed tests passed")
