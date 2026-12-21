"""What the export scripts of aubio's learned models share (2026-12-20).

- cheader: the C weight headers (float literals, arrays, the provenance
  comment, the aubio_nn_*_t tables of src/nn/nn.h);
- trees: LightGBM boosters flattened to the arrays of aubio_nn_trees_t, and
  run as src/nn/nn.c runs them;
- reference: the dense and GRU layers in numpy float32, as the parity
  fixtures compute them;
- fixture: the test signals' noise and the fixture headers of the C tests.

Each script puts this directory's parent (scripts/) on sys.path and imports
``nn.cheader`` and the others from there.
"""
