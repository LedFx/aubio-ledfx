"""Which commit a run on main or of a merge queue compares with (ci/plan_base.py)."""

import json
from pathlib import Path

from plan_base import git, last_passed, left_main

# GitHub's answer of 2026-12-28, 06:30 UTC, about the last 24 runs on main, with
# the fields that matter.
RECORDED = (Path(__file__).parent / "main-runs.json").read_text(encoding="utf-8")

LOCK = "bfaab4f7"  # #192, passed
SANITIZERS = "62f36ac8"  # #197, cancelled
ACTION = "993cd622"  # #200, passed


def passed_before(head: str, runs: str = RECORDED) -> str:
    return (last_passed(runs, head) or "nothing")[:8]


def recorded_with(**changes: str | None) -> str:
    """The recorded answer with other values in the run of #192."""
    answer = json.loads(RECORDED)
    (run,) = (r for r in answer["workflow_runs"] if r["head_sha"].startswith(LOCK))
    run.update(changes)
    return json.dumps(answer)


def test_cancelled_failed_and_waiting_runs_are_passed_over() -> None:
    # The runs of #191, #195, #196 and #198 were cancelled while they waited.
    assert passed_before(SANITIZERS) == LOCK
    # The run of #184 failed.
    assert passed_before("3610a1d1") == "3dbe02e6"
    # Of #214: four cancelled and one that still ran.
    assert passed_before("aabcb319") == ACTION
    # The push itself follows a commit that passed.
    assert passed_before("c291c515") == ACTION


def test_the_commit_itself_does_not_count() -> None:
    assert passed_before(ACTION) == LOCK


def test_only_main_s_own_runs_count() -> None:
    # Typed, since a lone None says nothing about what else it could be.
    others: tuple[dict[str, str | None], ...] = (
        {"event": "pull_request"},
        {"event": "merge_group"},
        {"head_branch": "v1.1.0"},
        {"conclusion": "failure"},
        {"conclusion": None},
    )
    for changes in others:
        assert passed_before(SANITIZERS, recorded_with(**changes)) == "3610a1d1"
    for event in ("schedule", "workflow_dispatch"):
        assert passed_before(SANITIZERS, recorded_with(event=event)) == LOCK


def test_no_base_builds_everything() -> None:
    # Every commit that passed is newer than this one (#163).
    assert passed_before("4131816f") == "nothing"
    # Passed, but no commit of this history.
    foreign = json.loads(RECORDED)
    for run in foreign["workflow_runs"]:
        run["head_sha"] = run["head_sha"][::-1]
    assert passed_before(SANITIZERS, json.dumps(foreign)) == "nothing"
    assert passed_before("0" * 40) == "nothing"
    error = '{"message": "Server Error"}'
    for answer in ("", error, "[]", '{"workflow_runs": []}', '{"workflow_runs": 1}'):
        assert passed_before(SANITIZERS, answer) == "nothing", answer


def test_a_queue_s_run_covers_the_entries_ahead() -> None:
    # As if #30, which changed C code, and #31, which moved documents, had
    # waited in a queue together.
    ahead, behind = "b6d79b36", "15695abf"
    main = git("rev-parse", f"{ahead}^")[0]
    assert left_main(behind, main) == main
    changed = git("diff", "--name-only", main, behind)
    assert "src/io/source_wavread.c" in changed
    assert "src/io/source_wavread.c" not in git("diff", "--name-only", ahead, behind)
    # Main has moved on since: still from where the two parted.
    assert (left_main("faf0f748", "49c12fdf") or "")[:8] == "b18e49d0"


def test_a_queue_s_run_without_a_base_builds_everything() -> None:
    assert left_main("0" * 40, "15695abf") is None
    assert left_main("15695abf", "origin/no-such-branch") is None
    # Main is this commit already: nothing would differ.
    assert left_main("15695abf", "15695abf") is None


if __name__ == "__main__":
    tests = [test for name, test in list(globals().items()) if name.startswith("test_")]
    for test in tests:
        test()
    print(f"{len(tests)} plan base tests passed")
