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
