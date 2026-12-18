"""Type stubs for aubio.slicing: cut a sound file into slices."""

# Lists, not any sequence: the function concatenates them with lists.
# timestamps_end may hold a float: aubio's cut command ends the last slices
# with 1e120, past any end of file.
def slice_source_at_stamps(
    source_file: str,
    timestamps: list[int],
    timestamps_end: list[int] | list[float] | None = None,
    output_dir: str | None = None,
    samplerate: int = 0,
    hopsize: int = 256,
    create_first: bool = False,
) -> None: ...
