#!/bin/sh
# Build static musl bash at 0x40000000 for Smolix.
set -eu
SRC_DIR="/tmp/opencode/bashport"
TARBALL="$SRC_DIR/bash-5.2.37.tar.gz"
if [ ! -f "$TARBALL" ]; then
    mkdir -p "$SRC_DIR"
    wget -q -O "$TARBALL" https://ftp.gnu.org/gnu/bash/bash-5.2.37.tar.gz || \
        wget -q -O "$TARBALL" https://github.com/gnu/bash/releases/download/bash-5.2.37/bash-5.2.37.tar.gz
fi
cd "$SRC_DIR"
if [ ! -d bash-5.2.37 ]; then
    tar xzf "$TARBALL"
fi
cd bash-5.2.37
# Rebuild with high load address (linker script via -Ttext-segment).
make clean >/dev/null 2>&1 || true
CC=musl-gcc CFLAGS="-O2" LDFLAGS="-static" ./configure --without-bash-malloc --disable-nls --enable-static-link --disable-net-redirections --without-curses --prefix=/usr >/dev/null
# Patch termcap for musl-gcc implicit write warning.
if ! grep -q '#include <unistd.h>' lib/termcap/tparam.c; then
    sed -i '1i #include <unistd.h>' lib/termcap/tparam.c
fi
make -j4 >/dev/null 2>&1 || true
# Relink at 0x40000000.
musl-gcc -static -O2 -rdynamic -Wl,-Ttext-segment=0x40000000 -o bash-hi shell.o eval.o y.tab.o general.o make_cmd.o print_cmd.o dispose_cmd.o execute_cmd.o variables.o copy_cmd.o error.o expr.o flags.o jobs.o subst.o hashcmd.o hashlib.o mailcheck.o trap.o input.o unwind_prot.o pathexp.o sig.o test.o version.o alias.o array.o arrayfunc.o assoc.o braces.o bracecomp.o bashhist.o bashline.o list.o stringlib.o locale.o findcmd.o redir.o pcomplete.o pcomplib.o syntax.o xmalloc.o -L./builtins -lbuiltins -L./lib/glob -lglob -L./lib/sh -lsh -L./lib/readline -lreadline -L./lib/history -lhistory ./lib/termcap/libtermcap.a -L./lib/tilde -ltilde
mkdir -p /root/opencode/smolos/build/nx
cp bash-hi /root/opencode/smolos/build/nx/bash.uo
