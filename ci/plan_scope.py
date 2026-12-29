"""Tells CI's Plan job what a change of pyproject.toml or uv.lock can affect.

    python3 ci/plan_scope.py FOLDER_WITH_THE_OLD_FILES

compares the two files there with those of the current directory and prints any
of these words: "all" (whatever builds or tests), "linux", "windows", "macos"
(that platform's wheels), "typing", "coverage" and "docs" (the Typing, Coverage
and Documentation jobs), "clang-tidy" (the C tests, as its job runs with them).
Nothing at all means that the lint job, which always runs, is enough.

Only a change that touches nothing but the tools below is let off. A tool this
file doesn't know, a package that a build needs too, or a file it can't read
counts as "all". ci/test_plan_scope.py tries it on updates from the history; it
needs a clone with the full history.
"""

import re
import sys
import tomllib
from collections.abc import Mapping
from pathlib import Path
from typing import NotRequired, TypedDict

# The tools that no build, test or wheel uses, by their dependency group. The
# groups have a job of the same name; only for "dev" the lint job is enough.
TOOLS = {
    "dev": {"clang-format", "ruff"},
    "typing": {"mypy", "pyrefly"},
    "coverage": {"gcovr"},
    "docs": {"sphinx"},
    "clang-tidy": {"clang-tidy"},
}
PLATFORMS = ("linux", "windows", "macos")

Parts = Mapping[str, object]


class Requirement(TypedDict):
    name: str


# What needed_by reads of a package in uv.lock.
Package = TypedDict(
    "Package",
    {
        "name": str,
        "dependencies": NotRequired[list[Requirement]],
        "optional-dependencies": NotRequired[dict[str, list[Requirement]]],
    },
)


def split_pyproject(text: str) -> tuple[Parts, Parts]:
    """What only one platform's wheels or one group's tools use, and the rest."""
    data = tomllib.loads(text)
    tool = data["tool"]
    tool.pop("ruff", None)
    parts = {name: tool["cibuildwheel"].pop(name, None) for name in PLATFORMS}
    for group, tools in TOOLS.items():
        requirements = data["dependency-groups"].get(group, [])
        parts[group] = [
            item
            for item in requirements
            if isinstance(item, str) and re.split(r"[^\w.-]", item)[0] in tools
        ]
        requirements[:] = [item for item in requirements if item not in parts[group]]
    parts["typing"].append(tool.pop("pyrefly", None))
    parts["coverage"].append(tool.pop("gcovr", None))
    # Only the documentation is built with this group and its Python.
    pythons = tool.get("uv", {}).get("dependency-groups", {})
    parts["docs"].append(pythons.pop("docs", None))
    return parts, data


def needed_by(roots: set[str], packages: list[Package]) -> set[str]:
    """The names of the roots and of everything they depend on."""
    found: set[str] = set()
    waiting = list(roots)
    while waiting:
        name = waiting.pop()
        if name in found:
            continue
        found.add(name)
        for package in packages:
            if package["name"] == name:
                lists = [package.get("dependencies", [])]
                lists += package.get("optional-dependencies", {}).values()
                waiting += [item["name"] for items in lists for item in items]
    return found


def split_lock(text: str) -> tuple[Parts, Parts]:
    """The packages that only one group's tools need, and the rest."""
    data = tomllib.loads(text)
    packages = data["package"]
    (project,) = (p for p in packages if p["source"].get("editable") == ".")
    tools_of: dict[str, set[str]] = {group: set() for group in TOOLS}
    for groups in (project["dev-dependencies"], project["metadata"]["requires-dev"]):
        for group, tools in TOOLS.items():
            items = groups.get(group, [])
            tools_of[group] |= {item["name"] for item in items if item["name"] in tools}
            items[:] = [item for item in items if item["name"] not in tools]
    docs_python = project.get("group-requires-python", {}).pop("docs", None)
    # uv writes the same markers in another order from one version to the next.
    for table in (data, *packages):
        table.get("resolution-markers", []).sort()

    others = {project["name"]}
    for items in project["dev-dependencies"].values():
        others |= {item["name"] for item in items}
    builds = needed_by(others, packages)
    only = {group: needed_by(tools_of[group], packages) - builds for group in TOOLS}
    parts = {
        group: [p for p in packages if p["name"] in names]
        for group, names in only.items()
    }
    parts["docs"].append(docs_python)
    # A package that nothing here needs stays in the rest.
    data["package"] = [p for p in packages if not any(p in q for q in parts.values())]
    return parts, data


def scope(old: tuple[str, str], new: tuple[str, str]) -> set[str]:
    """What differs between two pairs of pyproject.toml and uv.lock."""
    words = set()
    try:
        for split, before, after in zip((split_pyproject, split_lock), old, new):
            old_parts, old_rest = split(before)
            new_parts, new_rest = split(after)
            words |= {name for name in old_parts if old_parts[name] != new_parts[name]}
            if old_rest != new_rest:
                words.add("all")
    except (AttributeError, LookupError, TypeError, ValueError) as error:
        print(f"building everything: {error!r}", file=sys.stderr)
        return {"all", "macos"}
    return words - {"dev"}


def main() -> None:
    old, new = (
        (
            (folder / "pyproject.toml").read_text(encoding="utf-8"),
            (folder / "uv.lock").read_text(encoding="utf-8"),
        )
        for folder in (Path(sys.argv[1]), Path())
    )
    print(*sorted(scope(old, new)))


if __name__ == "__main__":
    main()
