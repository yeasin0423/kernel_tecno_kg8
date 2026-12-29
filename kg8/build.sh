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
export CC=clang
export CLANG_TRIPLE=aarch64-linux-gnu-
export CROSS_COMPILE=aarch64-linux-gnu-
export LD=ld.lld
export AR=llvm-ar
export NM=llvm-nm
export OBJCOPY=llvm-objcopy
export OBJDUMP=llvm-objdump
export STRIP=llvm-strip
export READELF=llvm-readelf
export HOSTCC=gcc
export HOSTCXX=g++
export KCFLAGS="${KCFLAGS:--w}"
export CONFIG_SECTION_MISMATCH_WARN_ONLY=y

echo "== clang    : $(clang --version | head -1)"
echo "== source   : $ROOT"
echo "== output   : $OUT"
echo "== defconfig: $DEFCONFIG"

mkdir -p "$OUT"

# 1. Configure
make -C "$ROOT" O="$OUT" "$DEFCONFIG"

# 2. Drop debug info unless explicitly requested (saves ~60% build time)
if [ "${DEBUG:-0}" != "1" ]; then
  "$ROOT/scripts/config" --file "$OUT/.config" --disable DEBUG_INFO
  make -C "$ROOT" O="$OUT" olddefconfig
fi

# 3. Build
echo "== building $TARGET with -j$JOBS"
make -C "$ROOT" O="$OUT" -j"$JOBS" "$TARGET"

ls -l "$OUT/arch/arm64/boot/$TARGET"
echo "== done"
