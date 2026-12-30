#!/bin/sh
# Compiles numpy for the armv7l wheels and their tests, in the build container.
#
# PyPI has no armv7l numpy. On a runner that emulates the container the image's
# GCC takes about 18 minutes for each Python. zig is a compiler in one static
# binary, so the runner's own processor runs it in a 32-bit Arm container too,
# and it still produces 32-bit Arm code. Only numpy is compiled with it: aubio,
# the code in the wheel, takes numpy's headers and is compiled by the image's
# GCC.
set -eu
zig=/opt/zig
case "${RUNNER_ARCH:-}" in # GitHub's; [tool.cibuildwheel.linux] passes it on
  X64) machine=x86_64 ;;
  ARM64) machine=aarch64 ;;
  *) machine='' && echo "RUNNER_ARCH is not set: compiling numpy with the image's GCC" ;;
esac
# Joined by &&: "set -e" does nothing in a function that an "if" calls.
# shellcheck disable=SC2086 # $platforms is two options
install_zig() {
  platforms="--platform manylinux2014_$machine --platform manylinux2010_$machine"
  # ARMv7 with hardware floating point, and the image's glibc.
  target="-target arm-linux-gnueabihf.2.31 -mcpu=generic+v7a+vfp3d16+thumb2"
  rm -rf "$zig" /tmp/zig &&
    # pip takes no constraints file next to hashes.
    env -u PIP_CONSTRAINT pip download -q --no-deps --require-hashes \
      --only-binary :all: $platforms --dest /tmp/zig -r "$(dirname "$0")/armv7l-zig.txt" &&
    pip install -q --no-index --no-deps --no-compile --only-binary :all: \
      $platforms --target "$zig" /tmp/zig/ziglang-*.whl &&
    "$zig/ziglang/zig" version &&
    printf '#!/bin/sh\nexec %s cc %s "$@"\n' "$zig/ziglang/zig" "$target" > "$zig/cc" &&
    printf '#!/bin/sh\nexec %s c++ %s "$@"\n' "$zig/ziglang/zig" "$target" > "$zig/c++" &&
    printf '#!/bin/sh\nexec %s ar "$@"\n' "$zig/ziglang/zig" > "$zig/ar" &&
    chmod +x "$zig/cc" "$zig/c++" "$zig/ar" &&
    touch "$zig/ready"
}
if [ -n "$machine" ]; then
  # The first Python installs it, the others find it.
  if [ -e "$zig/ready" ] || install_zig; then
    export CC="$zig/cc" CXX="$zig/c++" AR="$zig/ar"
  else # numpy is only for the tests: no reason to fail a release's wheel
    echo "::warning::zig can't be had or doesn't run: compiling numpy with the image's GCC, which takes hours under QEMU"
  fi
fi
# pip keeps the wheel in its cache: where this runs before the build and again
# before the tests, only the first run compiles.
pip install "numpy>=2.0"
