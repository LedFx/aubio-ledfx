/* the few FFTW3 single precision calls used, for hosts without fftw3.h */
#ifdef HAVE_FFTW3_H
#include <fftw3.h>
#else
#ifdef __cplusplus
extern "C" {
#endif
typedef float fftwf_complex[2];
typedef struct fftwf_plan_s *fftwf_plan;
fftwf_plan fftwf_plan_dft_r2c_1d(int n, float *in, fftwf_complex *out, unsigned flags);
fftwf_plan fftwf_plan_dft_c2r_1d(int n, fftwf_complex *in, float *out, unsigned flags);
void fftwf_execute(const fftwf_plan p);
void *fftwf_malloc(size_t n);
#define FFTW_MEASURE (0U)
#define FFTW_ESTIMATE (1U << 6)
#ifdef __cplusplus
}
#endif
#endif
