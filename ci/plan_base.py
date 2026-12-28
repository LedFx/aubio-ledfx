"""Tells CI's Plan job which commit a run on main or of a merge queue compares with.

    python3 ci/plan_base.py [RUNS]

For a push to main, RUNS is GitHub's answer about this workflow's runs on main.
The script prints the newest ancestor of HEAD on main whose run passed: what
changed since then is what still has to be built, also when the runs in between
were cancelled or failed. A run that built only a part is as good a base as any:
the rest was the same in its own base, which had passed. HEAD's own runs don't
count as a base. Running a push again still leaves out what passed in the merge
queue's run of the commit; only a manual run repeats everything.

That includes the armv7l wheels. From #219 (December 2026) until soon after, a
push to main didn't build them. The change that ended this was one of build.yml,
so a run that is compared with a commit from before it builds everything. What
passed doesn't say that the Coverage job ran well: that one only informs.

Without RUNS, for a merge queue, it prints where HEAD left main: the entries
ahead in the queue are merged with this one, so its run has to test them, too.

It prints nothing, and the Plan job builds everything it may, when no commit
fits or when RUNS or the history can't be read. ci/test_plan_base.py tries it on
a recorded answer; it needs a clone with the full history.
"""

import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# A pull request from a fork's branch "main" is listed as a run on main, too.
EVENTS = ("push", "schedule", "workflow_dispatch")


def git(*arguments: str) -> list[str]:
    return subprocess.run(
        ["git", *arguments], cwd=ROOT, check=True, capture_output=True, text=True
    ).stdout.split()


def left_main(head: str = "HEAD", main: str = "origin/main") -> str | None:
    """The newest commit of main before head, however many entries follow it."""
    try:
        (base,) = git("merge-base", main, head)
        return None if [base] == git("rev-parse", head) else base
    except (ValueError, subprocess.SubprocessError) as error:
        print(f"no commit to compare with: {error!r}", file=sys.stderr)
        return None


def last_passed(runs: str, head: str = "HEAD") -> str | None:
    """The newest commit before head that a run on main passed for."""
    try:
        passed = {
            run["head_sha"]
            for run in json.loads(runs)["workflow_runs"]
            if run["conclusion"] == "success"
            and run["head_branch"] == "main"
            and run["event"] in EVENTS
        }
        history = git("rev-list", "--first-parent", f"{head}^")
    except (LookupError, TypeError, ValueError, subprocess.SubprocessError) as error:
        print(f"no commit to compare with: {error!r}", file=sys.stderr)
        return None
    return next((commit for commit in history if commit in passed), None)


if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(last_passed(Path(sys.argv[1]).read_text(encoding="utf-8")) or "")
    else:
        print(left_main() or "")
