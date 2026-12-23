#!/bin/bash
# build-x86.sh - builds np2nw for 32-bit x86: ../bin/np2-286, np2-386, np2-9821
#
#   cd sdl; CFLAGS="-O2 -march=bonnell -pipe" ./build-x86.sh        (bonnell = Intel Atom N270)
#
# Needs gcc for a 32-bit target, SDL 1.2 (or sdl12-compat) and SDL_ttf.  The ARM assembly is
# replaced by its C counterparts, as in tests/hosttest.py, and the
# direct KMS display by the direct X11 one (x11disp.c; X11=0: SDL only, without libX11).
#
# Profile guided optimisation:
#   PGO=gen BIN=bin-gen ./build-x86.sh     instrumented build; running it writes ../obj/<name>/*.gcda
#   mkdir -p ../prof/<name>; cp ../obj/<name>/*.gcda ../prof/<name>/; rm -r ../obj/<name>
#   PGO=use ./build-x86.sh                 uses $PROF/<name>/*.gcda (default PROF=../prof)
# A profile only fits the sources it was recorded with.
#
# Other variables: CC, LDFLAGS, JOBS (compilers at the same time), BIN (output directory),
# WARN (warning flags, default -w).
set -eu
cd "$(dirname "$0")"
export CC="${CC:-gcc}"
if ! $CC ${CFLAGS:-} -dM -E -x c /dev/null | grep -q '__i386__'; then
	echo "build-x86.sh: $CC does not build for 32-bit x86" >&2; exit 1
fi
JOBS=${JOBS:-$(nproc)}; BIN=../${BIN:-bin}; PROF=${PROF:-../prof}
mkdir -p "$BIN"

# -fno-pie: the emulator's global state is accessed directly, see makefile.rpi386
FLAGS="${CFLAGS:--O2 -pipe} -std=gnu17 -fcommon -fno-pie -fomit-frame-pointer -fsigned-char"
FLAGS="$FLAGS -fno-strict-aliasing -fwrapv-pointer ${WARN--w} -fpermissive -D_GNU_SOURCE=1"
FLAGS="$FLAGS -Darm_pc=gregs[REG_EIP] $(sdl-config --cflags)"
LINK="${LDFLAGS:--Wl,-O1,--as-needed} -no-pie"
LIBS="$(sdl-config --libs) -lSDL_ttf -lpthread -lm"
if [ "${X11:-1}" = 0 ]; then
	DISPLAY_C=../tests/kmsstub.c
else
	DISPLAY_C=./x11disp.c; FLAGS="$FLAGS -DNP2_X11DISP"; LIBS="$LIBS -lXext -lX11"
fi

case "${PGO:-}" in
	gen) PFLAGS='-fprofile-generate -fprofile-update=single'; LINK="$LINK -fprofile-generate" ;;
	use) PFLAGS='-fprofile-use -fprofile-partial-training -Wmissing-profile' ;;
	'') PFLAGS= ;;
	*) echo "build-x86.sh: PGO must be gen or use" >&2; exit 1 ;;
esac

c_sources() {	# list file -> its sources with C files instead of the ARM assembly
	tr -d '\r' < "$1" | sed -e 's|^arm/parts\.s$|../common/parts.c|' \
		-e 's|^arm/opngeng\.s$|../sound/opngeng.c|' -e 's|^arm/psggeng\.s$|../sound/psggeng.c|' \
		-e 's|^arm/sdraw\.s$|../vram/sdraw.c|' -e 's|^arm/makegrph\.s$|../vram/makegrph.c|' \
		-e "s|^\./kmsdisp\.c\$|$DISPLAY_C|"
}

header() {	# ARM compiler.h, output directory -> compiler.h for x86
	mkdir -p "$2"
	tr -d '\r' < "$1" | sed -E -e '/^#define[[:space:]]+(OPNGENARM|CPUSTRUC_MEMWAIT)/d' \
		-e 's/^#if defined\(__ARM_FEATURE_UNALIGNED\) && defined\(__ARMEL__\)/#if defined(__i386__)/' > "$2/compiler.h"
}

includes() { printf ' -I%s' "$@"; }

build() {	# name, defines and includes, sources...
	local name=$1 flags=$2 obj=../obj/$1 f objs=(); shift 2
	mkdir -p "$obj"
	# GCC looks for the profile next to the object file, under the same name
	if [ "${PGO:-}" = use ]; then cp "$PROF/$name"/*.gcda "$obj/"; fi
	printf '%s\n' "$@" | FL="$FLAGS $flags $PFLAGS" O=$obj xargs -P"$JOBS" -I{} sh -c \
		'$CC -c $FL "$1" -o "$O/$(basename "$1" .c).o" || { echo "FAILED $1" >&2; exit 255; }' _ {}
	for f in "$@"; do objs+=("$obj/$(basename "$f" .c).o"); done
	$CC $LINK "${objs[@]}" $LIBS -o "$BIN/$name"
	echo "built $BIN/$name"
}

header raspberrypi386/compiler.h ../obj/x86-386
header raspberrypi/compiler.h ../obj/x86-286
DIRS="../mem ../io ../cbus ../bios ../lio ../vram ../sound ../sound/vermouth ../sound/getsnd ../fdd
	../font ../generic ../embed ../embed/menu ../embed/menubase ."
I386=$(includes ../obj/x86-386 .. ../common ../codecnv ../i386c ../i386c/ia32 \
	../i386c/ia32/instructions ../i386c/ia32/instructions/fpu $DIRS)
I286=$(includes ../obj/x86-286 .. ../common ../codecnv ../i286c $DIRS)

S386=$(c_sources sources-386.txt)
# sdrawex.c only complements the ARM sdraw.s; sdraw.c already contains it
S9821="$S386 $(c_sources sources-pc9821.txt | grep -v sdrawex)"
# 286: everything of the 386 list outside i386c, and the C 286 core
S286="$(grep -vE '/i386c/|/debugsub386' <<< "$S386") ../debugsub.c $(ls ../i286c/*.c)"

build np2-386 "$I386" $S386
build np2-9821 "-DSUPPORT_PC9821 -DSUPPORT_CRT31KHZ $I386" $S9821
build np2-286 "$I286" $S286
