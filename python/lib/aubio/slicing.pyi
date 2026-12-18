"""Type stubs for aubio.slicing: cut a sound file into slices."""

from collections.abc import Sequence

def slice_source_at_stamps(
    source_file: str,
    timestamps: Sequence[int],
    timestamps_end: Sequence[int] | None = None,
    output_dir: str | None = None,
    samplerate: int = 0,
    hopsize: int = 256,
    create_first: bool = False,
) -> None: ...
