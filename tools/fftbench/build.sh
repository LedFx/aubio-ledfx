#!/bin/sh
# build.sh EXT_DIR OUT_DIR [fftw: none|system|brew|so:PATH]
set -eu
EXT=$1; OUT=$2; FFTW=${3:-none}
HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$OUT"; cd "$OUT"
CFLAGS="-O3 -fPIC"
CMAKE=${CMAKE:-cmake}
cp "${OOURA8:-$EXT/aubio_ooura_fft8g.c}" ooura8.c
cc $CFLAGS -I"$HERE/shim" -c ooura8.c -o ooura8.o
sed 's/double/float/g' "$EXT/fft/fftsg.c" > fftsg.c
cc $CFLAGS -Dcdft=sg_cdft -Drdft=sg_rdft -Dddct=sg_ddct -Dddst=sg_ddst -Ddfct=sg_dfct -Ddfst=sg_dfst -c fftsg.c -o fftsg.o
cc $CFLAGS -I"$EXT/kissfft" -c "$EXT/kissfft/kiss_fft.c" -o kiss_fft.o
cc $CFLAGS -I"$EXT/kissfft" -c "$EXT/kissfft/kiss_fftr.c" -o kiss_fftr.o
$CMAKE -S "$EXT/pffft" -B pffft-build -DCMAKE_BUILD_TYPE=Release -DPFFFT_USE_TYPE_DOUBLE=OFF \
  -DPFFFT_BUILD_TESTS=OFF -DPFFFT_BUILD_BENCHMARKS=OFF -DPFFFT_BUILD_EXAMPLES=OFF \
  -DINSTALL_PFFFT=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON ${PFFFT_CMAKE_EXTRA:-} >cmake.log 2>&1 || { cat cmake.log; exit 1; }
$CMAKE --build pffft-build --target PFFFT -j 4 >>cmake.log 2>&1 || { tail -40 cmake.log; exit 1; }
PFLIB=$(find pffft-build -iname 'libpffft.a' | head -1)
DEFS=""; LIBS=""
case $FFTW in
  system) DEFS="-DWITH_FFTW -DHAVE_FFTW3_H"; LIBS="-lfftw3f" ;;
  brew) DEFS="-DWITH_FFTW -DHAVE_FFTW3_H -I$(brew --prefix fftw)/include"; LIBS="-L$(brew --prefix fftw)/lib -lfftw3f" ;;
  so:*) DEFS="-DWITH_FFTW"; LIBS="${FFTW#so:}" ;;
esac
EXTRA=""
[ "$(uname)" = Darwin ] && EXTRA="-framework Accelerate"
c++ -O3 -std=c++17 -DPOCKETFFT_NO_MULTITHREADING -I"$HERE/src" -I"$EXT/pocketfft" -I"$EXT/pffft/include" -I"$EXT/kissfft" $DEFS \
  "$HERE/src/bench.cpp" ooura8.o fftsg.o kiss_fft.o kiss_fftr.o "$PFLIB" $LIBS $EXTRA -lm -o fftbench
# code size of each backend, in a stripped shared object of its own
sizes() {
  name=$1; shift
  c++ -shared -O3 "$@" -o "size-$name.so" -lm
  strip -x "size-$name.so" 2>/dev/null || true
  [ "$(uname)" = Darwin ] || strip "size-$name.so"
  printf '%s,%s\n' "$name" "$(wc -c < "size-$name.so" | tr -d ' ')"
}
echo "backend,stripped_bytes" > sizes.csv
printf 'int nothing(void){return 0;}\n' > empty.c; cc -c -fPIC empty.c -o empty.o
sizes empty empty.o >> sizes.csv
sizes ooura-fft8g ooura8.o >> sizes.csv
sizes ooura-fftsg fftsg.o >> sizes.csv
sizes kissfft kiss_fft.o kiss_fftr.o >> sizes.csv
if [ "$(uname)" = Darwin ]; then sizes pffft -Wl,-force_load,"$PFLIB" >> sizes.csv
else sizes pffft -Wl,--whole-archive "$PFLIB" -Wl,--no-whole-archive >> sizes.csv; fi
printf '#include "pocketfft_hdronly.h"\n#include <complex>\nextern "C" void pf(float*a,std::complex<float>*b,size_t n){pocketfft::r2c<float>({n},{4},{8},0,true,a,b,1.f,1);pocketfft::c2r<float>({n},{8},{4},0,false,b,a,1.f,1);}\n' > pocket.cpp
c++ -O3 -std=c++17 -fPIC -DPOCKETFFT_NO_MULTITHREADING -I"$EXT/pocketfft" -c pocket.cpp -o pocket.o
sizes pocketfft pocket.o >> sizes.csv
cat sizes.csv
