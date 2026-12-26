#!/bin/bash
# The cores vgm (VGM, VGZ: FW/vgm) and ay (YM, VTX, PT3, AY, KSS: FW/ay) on the PC and on a simulated Pico:
#   run_ay.sh [PART ...]		all of them:
#     made		mkay.py's files: their tones within 1 Hz, at their times, on an NTSC and a PAL Atari; texts, songs, lengths, ends; the refusals
#     bad		every file of it: refused or played, under the address and undefined sanitizers
#     cut		every file cut at 25, 50 and 75%, and FUZZ copies with bytes changed: the same; MUS_DIR's too
#     same		at a step a chip tick, so that every write's tick tells, the study's prototype's outputs bit for bit: the VGZs and the YMs of 2 and 1 MHz, FIELDS
#				  fields each; the VTXs whole against their registers as libayemu unpacks them
#     gme		what is written to the chips, frame for frame, FRAMES of them: .AY and .KSS against Game_Music_Emu (mkay.py's, and MUS_DIR's); .PT3 against Bulba's
#				  own Z80 player, run by Game_Music_Emu
#     fm		the YM2612 (vgm_fm.c), sample for sample: the study's prototype on its own 106,680, by two sets of algorithms, which are all eight; MAME's fm.cpp (libvgm's
#				  copy, with the chip's own rounding) on writes by chance, FM_SEEDS times 200,000 samples, and all of its tables
#     sega		VGMs of the YM2612 and the SN76489, mkay.py's and MUS_DIR's, against libvgm: spectra, loudness (vgm_ref.c)
#   run_ay.sh arm [FIELDS [TUNE[:SONG] ...]]	the Pico alone (ay_arm.mjs): sizes, a tune's average and longest field, the stack, on NTSC and PAL. Without
#				  tunes all of MUS_DIR's and mkay.py's .AY and .KSS
# MUS_DIR/ayvgm: proto/ (the prototype), gme/ (libgme's sources), tunes/{vgz,ym,vtx,pt3,ay,kss}, ref/vtx (NAME.vtx.ym), ref/pt3 (NAME.pt3, NAME.ay). MUS_DIR/chips:
# bench/ (the study), src/libvgm. MUS_DIR/sega/tunes: .vgm, .vgz. Without them
# what needs it is SKIPped. All of it at once, a job a file. No tune nor anything made from one goes into the repository. Usage (Linux/WSL); arm-none-eabi-gcc, node: PATH or ~/opt, ~/.local
HERE="$(cd "$(dirname "$0")" && pwd)"; REPO="$(cd "$HERE/../.." && pwd)"
FW="$REPO/source/Pico VSCode Project/a8_pico_cart"; M="$MUS_DIR/ayvgm"
PATH="$PATH:$HOME/opt/arm-gnu/bin:$HOME/.local/bin"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
export ASAN_OPTIONS=detect_leaks=0 T M HERE REPO FUZZ=${FUZZ:-6} FIELDS=${FIELDS:-1200} FRAMES=${FRAMES:-3000} PYTHONDONTWRITEBYTECODE=1
J=$(nproc) bad=0 R_vgm=8 R_ay=70000			# (the core's ram: vgm uses none; the arena has 70K behind ay's statics)
mkdir -p "$T/m/vgm" "$T/m/ay"; python3 -I "$HERE/mkay.py" "$T/m" || exit 1
all() { xargs -r -d '\n' -P $J -I{} "$@"; }

if [ "$1" = arm ]; then
	N=${2:-600}; shift 2
	A=arm-none-eabi-; F="-mcpu=cortex-m0plus -mthumb -DNDEBUG -Wall -Wextra -Werror -std=gnu11 -ffunction-sections -fdata-sections"
	pico() {
		local X=$1 in o R i f b O
		[ $X = vgm ] && in="vgm fm" || in="ay z80run"; o="$T/$X.o"; mkdir "$o"; R=R_$X
		cat > "$o/ld" <<LD
ENTRY(entry)
SECTIONS
{
	/* the overlay, as memmap_custom.ld has it; what else runs in a field is in flash, but memcpy and memset: the ROM's */
	. = 0x20000000;
	.text : { KEEP(*(.start)) *ay_host.o(.text* .rodata*) *memcpy*(.text*) *memset*(.text*) . = ALIGN(4); }
	.ov : { __ov = .; $(for i in $in; do echo "*/$i.o(.text* .rodata* .data*)"; done) . = ALIGN(4); __ov_end = .; }
	.mu (NOLOAD) : { __bss_start__ = .; __mu = .; *$X.o/[!h]*.o(EXCLUDE_FILE(*ay_host.o) .bss* COMMON) . = ALIGN(8); __mu_end = .; . += ${!R}; }
	.bss (NOLOAD) : { *(.bss* COMMON) }
	_end = .; end = .;
	.flash 0x10200000 : { *(.text* .rodata* .flashcode* .data*) . = ALIGN(4); }
	/DISCARD/ : { *(.ARM.* .comment) }
	ASSERT(_end <= 0x20041000, "over the RAM")
}
LD
		for f in "$FW/$X"/*.c "$HERE/ay_host.c" "$FW/vgm/ay_mix.c"; do b="$(basename "$f" .c)"; case " $in ay_host " in *" $b "*) O=-O2;; *) O=-Os; esac
			${A}gcc $F $O -DX=$X -DRAM=${!R} -I"$FW" -I"$FW/fatfs" -c -o "$o/$b.o" "$f" || exit 1; done
		${A}gcc -mcpu=cortex-m0plus -mthumb -nostartfiles --specs=nosys.specs -Wl,--gc-sections,--no-warn-rwx-segments -T "$o/ld" -o "$o/p.elf" "$o"/*.o || exit 1
		${A}nm -nC "$o/p.elf" > "$T/$X.sym"; ${A}objcopy -O binary -R .flash "$o/p.elf" "$T/$X.bin"; ${A}objcopy -O binary -j .flash "$o/p.elf" "$T/$X.fla"
		awk -v x=$X 'function h(s, i, v) { for (v = i = 0; i++ < 8; ) v = v * 16 + index("0123456789abcdef", substr(s, i, 1)) - 1; return v } { a[$3] = h($1) }
			END { printf "%s: %d bytes of overlay, %d of static variables\n", x, a["__ov_end"] - a["__ov"], a["__mu_end"] - a["__mu"] }' "$T/$X.sym"
		${A}size "$o"/*.o | awk 'NR > 1 { print "  " $NF ": " $1 + $2 ", static " $3 }' | sed "s|$o/||" | grep -v ay_host
	}
	pico vgm > "$T/vgm.txt" & v=$!; pico ay > "$T/ay.txt" && wait $v || exit 1; cat "$T/vgm.txt" "$T/ay.txt"
	if [ $# -gt 0 ]; then printf '%s\n' "$@"; else ls -S "$M"/tunes/*/* "$M"/ref/pt3/*.ay "$MUS_DIR"/sega/tunes/*.vgm "$T"/m/vgm/{worst,worst1,stream,far,busy}.vg[mz] "$T"/m/ay/{three,cpc,hang}.ay "$T"/m/ay/{psg,scc,bank8,bank16}.kss 2>/dev/null | grep -v -- '-0[2-9]\.vgz\|-[1-9][0-9]\.vgz\|Quartet'; fi > "$T/list"		# (a VGZ's further songs are the first's kind; Quartet: over 2 MB)
	sed 's/.*/312 &\n262 &/' "$T/list" | all bash -c 'f="${1#* }"; case "$f" in *.[vV][gG]?*) c=vgm;; *) c=ay; esac; node --single-threaded "$HERE/ay_arm.mjs" "$T/$c" '$N' ${1%% *} "$f"' _ {} > "$T/arm.txt" || bad=1
	sort "$T/arm.txt" | uniq
	exit $bad
fi

build() {		# CORE NAME FLAGS...: the core with its .bss a section of a known name (music.c clears it before an open), and the host
	local x=$1 o="$T/$2" f r=R_$1; shift 2; mkdir "$o.d"
	for f in "$FW/$x"/*.c "$FW/vgm/ay_mix.c"; do gcc -std=gnu11 -g -Wall -Wextra -Werror "$@" -I"$FW" -I"$FW/fatfs" -c -o "$o.d/$(basename "$f" .c).o" "$f" & done; wait
	for f in "$FW/$x"/*.c "$FW/vgm/ay_mix.c"; do f="$o.d/$(basename "$f" .c).o"; [ -f "$f" ] || exit 1; objcopy --rename-section .bss=mu_core,alloc,load,contents,data "$f"; done
	gcc -std=gnu11 -g -Wall -Wextra -Werror "$@" -DX=$x -DRAM=${!r} -I"$FW" -I"$FW/fatfs" -o "$o" "$HERE/ay_host.c" "$o.d"/*.o -lm || exit 1
}
S="-O1 -fsanitize=address,undefined -fno-sanitize=shift,alignment,pointer-overflow -fno-sanitize-recover=all"
build vgm vfast -O2 & build ay afast -O2 & build vgm vasan $S & build ay aasan $S & wait
for x in vfast afast vasan aasan; do [ -x "$T/$x" ] || exit 1; done
cd "$T"

made() {
	cat > check.sh <<'S'
read core file what want <<< "$1"; x=./${core:0:1}fast f="m/$core/$file"
[ $what = t ] && { $x "$f" t $want | sed 's|^FAIL m/|FAIL |'; exit; }
got="$($x "$f" $what 0)"; [ "$got" = "$want" ] || echo "FAIL $core/$file: $got, want $want"
S
	{ LINES=262 all bash check.sh {} < m/list; grep ' t ' m/list | LINES=312 all bash check.sh {}; } > made.txt 2>&1
	python3 -I "$REPO/tools/mkfmtab.py" --check || bad=1		# (fm.c's tables are its)
	sort made.txt | head -40; [ -s made.txt ] && bad=1; echo "made: $(($(wc -l < m/list) + $(grep -c ' t ' m/list))) checks, $(grep -c . made.txt) failed"
}
bad() {
	{ ls m/vgm/* | sed 's|^|./vasan |'; ls m/ay/* | sed 's|^|./aasan |'; } | all bash -c '{} b' > bad.txt 2>&1 || bad=1
	grep -v ': played\|: refused' bad.txt | head -40; echo "bad: $(grep -c ': played' bad.txt) played, $(grep -c ': refused' bad.txt) refused"
}
cut() {
	{ ls m/vgm/* m/ay/*; [ -d "$M/tunes" ] && ls "$M"/tunes/vgz/*-01.vgz "$M"/tunes/{ym,vtx,pt3,ay,kss}/* "$M"/ref/pt3/*.ay 2>/dev/null; ls "$MUS_DIR"/sega/tunes/* 2>/dev/null; } | all bash -c 'case "$1" in *.[vV][gG]?*) x=./vasan;; *) x=./aasan; esac; $x "$1" c $FUZZ || [ $? = 3 ]' _ {} > cut.txt 2>&1 || bad=1		# (3: over 2 MB)
	grep -v ' played$\|^over 2 MB' cut.txt | head -40; awk '/ played$/ { p += $(NF - 3); a += $(NF - 1); n++ } END { print "cut: " n " files, " a " copies: " p " played, " a - p " refused" }' cut.txt
}
same() {
	[ -f "$M/proto/vgay.c" ] || { echo "SKIP same: no MUS_DIR"; return; }
	mkdir p; cp "$M"/proto/* p
	sed -i 's/ay_line\[312 + 1\]/ay_line[1300]/; s/8421376/8388608/' p/ay.inc; sed -i 's/uint16_t rate, lines/uint32_t rate, lines/' p/bench2.h		# a level a tick
	sed -i 's/(uint64_t)now \* lpu >> 32/TICK(now)/; s/int v = ay_line\[i\] + out\[i\]; out\[i\] = v > 32767 ? 32767 : v;/raw[i] = ay_line[i] + out[i];/; s/^static uint32_t now, vs/static int raw[1300]; static uint32_t CLK = 2000000; &/' p/vgay.c
	sed -i 's/for (int i = 0; i < n; i++) out\[i\] = ay_line\[i\];/for (int i = 0; i < n; i++) raw[i] = ay_line[i];/; s/^static struct {$/static int raw[1300]; static uint32_t CLK;\n&/; s/NUM(o); yf.step/CLK = clock; mu.rate = clock \/ 8; yf.step/' p/ymf.c
	sed -n 's/.*fir\[16\] = {\(.*\)};.*/#define FIR \1/p' "$FW/vgm/ay.inc" > p/fir.h
	cat > p/main.h <<'C'
#include "fir.h"
static int16_t b[1300];
int main(int c, char **v)		// FILE FIELDS OUT: a level a tick, then the core's filter; says the clock
{
	static const int fir[16] = {FIR}; static int h[32], n = 262 * 4;
	FILE *f = fopen(v[1], "rb"); DAT = malloc(2 << 20), SIZE = fread(DAT, 1, 2 << 20, f), f = fopen(v[3], "wb"), mu.rate = 250000, mu.lines = n;
	const char *e = x_open(); if (e) return 1;
	printf("%u\n", CLK), fflush(stdout); if (CLK % 1000000) return 1;		// (the others: no rate is a step a tick)
	x_song();
	for (int i = 0, j, k; i < atoi(v[2]) && !mu.end; i++) {
		x_play(b, n); if (mu.end) break;
		for (j = 0; j < n; j += 4) {
			int s = 0;
			for (k = 0; k < 28; k++) h[k] = h[k + 4];
			for (k = 0; k < 4; k++) h[28 + k] = raw[j + k] >> 1;
			for (k = 0; k < 16; k++) s += (h[k] + h[31 - k]) * fir[k];
			s >>= 14, fwrite(&s, 4, 1, f);
		}
	}
	return fclose(f);
}
C
	gcc -O2 -w -DHOST p/vgay.c -o pvgm && gcc -O2 -w -DHOST -DPK=40000 p/ymf.c -o pay || { bad=1; return; }
	cat > one.sh <<'S'
n="$(basename "$1")" o=o$$
case "$1" in
*.ref) f="${1%.ref}"; ./afast "$f" p 0 0 $o.m; ./afast "$M/ref/vtx/$(basename "$f").ym" p 0 0 $o.p;;
*) case "$1" in *vgz) x=v p=pvgm;; *) x=a p=pay; esac
	r="$(./${x}fast "$1" i)"; case "$r" in refused*|over*) echo "refused $n: ${r#refused: }"; exit; esac
	c=$(./$p "$1" $FIELDS $o.p) || { echo "not compared $n: a clock of $c Hz"; exit; }
	RATE=$((c / 32)) ./${x}fast "$1" p 0 $FIELDS $o.m > /dev/null;;
esac
w=$(($(stat -c %s $o.p) / 1048)); [ $w -gt 0 ] && cmp $o.p <(head -c $((w * 1048)) $o.m) > $o.c 2>&1 && echo "same $n, $w fields" || echo "DIFFERS $n: $(cat $o.c)"
rm -f $o.*
S
	{ ls "$M"/tunes/vgz/*-01.vgz "$M"/tunes/ym/*; ls "$M"/tunes/vtx/* | sed 's/$/.ref/'; } | all bash one.sh {} | sort > same.txt
	grep -v '^same' same.txt; echo "same: $(grep -c ^same same.txt) tunes the same, $(grep -c ^DIFFERS same.txt) not"; grep -q ^DIFFERS same.txt && bad=1
}
gme() {
	[ -f "$M/gme/Ay_Emu.cpp" ] || { echo "SKIP gme: no MUS_DIR"; return; }
	mkdir -p g l/ay l/vgm l/sms; cp "$M"/gme/* g; cp "$FW"/ay/* l/ay; cp "$FW"/vgm/ay* l/vgm; cp "$FW"/sms/sms{.h,_z80.c} l/sms; cp "$FW"/{music,cvideo}.h l
	sed -i '1i extern int frame_no; void hook(int r, int v);' g/{Ay,Kss}_Emu.cpp
	sed -i 's/apu.write( time, apu_addr, \([a-z_]*\) );/hook(apu_addr, \1), &/; s/next_play += play_period;/& frame_no++;/; s/GME_APU_HOOK( &emu, emu.ay_latch, data );/hook(emu.ay_latch, data);/; s/msx.scc->write( time(), scc_addr, data );/hook(256 + scc_addr, data), &/' g/{Ay,Kss}_Emu.cpp
	ls g/*.cpp "$HERE/ay_gme.cpp" | all bash -c 'g++ -O2 -w -DBLARGG_LITTLE_ENDIAN=1 -Ig -c -o "g/$(basename "$1").o" "$1"' _ {} && g++ -o glog g/*.o || { bad=1; return; }
	# the core with the same lines said: at the Z80's writes, and at pt3.c's frames
	sed -i 's/^#include "ay.h"/&\n#include <stdio.h>\nstatic int fr;\n#define LOG(r, v) printf("%d %02x %02x\\n", fr, (int)(r), (int)(v) \& 255)/; s/due += af.per;/& fr++;/; s/ay_port(t, latch, \([a-z]*\))/LOG(latch, \1), &/; s/scc_wr(at(left), a & 0xFF, v);/{ LOG(256 + ((a \& 0xDFFF) ^ 0x9800), v); & }/; s/^	ay_load(k);/& fr = 0, puts("start");/' l/ay/z80run.c
	cat > l/wrap.c <<'C'
#include <stdio.h>
#include <stdint.h>
int __real_pt3_frame(int, uint8_t *); void __real_pt3_song(void); static int fr;
void __wrap_pt3_song(void) { fr = 0, puts("start"), __real_pt3_song(); }
int __wrap_pt3_frame(int c, uint8_t *r) { int k = __real_pt3_frame(c, r), i; for (fr++, i = 0; i < 13 + (r[13] != 255); i++) printf("%d %02x %02x\n", fr, i, r[i]); return k; }
C
	gcc -std=gnu11 -O2 -w -DX=ay -DRAM=$R_ay -Il -I"$FW" -I"$FW/fatfs" -Wl,--wrap=pt3_frame,--wrap=pt3_song,-z,muldefs,--defsym=__start_mu_core=0,--defsym=__stop_mu_core=0 -o zlog "$HERE/ay_host.c" l/ay/*.c l/vgm/ay_mix.c l/wrap.c -lm || { bad=1; return; }
	cat > cmp.py <<'P'
import sys
MASK = {1: 15, 3: 15, 5: 15, 6: 31, 7: 63, 8: 31, 9: 31, 10: 31}
def rd(p, pt3):
	d = {}
	for l in open(p):
		f = l.split()
		if f == ['start']: d = {}
		elif len(f) == 3: r = int(f[1], 16); d.setdefault(int(f[0]), []).append((r, int(f[2], 16) & (MASK.get(r, 255) if pt3 else 255)))
	return d
pt3 = sys.argv[1].endswith('.pt3'); g, m = rd(sys.argv[2], pt3), rd(sys.argv[3], pt3)
if pt3: g.pop(0, 0); g = {k: v for k, v in g.items()}		# (the player's init: the chip silenced)
n = min(max(g, default=-1), max(m, default=-1)); n += n == 0; bad = [i for i in range(n) if g.get(i) != m.get(i)]; w = sum(len(v) for k, v in g.items() if k < n)
print('%s %s: %d frames, %d writes%s' % ('same' if w and not bad else 'DIFFERS', sys.argv[4], n, w, ', %d frames not, %s' % (len(bad), [(i, g.get(i, [])[:5], m.get(i, [])[:5]) for i in bad[:2]]) if bad else ''))
P
	cat > log.sh <<'S'
f="${1%:*}" s="${1##*:}" o=g$$; [ "$f" = "$1" ] && s=0; ./glog "${f/%.pt3/.ay}" $s $FRAMES > $o.g; ./zlog "$f" p $s $((FRAMES * 5 / 4)) $o.o > $o.m; python3 -I cmp.py "$f" $o.g $o.m "$(basename "$f"):$s"; rm -f $o.*
S
	{ for f in three.ay:{0,1} {cpc,over,hang,di}.ay {psg,pal,scc,ram,bank8,bank16}.kss; do echo m/ay/$f; done; ls "$M"/ref/pt3/* "$M"/tunes/{ay,kss}/* 2>/dev/null; } | all bash log.sh {} | sort > gme.txt
	grep -v ^same gme.txt; for k in pt3 ay kss; do echo "gme: .$k: $(grep -c "^same.*\.$k:" gme.txt) the same, $(grep -c "^DIFFERS.*\.$k:" gme.txt) not"; done; grep -q ^DIFFERS gme.txt && bad=1
	[ "$(ls "$M"/tunes/ay "$M"/tunes/kss 2>/dev/null | grep -c '\.')" -gt 0 ] || echo "gme: no real .AY or .KSS in MUS_DIR: those two only by made-up files"
}
L="$MUS_DIR/chips/src/libvgm"; I=(-I"$FW" -I"$FW/fatfs" -I"$FW/vgm")
chip() {		# FILE: MAME's fm.cpp as libvgm has it, but as the chip counts (Nuked-OPN2's ym3438.c, from its die): the envelopes' 4,096 is 1 again, a step has no part
			# below 1 before its multiple is taken, the third channel's own notes detune by themselves under the LFO too
	sed -E 's/OPN->eg_cnt\+\+;/if (++OPN->eg_cnt == 4096) OPN->eg_cnt = 1;/; s/= \(fc \* SLOT->mul\) >> 1;/= (fc >> 6) * SLOT->mul >> 1 << 6;/; s/\(\(finc \* (.*)mul\) >> 1\)/((finc >> 6) * \1mul >> 1 << 6)/; s/pm, kc, OPN->SL3.block_fnum\[(.)\]/pm, OPN->SL3.kcode[\1], OPN->SL3.block_fnum[\1]/' "$L/emu/cores/fmopn.c" > "$1"
	[ $(diff "$L/emu/cores/fmopn.c" "$1" | grep -c '^>') = 14 ] || { echo "FAIL: another fmopn.c than the one known"; return 1; }
}
fm() {
	local B="$MUS_DIR/chips/bench" F="-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Werror -std=gnu11" a; mkdir q
	if [ -f "$B/fmregs.h" ]; then
		for a in "4, 2, 5, 7, 0, 6" "1, 3, 1, 3, 1, 3"; do
			rm -rf q/s; mkdir q/s; cp "$B"/{fm.c,fmregs.h,fmtab.h,fmsin.h} q/s; mv q/s/fm.c q/s/study.c; sed -i "s/{4, 2, 5, 7, 0, 6}/{$a}/" q/s/fmregs.h
			gcc -O2 -w -c -o q/study.o q/s/study.c && gcc $F -DSTUDY "${I[@]}" -Iq/s -o q/study "$HERE/vgm_fm.c" "$FW/vgm/fm.c" q/study.o || { bad=1; return; }
			echo "fm: the study's, algorithms $a: $(./q/study study 120)" | tee -a q/out
		done
	else echo "SKIP fm: no study in MUS_DIR"; fi
	[ -f "$L/emu/cores/fmopn.c" ] || { echo "SKIP fm: no libvgm in MUS_DIR"; return; }
	chip q/fmopn.c || { bad=1; return; }
	sed -i -E 's/\(out_fm\[.\] (> 8191|< -8192)\) /&over++, /' q/fmopn.c		# (counted)
	printf 'long over;\n#include "fmopn.c"\nint mame_level(int phase, int att) { unsigned p = (att << 3) + sin_tab[phase]; return p < TL_TAB_LEN ? tl_tab[p] : 0; }\n' > q/mame.c
	gcc -O2 -w -DSNDDEV_SELECT -DSNDDEV_YM2612 -DEC_YM2612_GPGX -I"$L/emu/cores" -I"$L" -c -o q/mame.o q/mame.c && gcc -O2 -w -I"$L" -c -o q/log.o "$L/emu/logging.c" && gcc $F "${I[@]}" -o q/mame "$HERE/vgm_fm.c" "$FW/vgm/fm.c" q/{mame,log}.o -lm || { bad=1; return; }
	seq ${FM_SEEDS:-48} | all ./q/mame mame {} 200000 > q/mame.txt
	grep -v "^[0-9]* samples, 0 not" q/mame.txt | head; awk '/ 0 not the same/ { n++; s += $1; c += $7 } END { print "fm: MAME'"'"'s: " n " runs the same, " s " samples, in " c " of them a channel over its 14 bits" }' q/mame.txt
	grep -q "FAIL\|rror" q/out q/mame.txt && bad=1; [ $(grep -c " 0 not the same" q/mame.txt) = ${FM_SEEDS:-48} ] || bad=1
}
sega() {
	[ -f "$L/vgm2wav.cpp" ] || { echo "SKIP sega: no libvgm in MUS_DIR"; return; }
	local D="-O2 -w -DSNDDEV_SELECT -DSNDDEV_SN76496 -DSNDDEV_YM2612 -DEC_YM2612_GPGX -DEC_SN76496_MAME -DHAVE_STDINT_H -DVGM_LITTLE_ENDIAN -I." f
	mkdir -p v/o w; cp -r "$L"/{emu,player,utils,*.h,vgm2wav.cpp} v; chip v/emu/cores/fmopn.c || { bad=1; return; }
	sed -i 's/masterVol = 0x10000;/masterVol = 0x2000;/' v/vgm2wav.cpp		# (six channels at once would be over the 24 bits)
	(cd v; for f in emu/{SoundEmu,Resampler,panning,logging,dac_control}.c emu/cores/{sn764intf,sn76496,2612intf,fmopn}.c player/{dblk_compr,helper}.c utils/{DataLoader,FileLoader,MemoryLoader,StrUtils-CPConv_IConv}.c player/{playera,playerbase,vgmplayer,vgmplayer_cmdhandler,s98player,droplayer,gymplayer}.cpp vgm2wav.cpp; do echo "$f"; done | all bash -c 'case $1 in *.c) c=gcc;; *) c=g++; esac; $c '"$D"' -c -o o/$(basename ${1%.*}).o $1' _ {}; g++ -o ../vgm2wav o/*.o -lz -lm) && gcc -O2 -Wall -Wextra -Werror -o vref "$HERE/vgm_ref.c" -lm || { bad=1; return; }
	cat > ref.sh <<'S'
read least db f <<< "$1"; n="$(basename "$f")" o=w/$$
./vfast "$f" i | grep -q "VGM YM2612\|VGM SN76489" || exit 0		# (an AY's)
./vfast "$f" p 0 $(python3 -Ic 'import gzip, struct, sys; d = open(sys.argv[1], "rb").read(); d = gzip.decompress(d) if d[:2] == b"\x1f\x8b" else d; print(struct.unpack_from("<I", d, 0x18)[0] // 735)' "$f") $o.m > $o.t || { echo "$n: $(cat $o.t)"; exit; }
./vgm2wav --bps 24 --samplerate 188400 --fade 0 --loops 2 "$f" $o.w > /dev/null 2>&1; ./vref "$n" $o.m $o.w $least $db; rm -f $o.*
S
	{	# likeness at the least, loudness in dB: the FM's and the DAC's against the PSG's alone, 6 dB lower, as libvgm turns a file up that has only that
		for f in sms noise gg; do echo .99 -49.6 m/vgm/$f.vgm; done; for f in algs three sides pcm again drumloop worst1; do echo .99 -43.6 m/vgm/$f.vgm; done; for f in md.vgm worst.vgm fm.vgz; do echo .94 -43.6 m/vgm/$f; done
		# (a real tune: only that nothing is badly wrong. Its SSG-EG isn't played, libvgm's PSG swings to both sides, and voices in unison have other phases)
		ls "$MUS_DIR"/sega/tunes/* 2>/dev/null | sed 's/^/.75 -43.6 /'; } | all bash ref.sh {} | sort > sega.txt
	cat sega.txt; echo "sega: $(grep -c alike sega.txt) files compared, $(grep -c FAIL sega.txt) not alike"; grep -q FAIL sega.txt && bad=1
}
set -- ${@:-made bad cut same gme fm sega}
for p; do (bad=0; $p; exit $bad) > $p.out 2>&1 & w="$w $!"; done		# (each has files of its own)
for k in $w; do wait $k || bad=1; done
for p; do cat $p.out; done
exit $bad
