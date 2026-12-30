"""Consumer authority remains explicit around the pinned shared transaction."""

import json
import os
import re
import subprocess
import textwrap
import tomllib
from pathlib import Path
from tempfile import TemporaryDirectory

from ci_passed import Wheel, wheel_job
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

    plan, gate = job("plan"), job("ci-passed")
    needs = re.search(r"\n    needs: \[plan, (.+)\]\n", gate)
    assert needs is not None
    gating = needs[1].split(", ")
    planned = {"lint", "c-tests", "sanitizers", "clang-tidy", "typing", "docs"}
    planned |= {"python-double", "build-sdist", "build-wheels"}
    assert set(gating) == planned
    # The gate (ci/ci_passed.py) holds each result against the answer under the
    # job's own name, and knows the wheels of each platform by their jobs' names.
    assert "NEEDS: ${{ toJSON(needs) }}" in gate and "if: always()" in gate
    assert gate.rstrip().endswith('\n          python3 ci/ci_passed.py "$jobs"')
    wheel: Wheel = {
        "platform": "",
        "runner": "${{ matrix.runner }}",
        "arch": "${{ matrix.arch }}",
    }
    assert f"name: {wheel_job(wheel)}\n" in job("build-wheels")
    # Coverage only informs, so nothing may wait for it.
    assert "coverage" not in gate
    for name in [*gating, "coverage"]:
        text = " ".join(job(name).split())
        condition = f"needs.plan.outputs.{name} == 'true' "
        if name != "lint":
            condition = (
                "if: >- !cancelled() && (needs.lint.result == 'success' || "
                f"needs.plan.outputs.lint == 'false') && {condition}"
            )
        assert condition + "runs-on:" in text, name
        assert f"\n      {name}: ${{{{ steps.plan.outputs.{name} }}}}\n" in plan, name
        assert f'"{name}=$' in plan, name
        assert ("continue-on-error" in text) == (name == "coverage"), name
    # On main the plan leaves out what passed in the merge queue, by these names.
    for name, asked in {
        "lint": 'ran "Lint"',
        "clang-tidy": 'ran "clang-tidy"',
        "typing": 'ran "Typing (stubtest, pyrefly)"',
        "c-tests": r'"C tests (\(.name))"',
        "build-wheels": r'"Wheels (\(.runner) \(.arch))"',
    }.items():
        shown = re.sub(r"\\\(\.(\w+)\)", r"${{ matrix.\1 }}", asked).split('"')[1]
        assert asked in plan and f"name: {shown}\n" in job(name) + "\n", name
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


def test_the_merge_queue_leaves_out_only_what_it_means_to() -> None:
    workflow = (ROOT / ".github/workflows/build.yml").read_text()
    plan = workflow.split("\n  plan:\n", 1)[1].split("\n  lint:\n", 1)[0]
    # They run whenever the C tests do. Only a version-only release leaves them
    # out, and the merge queue the sanitizers: "CI passed" believes the plan.
    assert "sanitizers=$c_tests clang_tidy=$c_tests" in plan
    bump = plan.split('if [[ "$VERSION_SCOPE" == true && "$ABI_CHANGED" == false ', 1)[1]
    bump = bump.split("\n          fi\n", 1)[0]
    queue = plan.split('if [[ "$EVENT" == merge_group ]]; then\n', 1)[1]
    queue, main = queue.split("\n          elif ", 1)
    assert plan.count("sanitizers=false") == 2
    assert "sanitizers=false" in bump and "sanitizers=false" in queue
    assert plan.count("clang_tidy=false") == 2
    assert "clang_tidy=false" in bump and "clang_tidy=false" in main
    # A build that the queue asks for under a wrong name would drop out unseen.
    builds = re.search(r"<<'JSON'\n(.+?)\n +JSON\n", plan, re.DOTALL)
    assert builds is not None
    names = {build["name"] for build in json.loads(builds[1])}
    assert set(re.findall(r'\.name == "([^"]+)"', queue)) == {"release"} <= names
    config = tomllib.loads((ROOT / "pyproject.toml").read_text())
    rows = config["tool"]["release-ci"]["targets"]
    asked = re.findall(r'\.platform == "(\w+)" and \.arch == "(\w+)"', queue)
    assert set(asked) == {("linux", "x86_64"), ("windows", "AMD64")}
    assert set(asked) <= {(row["platform"], row["arch"]) for row in rows}
    # On main only a job that succeeded in the queue is left out.
    assert '.jobs[] | select(.conclusion == "success") | .name' in main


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


def test_the_abi3_wheel_is_for_the_oldest_python_supported() -> None:
    # Else pip would build from source on the Pythons that it leaves out.
    config = tomllib.loads((ROOT / "pyproject.toml").read_text())
    oldest = config["project"]["requires-python"].removeprefix(">=")
    module = (ROOT / "python/meson.build").read_text()
    assert re.findall(r"^  limited_api: .*'(3\.\d+)',$", module, re.MULTILINE) == [oldest]
    assert config["tool"]["cibuildwheel"]["build"][0] == f"cp{oldest.replace('.', '')}-*"
    assert config["tool"]["meson-python"]["limited-api"] is True


def test_workflows_install_nothing_beside_the_lock_file() -> None:
    # A package asked for by its name comes in whatever version is new that day.
    by_name = re.compile(
        r"\b(uvx|pipx|uv tool) |\buv run .*--with|\bpip3? (.* )?install "
    )
    # The checkout itself, with build tools that are already there.
    checkout = re.compile(
        r'uv pip install -q --python "\$venv/bin/python" --no-build-isolation'
        r'( -C\S+)* (\.|"\$source")'
    )
    found = []
    for path in sorted((ROOT / ".github/workflows").glob("*.y*ml")):
        for line in path.read_text().replace("\\\n", " ").splitlines():
            command = " ".join(line.split())
            if command.startswith("#") or by_name.search(command) is None:
                continue
            if checkout.fullmatch(command) is None:
                found.append(f"{path.name}: {command}")
    assert not found, "\n".join(found)


def test_the_wheels_and_the_sdist_are_built_with_locked_tools() -> None:
    config = tomllib.loads((ROOT / "pyproject.toml").read_text())

    def names(requirements: list[str]) -> set[str]:
        return {re.split(r"[^\w.-]", requirement)[0] for requirement in requirements}

    tools = names(config["dependency-groups"]["build-tools"])
    assert tools >= names(config["build-system"]["requires"]) | {"meson", "ninja"}

    # Without isolation a wheel is built with what before-build installed.
    export = "uv export -q --frozen --only-group build-tools"
    cibuildwheel = config["tool"]["cibuildwheel"]
    platforms = [value for value in cibuildwheel.values() if isinstance(value, dict)]
    tables = [cibuildwheel, *platforms, *cibuildwheel["overrides"]]
    assert [table["before-build"] for table in tables if "before-build" in table] == [
        f"{export} | uv pip install -r -",
        f"{export} --no-emit-package numpy --no-hashes | pip install -r /dev/stdin"
        " && sh {project}/ci/armv7l-numpy.sh",
    ]
    # Where the abi3 wheel is only tested, before-build doesn't run.
    assert [table["before-test"] for table in tables if "before-test" in table] == [
        "sh {project}/ci/armv7l-numpy.sh"
    ]
    frontends = [table["build-frontend"] for table in tables if "build-frontend" in table]
    assert frontends == [
        {"name": "build[uv]", "args": ["--no-isolation"]},
        {"name": "pip", "args": ["--no-build-isolation"]},
    ]

    # armv7l: numpy is compiled, and its versions are not in uv.lock.
    (armv7l,) = (table for table in tables if "armv7l" in table.get("select", ""))
    constraints = armv7l["environment"]["PIP_CONSTRAINT"]
    assert constraints == "/project/ci/armv7l-constraints.txt"
    lines = (ROOT / "ci/armv7l-constraints.txt").read_text().splitlines()
    pins = [line for line in lines if line and not line.startswith("#")]
    exact = r'numpy==\d+\.\d+\.\d+ ; python_version (>=|<) "3\.\d+"'
    assert pins and all(re.fullmatch(exact, line) for line in pins), pins
    script = (ROOT / "ci/armv7l-numpy.sh").read_text()
    assert re.findall(r"^ *pip install (?!-q --no-index).+", script, re.MULTILINE) == [
        'pip install "numpy>=2.0"'
    ]

    workflow = (ROOT / ".github/workflows/build.yml").read_text()
    sdist = workflow.split("\n  build-sdist:\n", 1)[1].split("\n  build-wheels:\n", 1)[0]
    commands = [" ".join(line.split()) for line in sdist.splitlines()]
    assert "CIBW_" not in workflow  # it would overrule pyproject.toml
    file = '"$RUNNER_TEMP/build-tools.txt"'
    assert f"{export} -o {file}" in commands
    assert [line for line in commands if "uv build" in line] == [
        f"uv build --sdist --python 3.12 --build-constraints {file} --require-hashes"
    ]


def test_a_change_of_the_c_reference_script_builds_only_the_documentation() -> None:
    workflows = ROOT / ".github/workflows"
    for name in ("build.yml", "pages.yml"):
        lines = (workflows / name).read_text().splitlines()
        code = "\n".join(line for line in lines if not line.lstrip().startswith("#"))
        # The whole line: nothing after it may hide a failure.
        assert re.search(
            r'\n +run: sh ci/c-reference\.sh "\$RUNNER_TEMP/html"\n', code
        ), f"{name} doesn't run ci/c-reference.sh"
        assert "doxygen" not in code.lower(), f"{name}: that is the script's work"
    # The plan's loop over the changed files, with what it starts from.
    workflow = (workflows / "build.yml").read_text()
    match = re.search(
        r'\n( +build_all\(\) .+\n(?:.*\n)*? +done <<< "\$files"\n)', workflow
    )
    assert match is not None
    answers = ("c_tests", "linux", "windows", "macos", "docs", "coverage", "typing")
    script = (
        "".join(f"{answer}=false\n" for answer in answers)
        + 'scope=""\n'
        + textwrap.dedent(match[1])
        + f'echo {" ".join(f"{answer}=${answer}" for answer in answers)} "$scope"'
    )

    def built(path: str) -> set[str]:
        plan = subprocess.run(
            ["bash", "-euo", "pipefail", "-c", script],
            env={**os.environ, "files": path},
            capture_output=True,
            check=True,
            text=True,
        )
        words = plan.stdout.split()
        return {word.removesuffix("=true") for word in words if "=false" not in word}

    assert built("ci/c-reference.sh") == {"docs"}
    assert {"c_tests", "linux", "windows"} <= built("some/unknown.file")


def test_upload_sidecars_leave_frozen_inputs_unchanged() -> None:
    with TemporaryDirectory() as directory:
        tmp_path = Path(directory)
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
    tests = [test for name, test in list(globals().items()) if name.startswith("test_")]
    for test in tests:
        test()
    print(f"{len(tests)} shared publication contracts passed")
