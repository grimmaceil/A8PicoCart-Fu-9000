#!/bin/bash
# The trackers' core (FW/trk) on the PC and on a simulated Pico:
#   run_trk.sh				the generated files are trk/mk.py's; then, with the tunes, the four parts:
#     reference	libxmp's 623 test tunes, 1,500 ticks each: every voice's sample, volume, period and place as the untouched libxmp has them (SAME of them
#				  exactly, or the place alone off, where Protracker's change of sample falls inside a tick); music.h's promises over 600 fields; every tune comes to its end
#     cut		each tune's file at 25, 50 and 75% under the address and undefined sanitizers, and FUZZ copies of each with bytes changed: refused or
#				  played, nothing outside the file or the arena, in time
#     med4		a made-up MED 4: its synth sound's waveforms tick by tick, command E as MED's own player has it
#     tempo		a made-up IT of a click a row at BPM 130 for 180 s: every click within 2 ms of its time, and of it2play's
#   run_trk.sh arm [FIELDS [TUNE ...]]	the firmware's own (build/a8_pico_cart.elf, ELF=) on a simulated Pico at 250 MHz, trk_arm.mjs: the cache emptied
#				  before each field, waves on: a tune's average and longest field, its stack; over 8.6 ms on NTSC (LINES=312: 10.8) fails. The
#				  heaviest real tunes if none is named. ARENA=N: only so many bytes of the core's memory; PROF=N: what takes the longest
#   run_trk.sh vis [FIELDS]		the same Pico: every picture at 192 lines, the sliders, the panel and all nine filters, ms a field (the pictures' share: 2.9). WAY=N: how far deep space has come
# MUS_DIR: a folder with the clones libxmp (5c63c2f7), hivelytracker (f393ca7c) and it2play, where the study put them otherwise; without it SKIP.
# No tune nor anything made from one goes into the repository. Usage (Linux/WSL); arm-none-eabi-gcc, node: PATH or the maintainer's ~/opt, ~/.local
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$HERE/../.."
FW="$REPO/source/Pico VSCode Project/a8_pico_cart"
MUS_DIR="${MUS_DIR:-$REPO/.superpowers/sdd/2026-12-25-music/tmp/trackers}" SAME=${SAME:-511} FUZZ=${FUZZ:-6}
PATH="$PATH:$HOME/opt/arm-gnu/bin:$HOME/.local/bin"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
export T PYTHONDONTWRITEBYTECODE=1
bad=0
[ "$1" = vis ] || [ -d "$MUS_DIR/libxmp/src" ] || { echo "SKIP trk: no libxmp in MUS_DIR ($MUS_DIR)"; exit 0; }
if [ "$1" = arm ] || [ "$1" = vis ]; then
	VIS=; [ "$1" = arm ] || VIS=1
	E="${ELF:-$REPO/build/a8_pico_cart.elf}" N=${2:-3600} D="$MUS_DIR/libxmp/test-dev/data" H="$MUS_DIR/hivelytracker/Songs"; shift; shift
	arm-none-eabi-nm "$E" | grep -q ' trk_open$' || { echo "SKIP trk arm: no firmware with the trackers in it ($E): ./build.sh"; exit 0; }
	arm-none-eabi-objcopy -O binary "$E" "$T/fw.bin"		# names: the other machines' sets lie at .ov_trk's addresses
	arm-none-eabi-objdump -t "$E" | sed -nE 's/^([0-9a-f]{8}) (.{7}) (\S+)\t[0-9a-f]+ (\.hidden )?(.*)$/\1|\2|\3|\5/p' |
		awk -F'|' '$3 !~ /^\.ov_/ || $3 == ".ov_trk" { print $1, ($2 ~ /F/ ? "t" : "b"), $4 }' > "$T/fw.sym"
	[ -z "$VIS" ] || set -- vis-192-{0..17} vis-128-{18..20}
	[ $# = 0 ] && set -- "$D"/m/{4th_Symmetriad.it,Fight2.it,"another life.it",sll7.mod,xyce-dans_la_rue.xm,"memories of anna.mmd1"} "$D"/p/data_jack.s3m "$H"/{yoake_no_myoujou,drainage_proble}.hvl
	printf '%s\n' "$@" | REPO="$REPO" xargs -P ${JOBS:-$(nproc)} -d '\n' -n 1 node --single-threaded "$HERE/trk_arm.mjs" "$T/fw" $N || bad=1
	exit $bad
fi

build() {		# NAME FLAGS...: trk/ and the host, 4 at once
	local o="$T/$1"; shift; mkdir "$o.d"
	printf '%s\n' "$FW"/trk/[!h]*.c "$FW/trk/hvl.c" "$FW"/trk/loaders/*.c "$HERE/trk_host.c" | FL="$*" O="$o.d" H="$FW/trk" xargs -P ${JOBS:-$(nproc)} -d '\n' -n 1 sh -c \
		'gcc -g $FL -include "$H/trk.h" -I"$H" -fsingle-precision-constant -w -Werror=implicit-function-declaration -Werror=incompatible-pointer-types -c -o "$O/$(echo "$1" | sed "s|.*/trk/||; s|.*/||; s|/|_|").o" "$1"' _ &&
	gcc $* -o "$o" "$o.d"/*.o -lm || { echo "FAIL: the build"; exit 1; }
}
build fast -O2; build asan -O1 -fsanitize=address,undefined -fno-sanitize=shift,alignment -fno-sanitize-recover=all
mkdir "$T/ref"		# the untouched libxmp, its own way
( cd "$MUS_DIR/libxmp" && ls src/*.c src/loaders/*.c | grep -v 'win32\|lutgen' | O="$T/ref" xargs -P ${JOBS:-$(nproc)} -n 1 sh -c 'gcc -O2 -w -c -DLIBXMP_STATIC -DLIBXMP_NO_PROWIZARD -DLIBXMP_NO_DEPACKERS \
	-DHAVE_POWF -DHAVE_DIRENT -DHAVE_FNMATCH -D_REENTRANT -Iinclude -Isrc -Isrc/loaders -o "$O/$(echo "$1" | tr / _).o" "$1" 2>/dev/null' _
	gcc -O2 -w -DREF -DLIBXMP_STATIC -DFLAG_ACTIVE="$(sed -n 's/^#define FLAG_ACTIVE[ \t]*//p' src/mixer.c | tr -d ' \r')" -Iinclude -Isrc "$HERE/trk_host.c" "$T"/ref/*.o -o "$T/refx" -lm ) \
	|| { echo "FAIL: libxmp's build"; exit 1; }
mkdir -p "$T/mk/loaders"; python3 -I "$FW/trk/mk.py" "$MUS_DIR/libxmp" "$MUS_DIR/hivelytracker" "$T/mk" > "$T/mk.log" || bad=1
( cd "$T/mk" && find . -type f | while read -r f; do cmp -s "$f" "$FW/trk/$f" || echo "FAIL trk/$f is not mk.py's"; done ) | grep . && bad=1
find "$MUS_DIR/libxmp/test-dev" "$MUS_DIR/hivelytracker/Songs" -type f | grep -iE '\.(mod|xm|s3m|it|med|mmd.|ahx|hvl)$|/mod\.[^/]*$' | sort > "$T/tunes"
python3 -I "$HERE/trk_check.py" "$T" "$T/tunes" $SAME $FUZZ "$MUS_DIR/it2play" || bad=1
exit $bad
