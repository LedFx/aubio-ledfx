/* What the constructors do when memory runs out.
 *
 * Each case below makes an object, uses it and deletes it. It runs with
 * enough memory first, then again and again: with the 1st allocation failing,
 * the 2nd, the 3rd and so on, once with only that one failing and once with
 * all the later ones failing too. Every time the constructor must either
 * return NULL and keep no memory, or return an object that gives the same
 * results as the one made with enough memory (an fft can do without pffft).
 * A setter that allocates must either work, or fail and leave the object
 * giving the same results as before.
 *
 * The linker makes the allocations fail: with --wrap=calloc, a call to calloc
 * in the static libaubio goes to __wrap_calloc below. Nothing in the library
 * knows about it. Linkers that have no --wrap skip this test
 * (tests/meson.build).
 *
 * Each case runs in a process of its own, so that a crash in one of them
 * doesn't hide the others.
 */

#define AUBIO_UNSTABLE 1
#include "aubio.h"
#include "tempo/beatnn.h"
#include "tempo/livebeat_model.h"
#include "utils_tests.h"
#include <limits.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef HAVE_FFTW3
#include <fftw3.h>
#endif

#define WIN 256
#define HOP 128
#define RATE 8000

static uint_t calls = 0;     /* allocations so far */
static uint_t fail_from = 0; /* the first one to fail, 0 for none */
static uint_t fail_to = 0;   /* the last one to fail */
static sint_t live = 0;      /* allocated and not freed yet */
static uint_t errors = 0;    /* logged so far */
static uint_t messages = 0;  /* the same, with the warnings */
static uint_t in_reset = 0;  /* allocations that a reset made: there are none */

static int fails(void) {
  calls++;
  return calls >= fail_from && calls <= fail_to;
}

static void *counted(void *p) {
  if (p)
    live++;
  return p;
}

void *__real_malloc(size_t size);
void *__real_calloc(size_t n, size_t size);
void __real_free(void *p);
void *__wrap_malloc(size_t size);
void *__wrap_calloc(size_t n, size_t size);
void __wrap_free(void *p);

void *__wrap_malloc(size_t size) {
  return fails() ? NULL : counted(__real_malloc(size));
}

void *__wrap_calloc(size_t n, size_t size) {
  return fails() ? NULL : counted(__real_calloc(n, size));
}

void __wrap_free(void *p) {
  if (p)
    live--;
  __real_free(p);
}

#ifdef HAVE_FFTW3
/* FFTW stops the program when its own allocations fail, inside libfftw3. What
 * can fail for its caller is fftw_malloc, and a plan, which is then NULL. */
#ifdef HAVE_FFTW3F
#define FFTW(name) fftwf_##name
#define REAL(name) __real_fftwf_##name
#define WRAP(name) __wrap_fftwf_##name
#else
#define FFTW(name) fftw_##name
#define REAL(name) __real_fftw_##name
#define WRAP(name) __wrap_fftw_##name
#endif

void *REAL(malloc)(size_t size);
void REAL(free)(void *p);
FFTW(plan)
REAL(plan_dft_r2c_1d)(int n, smpl_t *in, FFTW(complex) * out, unsigned flags);
FFTW(plan)
REAL(plan_dft_c2r_1d)(int n, FFTW(complex) * in, smpl_t *out, unsigned flags);
FFTW(plan)
REAL(plan_r2r_1d)(int n, smpl_t *in, smpl_t *out, FFTW(r2r_kind) kind,
                  unsigned flags);
void REAL(destroy_plan)(FFTW(plan) plan);
void *WRAP(malloc)(size_t size);
void WRAP(free)(void *p);
FFTW(plan)
WRAP(plan_dft_r2c_1d)(int n, smpl_t *in, FFTW(complex) * out, unsigned flags);
FFTW(plan)
WRAP(plan_dft_c2r_1d)(int n, FFTW(complex) * in, smpl_t *out, unsigned flags);
FFTW(plan)
WRAP(plan_r2r_1d)(int n, smpl_t *in, smpl_t *out, FFTW(r2r_kind) kind,
                  unsigned flags);
void WRAP(destroy_plan)(FFTW(plan) plan);

void *WRAP(malloc)(size_t size) {
  return fails() ? NULL : counted(REAL(malloc)(size));
}

void WRAP(free)(void *p) {
  if (p)
    live--;
  REAL(free)(p);
}

FFTW(plan)
WRAP(plan_dft_r2c_1d)(int n, smpl_t *in, FFTW(complex) * out, unsigned flags) {
  return fails() ? NULL : counted(REAL(plan_dft_r2c_1d)(n, in, out, flags));
}

FFTW(plan)
WRAP(plan_dft_c2r_1d)(int n, FFTW(complex) * in, smpl_t *out, unsigned flags) {
  return fails() ? NULL : counted(REAL(plan_dft_c2r_1d)(n, in, out, flags));
}

FFTW(plan)
WRAP(plan_r2r_1d)(int n, smpl_t *in, smpl_t *out, FFTW(r2r_kind) kind,
                  unsigned flags) {
  return fails() ? NULL : counted(REAL(plan_r2r_1d)(n, in, out, kind, flags));
}

void WRAP(destroy_plan)(FFTW(plan) plan) {
  if (plan)
    live--;
  REAL(destroy_plan)(plan);
}
#endif /* HAVE_FFTW3 */

/* The input and output of the cases are not allocated: only the library's
 * own allocations are counted. */
static smpl_t noise_data[WIN * 4], out_data[WIN * 4];
static smpl_t norm_data[WIN / 2 + 1], phas_data[WIN / 2 + 1];
static smpl_t norm2_data[WIN / 2 + 1], phas2_data[WIN / 2 + 1];
static fvec_t out;
static cvec_t grain = {WIN / 2 + 1, norm_data, phas_data};
static cvec_t grain2 = {WIN / 2 + 1, norm2_data, phas2_data};
static double sum;       /* of all the outputs of the case */
static int skip_set = 0; /* leave out the setter of a TRY_SET */

/* the input of the nth call: quiet noise, with a loud hop now and then */
static void make_input(uint_t n) {
  uint_t i, seed = n + 1;
  double loud = n % 4 == 3 ? 1. : .03;
  for (i = 0; i < WIN * 4; i++)
    noise_data[i] = (smpl_t)(.9 * loud * utils_lcg_noise(&seed));
  for (i = 0; i < WIN / 2 + 1; i++) {
    norm_data[i] = (smpl_t)(9. * loud * (1. + utils_lcg_noise(&seed)));
    phas_data[i] = (smpl_t)(3. * utils_lcg_noise(&seed));
  }
}

static fvec_t *noise(uint_t length) {
  static fvec_t in;
  in.length = length;
  in.data = noise_data;
  return &in;
}

static fvec_t *output(uint_t length) {
  out.length = length;
  out.data = out_data;
  fvec_zeros(&out);
  return &out;
}

static void add(const fvec_t *v) {
  uint_t i;
  for (i = 0; i < v->length; i++)
    sum += fabs(v->data[i]);
}

/* add up the outputs of so many calls, which each write to an output of
 * so many samples */
#define RUN(times, length, call)                                               \
  do {                                                                         \
    uint_t t_;                                                                 \
    for (t_ = 0; t_ < (times); t_++) {                                         \
      make_input(t_);                                                          \
      output(length);                                                          \
      call;                                                                    \
      add(&out);                                                               \
    }                                                                          \
  } while (0)

#define RESET(call)                                                            \
  do {                                                                         \
    uint_t before_ = calls;                                                    \
    call;                                                                      \
    in_reset += calls - before_;                                               \
  } while (0)

/* try_NAME makes an object o, uses it, deletes it, and returns 1, or returns
 * 0 if there was no memory for the object */
#define TRY(name, type, create, use, delete)                                   \
  static int try_##name(const char_t *mode) {                                  \
    type *o = create;                                                          \
    (void)mode;                                                                \
    if (!o)                                                                    \
      return 0;                                                                \
    use;                                                                       \
    delete(o);                                                                 \
    return 1;                                                                  \
  }

/* The same, with a setter that allocates. When there is no memory for it, it
 * says so, and the object is used as it is: try_NAME returns 2. */
#define TRY_SET(name, type, create, set, use, delete)                          \
  static int try_##name(const char_t *mode) {                                  \
    type *o = create;                                                          \
    int made = 2;                                                              \
    (void)mode;                                                                \
    if (!o)                                                                    \
      return 0;                                                                \
    if (!skip_set && set == 0)                                                 \
      made = 1;                                                                \
    use;                                                                       \
    delete(o);                                                                 \
    return made;                                                               \
  }

TRY(fvec, fvec_t, new_fvec(WIN), add(o), del_fvec)
TRY(lvec, lvec_t, new_lvec(WIN), sum += (double)o->data[WIN - 1], del_lvec)
TRY(cvec, cvec_t, new_cvec(WIN), cvec_copy(&grain, o), del_cvec)
TRY(fmat, fmat_t, new_fmat(4, WIN), fmat_ones(o), del_fmat)
TRY(window, fvec_t, new_aubio_window(mode, WIN), add(o), del_fvec)

TRY(hist, aubio_hist_t, new_aubio_hist(0., 1., 10),
    RUN(2, WIN, fvec_copy(noise(WIN), &out); aubio_hist_do(o, &out);
        sum += aubio_hist_mean(o)),
    del_aubio_hist)
TRY(scale, aubio_scale_t, new_aubio_scale(0., 1., 0., 2.),
    RUN(2, WIN, fvec_copy(noise(WIN), &out); aubio_scale_do(o, &out)),
    del_aubio_scale)
TRY(parameter, aubio_parameter_t, new_aubio_parameter(0., 1., 10),
    sum += aubio_parameter_get_next_value(o), del_aubio_parameter)

#define FILTER                                                                 \
  RUN(2, WIN, fvec_copy(noise(WIN), &out); aubio_filter_do(o, &out))
TRY(filter, aubio_filter_t, new_aubio_filter(5), FILTER, del_aubio_filter)
TRY(a_weighting, aubio_filter_t, new_aubio_filter_a_weighting(RATE), FILTER,
    del_aubio_filter)
TRY(c_weighting, aubio_filter_t, new_aubio_filter_c_weighting(RATE), FILTER,
    del_aubio_filter)
TRY(biquad, aubio_filter_t, new_aubio_filter_biquad(.2, .3, .2, -.6, .2),
    FILTER, del_aubio_filter)

TRY(fft, aubio_fft_t, new_aubio_fft(WIN),
    RUN(2, WIN, aubio_fft_do(o, noise(WIN), &grain2);
        aubio_fft_rdo(o, &grain2, &out)),
    del_aubio_fft)
/* pffft has no fft of this size, ooura does */
TRY(fft_small, aubio_fft_t, new_aubio_fft(16),
    RUN(2, 16, aubio_fft_do_complex(o, noise(16), &out)), del_aubio_fft)
TRY(dct, aubio_dct_t, new_aubio_dct(32),
    RUN(2, 32, aubio_dct_do(o, noise(32), &out));
    RUN(2, 32, aubio_dct_rdo(o, noise(32), &out)), del_aubio_dct)
/* a size that only the plain dct and FFTW can do */
TRY(dct_plain, aubio_dct_t, new_aubio_dct(13),
    RUN(2, 13, aubio_dct_do(o, noise(13), &out));
    RUN(2, 13, aubio_dct_rdo(o, noise(13), &out)), del_aubio_dct)
TRY(pvoc, aubio_pvoc_t, new_aubio_pvoc(WIN, HOP),
    RUN(4, HOP, aubio_pvoc_do(o, noise(HOP), &grain2);
        aubio_pvoc_rdo(o, &grain2, &out));
    RESET(aubio_pvoc_reset(o)), del_aubio_pvoc)
TRY(filterbank, aubio_filterbank_t, new_aubio_filterbank(20, WIN),
    aubio_filterbank_set_power(o, 2.);
    fmat_ones(aubio_filterbank_get_coeffs(o));
    RUN(2, 20, aubio_filterbank_do(o, &grain, &out)), del_aubio_filterbank)
TRY(mfcc, aubio_mfcc_t, new_aubio_mfcc(WIN, 40, 13, RATE),
    RUN(2, 13, aubio_mfcc_do(o, &grain, &out)), del_aubio_mfcc)
TRY(mfcc_32, aubio_mfcc_t, new_aubio_mfcc(WIN, 32, 13, RATE),
    RUN(2, 13, aubio_mfcc_do(o, &grain, &out)), del_aubio_mfcc)
TRY(specdesc, aubio_specdesc_t, new_aubio_specdesc(mode, WIN),
    RUN(5, 1, aubio_specdesc_do(o, &grain, &out)), del_aubio_specdesc)
TRY(whitening, aubio_spectral_whitening_t,
    new_aubio_spectral_whitening(WIN, HOP, RATE), cvec_copy(&grain, &grain2);
    RUN(2, 1, aubio_spectral_whitening_do(o, &grain2); sum += grain2.norm[1]),
    del_aubio_spectral_whitening)
TRY(pcen, aubio_pcen_t, new_aubio_pcen(20, HOP, RATE),
    RUN(2, 20, aubio_pcen_do(o, noise(20), &out));
    RESET(aubio_pcen_reset(o)), del_aubio_pcen)
TRY(chroma, aubio_chroma_t, new_aubio_chroma(WIN, RATE),
    RUN(2, 12, aubio_chroma_do(o, &grain, &out)), del_aubio_chroma)
static cvec_t steady = {WIN / 2 + 1, out_data, out_data + WIN};
TRY(tss, aubio_tss_t, new_aubio_tss(WIN, HOP),
    RUN(3, 1, aubio_tss_do(o, &grain, &grain2, &steady);
        sum += grain2.norm[1] + steady.norm[1]),
    del_aubio_tss)

#define BANDS(n) RUN(2, n, aubio_filterbank_do(o, &grain, &out))
TRY_SET(set_mel_coeffs, aubio_filterbank_t, new_aubio_filterbank(20, WIN),
        aubio_filterbank_set_mel_coeffs(o, RATE, 0., RATE / 2), BANDS(20),
        del_aubio_filterbank)
TRY_SET(set_mel_coeffs_htk, aubio_filterbank_t, new_aubio_filterbank(20, WIN),
        aubio_filterbank_set_mel_coeffs_htk(o, RATE, 0., RATE / 2), BANDS(20),
        del_aubio_filterbank)
TRY_SET(set_mel_coeffs_slaney, aubio_filterbank_t,
        new_aubio_filterbank(40, WIN),
        aubio_filterbank_set_mel_coeffs_slaney(o, RATE), BANDS(40),
        del_aubio_filterbank)
TRY_SET(mfcc_set_mel_coeffs, aubio_mfcc_t, new_aubio_mfcc(WIN, 20, 13, RATE),
        aubio_mfcc_set_mel_coeffs(o, 100., RATE / 4),
        RUN(2, 13, aubio_mfcc_do(o, &grain, &out)), del_aubio_mfcc)
TRY_SET(specdesc_set_samplerate, aubio_specdesc_t,
        new_aubio_specdesc("superflux", WIN),
        aubio_specdesc_set_samplerate(o, RATE),
        RUN(5, 1, aubio_specdesc_do(o, &grain, &out)), del_aubio_specdesc)

TRY(pitch, aubio_pitch_t, new_aubio_pitch(mode, WIN, HOP, RATE),
    RUN(4, 1, aubio_pitch_do(o, noise(HOP), &out);
        sum += aubio_pitch_get_confidence(o));
    RESET(aubio_pitch_reset(o)), del_aubio_pitch)
#define PITCH(name, create, length)                                            \
  TRY(name, aubio_##name##_t, create,                                          \
      RUN(3, 2, aubio_##name##_do(o, noise(length), &out)), del_aubio_##name)
PITCH(pitchyin, new_aubio_pitchyin(WIN), WIN)
PITCH(pitchyinfast, new_aubio_pitchyinfast(WIN), WIN)
PITCH(pitchyinfft, new_aubio_pitchyinfft(RATE, WIN), WIN)
PITCH(pitchpyinfft, new_aubio_pitchpyinfft(RATE, WIN, HOP), WIN)
PITCH(pitchschmitt, new_aubio_pitchschmitt(WIN), WIN)
PITCH(pitchspecacf, new_aubio_pitchspecacf(WIN), WIN)
PITCH(pitchfcomb, new_aubio_pitchfcomb(WIN, HOP), HOP)
TRY(pitchmcomb, aubio_pitchmcomb_t, new_aubio_pitchmcomb(WIN, HOP),
    RUN(3, 1, aubio_pitchmcomb_do(o, &grain, &out)), del_aubio_pitchmcomb)
TRY_SET(pitchpyinfft_set_lag, aubio_pitchpyinfft_t,
        new_aubio_pitchpyinfft(RATE, WIN, HOP),
        aubio_pitchpyinfft_set_lag(o, 3),
        RUN(5, 1, aubio_pitchpyinfft_do(o, noise(WIN), &out);
            sum += aubio_pitchpyinfft_get_confidence(o)),
        del_aubio_pitchpyinfft)

TRY(peakpicker, aubio_peakpicker_t, new_aubio_peakpicker(),
    RUN(9, 1, aubio_peakpicker_do(o, noise(1), &out);
        add(aubio_peakpicker_get_thresholded_input(o))),
    del_aubio_peakpicker)
TRY(onset, aubio_onset_t, new_aubio_onset(mode, WIN, HOP, RATE),
    RUN(9, 1, aubio_onset_do(o, noise(HOP), &out);
        sum += aubio_onset_get_descriptor(o));
    RESET(aubio_onset_reset(o)), del_aubio_onset)
TRY_SET(onset_set_low_latency, aubio_onset_t,
        new_aubio_onset("energy", WIN, HOP, RATE),
        aubio_onset_set_low_latency(o, 1),
        RUN(9, 1, aubio_onset_do(o, noise(HOP), &out);
            sum += fabs(aubio_onset_get_thresholded_descriptor(o))),
        del_aubio_onset)
TRY_SET(onset_set_default_parameters, aubio_onset_t,
        new_aubio_onset("energy", WIN, HOP, RATE),
        aubio_onset_set_default_parameters(o, "hfc"),
        RUN(9, 1, aubio_onset_do(o, noise(HOP), &out);
            sum += fabs(aubio_onset_get_thresholded_descriptor(o)) +
                   aubio_onset_get_compression(o) + aubio_onset_get_delay(o)),
        del_aubio_onset)
/* the mode is on before and after, with other settings of the picker */
TRY_SET(onset_from_hfc_to_phase, aubio_onset_t,
        new_aubio_onset("hfc", WIN, HOP, RATE),
        aubio_onset_set_default_parameters(o, "phase"),
        RUN(9, 1, aubio_onset_do(o, noise(HOP), &out);
            sum += fabs(aubio_onset_get_thresholded_descriptor(o))),
        del_aubio_onset)
TRY(drums, aubio_drums_t, new_aubio_drums(WIN, HOP, RATE),
    RUN(9, AUBIO_DRUMS_KICK_NOUT,
        aubio_drums_do_kick(o, &grain, noise(HOP), &out)),
    del_aubio_drums)

/* more hops than one step of the beat tracker */
TRY(tempo, aubio_tempo_t, new_aubio_tempo(mode, WIN, HOP, RATE),
    RUN(199, 1, aubio_tempo_do(o, noise(HOP), &out);
        sum += aubio_tempo_get_bpm(o) + aubio_tempo_get_confidence(o));
    RESET(aubio_tempo_reset(o)), del_aubio_tempo)
TRY_SET(tempo_set_fast_response, aubio_tempo_t,
        new_aubio_tempo("default", WIN, HOP, RATE),
        aubio_tempo_set_fast_response(o, 0),
        RUN(199, 1, aubio_tempo_do(o, noise(HOP), &out);
            sum += aubio_tempo_get_bpm(o) + aubio_tempo_get_confidence(o)),
        del_aubio_tempo)
TRY(beatnn, aubio_beatnn_t, new_aubio_beatnn(HOP, RATE),
    RUN(3, 1, aubio_beatnn_do(o, noise(HOP)); sum += aubio_beatnn_get_beat(o)),
    del_aubio_beatnn)
static uint8_t *model; /* made before any allocation fails */
TRY(livebeat, aubio_livebeat_t,
    new_aubio_livebeat(model, MODEL_SIZE, HOP, RATE),
    RUN(20, 1, aubio_livebeat_do(o, noise(HOP));
        sum += aubio_livebeat_get_activation(o));
    RESET(aubio_livebeat_reset(o)), del_aubio_livebeat)
TRY(beattracking, aubio_beattracking_t, new_aubio_beattracking(WIN, HOP, RATE),
    RUN(3, WIN / 4, aubio_beattracking_do(o, noise(WIN), &out)),
    del_aubio_beattracking)
static aubio_tempo_t *still; /* only its getters are called */
TRY(sections, aubio_sections_t, new_aubio_sections(WIN, HOP, RATE),
    RUN(9, AUBIO_SECTIONS_NOUT, aubio_sections_do(o, noise(HOP), still, &out)),
    del_aubio_sections)

TRY(notes, aubio_notes_t, new_aubio_notes(mode, WIN, HOP, RATE),
    RUN(20, 3, make_input(3); aubio_notes_do(o, noise(HOP), &out));
    RESET(aubio_notes_reset(o)), del_aubio_notes)
TRY(notefinder, aubio_notefinder_t, new_aubio_notefinder(WIN, RATE),
    RUN(3, 12, aubio_notefinder_do(o, &grain, &out)), del_aubio_notefinder)
/* at this rate the bands take many bins, more or fewer with the tuning */
TRY_SET(notefinder_set_tuning, aubio_notefinder_t,
        new_aubio_notefinder(WIN, RATE / 8),
        aubio_notefinder_set_tuning(o, 400.),
        RUN(3, 12, aubio_notefinder_do(o, &grain, &out));
        aubio_notefinder_get_spectrum(o, output(AUBIO_NOTEFINDER_NBANDS));
        add(&out); sum += aubio_notefinder_get_tuning(o), del_aubio_notefinder)

/* As free does, the destructors take NULL. They get it from the destructor of
 * an object that was only half made. */
static int try_delete_null(const char_t *mode) {
  (void)mode;
  del_fvec(NULL);
  del_lvec(NULL);
  del_cvec(NULL);
  del_fmat(NULL);
  del_aubio_hist(NULL);
  del_aubio_scale(NULL);
  del_aubio_parameter(NULL);
  del_aubio_filter(NULL);
  del_aubio_fft(NULL);
  del_aubio_dct(NULL);
  del_aubio_pvoc(NULL);
  del_aubio_filterbank(NULL);
  del_aubio_mfcc(NULL);
  del_aubio_specdesc(NULL);
  del_aubio_spectral_whitening(NULL);
  del_aubio_pcen(NULL);
  del_aubio_chroma(NULL);
  del_aubio_tss(NULL);
  del_aubio_pitch(NULL);
  del_aubio_pitchyin(NULL);
  del_aubio_pitchyinfast(NULL);
  del_aubio_pitchyinfft(NULL);
  del_aubio_pitchpyinfft(NULL);
  del_aubio_pitchschmitt(NULL);
  del_aubio_pitchspecacf(NULL);
  del_aubio_pitchfcomb(NULL);
  del_aubio_pitchmcomb(NULL);
  del_aubio_peakpicker(NULL);
  del_aubio_onset(NULL);
  del_aubio_drums(NULL);
  del_aubio_beattracking(NULL);
  del_aubio_beatnn(NULL);
  del_aubio_tempo(NULL);
  del_aubio_livebeat(NULL);
  del_aubio_sections(NULL);
  del_aubio_notes(NULL);
  del_aubio_notefinder(NULL);
  return 1;
}

typedef struct {
  const char *name;
  int (*try)(const char_t *mode);
  const char_t *mode;
} case_t;

#define CASE(name) {#name, try_##name, "default"}
#define MODE(name, mode) {#name " " mode, try_##name, mode}

static const case_t cases[] = {
    CASE(delete_null),
    CASE(fvec),
    CASE(lvec),
    CASE(cvec),
    CASE(fmat),
    MODE(window, "hanningz"),
    CASE(hist),
    CASE(scale),
    CASE(parameter),
    CASE(filter),
    CASE(a_weighting),
    CASE(c_weighting),
    CASE(biquad),
    CASE(fft),
    CASE(fft_small),
    CASE(dct),
    CASE(dct_plain),
    CASE(pvoc),
    CASE(filterbank),
    CASE(mfcc),
    CASE(mfcc_32),
    MODE(specdesc, "energy"),
    MODE(specdesc, "complex"),
    MODE(specdesc, "phase"),
    MODE(specdesc, "wphase"),
    MODE(specdesc, "specdiff"),
    MODE(specdesc, "kl"),
    MODE(specdesc, "superflux"),
    MODE(specdesc, "centroid"),
    CASE(whitening),
    CASE(pcen),
    CASE(chroma),
    CASE(tss),
    CASE(set_mel_coeffs),
    CASE(set_mel_coeffs_htk),
    CASE(set_mel_coeffs_slaney),
    CASE(mfcc_set_mel_coeffs),
    CASE(specdesc_set_samplerate),
    CASE(pitchyin),
    CASE(pitchyinfast),
    CASE(pitchyinfft),
    CASE(pitchpyinfft),
    CASE(pitchschmitt),
    CASE(pitchspecacf),
    CASE(pitchfcomb),
    CASE(pitchmcomb),
    MODE(pitch, "yin"),
    MODE(pitch, "yinfast"),
    MODE(pitch, "yinfft"),
    MODE(pitch, "pyinfft"),
    MODE(pitch, "schmitt"),
    MODE(pitch, "specacf"),
    MODE(pitch, "fcomb"),
    MODE(pitch, "mcomb"),
    CASE(pitchpyinfft_set_lag),
    CASE(peakpicker),
    CASE(onset),
    MODE(onset, "complex"),
    MODE(onset, "superflux"),
    CASE(drums),
    CASE(beattracking),
    CASE(beatnn),
    CASE(tempo),
    MODE(tempo, "beatnn"),
    CASE(livebeat),
    CASE(sections),
    CASE(notes),
    CASE(notefinder),
    CASE(onset_set_low_latency),
    CASE(onset_set_default_parameters),
    CASE(onset_from_hfc_to_phase),
    CASE(tempo_set_fast_response),
    CASE(notefinder_set_tuning),
};

#define N_CASES (sizeof(cases) / sizeof(cases[0]))

/* run a case with the allocations from first to last failing, 0 for none */
static int run_case(const case_t *c, uint_t first, uint_t last) {
  int made;
  make_input(0);
  sum = 0.;
  calls = 0;
  fail_from = first;
  fail_to = last;
  made = c->try(c->mode);
  fail_from = fail_to = 0;
  return made;
}

/* returns the number of faults found */
static int check_case(const case_t *c) {
  uint_t n, all, told, told_all;
  sint_t before = live;
  double whole, unset = 0.;
  int faults = 0;
  if (run_case(c, 0, 0) != 1 || live != before) {
    PRINT_ERR("%s: failed with enough memory\n", c->name);
    return 1;
  }
  if (in_reset) {
    PRINT_ERR("%s: %d allocations in its reset\n", c->name, in_reset);
    return 1;
  }
  whole = sum;
  skip_set = 1;
  if (run_case(c, 0, 0) == 2)
    unset = sum;
  skip_set = 0;
  for (all = 0; all < 2; all++) {
    for (n = 1;; n++) {
      int made;
      double expected;
      told = errors;
      told_all = messages;
      made = run_case(c, n, all ? UINT_MAX : n);
      expected = made == 2 ? unset : whole;
      if (!made && errors != told) {
        PRINT_ERR("%s: logged an error after allocation %d failed: only for"
                  " what the caller can mend\n",
                  c->name, n);
        faults++;
      }
      if (made == 2 && messages != told_all) {
        PRINT_ERR("%s: the setter warned and then failed, at allocation %d:"
                  " the warning isn't the reason\n",
                  c->name, n);
        faults++;
      }
      if (live != before) {
        PRINT_ERR("%s: %d allocations lost after allocation %d failed\n",
                  c->name, live - before, n);
        before = live;
        faults++;
      }
      if (calls < n)
        break; /* there is no nth allocation: none failed */
      /* another fft or dct may round differently */
      if (made && !(fabs(sum - expected) <= 1e-3 * fabs(expected))) {
        PRINT_ERR("%s: %s after allocation %d failed: got %f, not %f\n",
                  c->name, made == 2 ? "changed" : "not whole", n, sum,
                  expected);
        faults++;
      }
    }
  }
  if (faults)
    return faults;
  PRINT_MSG("%s: ok with each of %d allocations failing\n", c->name, n - 1);
  return 0;
}

/* returns 1 if the case failed */
static int check_in_child(const case_t *c) {
  int status = 0;
  pid_t pid;
  fflush(stdout);
  fflush(stderr);
  pid = fork();
  if (pid == 0) {
    exit(check_case(c) ? 1 : 0);
  }
  if (pid < 0 || waitpid(pid, &status, 0) != pid) {
    PRINT_ERR("%s: could not run\n", c->name);
    return 1;
  }
  if (WIFSIGNALED(status)) {
    PRINT_ERR("%s: crashed, signal %d\n", c->name, WTERMSIG(status));
    return 1;
  }
  return WEXITSTATUS(status) != 0;
}

static void count_errors(sint_t level, const char_t *message, void *data) {
  (void)message;
  (void)data;
  errors += level == AUBIO_LOG_ERR;
  messages++;
}

int main(void) {
  uint_t i, failed = 0;
  aubio_log_set_function(count_errors, NULL);
  still = new_aubio_tempo("default", WIN, HOP, RATE);
  model = make_livebeat_model();
  if (!still || !model)
    return 1;
  for (i = 0; i < N_CASES; i++)
    failed += check_in_child(&cases[i]);
  del_aubio_tempo(still);
  free(model);
  PRINT_MSG("%d of %d cases failed\n", failed, (uint_t)N_CASES);
  return failed != 0;
}
