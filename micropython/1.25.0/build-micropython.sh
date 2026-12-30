#!/bin/sh
# Build static musl MicroPython (unix port) at 0x40000000 for Smolix.
set -eu
PKG_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
SRC_DIR="/tmp/opencode/micropython-build"
VERSION=1.25.0
TARBALL="$SRC_DIR/v${VERSION}.tar.gz"
OUT="${1:-$PKG_DIR/micropython.elf}"

mkdir -p "$SRC_DIR"
if [ ! -f "$TARBALL" ]; then
    wget -q -O "$TARBALL" "https://github.com/micropython/micropython/archive/refs/tags/v${VERSION}.tar.gz"
fi
if [ ! -d "$SRC_DIR/micropython-${VERSION}" ]; then
    tar xzf "$TARBALL" -C "$SRC_DIR"
fi

# Smolix variant: no libffi/BerkeleyDB/mbedTLS submodules, no pthreads or
# termios/readline; keep the standard Unix feature set (os, sys, time, socket).
VARIANT_DIR="$SRC_DIR/micropython-${VERSION}/ports/unix/variants/smolix"
mkdir -p "$VARIANT_DIR"
printf 'Smolix frozen modules\n' > "$VARIANT_DIR/README.md"
cat > "$VARIANT_DIR/mpconfigvariant.mk" <<'EOF'
FROZEN_MANIFEST = variants/smolix/manifest.py

MICROPY_PY_BTREE = 0
MICROPY_PY_FFI = 0
MICROPY_PY_SOCKET = 1
MICROPY_PY_THREAD = 0
MICROPY_PY_TERMIOS = 0
MICROPY_PY_SSL = 0
MICROPY_USE_READLINE = 0

MICROPY_VFS_FAT = 0
MICROPY_VFS_LFS1 = 0
MICROPY_VFS_LFS2 = 0
EOF
cat > "$VARIANT_DIR/mpconfigvariant.h" <<'EOF'
#define MICROPY_CONFIG_ROM_LEVEL (MICROPY_CONFIG_ROM_LEVEL_EXTRA_FEATURES)
#include "../mpconfigvariant_common.h"
EOF
cat > "$VARIANT_DIR/manifest.py" <<EOF
module("requests.py", base_path="$VARIANT_DIR")
module("urequests.py", base_path="$VARIANT_DIR")
module("mip.py", base_path="$VARIANT_DIR")
module("pip.py", base_path="$VARIANT_DIR")
EOF
cp "$PKG_DIR/src/modsmolix.c" "$VARIANT_DIR/modsmolix.c"
cp "$PKG_DIR/src/requests.py" "$VARIANT_DIR/requests.py"
cp "$PKG_DIR/src/urequests.py" "$VARIANT_DIR/urequests.py"
cp "$PKG_DIR/src/mip.py" "$VARIANT_DIR/mip.py"
cp "$PKG_DIR/src/pip.py" "$VARIANT_DIR/pip.py"
cp "$PKG_DIR/src/smolix_vk.c" "$VARIANT_DIR/smolix_vk.c"

cd "$SRC_DIR/micropython-${VERSION}/ports/unix"
make -j4 VARIANT=smolix CC=musl-gcc MPY_LIB_DIR="$VARIANT_DIR" \
    CFLAGS_EXTRA="-I$PKG_DIR/include -I/tmp/opencode/kheaders -DSMOLIX_MUSL_BUILD" \
    LDFLAGS_EXTRA="-static -Wl,-Ttext-segment=0x40000000" \
    STRIP= >/tmp/opencode/mp_build.log 2>&1

mkdir -p "$(dirname "$OUT")"
cp build-smolix/micropython "$OUT"
strip "$OUT" 2>/dev/null || true
chmod +x "$OUT"
echo "==> $OUT ready"
