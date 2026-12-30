# What the module uses of aubio.h.

cdef extern from "aubio.h" nogil:
    # float, or double with -Ddouble=true. Cython has to take it for a double: it
    # would round what it converts to a float.
    ctypedef double smpl_t
    ctypedef unsigned int uint_t

    ctypedef struct fvec_t:
        uint_t length
        smpl_t *data

    ctypedef struct cvec_t:
        uint_t length
        smpl_t *norm
        smpl_t *phas

    enum:
        AUBIO_LOG_ERR
        AUBIO_LOG_WRN
    ctypedef void (*aubio_log_function_t)(int, const char *, void *) noexcept
    aubio_log_function_t aubio_log_set_level_function(
        int level, aubio_log_function_t function, void *data)

    ctypedef struct aubio_fft_t
    aubio_fft_t *new_aubio_fft(uint_t size)
    void del_aubio_fft(aubio_fft_t *)
    void aubio_fft_do(aubio_fft_t *, const fvec_t *input, cvec_t *spectrum)
    void aubio_fft_rdo(aubio_fft_t *, const cvec_t *spectrum, fvec_t *output)

    ctypedef struct aubio_pvoc_t
    aubio_pvoc_t *new_aubio_pvoc(uint_t win_s, uint_t hop_s)
    void del_aubio_pvoc(aubio_pvoc_t *)
    void aubio_pvoc_do(aubio_pvoc_t *, const fvec_t *input, cvec_t *fftgrain)
    void aubio_pvoc_rdo(aubio_pvoc_t *, cvec_t *fftgrain, fvec_t *output)
    uint_t aubio_pvoc_set_window(aubio_pvoc_t *, const char *window_type)

    ctypedef struct aubio_dct_t
    aubio_dct_t *new_aubio_dct(uint_t size)
    void del_aubio_dct(aubio_dct_t *)
    void aubio_dct_do(aubio_dct_t *, const fvec_t *input, fvec_t *dct_output)
    void aubio_dct_rdo(aubio_dct_t *, const fvec_t *input, fvec_t *idct_output)

    ctypedef struct aubio_mfcc_t
    aubio_mfcc_t *new_aubio_mfcc(
        uint_t buf_size, uint_t n_filters, uint_t n_coeffs, uint_t samplerate)
    void del_aubio_mfcc(aubio_mfcc_t *)
    void aubio_mfcc_do(aubio_mfcc_t *, const cvec_t *spectrum, fvec_t *out)
    uint_t aubio_mfcc_set_power(aubio_mfcc_t *, smpl_t power)
    smpl_t aubio_mfcc_get_power(aubio_mfcc_t *)
    uint_t aubio_mfcc_set_scale(aubio_mfcc_t *, smpl_t scale)
    smpl_t aubio_mfcc_get_scale(aubio_mfcc_t *)
    uint_t aubio_mfcc_set_mel_coeffs(aubio_mfcc_t *, smpl_t fmin, smpl_t fmax)
    uint_t aubio_mfcc_set_mel_coeffs_htk(aubio_mfcc_t *, smpl_t fmin, smpl_t fmax)
    uint_t aubio_mfcc_set_mel_coeffs_slaney(aubio_mfcc_t *)

    ctypedef struct aubio_specdesc_t
    aubio_specdesc_t *new_aubio_specdesc(const char *method, uint_t buf_size)
    void del_aubio_specdesc(aubio_specdesc_t *)
    void aubio_specdesc_do(aubio_specdesc_t *, const cvec_t *fftgrain, fvec_t *desc)
    uint_t aubio_specdesc_set_samplerate(aubio_specdesc_t *, uint_t samplerate)
    uint_t aubio_specdesc_get_samplerate(const aubio_specdesc_t *)

    ctypedef struct aubio_pcen_t
    aubio_pcen_t *new_aubio_pcen(uint_t n_channels, uint_t hop_size, uint_t samplerate)
    void del_aubio_pcen(aubio_pcen_t *)
    void aubio_pcen_do(aubio_pcen_t *, const fvec_t *energies, fvec_t *out)
    void aubio_pcen_reset(aubio_pcen_t *)
    uint_t aubio_pcen_set_time_constant(aubio_pcen_t *, smpl_t time_constant)
    smpl_t aubio_pcen_get_time_constant(const aubio_pcen_t *)
    uint_t aubio_pcen_set_smoothing(aubio_pcen_t *, smpl_t b)
    smpl_t aubio_pcen_get_smoothing(const aubio_pcen_t *)
    uint_t aubio_pcen_set_gain(aubio_pcen_t *, smpl_t gain)
    smpl_t aubio_pcen_get_gain(const aubio_pcen_t *)
    uint_t aubio_pcen_set_bias(aubio_pcen_t *, smpl_t bias)
    smpl_t aubio_pcen_get_bias(const aubio_pcen_t *)
    uint_t aubio_pcen_set_power(aubio_pcen_t *, smpl_t power)
    smpl_t aubio_pcen_get_power(const aubio_pcen_t *)
    uint_t aubio_pcen_set_eps(aubio_pcen_t *, smpl_t eps)
    smpl_t aubio_pcen_get_eps(const aubio_pcen_t *)

    ctypedef struct aubio_chroma_t
    aubio_chroma_t *new_aubio_chroma(uint_t buf_size, uint_t samplerate)
    void del_aubio_chroma(aubio_chroma_t *)
    void aubio_chroma_do(aubio_chroma_t *, const cvec_t *fftgrain, fvec_t *out)
    uint_t aubio_chroma_set_range(aubio_chroma_t *, smpl_t fmin, smpl_t fmax)
    smpl_t aubio_chroma_get_fmin(const aubio_chroma_t *)
    smpl_t aubio_chroma_get_fmax(const aubio_chroma_t *)
    uint_t aubio_chroma_set_tuning(aubio_chroma_t *, smpl_t a4)
    smpl_t aubio_chroma_get_tuning(const aubio_chroma_t *)

    ctypedef struct aubio_tss_t
    aubio_tss_t *new_aubio_tss(uint_t buf_size, uint_t hop_size)
    void del_aubio_tss(aubio_tss_t *)
    void aubio_tss_do(
        aubio_tss_t *, const cvec_t *spectrum, cvec_t *transient, cvec_t *steady)
    uint_t aubio_tss_set_threshold(aubio_tss_t *, smpl_t thrs)
    smpl_t aubio_tss_get_threshold(const aubio_tss_t *)
    uint_t aubio_tss_set_alpha(aubio_tss_t *, smpl_t alpha)
    smpl_t aubio_tss_get_alpha(const aubio_tss_t *)
    uint_t aubio_tss_set_beta(aubio_tss_t *, smpl_t beta)
    smpl_t aubio_tss_get_beta(const aubio_tss_t *)

    ctypedef struct aubio_onset_t
    aubio_onset_t *new_aubio_onset(
        const char *method, uint_t buf_size, uint_t hop_size, uint_t samplerate)
    void del_aubio_onset(aubio_onset_t *)
    void aubio_onset_do(aubio_onset_t *, const fvec_t *input, fvec_t *onset)
    uint_t aubio_onset_get_last(const aubio_onset_t *)
    smpl_t aubio_onset_get_last_s(const aubio_onset_t *)
    smpl_t aubio_onset_get_last_ms(const aubio_onset_t *)
    uint_t aubio_onset_set_awhitening(aubio_onset_t *, uint_t enable)
    smpl_t aubio_onset_get_awhitening(aubio_onset_t *)
    uint_t aubio_onset_set_compression(aubio_onset_t *, smpl_t)
    smpl_t aubio_onset_get_compression(aubio_onset_t *)
    uint_t aubio_onset_set_silence(aubio_onset_t *, smpl_t silence)
    smpl_t aubio_onset_get_silence(const aubio_onset_t *)
    smpl_t aubio_onset_get_descriptor(const aubio_onset_t *)
    smpl_t aubio_onset_get_thresholded_descriptor(const aubio_onset_t *)
    uint_t aubio_onset_set_threshold(aubio_onset_t *, smpl_t threshold)
    smpl_t aubio_onset_get_threshold(const aubio_onset_t *)
    uint_t aubio_onset_set_minioi(aubio_onset_t *, uint_t minioi)
    uint_t aubio_onset_set_minioi_s(aubio_onset_t *, smpl_t minioi)
    uint_t aubio_onset_set_minioi_ms(aubio_onset_t *, smpl_t minioi)
    uint_t aubio_onset_get_minioi(const aubio_onset_t *)
    smpl_t aubio_onset_get_minioi_s(const aubio_onset_t *)
    smpl_t aubio_onset_get_minioi_ms(const aubio_onset_t *)
    uint_t aubio_onset_set_delay(aubio_onset_t *, uint_t delay)
    uint_t aubio_onset_set_delay_s(aubio_onset_t *, smpl_t delay)
    uint_t aubio_onset_set_delay_ms(aubio_onset_t *, smpl_t delay)
    uint_t aubio_onset_get_delay(const aubio_onset_t *)
    smpl_t aubio_onset_get_delay_s(const aubio_onset_t *)
    smpl_t aubio_onset_get_delay_ms(const aubio_onset_t *)
    uint_t aubio_onset_set_low_latency(aubio_onset_t *, uint_t enable)
    uint_t aubio_onset_get_low_latency(const aubio_onset_t *)
    uint_t aubio_onset_set_default_parameters(
        aubio_onset_t *, const char *onset_mode)

# the C code that isn't moved yet
cdef extern from "legacy.h":
    int PyAubio_AddLegacy(object module) except -1
    void PyAubio_LegacyLog(int level, const char *message, void *data) noexcept nogil
    ctypedef struct PyAubio_CvecArrays:
        PyObject *norm
        PyObject *phas
