"""The installed package carries libaubio once, inside the extension module.

The extension links libaubio statically (python/meson.build), so a shared
libaubio, its headers or its pkg-config file in the wheel are a second copy of
the library (0.4.13's linux wheels shipped a 33.6 MB libaubio.so beside a
33.7 MB _aubio.so) or files no Python user can use.
"""

import json
import re
from importlib import metadata

import pytest

DIST = "aubio-ledfx"


def installed_files():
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
    return [str(f).replace("\\", "/") for f in dist.files]


def test_no_shared_libaubio():
    # libaubio.so.5, libaubio.5.dylib, aubio.dll / libaubio.dll
    shared = re.compile(r"(^|/)(lib)?aubio([.-][^/]*)?\.(so|dylib|dll)(\.[0-9.]+)?$")
    assert [f for f in installed_files() if shared.search(f)] == []


def test_no_c_development_files():
    dev = [f for f in installed_files() if f.endswith((".h", ".pc", ".a", ".lib"))]
    assert dev == []


def test_extension_module_is_installed():
    ext = re.compile(r"^aubio/_aubio\.[^/]*(\.so|\.pyd)$")
    assert [f for f in installed_files() if ext.search(f)] != []


def test_type_stubs_are_installed():
    """PEP 561: py.typed and the stubs, beside the modules they describe"""
    files = installed_files()
    for name in ("py.typed", "__init__.pyi", "_aubio.pyi", "midiconv.pyi", "slicing.pyi"):
        assert "aubio/" + name in files, name
