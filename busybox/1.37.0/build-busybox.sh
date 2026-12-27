#!/bin/sh
# Build static musl BusyBox at 0x40000000 for Smolix.
# The BusyBox .config is stored gzip+base64 encoded in pkg.properties
# (PKG_BUILD_CONFIG_GZ_B64) alongside the normal package metadata.
set -eu
PKG_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
SRC_DIR="/tmp/opencode/busyboxport"
TARBALL="/tmp/opencode/busybox-1.37.0.tar.bz2"
VERSION=1.37.0
OUT="${1:-$PKG_DIR/busybox.elf}"

if [ ! -f "$TARBALL" ]; then
    wget -q -O "$TARBALL" "https://busybox.net/downloads/busybox-$VERSION.tar.bz2"
fi
mkdir -p "$SRC_DIR"
if [ ! -d "$SRC_DIR/busybox-$VERSION" ]; then
    tar xjf "$TARBALL" -C "$SRC_DIR"
fi
cd "$SRC_DIR/busybox-$VERSION"
sed -n "s/^PKG_BUILD_CONFIG_GZ_B64='\(.*\)'$/\1/p" "$PKG_DIR/pkg.properties" \
    | base64 -d | gzip -dc > .config
touch .config
make oldconfig </dev/null >/dev/null 2>&1
EXTRA_CFLAGS=""
if [ -d /tmp/opencode/kheaders ]; then
    EXTRA_CFLAGS="-I/tmp/opencode/kheaders"
fi
make -j4 CC=musl-gcc EXTRA_CFLAGS="$EXTRA_CFLAGS" \
    LDFLAGS="-static -Wl,-Ttext-segment=0x40000000" >/tmp/bb_build.log 2>&1
mkdir -p "$(dirname "$OUT")"
cp busybox "$OUT"
chmod +x "$OUT"
echo "==> $OUT ready"
