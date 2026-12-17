"""The installed package carries libaubio once, inside the extension module.

The extension links libaubio statically (python/meson.build), so a shared
libaubio, its headers or its pkg-config file in the wheel are a second copy of
the library (0.4.13's linux wheels shipped a 33.6 MB libaubio.so beside a
33.7 MB _aubio.so) or files no Python user can use.
"""

import re
from importlib import metadata

import pytest

DIST = "aubio-ledfx"


def installed_files():
    try:
        files = metadata.files(DIST)
    except metadata.PackageNotFoundError:
        files = None
    if not files:
        pytest.skip(DIST + " is not installed with a RECORD (source tree run)")
    return [str(f).replace("\\", "/") for f in files]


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
