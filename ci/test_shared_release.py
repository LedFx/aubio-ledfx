"""Consumer authority remains explicit around the pinned shared transaction."""

import os
import re
import subprocess
import textwrap
import tomllib
from pathlib import Path
from tempfile import TemporaryDirectory

from plan_scope import TOOLS

ROOT = Path(__file__).resolve().parents[1]


def test_release_workflow_preserves_identity_gates_and_same_run_artifacts() -> None:
    workflow = (ROOT / ".github/workflows/build.yml").read_text()
    job = workflow.split("\n  publish-release:\n", 1)[1]
    for required in (
        "needs: [plan, ci-passed]",
        "github.repository == 'LedFx/aubio-ledfx'",
        "github.event_name == 'push'",
        "startsWith(github.ref, 'refs/tags/v')",
        "needs.ci-passed.result == 'success'",
        "!cancelled()",
        "needs.plan.result == 'success'",
        "needs.plan.outputs.release == 'true'",
        "name: pypi",
        "queue: max",
        "cancel-in-progress: false",
        "pattern: wheels-*",
        "permission-contents: write",
        "permission-attestations: write",
    ):
        assert required in job
    assert "run-id:" not in job
    assert job.count("id-token: write") == 1
    assert "name: cibw-sdist" in job
    pins = re.findall(
        r"uses: LedFx/release-ci/actions/release@([0-9a-f]{40})(?:[ \t]+#.*)?[ \t]*$",
        job,
        re.MULTILINE,
    )
    assert len(pins) == 3 and len(set(pins)) == 1
    assert job.count("uses: LedFx/release-ci/actions/release@") == 3
    assert job.count("project: release-tools") == 3
    assert job.count("wheel-plan: ${{ needs.plan.outputs.wheel-plan }}") == 3
    planning = re.findall(
        r"uses: LedFx/release-ci/actions/plan@([0-9a-f]{40})(?:[ \t]+#.*)?[ \t]*$",
        workflow,
        re.MULTILINE,
    )
    assert planning == [pins[0]]
    assert "sparse-checkout-cone-mode: false" in job
    assert "pyproject.toml" in job
    assert "policy:" not in workflow
    assert (
        "uv run --frozen --only-group wheel-build python -m cibuildwheel ." in workflow
    )
    assert (
        '--config-file pyproject.toml --platform "$PLATFORM" --archs "$ARCH"'
        in workflow
    )
    assert "uses: pypa/cibuildwheel@" not in workflow
    assert (
        job.index("phase: prepare")
        < job.index("uses: actions/attest@")
        < job.index("phase: check-upload")
        < job.index("uses: pypa/gh-action-pypi-publish@")
        < job.index("phase: finalize")
    )
    assert "bundle-path" in job and "release-snapshot.json" in job
    assert "softprops" not in workflow and "--clobber" not in workflow


def test_planned_jobs_follow_the_plan() -> None:
    workflow = (ROOT / ".github/workflows/build.yml").read_text()

    def job(name: str) -> str:
        text = workflow.split(f"\n  {name}:\n", 1)[1]
        return re.split(r"\n  (?! )", text, maxsplit=1)[0]

    gate = job("ci-passed")
    planned = {"c-tests": "c-tests", "sanitizers": "c-tests", "typing": "typing"}
    planned |= {"clang-tidy": "c-tests", "docs": "docs", "coverage": "coverage"}
    for name, output in planned.items():
        assert f"if: needs.plan.outputs.{output} == 'true'" in job(name), name
        # Coverage only informs, so nothing may wait for it.
        assert (f"needs.{name}.result" in gate) == (name != "coverage"), name
        assert ("continue-on-error" in job(name)) == (name == "coverage"), name
    assert "coverage" not in gate
    # Without a case of its own, a word of ci/plan_scope.py would build nothing.
    for group in TOOLS.keys() - {"dev"}:
        assert f"\n                {group}) " in job("plan"), group
    # One result for all of them: the gate sees when any of these fails.
    names = re.findall(r"- name: (.+)\n +setup: ", job("sanitizers"))
    assert {"Valgrind", "MemorySanitizer"} < set(names), names


def test_only_pull_requests_and_the_queue_leave_out_armv7l() -> None:
    workflow = (ROOT / ".github/workflows/build.yml").read_text()
    # What the plan sets for the filter of the wheel jobs.
    match = re.search(r"\n( +case .+\n.+ armv7l=.+\n(?:.+\n)*? +esac\n)", workflow)
    assert match is not None
    assert 'and ($armv7l or .arch != "armv7l")' in workflow
    main, tag = "refs/heads/main", "refs/tags/v1.2.0"
    for event, ref, built in (
        ("push", main, "true"),
        ("push", tag, "true"),
        ("schedule", main, "true"),
        ("workflow_dispatch", "refs/heads/some-branch", "true"),
        ("pull_request", "refs/pull/1/merge", "false"),
        ("merge_group", "refs/heads/gh-readonly-queue/main/pr-1", "false"),
    ):
        script = textwrap.dedent(match[1]) + 'echo "$armv7l"'
        plan = subprocess.run(
            ["bash", "-euo", "pipefail", "-c", script],
            env={**os.environ, "EVENT": event, "REF": ref},
            capture_output=True,
            check=True,
            text=True,
        )
        assert plan.stdout.strip() == built, (event, ref)


def test_pushes_to_main_cancel_no_weekly_or_manual_run() -> None:
    # A waiting run is cancelled by the next of its group, and a push builds less.
    workflow = (ROOT / ".github/workflows/build.yml").read_text()
    concurrency = workflow.split("\nconcurrency:\n", 1)[1].split("\npermissions:", 1)[0]
    group = " ".join(concurrency.split("  group: >-\n", 1)[1].split("  #", 1)[0].split())
    assert group == (
        "${{ github.workflow }}-${{ github.ref }}${{ github.event_name == 'push' && "
        "github.ref == 'refs/heads/main' && ' push' || '' }}"
    )
    assert "cancel-in-progress: ${{ github.event_name == 'pull_request' }}" in concurrency


def test_pyproject_keeps_native_portable_matrix() -> None:
    config = tomllib.loads((ROOT / "pyproject.toml").read_text())
    rows = config["tool"]["release-ci"]["targets"]
    assert rows and len({(row["platform"], row["arch"]) for row in rows}) == len(rows)
    assert all({"runner", "platform", "arch"} <= set(row) for row in rows)
    dependencies = config["dependency-groups"]["wheel-build"]
    assert len(dependencies) == 1
    assert re.fullmatch(
        r"cibuildwheel(?:\[uv\])?==[0-9]+\.[0-9]+\.[0-9]+", dependencies[0]
    )
    assert config["project"]["name"] == "aubio-ledfx"
    assert set(config["tool"]["release-ci"]) == {"targets"}
    assert not (ROOT / ".github/release-policy.json").exists()


def test_upload_sidecars_leave_frozen_inputs_unchanged(tmp_path: Path) -> None:
    workflow = (ROOT / ".github/workflows/build.yml").read_text()
    match = re.search(
        r"(?m)^      - name: Stage verified distributions for PyPI\n"
        r"(?:(?:^        .*\n)|(?:^\n))*?^        run: \|\n"
        r"((?:^          .*\n|^\n)+)",
        workflow,
    )
    assert match is not None, "The uploader needs a separate verified input copy"
    stage = workflow.split("      - name: Stage verified distributions for PyPI\n", 1)[
        1
    ].split("\n      - ", 1)[0]
    assert "if: steps.upload.outputs.pypi_upload == 'true'" in stage
    assert "working-directory: ${{ github.workspace }}" in stage
    assert workflow.index("phase: check-upload") < workflow.index(
        "Stage verified distributions for PyPI"
    )
    uploader = workflow.split("uses: pypa/gh-action-pypi-publish@", 1)[1].split(
        "\n      - ", 1
    )[0]
    assert "packages-dir: pypi-dist/" in uploader
    script = textwrap.dedent(match.group(1))
    original = tmp_path / "dist"
    original.mkdir()
    frozen = {
        "example-1.0-py3-none-any.whl": b"tested wheel",
        "example-1.0.tar.gz": b"tested sdist",
    }
    for name, data in frozen.items():
        (original / name).write_bytes(data)
    result = subprocess.run(
        ["bash", "-euo", "pipefail", "-c", script],
        cwd=tmp_path,
        env={**os.environ, "GITHUB_WORKSPACE": str(tmp_path)},
        capture_output=True,
        check=False,
    )
    assert result.returncode == 0, result.stderr
    staging = tmp_path / "pypi-dist"
    assert {p.name: p.read_bytes() for p in staging.iterdir()} == frozen
    for name in frozen:
        (staging / (name + ".publish.attestation")).write_bytes(
            b"generated PyPI sidecar"
        )
    assert {p.name: p.read_bytes() for p in original.iterdir()} == frozen
    before_retry = {p.name: p.read_bytes() for p in staging.iterdir()}
    retry = subprocess.run(
        ["bash", "-euo", "pipefail", "-c", script],
        cwd=tmp_path,
        env={**os.environ, "GITHUB_WORKSPACE": str(tmp_path)},
        capture_output=True,
        check=False,
    )
    assert retry.returncode != 0
    assert {p.name: p.read_bytes() for p in staging.iterdir()} == before_retry
    assert {p.name: p.read_bytes() for p in original.iterdir()} == frozen


if __name__ == "__main__":
    test_release_workflow_preserves_identity_gates_and_same_run_artifacts()
    test_planned_jobs_follow_the_plan()
    test_only_pull_requests_and_the_queue_leave_out_armv7l()
    test_pushes_to_main_cancel_no_weekly_or_manual_run()
    test_pyproject_keeps_native_portable_matrix()
    with TemporaryDirectory() as directory:
        test_upload_sidecars_leave_frozen_inputs_unchanged(Path(directory))
    print("6 shared publication contracts passed")
