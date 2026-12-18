// Real FFT speed and accuracy for the sizes aubio-ledfx uses, per backend.
// Forward transform: real input of N floats to N/2 + 1 complex bins, timed
// with the copy of the input each in-place backend needs (aubio copies too).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include <complex>
#include <algorithm>
#include <chrono>
#include <string>
#include <functional>
#include "pocketfft_hdronly.h"
extern "C" {
#include "pffft/pffft.h"
#include "kiss_fftr.h"
void aubio_ooura_rdft(int, int, float *, int *, float *);
void sg_rdft(int, int, float *, int *, float *);
}
#ifdef WITH_FFTW
#include "fftw_decl.h"
#endif
#ifdef __APPLE__
#include <Accelerate/Accelerate.h>
#endif

typedef std::complex<double> cd;
static std::vector<float> input;
static std::vector<cd> ref;

struct Backend {
  std::string name;
  std::function<void()> fwd;      // input -> internal output
  std::function<void()> inv;      // spectrum -> real (inverse), timed only
  std::function<void(std::vector<cd>&)> get; // N/2+1 bins, e^{-j} convention
};

static double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static double time_ns(const std::function<void()>& f, int N) {
  // batches of ~20 ms; median of 15 batch means
  int reps = 64;
  for (;;) {
    double t0 = now();
    for (int i = 0; i < reps; i++) f();
    double dt = now() - t0;
    if (dt > 0.02) break;
    reps *= 2;
  }
  std::vector<double> m;
  for (int b = 0; b < 15; b++) {
    double t0 = now();
    for (int i = 0; i < reps; i++) f();
    m.push_back((now() - t0) / reps * 1e9);
  }
  std::sort(m.begin(), m.end());
  (void)N;
  return m[m.size() / 2];
}

int main(int argc, char **argv) {
  std::vector<int> sizes = {512, 1024, 2048, 4096};
  if (argc > 1) { sizes.clear(); for (int i = 1; i < argc; i++) sizes.push_back(atoi(argv[i])); }
  fprintf(stderr, "pffft simd: %s (%d floats)\n", pffft_simd_arch(), pffft_simd_size());
  printf("backend,N,fwd_ns,inv_ns,max_err_rel,rms_err_rel\n");
  for (int N : sizes) {
    input.resize(N);
    srand(12345);
    for (int i = 0; i < N; i++) input[i] = (float)(2.0 * rand() / RAND_MAX - 1.0);
    // double-precision reference
    {
      std::vector<double> din(input.begin(), input.end());
      ref.assign(N / 2 + 1, cd());
      pocketfft::r2c<double>({(size_t)N}, {sizeof(double)}, {sizeof(cd)}, 0, true, din.data(), ref.data(), 1.);
    }
    std::vector<Backend> bs;
    // ooura fft8g (aubio's)
    std::vector<float> o8(N), o8w(N / 2); std::vector<int> o8ip(2 + (int)std::sqrt(N / 2) + 2, 0);
    aubio_ooura_rdft(N, 1, o8.data(), o8ip.data(), o8w.data());
    bs.push_back({"ooura-fft8g (aubio today)",
      [&]{ memcpy(o8.data(), input.data(), N * 4); aubio_ooura_rdft(N, 1, o8.data(), o8ip.data(), o8w.data()); },
      [&]{ aubio_ooura_rdft(N, -1, o8.data(), o8ip.data(), o8w.data()); },
      [&](std::vector<cd>& X){ memcpy(o8.data(), input.data(), N * 4); aubio_ooura_rdft(N, 1, o8.data(), o8ip.data(), o8w.data());
        X[0] = o8[0]; X[N/2] = o8[1]; for (int k = 1; k < N/2; k++) X[k] = cd(o8[2*k], -o8[2*k+1]); }});
    // ooura fftsg
    std::vector<float> os(N), osw(N / 2); std::vector<int> osip(2 + (int)std::sqrt(N / 2) + 2, 0);
    sg_rdft(N, 1, os.data(), osip.data(), osw.data());
    bs.push_back({"ooura-fftsg",
      [&]{ memcpy(os.data(), input.data(), N * 4); sg_rdft(N, 1, os.data(), osip.data(), osw.data()); },
      [&]{ sg_rdft(N, -1, os.data(), osip.data(), osw.data()); },
      [&](std::vector<cd>& X){ memcpy(os.data(), input.data(), N * 4); sg_rdft(N, 1, os.data(), osip.data(), osw.data());
        X[0] = os[0]; X[N/2] = os[1]; for (int k = 1; k < N/2; k++) X[k] = cd(os[2*k], -os[2*k+1]); }});
    // pffft
    PFFFT_Setup *ps = pffft_new_setup(N, PFFFT_REAL);
    float *pin = (float*)pffft_aligned_malloc(N * 4), *pout = (float*)pffft_aligned_malloc(N * 4), *pwk = (float*)pffft_aligned_malloc(N * 4);
    bs.push_back({"pffft (ordered)",
      [&]{ memcpy(pin, input.data(), N * 4); pffft_transform_ordered(ps, pin, pout, pwk, PFFFT_FORWARD); },
      [&]{ pffft_transform_ordered(ps, pout, pin, pwk, PFFFT_BACKWARD); },
      [&](std::vector<cd>& X){ memcpy(pin, input.data(), N * 4); pffft_transform_ordered(ps, pin, pout, pwk, PFFFT_FORWARD);
        X[0] = pout[0]; X[N/2] = pout[1]; for (int k = 1; k < N/2; k++) X[k] = cd(pout[2*k], pout[2*k+1]); }});
    bs.push_back({"pffft (unordered)",
      [&]{ memcpy(pin, input.data(), N * 4); pffft_transform(ps, pin, pout, pwk, PFFFT_FORWARD); },
      [&]{ pffft_transform(ps, pout, pin, pwk, PFFFT_BACKWARD); },
      nullptr});
    // kissfft
    kiss_fftr_cfg kf = kiss_fftr_alloc(N, 0, 0, 0), ki = kiss_fftr_alloc(N, 1, 0, 0);
    std::vector<float> kin(N); std::vector<kiss_fft_cpx> kout(N / 2 + 1);
    bs.push_back({"kissfft",
      [&]{ memcpy(kin.data(), input.data(), N * 4); kiss_fftr(kf, kin.data(), kout.data()); },
      [&]{ kiss_fftri(ki, kout.data(), kin.data()); },
      [&](std::vector<cd>& X){ memcpy(kin.data(), input.data(), N * 4); kiss_fftr(kf, kin.data(), kout.data());
        for (int k = 0; k <= N/2; k++) X[k] = cd(kout[k].r, kout[k].i); }});
    // pocketfft (C++)
    std::vector<float> pcin(N); std::vector<std::complex<float>> pcout(N / 2 + 1);
    pocketfft::shape_t shp{(size_t)N}; pocketfft::stride_t sr{4}, sc{8};
    bs.push_back({"pocketfft (C++)",
      [&]{ memcpy(pcin.data(), input.data(), N * 4); pocketfft::r2c<float>(shp, sr, sc, 0, true, pcin.data(), pcout.data(), 1.f, 1); },
      [&]{ pocketfft::c2r<float>(shp, sc, sr, 0, false, pcout.data(), pcin.data(), 1.f, 1); },
      [&](std::vector<cd>& X){ memcpy(pcin.data(), input.data(), N * 4); pocketfft::r2c<float>(shp, sr, sc, 0, true, pcin.data(), pcout.data(), 1.f, 1);
        for (int k = 0; k <= N/2; k++) X[k] = cd(pcout[k].real(), pcout[k].imag()); }});
#ifdef WITH_FFTW
    float *fin = (float*)fftwf_malloc(N * 4); fftwf_complex *fout = (fftwf_complex*)fftwf_malloc((N/2+1) * 8);
    float *fin2 = (float*)fftwf_malloc(N * 4); fftwf_complex *fout2 = (fftwf_complex*)fftwf_malloc((N/2+1) * 8);
    double tp0 = now();
    fftwf_plan pe = fftwf_plan_dft_r2c_1d(N, fin, fout, FFTW_ESTIMATE), pei = fftwf_plan_dft_c2r_1d(N, fout, fin, FFTW_ESTIMATE);
    double tp1 = now();
    fftwf_plan pm = fftwf_plan_dft_r2c_1d(N, fin2, fout2, FFTW_MEASURE), pmi = fftwf_plan_dft_c2r_1d(N, fout2, fin2, FFTW_MEASURE);
    double tp2 = now();
    fprintf(stderr, "fftw plan N=%d estimate %.3f ms measure %.1f ms\n", N, (tp1 - tp0) * 1e3, (tp2 - tp1) * 1e3);
    bs.push_back({"fftw3f (ESTIMATE, as aubio)",
      [&]{ memcpy(fin, input.data(), N * 4); fftwf_execute(pe); },
      [&]{ fftwf_execute(pei); },
      [&](std::vector<cd>& X){ memcpy(fin, input.data(), N * 4); fftwf_execute(pe); for (int k = 0; k <= N/2; k++) X[k] = cd(fout[k][0], fout[k][1]); }});
    bs.push_back({"fftw3f (MEASURE)",
      [&]{ memcpy(fin2, input.data(), N * 4); fftwf_execute(pm); },
      [&]{ fftwf_execute(pmi); },
      [&](std::vector<cd>& X){ memcpy(fin2, input.data(), N * 4); fftwf_execute(pm); for (int k = 0; k <= N/2; k++) X[k] = cd(fout2[k][0], fout2[k][1]); }});
#endif
#ifdef __APPLE__
    // what aubio's Accelerate build uses: vDSP_DFT_zrop
    vDSP_DFT_Setup vs = vDSP_DFT_zrop_CreateSetup(NULL, N, vDSP_DFT_FORWARD);
    vDSP_DFT_Setup vsi = vDSP_DFT_zrop_CreateSetup(vs, N, vDSP_DFT_INVERSE);
    std::vector<float> vr(N/2), vi(N/2), vor(N/2), voi(N/2);
    int log2n = 0; while ((1 << log2n) < N) log2n++;
    FFTSetup zs = vDSP_create_fftsetup(log2n, FFT_RADIX2);
    std::vector<float> zr(N/2), zi(N/2);
    bs.push_back({"vDSP_fft_zrip (aubio on macOS)",
      [&]{ DSPSplitComplex z{zr.data(), zi.data()}; vDSP_ctoz((const DSPComplex*)input.data(), 2, &z, 1, N/2); vDSP_fft_zrip(zs, &z, 1, log2n, FFT_FORWARD); },
      [&]{ DSPSplitComplex z{zr.data(), zi.data()}; vDSP_fft_zrip(zs, &z, 1, log2n, FFT_INVERSE); },
      [&](std::vector<cd>& X){ DSPSplitComplex z{zr.data(), zi.data()}; vDSP_ctoz((const DSPComplex*)input.data(), 2, &z, 1, N/2); vDSP_fft_zrip(zs, &z, 1, log2n, FFT_FORWARD);
        X[0] = zr[0] / 2.; X[N/2] = zi[0] / 2.; for (int k = 1; k < N/2; k++) X[k] = cd(zr[k] / 2., zi[k] / 2.); }});
    bs.push_back({"vDSP_DFT_zrop",
      [&]{ DSPSplitComplex z{vr.data(), vi.data()}; vDSP_ctoz((const DSPComplex*)input.data(), 2, &z, 1, N/2); vDSP_DFT_Execute(vs, vr.data(), vi.data(), vor.data(), voi.data()); },
      [&]{ vDSP_DFT_Execute(vsi, vor.data(), voi.data(), vr.data(), vi.data()); },
      [&](std::vector<cd>& X){ DSPSplitComplex z{vr.data(), vi.data()}; vDSP_ctoz((const DSPComplex*)input.data(), 2, &z, 1, N/2); vDSP_DFT_Execute(vs, vr.data(), vi.data(), vor.data(), voi.data());
        // zrop output is 2x the DFT; DC in real[0], Nyquist in imag[0]
        X[0] = vor[0] / 2.; X[N/2] = voi[0] / 2.; for (int k = 1; k < N/2; k++) X[k] = cd(vor[k] / 2., voi[k] / 2.); }});
#endif
    for (auto& b : bs) {
      double tf = time_ns(b.fwd, N);
      b.fwd();
      double ti = time_ns(b.inv, N);
      double maxe = NAN, rms = NAN;
      if (b.get) {
        std::vector<cd> X(N / 2 + 1);
        b.get(X);
        double scale = 0, se = 0, sr2 = 0; maxe = 0;
        for (auto& r : ref) scale = std::max(scale, std::abs(r));
        for (int k = 0; k <= N/2; k++) { double e = std::abs(X[k] - ref[k]); maxe = std::max(maxe, e); se += e*e; sr2 += std::norm(ref[k]); }
        maxe /= scale; rms = std::sqrt(se / sr2);
      }
      printf("%s,%d,%.0f,%.0f,%.2e,%.2e\n", b.name.c_str(), N, tf, ti, maxe, rms);
      fflush(stdout);
    }
    pffft_destroy_setup(ps); pffft_aligned_free(pin); pffft_aligned_free(pout); pffft_aligned_free(pwk);
    free(kf); free(ki);
  }
  return 0;
}
