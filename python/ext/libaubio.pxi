# What the module uses of aubio.h.

cdef extern from "aubio.h" nogil:
    # float, or double with -Ddouble=true. Cython has to take it for a double: it
    # would round what it converts to a float.
    ctypedef double smpl_t
    ctypedef double lsmp_t # that, or long double with -Ddouble=true
    ctypedef unsigned int uint_t
    ctypedef int sint_t

    ctypedef struct fvec_t:
        uint_t length
        smpl_t *data

    void fvec_zeros(fvec_t *)

    ctypedef struct cvec_t:
        uint_t length
        smpl_t *norm
        smpl_t *phas

    ctypedef struct lvec_t:
        uint_t length
        lsmp_t *data

    ctypedef struct fmat_t:
        uint_t length
        uint_t height
        smpl_t **data

    enum:
        AUBIO_LOG_ERR
        AUBIO_LOG_WRN
    ctypedef void (*aubio_log_function_t)(int, const char *, void *) noexcept
    aubio_log_function_t aubio_log_set_level_function(
        int level, aubio_log_function_t function, void *data)

    uint_t fvec_set_window(fvec_t *window, const char *window_type)
    smpl_t aubio_unwrap2pi(smpl_t phase)
    smpl_t aubio_bintomidi(smpl_t bin, smpl_t samplerate, smpl_t fftsize)
    smpl_t aubio_miditobin(smpl_t midi, smpl_t samplerate, smpl_t fftsize)
    smpl_t aubio_bintofreq(smpl_t bin, smpl_t samplerate, smpl_t fftsize)
    smpl_t aubio_freqtobin(smpl_t freq, smpl_t samplerate, smpl_t fftsize)
    smpl_t aubio_hztomel(smpl_t freq)
    smpl_t aubio_meltohz(smpl_t mel)
    smpl_t aubio_hztomel_htk(smpl_t freq)
    smpl_t aubio_meltohz_htk(smpl_t mel)
    smpl_t aubio_freqtomidi(smpl_t freq)
    smpl_t aubio_miditofreq(smpl_t midi)
    smpl_t aubio_zero_crossing_rate(fvec_t *v)
    smpl_t aubio_level_lin(const fvec_t *v)
    smpl_t aubio_db_spl(const fvec_t *v)
    uint_t aubio_silence_detection(const fvec_t *v, smpl_t threshold)
    smpl_t aubio_level_detection(const fvec_t *v, smpl_t threshold)

    ctypedef struct aubio_fft_t
    aubio_fft_t *new_aubio_fft(uint_t size)
    void del_aubio_fft(aubio_fft_t *)
    void aubio_fft_do(aubio_fft_t *, const fvec_t *input, cvec_t *spectrum)
    void aubio_fft_rdo(aubio_fft_t *, const cvec_t *spectrum, fvec_t *output)

    ctypedef struct aubio_pvoc_t
    aubio_pvoc_t *new_aubio_pvoc(uint_t win_s, uint_t hop_s)
    void del_aubio_pvoc(aubio_pvoc_t *)
    void aubio_pvoc_reset(aubio_pvoc_t *)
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
    void aubio_onset_reset(aubio_onset_t *)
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

    ctypedef struct aubio_pitch_t
    aubio_pitch_t *new_aubio_pitch(
        const char *method, uint_t buf_size, uint_t hop_size, uint_t samplerate)
    void del_aubio_pitch(aubio_pitch_t *)
    void aubio_pitch_reset(aubio_pitch_t *)
    void aubio_pitch_do(aubio_pitch_t *, const fvec_t *input, fvec_t *out)
    uint_t aubio_pitch_set_tolerance(aubio_pitch_t *, smpl_t tol)
    smpl_t aubio_pitch_get_tolerance(aubio_pitch_t *)
    uint_t aubio_pitch_set_unit(aubio_pitch_t *, const char *mode)
    const char *aubio_pitch_get_unit(const aubio_pitch_t *)
    uint_t aubio_pitch_set_silence(aubio_pitch_t *, smpl_t silence)
    smpl_t aubio_pitch_get_silence(aubio_pitch_t *)
    smpl_t aubio_pitch_get_confidence(aubio_pitch_t *)

    ctypedef struct aubio_notes_t
    aubio_notes_t *new_aubio_notes(
        const char *method, uint_t buf_size, uint_t hop_size, uint_t samplerate)
    void del_aubio_notes(aubio_notes_t *)
    void aubio_notes_reset(aubio_notes_t *)
    void aubio_notes_do(aubio_notes_t *, const fvec_t *input, fvec_t *output)
    uint_t aubio_notes_set_silence(aubio_notes_t *, smpl_t silence)
    smpl_t aubio_notes_get_silence(const aubio_notes_t *)
    uint_t aubio_notes_set_minioi_ms(aubio_notes_t *, smpl_t minioi_ms)
    smpl_t aubio_notes_get_minioi_ms(const aubio_notes_t *)
    uint_t aubio_notes_set_release_drop(aubio_notes_t *, smpl_t release_drop)
    smpl_t aubio_notes_get_release_drop(const aubio_notes_t *)

    ctypedef struct aubio_tempo_t
    aubio_tempo_t *new_aubio_tempo(
        const char *method, uint_t buf_size, uint_t hop_size, uint_t samplerate)
    void del_aubio_tempo(aubio_tempo_t *)
    void aubio_tempo_reset(aubio_tempo_t *)
    void aubio_tempo_do(aubio_tempo_t *, const fvec_t *input, fvec_t *tempo)
    smpl_t aubio_tempo_get_activation(aubio_tempo_t *)
    smpl_t aubio_tempo_get_downbeat_activation(aubio_tempo_t *)
    uint_t aubio_tempo_get_last(aubio_tempo_t *)
    smpl_t aubio_tempo_get_last_s(aubio_tempo_t *)
    smpl_t aubio_tempo_get_last_ms(aubio_tempo_t *)
    uint_t aubio_tempo_set_silence(aubio_tempo_t *, smpl_t silence)
    uint_t aubio_tempo_set_hold_s(aubio_tempo_t *, smpl_t seconds)
    smpl_t aubio_tempo_get_hold_s(const aubio_tempo_t *)
    uint_t aubio_tempo_is_holding(const aubio_tempo_t *)
    smpl_t aubio_tempo_get_silence(aubio_tempo_t *)
    uint_t aubio_tempo_set_threshold(aubio_tempo_t *, smpl_t threshold)
    smpl_t aubio_tempo_get_threshold(aubio_tempo_t *)
    smpl_t aubio_tempo_get_period(aubio_tempo_t *)
    smpl_t aubio_tempo_get_period_s(aubio_tempo_t *)
    smpl_t aubio_tempo_get_bpm(aubio_tempo_t *)
    smpl_t aubio_tempo_get_confidence(aubio_tempo_t *)
    smpl_t aubio_tempo_get_phase(aubio_tempo_t *)
    smpl_t aubio_tempo_get_pulse(aubio_tempo_t *)
    uint_t aubio_tempo_set_phase_advance_s(aubio_tempo_t *, smpl_t advance)
    uint_t aubio_tempo_set_phase_advance_ms(aubio_tempo_t *, smpl_t advance)
    smpl_t aubio_tempo_get_phase_advance_s(aubio_tempo_t *)
    smpl_t aubio_tempo_get_phase_advance_ms(aubio_tempo_t *)
    uint_t aubio_tempo_get_bar_beat(aubio_tempo_t *)
    smpl_t aubio_tempo_get_bar_position(aubio_tempo_t *)
    smpl_t aubio_tempo_get_bar_confidence(aubio_tempo_t *)
    uint_t aubio_tempo_set_bar_length(aubio_tempo_t *, uint_t beats)
    uint_t aubio_tempo_get_bar_length(aubio_tempo_t *)
    uint_t aubio_tempo_set_prior(aubio_tempo_t *, smpl_t centre_bpm, smpl_t width)
    smpl_t aubio_tempo_get_prior(aubio_tempo_t *)
    smpl_t aubio_tempo_get_prior_width(aubio_tempo_t *)
    uint_t aubio_tempo_set_fast_response(aubio_tempo_t *, uint_t fast)
    uint_t aubio_tempo_get_fast_response(aubio_tempo_t *)
    uint_t aubio_tempo_set_tatum_signature(aubio_tempo_t *, uint_t signature)
    uint_t aubio_tempo_get_tatum_signature(const aubio_tempo_t *)
    uint_t aubio_tempo_was_tatum(aubio_tempo_t *)
    smpl_t aubio_tempo_get_last_tatum(aubio_tempo_t *)
    uint_t aubio_tempo_set_delay(aubio_tempo_t *, sint_t delay)
    uint_t aubio_tempo_set_delay_s(aubio_tempo_t *, smpl_t delay)
    uint_t aubio_tempo_set_delay_ms(aubio_tempo_t *, smpl_t delay)
    sint_t aubio_tempo_get_delay(aubio_tempo_t *)
    smpl_t aubio_tempo_get_delay_s(aubio_tempo_t *)
    smpl_t aubio_tempo_get_delay_ms(aubio_tempo_t *)

    enum:
        AUBIO_SECTIONS_NOUT
        AUBIO_SECTIONS_NFEAT
        aubio_sections_provisional_none
        aubio_sections_provisional_started
        aubio_sections_provisional_confirmed
        aubio_sections_provisional_withdrawn
    ctypedef struct aubio_livebeat_t
    aubio_livebeat_t *new_aubio_livebeat(
        const void *model, uint_t size, uint_t hop_size, uint_t samplerate)
    void del_aubio_livebeat(aubio_livebeat_t *)
    void aubio_livebeat_do(aubio_livebeat_t *, const fvec_t *input)
    uint_t aubio_livebeat_get_count(const aubio_livebeat_t *)
    uint_t aubio_livebeat_get_last(const aubio_livebeat_t *)
    smpl_t aubio_livebeat_get_last_s(const aubio_livebeat_t *)
    smpl_t aubio_livebeat_get_last_ms(const aubio_livebeat_t *)
    double aubio_livebeat_get_position(const aubio_livebeat_t *)
    smpl_t aubio_livebeat_get_period_s(const aubio_livebeat_t *)
    smpl_t aubio_livebeat_get_bpm(const aubio_livebeat_t *)
    smpl_t aubio_livebeat_get_confidence(const aubio_livebeat_t *)
    smpl_t aubio_livebeat_get_activation(const aubio_livebeat_t *)
    void aubio_livebeat_reset(aubio_livebeat_t *)
    uint_t aubio_livebeat_set_hold_s(aubio_livebeat_t *, smpl_t seconds)
    smpl_t aubio_livebeat_get_hold_s(const aubio_livebeat_t *)
    uint_t aubio_livebeat_is_holding(const aubio_livebeat_t *)

    ctypedef struct aubio_sections_t
    aubio_sections_t *new_aubio_sections(
        uint_t buf_size, uint_t hop_size, uint_t samplerate)
    void del_aubio_sections(aubio_sections_t *)
    void aubio_sections_do(
        aubio_sections_t *, const fvec_t *input, aubio_tempo_t *, fvec_t *out)
    void aubio_sections_do_features(
        aubio_sections_t *, const fvec_t *features, fvec_t *out)
    void aubio_sections_reset(aubio_sections_t *)
    uint_t aubio_sections_get_section(const aubio_sections_t *)
    smpl_t aubio_sections_get_intensity(const aubio_sections_t *)
    uint_t aubio_sections_get_breakdown(const aubio_sections_t *)
    smpl_t aubio_sections_get_riser(const aubio_sections_t *)
    uint_t aubio_sections_get_beats(const aubio_sections_t *)
    void aubio_sections_get_features(const aubio_sections_t *, fvec_t *features)
    uint_t aubio_sections_set_silence(aubio_sections_t *, smpl_t silence)
    smpl_t aubio_sections_get_silence(const aubio_sections_t *)
    uint_t aubio_sections_set_provisional(aubio_sections_t *, uint_t enable)
    uint_t aubio_sections_get_provisional(const aubio_sections_t *)
    uint_t aubio_sections_get_provisional_drop_start(const aubio_sections_t *)
    smpl_t aubio_sections_get_provisional_probability(const aubio_sections_t *)

    ctypedef struct aubio_filterbank_t
    aubio_filterbank_t *new_aubio_filterbank(uint_t n_filters, uint_t win_s)
    void del_aubio_filterbank(aubio_filterbank_t *)
    void aubio_filterbank_do(aubio_filterbank_t *, const cvec_t *input, fvec_t *out)
    uint_t aubio_filterbank_set_triangle_bands(
        aubio_filterbank_t *, const fvec_t *freqs, smpl_t samplerate)
    uint_t aubio_filterbank_set_mel_coeffs_slaney(
        aubio_filterbank_t *, smpl_t samplerate)
    uint_t aubio_filterbank_set_mel_coeffs(
        aubio_filterbank_t *, smpl_t samplerate, smpl_t fmin, smpl_t fmax)
    uint_t aubio_filterbank_set_mel_coeffs_htk(
        aubio_filterbank_t *, smpl_t samplerate, smpl_t fmin, smpl_t fmax)
    uint_t aubio_filterbank_set_coeffs(aubio_filterbank_t *, const fmat_t *filters)
    uint_t aubio_filterbank_set_norm(aubio_filterbank_t *, smpl_t norm)
    smpl_t aubio_filterbank_get_norm(aubio_filterbank_t *)
    uint_t aubio_filterbank_set_power(aubio_filterbank_t *, smpl_t power)
    smpl_t aubio_filterbank_get_power(aubio_filterbank_t *)
    uint_t aubio_mel_frequencies(
        fvec_t *freqs, smpl_t fmin, smpl_t fmax, uint_t htk)

    ctypedef struct aubio_filter_t
    aubio_filter_t *new_aubio_filter(uint_t order)
    void del_aubio_filter(aubio_filter_t *)
    void aubio_filter_do_outplace(aubio_filter_t *, const fvec_t *input, fvec_t *out)
    void aubio_filter_do_reset(aubio_filter_t *)
    lvec_t *aubio_filter_get_feedforward(const aubio_filter_t *)
    lvec_t *aubio_filter_get_feedback(const aubio_filter_t *)
    uint_t aubio_filter_get_samplerate(const aubio_filter_t *)
    uint_t aubio_filter_set_a_weighting(aubio_filter_t *, uint_t samplerate)
    uint_t aubio_filter_set_c_weighting(aubio_filter_t *, uint_t samplerate)
    uint_t aubio_filter_set_biquad(
        aubio_filter_t *, lsmp_t b0, lsmp_t b1, lsmp_t b2, lsmp_t a1, lsmp_t a2)

    enum:
        AUBIO_DRUMS_KICK_NOUT
        AUBIO_DRUMS_KICK_NFEAT
    ctypedef struct aubio_drums_t
    aubio_drums_t *new_aubio_drums(uint_t buf_size, uint_t hop_size, uint_t samplerate)
    void del_aubio_drums(aubio_drums_t *)
    void aubio_drums_do(aubio_drums_t *, const cvec_t *fftgrain, fvec_t *out)
    void aubio_drums_do_kick(
        aubio_drums_t *, const cvec_t *fftgrain, const fvec_t *input, fvec_t *out)
    uint_t aubio_drums_get_kick_delay(const aubio_drums_t *)
    void aubio_drums_get_kick_features(const aubio_drums_t *, fvec_t *features)
    smpl_t aubio_drums_kick_probability(const aubio_drums_t *, const fvec_t *features)
    void aubio_drums_reset(aubio_drums_t *)
    uint_t aubio_drums_set_threshold(aubio_drums_t *, smpl_t threshold)
    smpl_t aubio_drums_get_threshold(const aubio_drums_t *)
    uint_t aubio_drums_set_kick_threshold(aubio_drums_t *, smpl_t kick_threshold)
    smpl_t aubio_drums_get_kick_threshold(const aubio_drums_t *)

    enum:
        AUBIO_NOTEFINDER_MAXNOTES
        AUBIO_NOTEFINDER_NBANDS
        AUBIO_NOTEFINDER_BPO
    ctypedef struct aubio_notefinder_t
    aubio_notefinder_t *new_aubio_notefinder(uint_t buf_size, uint_t samplerate)
    void del_aubio_notefinder(aubio_notefinder_t *)
    void aubio_notefinder_do(aubio_notefinder_t *, const cvec_t *fftgrain, fvec_t *out)
    void aubio_notefinder_do_activations(
        aubio_notefinder_t *, const cvec_t *fftgrain, const fvec_t *activations,
        fvec_t *out)
    uint_t aubio_notefinder_get_count(const aubio_notefinder_t *)
    void aubio_notefinder_get_positions(const aubio_notefinder_t *, fvec_t *out)
    void aubio_notefinder_get_amplitudes(const aubio_notefinder_t *, fvec_t *out)
    void aubio_notefinder_get_slow_amplitudes(const aubio_notefinder_t *, fvec_t *out)
    void aubio_notefinder_get_ids(const aubio_notefinder_t *, fvec_t *out)
    void aubio_notefinder_get_activations(const aubio_notefinder_t *, fvec_t *out)
    void aubio_notefinder_get_spectrum(const aubio_notefinder_t *, fvec_t *out)
    void aubio_notefinder_get_folded(const aubio_notefinder_t *, fvec_t *out)
    smpl_t aubio_notefinder_get_level(const aubio_notefinder_t *)
    uint_t aubio_notefinder_set_frontend(aubio_notefinder_t *, const char *frontend)
    const char *aubio_notefinder_get_frontend(const aubio_notefinder_t *)
    uint_t aubio_notefinder_set_range(aubio_notefinder_t *, smpl_t fmin, smpl_t fmax)
    smpl_t aubio_notefinder_get_fmin(const aubio_notefinder_t *)
    smpl_t aubio_notefinder_get_fmax(const aubio_notefinder_t *)
    uint_t aubio_notefinder_set_tuning(aubio_notefinder_t *, smpl_t tuning)
    smpl_t aubio_notefinder_get_tuning(const aubio_notefinder_t *)
    uint_t aubio_notefinder_set_threshold(aubio_notefinder_t *, smpl_t threshold)
    smpl_t aubio_notefinder_get_threshold(const aubio_notefinder_t *)
    uint_t aubio_notefinder_set_release(aubio_notefinder_t *, smpl_t release)
    smpl_t aubio_notefinder_get_release(const aubio_notefinder_t *)
    uint_t aubio_notefinder_set_attack(aubio_notefinder_t *, smpl_t attack)
    smpl_t aubio_notefinder_get_attack(const aubio_notefinder_t *)
    uint_t aubio_notefinder_set_smoothing(aubio_notefinder_t *, smpl_t smoothing)
    smpl_t aubio_notefinder_get_smoothing(const aubio_notefinder_t *)
    uint_t aubio_notefinder_set_blur(aubio_notefinder_t *, smpl_t blur)
    smpl_t aubio_notefinder_get_blur(const aubio_notefinder_t *)
    uint_t aubio_notefinder_set_contrast(aubio_notefinder_t *, smpl_t contrast)
    smpl_t aubio_notefinder_get_contrast(const aubio_notefinder_t *)
    uint_t aubio_notefinder_set_exponent(aubio_notefinder_t *, smpl_t exponent)
    smpl_t aubio_notefinder_get_exponent(const aubio_notefinder_t *)
    uint_t aubio_notefinder_set_jump(aubio_notefinder_t *, smpl_t jump)
    smpl_t aubio_notefinder_get_jump(const aubio_notefinder_t *)
    uint_t aubio_notefinder_set_silence(aubio_notefinder_t *, smpl_t silence)
    smpl_t aubio_notefinder_get_silence(const aubio_notefinder_t *)
    void aubio_notefinder_reset(aubio_notefinder_t *)

cdef extern from "spectral/filterbank_priv.h" nogil:
    const fmat_t *aubio_filterbank_peek_coeffs(const aubio_filterbank_t *)

# aubio.h includes it only for those who define AUBIO_UNSTABLE
cdef extern from "mathutils.h" nogil:
    void fvec_shift(fvec_t *v)
    void fvec_ishift(fvec_t *v)
    smpl_t fvec_alpha_norm(fvec_t *v, smpl_t p)
    void fvec_min_removal(fvec_t *v)
