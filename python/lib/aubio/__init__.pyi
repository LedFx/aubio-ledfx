"""Type stubs for the aubio package: the C extension's classes and functions
(aubio._aubio), the MIDI conversions (aubio.midiconv), slicing
(aubio.slicing) and fvec."""

from typing import Any, Final

import numpy as np
from numpy.typing import ArrayLike, NDArray

from . import midiconv as midiconv, slicing as slicing
from ._aubio import *
from ._aubio import __version__ as __version__
from .midiconv import *
from .slicing import *

version: Final[str]

class fvec(np.ndarray[Any, np.dtype[np.float32]]):
    """fvec(input_arg=1024): a 1-D array of float_type. Making one gives a
    plain numpy array, not an fvec: annotate vectors as
    numpy.typing.NDArray[numpy.float32]."""

    def __new__(  # type: ignore[misc]
        cls, input_arg: int | ArrayLike = 1024
    ) -> NDArray[np.float32]: ...
