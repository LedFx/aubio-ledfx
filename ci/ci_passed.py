"""Decides CI's "CI passed" check: whether each job ended as the plan wanted.

    python3 ci/ci_passed.py JOBS

The results and the plan are in NEEDS (GitHub's "needs"). A job has to succeed,
unless the plan left it out: then it has to be skipped. A plan that failed has
no outputs, so then every job has to succeed.

One exception: a pull request may lack macOS wheels when GitHub had no Mac free
for them. The release pull request may not, nor may any other event (EVENT and
HEAD_REF tell). The wheels of all platforms are one job with one result, so JOBS,
GitHub's answer about the jobs of all attempts of this run, tells what became of
each. A macOS wheel job is only missing when it was cancelled and no attempt of it
ever had a runner. Every other wheel job has to succeed, and what JOBS doesn't
tell counts as failed.

ci/test_ci_passed.py tries it on recorded runs.
"""

import json
import os
import sys
from pathlib import Path
from typing import TypedDict


class Need(TypedDict):
    result: str
    outputs: dict[str, str]


class Job(TypedDict):
    name: str
    run_attempt: int
    conclusion: str | None
    runner_id: int | None  # 0 when no runner took the job


class Wheel(TypedDict):
    platform: str
    runner: str
    arch: str


def wheel_job(wheel: Wheel) -> str:
    """The name that build.yml gives a wheel's job."""
    return f"Wheels ({wheel['runner']} {wheel['arch']})"


def may_lack_macs(event: str, head_ref: str) -> bool:
    return event == "pull_request" and not head_ref.startswith("release-please--")


def wheel_verdict(wheel: Wheel, jobs: list[Job], attempt: int) -> str:
    tries = [job for job in jobs if job["name"] == wheel_job(wheel)]
    now = [job["conclusion"] for job in tries if job["run_attempt"] == attempt]
    if now == ["success"]:
        return "ok"
    if (
        wheel["platform"] == "macos"
        and now == ["cancelled"]
        and all(job["runner_id"] == 0 for job in tries)
    ):
        return "no Mac"
    return "BAD"


def wheel_verdicts(plan: dict[str, str], jobs: str, attempt: int) -> dict[str, str]:
    wheels: list[Wheel] = json.loads(plan["wheels"])
    pages: list[dict[str, list[Job]]] = json.loads(jobs)
    listed = [job for page in pages for job in page["jobs"]]
    return {wheel_job(wheel): wheel_verdict(wheel, listed, attempt) for wheel in wheels}


def ci_passed(
    needs: dict[str, Need], jobs: str, *, event: str, head_ref: str, attempt: int
) -> tuple[bool, list[str]]:
    """Whether the run may pass, and the lines that say why."""
    plan = needs["plan"]["outputs"]
    wheels: dict[str, str]
    report: list[str] = []
    missing: list[str] = []
    good = True
    for name, need in needs.items():
        result = need["result"]
        want = "skipped" if plan.get(name) == "false" else "success"
        # "abandoned" is GitHub's undocumented word for a job that no runner took,
        # and also for a matrix in which another job failed. When somebody cancels
        # the run, it is "cancelled".
        if (name, result, want) == ("build-wheels", "abandoned", "success") and (
            may_lack_macs(event, head_ref)
        ):
            try:
                wheels = wheel_verdicts(plan, jobs, attempt)
            except (LookupError, TypeError, ValueError) as error:
                report.append(f"can't tell which wheels are missing: {error!r}")
                wheels = {}
            report += [f"{verdict} {wheel}" for wheel, verdict in wheels.items()]
            missing = [wheel for wheel, verdict in wheels.items() if verdict == "no Mac"]
            verdict = "ok" if missing and "BAD" not in wheels.values() else "BAD"
        else:
            verdict = "ok" if result == want else "BAD"
        report.append(f"{verdict} {name}: {result}, expected {want}")
        good = good and verdict == "ok"
    if not good:
        report.append(
            "::error::A job that this run planned did not succeed. "
            "If it got no runner, re-run the failed jobs."
        )
    elif missing:
        report.append(f"::warning::GitHub had no Mac free for {', '.join(missing)}")
    return good, report


def main() -> int:
    good, report = ci_passed(
        json.loads(os.environ["NEEDS"]),
        Path(sys.argv[1]).read_text(encoding="utf-8"),
        event=os.environ["EVENT"],
        head_ref=os.environ["HEAD_REF"],
        attempt=int(os.environ["ATTEMPT"]),
    )
    print("\n".join(report))
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
