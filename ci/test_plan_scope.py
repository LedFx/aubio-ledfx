"""What a change of uv.lock or pyproject.toml makes CI run (ci/plan_scope.py)."""

import re
import subprocess
from pathlib import Path

from plan_scope import scope

ROOT = Path(__file__).resolve().parents[1]
NOTHING: set[str] = set()
EVERYTHING = {"all", "macos"}


def files_at(commit: str) -> tuple[str, str]:
    """pyproject.toml and uv.lock as they were in a commit."""
    pyproject, lock = (
        subprocess.run(
            ["git", "show", f"{commit}:{name}"],
            cwd=ROOT,
            check=True,
            capture_output=True,
            text=True,
            encoding="utf-8",
        ).stdout
        for name in ("pyproject.toml", "uv.lock")
    )
    return pyproject, lock


def scope_of(commit: str) -> set[str]:
    return scope(files_at(f"{commit}^"), files_at(commit))


# main after #217: the files that the made-up changes below start from.
BASE = files_at("adc1fe56")


def scope_after(*edits: tuple[int, str, str]) -> set[str]:
    """The scope of BASE with a text replaced in file 0 (pyproject) or 1 (lock)."""
    files = list(BASE)
    for index, old, new in edits:
        assert old in files[index], f"the example has no {old!r}"
        files[index] = files[index].replace(old, new)
    return scope(BASE, (files[0], files[1]))


def bump(package: str) -> tuple[int, str, str]:
    """An edit that gives a package of the lock file another version."""
    found = re.search(rf'name = "{package}"\nversion = "[^"]+"', BASE[1])
    assert found is not None, package
    return 1, found[0], f'name = "{package}"\nversion = "99"'


def test_updates_from_the_history() -> None:
    # ruff 0.17.7 (#196): the lint job, which always runs, is its only user.
    assert scope_of("ed8081f62994b434e2f58fb942b85f257a271200") == NOTHING
    # pyrefly 1.5.3 (#195) and 1.5.2 (#167): the typing job runs it too.
    assert scope_of("e583f867757ca2302680fea3f723d920b29a4d9d") == {"typing"}
    assert scope_of("3fc82e61") == {"typing"}
    # Lock file maintenance that only sorted the resolution markers (#198).
    assert scope_of("69d10a678c89d4eb485ada69ad61e3b5f75b2b5f") == NOTHING
    # Lock file maintenance that moved meson and pygments, pytest's (#192).
    assert scope_of("bfaab4f7") == {"all"}
    # ... numpy, packaging and others (#100).
    assert scope_of("132fae24") == {"all"}
    # cibuildwheel 4.3.5 (#92).
    assert scope_of("c9b16bbd") == {"all"}
    # A new dependency group, with much that others need too (#204).
    assert scope_of("c3a84107") == {"all", "docs"}
    # Another new one, for gcovr (#211).
    assert scope_of("bd93ae3e") == {"all", "coverage"}
    # Sphinx on one Python only, which gave every package other markers (#217).
    assert scope_of("adc1fe56") == {"all", "docs"}
    # The build requirements, and cibuildwheel's table for Linux (#163).
    assert scope_of("4131816f") == {"all", "linux"}


def test_build_and_test_packages_build_everything() -> None:
    assert scope_after(bump("numpy")) == {"all"}
    for package in ("cibuildwheel", "meson-python", "ninja", "pytest", "pluggy"):
        assert scope_after(bump(package)) == {"all"}, package
    assert scope_after((0, '"numpy>=2.0"]', '"numpy>=2.1"]')) == {"all"}
    # Together with a lint tool.
    assert scope_after(bump("ruff"), bump("numpy")) == {"all"}


def test_what_only_the_type_checkers_need_runs_the_typing_job() -> None:
    for package in ("mypy", "librt", "pyrefly"):
        assert scope_after(bump(package)) == {"typing"}, package


def test_what_only_sphinx_needs_runs_the_documentation_job() -> None:
    for package in ("sphinx", "babel"):
        assert scope_after(bump(package)) == {"docs"}, package
    assert scope_after((0, '"sphinx>=9"', '"sphinx>=9.1"')) == {"docs"}
    # The Python that the manual is built with; the lock file has it, too.
    newer = ('docs = { requires-python = ">=3.14"', 'docs = { requires-python = ">=3.15"')
    locked = ('docs = ">=3.14"', 'docs = ">=3.15"')
    assert scope_after((0, *newer)) == scope_after((1, *locked)) == {"docs"}
    # Another group's Python can change what builds and tests.
    typing = (0, "docs = { requires", 'typing = { requires-python = ">=3.12" }\ndocs = { requires')
    assert scope_after(typing) == {"all"}
    # Its pygments is pytest's too.
    assert scope_after(bump("pygments")) == {"all"}


def test_what_only_gcovr_needs_runs_the_coverage_job() -> None:
    for package in ("gcovr", "lxml"):
        assert scope_after(bump(package)) == {"coverage"}, package
    # Sphinx needs jinja2, too.
    assert scope_after(bump("jinja2")) == {"coverage", "docs"}
    assert scope_after((0, 'filter = ["src/", ', 'filter = [')) == {"coverage"}


def test_what_only_clang_tidy_needs_runs_the_c_tests() -> None:
    pyproject, lock = BASE
    # The group is newer than BASE. The typing group has meson, too.
    group = 'clang-tidy = ["clang-tidy==23.1.6", "meson>=1.9.0"]\n'
    needs = 'clang-tidy = [{ name = "clang-tidy" }, { name = "meson" }]\n'
    package = '\n[[package]]\nname = "clang-tidy"\nversion = "23.1.6"\nsource = {}\n'
    pyproject = pyproject.replace("\ndocs = [", "\n" + group + "docs = [")
    for table in ("dev-dependencies", "metadata.requires-dev"):
        header = f"[package.{table}]\n"
        assert header in lock
        lock = lock.replace(header, header + needs)
    before = (pyproject, lock + package)
    assert scope(BASE, before) == {"all", "clang-tidy"}

    newer = package.replace("23.1.6", "23.1.7")
    assert scope(before, (pyproject, lock + newer)) == {"clang-tidy"}
    pinned = pyproject.replace("clang-tidy==23.1.6", "clang-tidy==23.1.7")
    assert pinned != pyproject
    assert scope(before, (pinned, lock + newer)) == {"clang-tidy"}
    _, old, new = bump("meson")
    assert scope(before, (pyproject, lock.replace(old, new) + package)) == {"all"}


def test_what_only_clang_format_needs_runs_the_lint_job() -> None:
    pyproject, lock = BASE
    # It is newer than BASE.
    dev = 'dev = ["clang-format==23.1.8", '
    assert 'dev = ["' in pyproject
    pyproject = pyproject.replace("dev = [", dev, 1)
    needs = '    { name = "clang-format" },\n'
    ruff = 'dev = [\n    { name = "ruff" },\n'
    assert ruff in lock
    lock = lock.replace(ruff, ruff + needs)
    header = "[package.metadata.requires-dev]\n"
    ruff = 'dev = [{ name = "ruff", '
    assert header in lock and ruff in lock
    lock = lock.replace(ruff, 'dev = [{ name = "clang-format" }, { name = "ruff", ')
    package = '\n[[package]]\nname = "clang-format"\nversion = "23.1.8"\nsource = {}\n'
    before = (pyproject, lock + package)
    after = (
        pyproject.replace("clang-format==23.1.8", "clang-format==23.1.9"),
        lock + package.replace("23.1.8", "23.1.9"),
    )
    assert scope(before, after) == NOTHING


def test_a_package_shared_with_a_build_builds_everything() -> None:
    pyproject, lock = BASE
    # mypy needs librt: let pytest need it too. pytest needs pluggy: ruff too.
    pytest_needs = '    { name = "pluggy" },\n'
    ruff = bump("ruff")[1]
    for package, old, new in (
        ("librt", pytest_needs, pytest_needs + '    { name = "librt" },\n'),
        ("pluggy", ruff, ruff + '\ndependencies = [{ name = "pluggy" }]'),
    ):
        assert old in lock
        before = lock.replace(old, new)
        _, old, new = bump(package)
        after = before.replace(old, new)
        assert scope((pyproject, before), (pyproject, after)) == {"all"}, package


def test_a_package_that_nothing_needs_builds_everything() -> None:
    pyproject, lock = BASE
    stray = '\n[[package]]\nname = "stray"\nversion = "1"\nsource = { virtual = "x" }\n'
    assert scope(BASE, (pyproject, lock + stray)) == {"all"}
    newer = stray.replace('"1"', '"2"')
    assert scope((pyproject, lock + stray), (pyproject, lock + newer)) == {"all"}


def test_a_tool_is_known_by_its_group() -> None:
    # An unknown tool, and a known one where the wheels are built.
    assert scope_after((0, 'dev = ["ruff', 'dev = ["codespell", "ruff')) == {"all"}
    wheel_build = (0, 'wheel-build = ["', 'wheel-build = ["ruff", "')
    assert scope_after(wheel_build) == {"all"}


def test_settings() -> None:
    assert scope_after((0, 'select = ["E9", ', 'select = ["E9", "B", ')) == NOTHING
    # The typing job reads pyrefly's settings, too.
    assert scope_after((0, 'preset = "strict"', 'preset = "legacy"')) == {"typing"}
    for old, new in (
        ("build-verbosity = 1", "build-verbosity = 2"),
        ('    { file = "VERSION" },', ""),  # [tool.uv]
        ("--tags=python-runtime", "--tags=runtime"),  # [tool.meson-python]
        ('runner = "windows-latest"', 'runner = "windows-2025"'),  # release-ci's
    ):
        assert scope_after((0, old, new)) == {"all"}, old
    assert scope_after((0, "--vsenv", "--other")) == {"windows"}
    both = scope_after((0, "--vsenv", "--other"), bump("pyrefly"))
    assert both == {"windows", "typing"}
    assert scope_after((0, '"manylinux_2_31"', '"manylinux_2_35"')) == {"linux"}
    assert scope_after((1, 'requires-python = ">=3.11"', "")) == {"all"}


def test_unreadable_files_build_everything() -> None:
    pyproject, lock = BASE
    for broken in ("", "not = [toml", "package = 1", "tool = 1"):
        assert scope((broken, lock), BASE) == EVERYTHING
        assert scope((pyproject, broken), BASE) == EVERYTHING
        assert scope(BASE, (pyproject, broken)) == EVERYTHING


if __name__ == "__main__":
    tests = [test for name, test in list(globals().items()) if name.startswith("test_")]
    for test in tests:
        test()
    print(f"{len(tests)} plan scope tests passed")
