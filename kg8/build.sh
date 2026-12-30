#!/usr/bin/env bash
# Build the Tecno Spark 8 Pro (KG8 / H698) kernel.
#
# Environment overrides:
#   OUT        output directory (default: <repo>/out)
#   JOBS       parallel jobs (default: nproc)
#   CLANG_DIR  clang-r383902 bin directory (default: /opt/clang-r383902)
#   DEFCONFIG  defconfig name (default: kg8_defconfig)
#   TARGET     make target (default: Image.gz)
#   DEBUG=1    keep CONFIG_DEBUG_INFO (slow, huge vmlinux)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${OUT:-$ROOT/out}"
JOBS="${JOBS:-$(nproc)}"
CLANG_DIR="${CLANG_DIR:-/opt/clang-r383902}"
DEFCONFIG="${DEFCONFIG:-kg8_defconfig}"
TARGET="${TARGET:-Image.gz}"

if [ -d "$CLANG_DIR/bin" ]; then
  export PATH="$CLANG_DIR/bin:$PATH"
fi

export ARCH=arm64
export SUBARCH=arm64
export CLANG_TRIPLE=aarch64-linux-gnu-
export CROSS_COMPILE=aarch64-linux-gnu-
export KCFLAGS="${KCFLAGS:--w}"
# Without LOCALVERSION being set (even to empty), scripts/setlocalversion appends
# "+" to the release string when CONFIG_LOCALVERSION_AUTO is off.  CONFIG_LOCALVERSION
# itself comes from the defconfig (-yeasin0423).
export LOCALVERSION=""
export CONFIG_SECTION_MISMATCH_WARN_ONLY=y

# 4.14 kbuild assigns CC/LD/... inside the Makefile, so exporting them is not
# enough: they must be passed on the make command line, otherwise kbuild falls
# back to $(CROSS_COMPILE)gcc.
MAKEVARS=(
  ARCH=arm64
  SUBARCH=arm64
  CC=clang
  CLANG_TRIPLE=aarch64-linux-gnu-
  CROSS_COMPILE=aarch64-linux-gnu-
  LD=ld.lld
  AR=llvm-ar
  NM=llvm-nm
  OBJCOPY=llvm-objcopy
  OBJDUMP=llvm-objdump
  STRIP=llvm-strip
  READELF=llvm-readelf
  HOSTCC=gcc
  HOSTCXX=g++
)

echo "== clang    : $(clang --version | head -1)"
echo "== source   : $ROOT"
echo "== output   : $OUT"
echo "== defconfig: $DEFCONFIG"

mkdir -p "$OUT"

# 1. Configure
make -C "$ROOT" O="$OUT" "${MAKEVARS[@]}" "$DEFCONFIG"

# 2. Drop debug info unless explicitly requested (saves ~60% build time)
if [ "${DEBUG:-0}" != "1" ]; then
  "$ROOT/scripts/config" --file "$OUT/.config" --disable DEBUG_INFO
  make -C "$ROOT" O="$OUT" "${MAKEVARS[@]}" olddefconfig
fi

# 3. Build
echo "== building $TARGET with -j$JOBS"
make -C "$ROOT" O="$OUT" "${MAKEVARS[@]}" -j"$JOBS" "$TARGET"

ls -l "$OUT/arch/arm64/boot/$TARGET"
echo "== done"
