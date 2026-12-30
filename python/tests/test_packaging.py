"""The installed package carries libaubio once, inside the extension module.

The extension links libaubio statically (python/meson.build), so a shared
libaubio, its headers or its pkg-config file in the wheel are a second copy of
the library (0.4.13's linux wheels shipped a 33.6 MB libaubio.so beside a
33.7 MB _aubio.so) or files no Python user can use.
"""

import json
import os
import re
import sys
import sysconfig
from importlib import metadata

import pytest

DIST = "aubio-ledfx"


def installed() -> metadata.Distribution:
    try:
        dist = metadata.distribution(DIST)
    except metadata.PackageNotFoundError:
        pytest.skip(DIST + " is not installed (source tree run)")
    # An editable install (pip install -e) records a loader, not the package
    # files: the extension stays in the build directory (PEP 610).
    direct_url = dist.read_text("direct_url.json")
    if direct_url and json.loads(direct_url).get("dir_info", {}).get("editable"):
        pytest.skip(DIST + " is an editable install: no wheel contents to check")
    if not dist.files:
        pytest.skip(DIST + " is installed without a RECORD")
    return dist


def installed_files() -> list[str]:
    return [str(f).replace("\\", "/") for f in installed().files or []]


def test_no_shared_libaubio():
    # libaubio.so.5, libaubio.5.dylib, aubio.dll / libaubio.dll
    shared = re.compile(r"(^|/)(lib)?aubio([.-][^/]*)?\.(so|dylib|dll)(\.[0-9.]+)?$")
    assert [f for f in installed_files() if shared.search(f)] == []


def test_no_c_development_files():
    dev = [f for f in installed_files() if f.endswith((".h", ".pc", ".a", ".lib"))]
    assert dev == []


def test_extension_module_is_installed():
    # On Windows a module for the stable ABI has no tag in its name: _aubio.pyd
    ext = re.compile(r"^aubio/_aubio(\.[^/]*)?\.(so|pyd)$")
    assert len([f for f in installed_files() if ext.search(f)]) == 1


def test_wheel_is_for_every_later_python() -> None:
    """One wheel for all Pythons with a GIL, and one for each without

    The first number is the Python that built it: 3.11 for the wheels on PyPI.
    """
    tag = re.search(r"^Tag: cp3(\d+)-(\w+)-", installed().read_text("WHEEL") or "", re.M)
    assert tag is not None
    minor = sys.version_info.minor
    if sysconfig.get_config_var("Py_GIL_DISABLED"):
        assert tag.groups() == (str(minor), f"cp3{minor}t")
    elif tag[2] != "abi3" and "CIBUILDWHEEL" not in os.environ:
        pytest.skip("built with -Dpython.allow_limited_api=false")
    else:
        assert tag[2] == "abi3"
        assert 11 <= int(tag[1]) <= minor


def test_type_stubs_are_installed():
    """PEP 561: py.typed and the stubs, beside the modules they describe"""
    files = installed_files()
    for name in ("py.typed", "__init__.pyi", "_aubio.pyi", "midiconv.pyi"):
        assert "aubio/" + name in files, name
