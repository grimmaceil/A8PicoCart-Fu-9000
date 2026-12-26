#!/bin/bash
# The Atari trackers' files (FW/mos/mos_mod.c) beside ASAP's converter: every module of ASAP's examples/ and what is made from them here (two songs, four
# channels, other addresses, other call rates, bytes behind the end; lifetime.mpt has MPT's own fault), and the SAP file asapconv makes of each:
#   the songs, the one to start with, the voices, the time between calls, every length; every song's outputs, 900 fields, bit for bit
#   a MD1 and a MD2 without its samples plays; each cut at 25, 50, 75% and FUZZ copies with bytes changed, under the sanitizers
#   players.h is what mkplayers.py makes (with MADS)
# MUS_DIR: a folder with asap/ (466f966); SKIP without. Nothing made from a tune goes into the repository. Usage (Linux/WSL)
HERE="$(cd "$(dirname "$0")" && pwd)"
export PYTHONDONTWRITEBYTECODE=1 ASAN_OPTIONS=detect_leaks=0 FUZZ=${FUZZ:-20}
[ -d "$MUS_DIR/asap/examples" ] || { echo "SKIP mod6: no MUS_DIR"; exit 0; }
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
bad=0
bash "$HERE/run_mos.sh" build "$T" || exit 1
[ -z "$MADS" ] || python3 "$HERE/../../tools/mkplayers.py" --check || bad=1
A="$MUS_DIR/asap"; gcc -O2 -w -I"$A" -o "$T/asapconv" "$A"/{asapconv,asap,asap-stdio}.c -lm || exit 1
mkdir "$T/m" "$T/alone"; cd "$T/m"
cp "$A"/examples/*.{cmr,tmc,mpt,cmc,FC,dmc,rmt,d15,md1,tm2,cm3,d8,md2,cms,tm8,dlt} .; cp *.md? ../alone
python3 -I - <<'P'
import glob
def w(b, i): return b[i] | b[i + 1] << 8
def put(b, i, v): b[i:i + 2] = bytes((v & 255, v >> 8))
def save(n, b): open(n, 'wb').write(b)
R = {f: bytearray(open(f, 'rb').read()) for f in glob.glob('*.*')}
def of(e): return next(bytearray(b) for f, b in R.items() if f.lower().endswith(e))
save('fast.mpd', of('.mpt'))
b = of('.cmc'); b[0x206 + 3] = 0x8F; save('two.cmc', b)						# the end of a song in the middle: a second one behind it
b = of('.tmc'); b[0x1A6 + 14 + 32:0x1A6 + 16 + 32] = b'\x80\x80'; save('two.tmc', b)
b = of('.tm2'); b[0x386 + 16 + 17] = 0; save('two.tm2', b)
b = of('.mpt'); b[0x1D0 + 4:0x1D0 + 6] = b'\xFF\0'; save('two.mpt', b)
b = of('.md1'); b[0x1D0 + 4:0x1D0 + 6] = b'\xFF\0'; save('barymag2.md1', b); save('barymag2.d15', of('.d15'))
b = of('.md2'); b[0x1D0 + 2:0x1D0 + 4] = b'\xFF\0'; save('spirit2.md2', b); save('spirit2.d8', of('.d8'))
save('../high.md1', of('.md1')); save('../high.d15', b'\xFE' + bytes(15) + b'\xFF' + bytes(12303))		# (samples at the memory's end, more bytes than they say)
b = of('.mpt')[:0x1D0 + 40]; m = w(b, 2); put(b, 4, m + 0x1CA + 40 - 21)										# (MPT's own fault, its first pattern behind the module's end)
for c in range(4): a = m + 0x1CA + c * 200; b[0x1C6 + c], b[0x1CA + c] = a & 255, a >> 8
b[6:0xC6] = bytes(0xC0); put(b, 6, m + 0x1CA + 800 - 20); save('../past.mpt', b)
save('eight.md1', of('.md1')); save('eight.d8', of('.d15'))					# (a MD1 whose samples are of the slower kind)
b = of('.dlt'); b[0x2006 + 2], b[0x2086 + 2] = 0x41, 0; save('two.dlt', b)
b = of('.fc')
for n in range(3): b[3 + n * 256 + 2] = 0xFE
save('two.fc', b)
for k in (1, 2, 3, 4):
	b = of('.tmc'); b[0x25] = k; save('rate%d.tmc' % k, b)
	b = of('.tm2'); b[0x25] = k; save('rate%d.tm2' % k, b)
	b = of('.rmt'); b[0xC] = k; save('rate%d.rmt' % k, b)
r = of('.rmt'); s = w(r, 0x14); at = s - w(r, 2) + 6; k = r[9] - 48; n = (w(r, 4) + 1 - s) // k; L = [r[at + i * k:at + i * k + k] for i in range(n)]
def rmt(name, lines, k):		# a song of lines of k tracks in its place, the jumps' addresses anew
	b = r[:at]; b[9] = 48 + k
	for x in lines: b += bytes((0xFE, x[1])) + (s + x[1] * k).to_bytes(2, 'little') + bytes(k - 4) if x[0] == 0xFE else x[:k]
	put(b, 4, s + len(lines) * k - 1); save(name, b)
end = [] if L[-1][0] == 0xFE else [b'\xFE\0']
rmt('four.rmt', L, 4)
rmt('two.rmt', L + end + L[1:4] + [bytes((0xFE, n + len(end)))], k)
P
for f in Lasermania.cmc title.cms kol5.cm3 Delirium_Tremens.cmr Euglena_Zielona.tmc fred.tm2 lifetime.mpt aurora_s.rmt four.rmt two.rmt barymag.md1; do		# elsewhere: where they stay, and under the players
	../asapconv --address=4321 -o "at4321_$f" "$f" && ../asapconv --address=0800 -o "low_$f" "$f"
	a=1000; [ "${f##*.}" = tm2 ] && a=1400
	../asapconv --address=$a -o "$T/low_$f" "$f"
done 2>&1 | grep -v '^$'
cp barymag.d15 at4321_barymag.d15; cp barymag.d15 low_barymag.d15; cp barymag.d15 ../low_barymag.d15
for f in Komar.mpt aurora_s.rmt; do cp $f "tail_$f"; head -c 100 /dev/zero >> "tail_$f"; cp $f "$T/tail_$f"; done
cat > ../one.sh <<'S'
f="$1"; T="$(cd .. && pwd)"; s="$T/$f.sap"; r="$f"; [ -f "../$f" ] && r="../$f"
../asapconv -o "$s" "$r" > "$s.e" 2>&1 || { echo "ASAP doesn't take $f: $(tail -1 "$s.e")"; exit; }
a="$(../fast "$f" l)"; b="$(../fast "$s" l)"
[ "$a" = "$b" ] || { echo "DIFFERS $f: $a, ASAP's $b"; exit; }
for k in $(seq 0 $((${a%%|*} - 1))); do for l in 262 312; do
	LINES=$l ../fast "$f" p $k 900 "$s.o" > "$s.t" && LINES=$l ../fast "$s" p $k 900 "$s.p" && cmp "$s.o" "$s.p" && echo "same $f song $k $l" || echo "DIFFERS $f song $k $l $(cat "$s.t")"
done; done
rm -f "$s".?
S
ls | grep -v -i '\.d15$\|\.d8$' > ../list
xargs -d '\n' -P ${JOBS:-$(nproc)} -I{} bash ../one.sh {} < ../list | sort > ../same.txt
grep -v '^same' ../same.txt; grep -q ^DIFFERS ../same.txt && bad=1
echo "mod6: $(wc -l < ../list) modules, $(grep -c '^same' ../same.txt) songs and pictures' rates the same, $(grep -c '^DIFFERS' ../same.txt) not"
for f in ../alone/*; do
	n="$(../fast $f p 0 600 ../o > ../t && od -An -v -tx4 ../o | tr ' ' '\n' | sort -u | wc -l)"
	[ "$n" ] && { [ "$n" -gt 1000 ] || [ "$f" = ../alone/spirit1.md2 ]; } || { echo "FAIL $f without its samples: $(cat ../t)"; bad=1; }		# (that one is nothing but samples)
done
for f in high.md1 past.mpt; do ../asan ../$f c $FUZZ > ../t 2>&1 || { echo "FAIL $f: $(grep -m 1 'FAIL\|ERROR' ../t)"; bad=1; }; done
xargs -d '\n' -P ${JOBS:-$(nproc)} -I{} ../asan {} c $FUZZ < ../list > ../cut.txt 2>&1 || bad=1
grep -v ' played$' ../cut.txt | head -40; awk '/ played$/ { p += $(NF - 3); a += $(NF - 1) } END { print "cut: " NR " files, " a " copies: " p " played, " a - p " refused" }' ../cut.txt
exit $bad
