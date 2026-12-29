// gain in dB of the filter at freq, measured on a steady sine. Include it
// after aubio.h and utils_tests.h.
static smpl_t gain_db(aubio_filter_t *f, uint_t samplerate, smpl_t freq) {
  uint_t i, n = samplerate;
  fvec_t *v = new_fvec(n);
  smpl_t in = 0., out = 0.;
  for (i = 0; i < n; i++) {
    v->data[i] = (smpl_t)sin(2. * M_PI * freq * i / samplerate);
    if (i >= n / 2)
      in += v->data[i] * v->data[i];
  }
  aubio_filter_do_reset(f);
  aubio_filter_do(f, v);
  for (i = n / 2; i < n; i++)
    out += v->data[i] * v->data[i];
  del_fvec(v);
  return (smpl_t)(10. * log10(out / in));
}
