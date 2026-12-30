#!/bin/bash
# Host-side unit tests for the parts of the firmware that don't need a Pico,
# and a small flash file system image (tests/sim/flashfs.img) for the bus
# simulation's directory test.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$HERE/../source/Pico VSCode Project/a8_pico_cart"
OUT="$(mktemp -d)"; export OUT
# What doesn't depend on the rest runs beside it: par CMD... starts it, its output kept; pardone waits for all of them, shows them in their
# order and ends the suite if one failed (one killed before it wrote its code has failed too)
np=0
par() { local o="$OUT/par.$((np += 1))"; { local r=0; ( set -e; "$@" ) > "$o" 2>&1 || r=$?; echo $r > "$o.rc"; } & }
pardone() {
	local i r=0
	wait
	for i in $(seq $np); do cat "$OUT/par.$i"; [ "$(cat "$OUT/par.$i.rc" 2>/dev/null)" = 0 ] || r=1; done
	return $r
}
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_bus_timing.c" -o "$OUT/test_bus_timing"
"$OUT/test_bus_timing"
# flash_fs.c, the USB drive's sectors in the flash's 4K blocks, on a fake flash
# (the SDK headers it includes are empty here: the test has what it uses of them)
mkdir -p "$OUT/sdk/pico" "$OUT/sdk/hardware" && touch "$OUT/sdk/pico/stdlib.h" "$OUT/sdk/hardware/flash.h" "$OUT/sdk/hardware/sync.h"
gcc -std=c11 -O2 -Wall -Wextra -Werror -Wno-int-to-pointer-cast -I"$FW" -I"$OUT/sdk" "$HERE/test_flash_fs.c" "$FW/remember.c" -o "$OUT/test_flash_fs"
"$OUT/test_flash_fs"
# ... and the drive through a power cut at every flash step, with FatFs as the cart has it
gcc -O2 -w -I"$FW/fatfs" -c "$FW/fatfs/ff.c" -o "$OUT/ff.o" && gcc -O2 -w -I"$FW/fatfs" -c "$FW/fatfs/ffunicode.c" -o "$OUT/ffunicode.o"
gcc -std=c11 -O2 -Wall -Wextra -Werror -Wno-int-to-pointer-cast -I"$FW" -I"$FW/fatfs" -I"$OUT/sdk" "$HERE/test_power_cut.c" "$FW/save.c" "$FW/remember.c" "$OUT/ff.o" "$OUT/ffunicode.o" -o "$OUT/test_power_cut"
"$OUT/test_power_cut"
# flash FS image: five files the menu lists, sorted ALPHA.CAR first (CAR, ROM,
# XEX, and two blank single density ATRs, one with a name longer than the
# menu's line: the simulation's drivetest). The CAR is an 8K cartridge of
# "A8PC" lines and the XEX 300 bytes of "XEX" lines: the simulation's Remember
# tests look for them on the bus. flashfs-r.img has a folder, for those tests.
# a music session's part on core 0 (music.c), with a made-up core, over FatFs on a volume in memory
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -fno-pie -no-pie -I"$FW" -I"$FW/fatfs" -o "$OUT/test_music" "$HERE/test_music.c" "$FW/save.c" "$FW/remember.c" "$FW/cvideo.c" "$FW/video.c" "$FW/inflate.c" "$FW/vpad.c" "$FW/menu_names.c" "$OUT/ff.o" "$OUT/ffunicode.o" -lm
"$OUT/test_music"
# its pictures (vis.c): every row written, no flashing, both standards, all palettes
gcc -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize=shift -fno-sanitize-recover=all -D_DEFAULT_SOURCE -I"$FW" "$HERE/test_vis.c" -lm -o "$OUT/test_vis"
seq 0 15 | xargs -P "${JOBS:-$(nproc)}" -n 1 "$OUT/test_vis" "$HERE/../tools/a8video"		# (a picture each; 15: those of silence)
# the trackers against libxmp and Hively Tracker, about a minute; SKIP without them (MUS_DIR)
par bash "$HERE/music/run_trk.sh"
# SID, SAP and NSF, made-up and spoiled files (with MUS_DIR the real ones); the Atari trackers against ASAP (SKIP without)
par bash "$HERE/music/run_mos.sh"
# VGM, YM, VTX, PT3, AY, KSS (vgm/, ay/)
par bash "$HERE/music/run_ay.sh"
par bash "$HERE/music/run_gbs.sh"
# SPC, made-up and spoiled files; beside snes_spc with MUS_DIR
par bash "$HERE/music/run_spc.sh"
# MP3 beside minimp3 (vec: SKIP without), a minute
par bash "$HERE/music/run_mp3.sh"
par bash "$HERE/music/run_mod6.sh"
gcc -O1 -w -I"$FW" -I"$FW/fatfs" -o "$OUT/mkflashfs" "$HERE/mkflashfs.c" "$FW/fatfs/ff.c" "$FW/fatfs/ffunicode.c"
{ printf 'CART\000\000\000\001\000\000\000\000\000\000\000\000'; yes A8PC | head -c 8192; } > "$OUT/ALPHA.CAR"
head -c 8192 /dev/zero > "$OUT/beta.rom"; yes XEX | head -c 300 > "$OUT/GAMMA.XEX"
LONG="$OUT/Long name test disk - a name over 31 characters - Disk 1.atr"
{ printf '\226\002\200\026\200\000'; head -c 92170 /dev/zero; } > "$LONG"; cp "$LONG" "$OUT/SHORT.ATR"
"$OUT/mkflashfs" "$HERE/sim/flashfs.img" "$OUT/ALPHA.CAR" "$OUT/beta.rom" "$OUT/GAMMA.XEX" "$LONG" "$OUT/SHORT.ATR" > /dev/null
cp "$OUT/ALPHA.CAR" "$OUT/PACMAN.CAR"; cp "$OUT/SHORT.ATR" "$OUT/DISK1.ATR"; cp "$OUT/SHORT.ATR" "$OUT/DISK2.ATR"
"$OUT/mkflashfs" "$HERE/sim/flashfs-r.img" "$OUT/ALPHA.CAR" GAMES/ "$OUT/PACMAN.CAR" "$OUT/DISK1.ATR" "$OUT/DISK2.ATR" > /dev/null
# flashfs-s.img: a search's results in a folder (bus_sim.mjs searchtest): ALPHA.CAR in the root, GAMES/ with
# PACMAN.CAR, DISK1.ATR and the long-named disk (there only)
"$OUT/mkflashfs" "$HERE/sim/flashfs-s.img" "$OUT/ALPHA.CAR" ARCADE/ GAMES/ "$OUT/PACMAN.CAR" "$OUT/DISK1.ATR" "$LONG" > /dev/null
# flashfs-n.img: a NES game in the menu (bus_sim.mjs nestest): GAME.NES and tiny.nes, made-up iNES files (a 16K program
# and 8K of graphics, the pattern's bytes: no game of anyone's), BAD.NES (ALPHA.CAR's bytes: an Atari cartridge
# renamed), GAME.ROM and GAME.BIN (8K without a header), GAME12.ROM (12K: a 2600's size alone), GAME.FDS (not listed) and GAME.NSF (a tune); GAME.GB and GAME.GBC (32K, no
# mapper, the header's sum right), GAME.A26 (4K), GAME.SMS (32K), and what the menu refuses: BAD.GB (no such sum), BAD.GBC (for the colour
# machine alone, $C0), BAD.A26, BAD.SMS (ALPHA.CAR: no 2600 cartridge's size, no multiple of 8K). By their bytes, whatever the name (v0.3.24): NES.BIN
# (GAME.NES's), GB.ROM (GAME.GB's with the logo's first bytes), SMS.BIN (GAME.SMS's with TMR SEGA at $7FF0)
python3 - "$OUT" <<'PY'
import sys
o = sys.argv[1] + '/'
pat = bytes((((p * 131) ^ ((p >> 9) * 29) ^ ((p >> 13) * 7)) + 0x35) & 0xff for p in range(32768))
for n in ('GAME.NES', 'tiny.nes'):
    open(o + n, 'wb').write(b'NES\x1a\x01\x01' + bytes(10) + pat[:24576])
for n in ('GAME.ROM', 'GAME.BIN'):
    open(o + n, 'wb').write(pat[:8192])
open(o + 'GAME12.ROM', 'wb').write(pat[:12288])
open(o + 'GAME.FDS', 'wb').write(b'FDS\x1a\x01' + bytes(11) + pat[:8192])
open(o + 'GAME.NSF', 'wb').write(b'NESM\x1a\x01' + bytes(122) + pat[:8192])
for n, colour in (('GAME.GB', 0), ('GAME.GBC', 0x80), ('BAD.GBC', 0xC0)):
    h = pat[0x134:0x143] + bytes((colour, 0, 0, 0, 0, 0, 0, 0, 0, 0))
    open(o + n, 'wb').write(pat[:0x134] + h + bytes((-sum(h) - 25 & 255,)) + pat[0x14E:])
g = open(o + 'GAME.GB', 'rb').read()
open(o + 'GB.ROM', 'wb').write(g[:0x104] + bytes.fromhex('CEED6666CC0D000B') + g[0x10C:])
open(o + 'NES.BIN', 'wb').write(open(o + 'GAME.NES', 'rb').read())
open(o + 'BAD.GB', 'wb').write(pat)
open(o + 'GAME.A26', 'wb').write(pat[:4096])
open(o + 'GAME.SMS', 'wb').write(pat)
open(o + 'SMS.BIN', 'wb').write(pat[:0x7FF0] + b'TMR SEGA' + pat[0x7FF8:])
PY
for n in BAD.NES BAD.A26 BAD.SMS; do cp "$OUT/ALPHA.CAR" "$OUT/$n"; done
( cd "$OUT" && ./mkflashfs "$HERE/sim/flashfs-n.img" GAME.NES tiny.nes BAD.NES GAME.ROM GAME.BIN GAME12.ROM GAME.FDS GAME.NSF GAME.GB GAME.GBC GAME.A26 GAME.SMS BAD.GB BAD.GBC BAD.A26 BAD.SMS NES.BIN GB.ROM SMS.BIN > /dev/null )
# flashfs-big.img: seven made-up cartridges over 128K (CAR types 30, 31, 32, 42, 61, 64, 75:
# bigcart.h), each payload byte BIGPAT of its place (bus_sim.mjs has the same
# rule, so no file of anyone's is needed)
python3 - "$OUT" <<'PY'
import sys
pat = lambda p: (((p * 131) ^ ((p >> 9) * 29) ^ ((p >> 13) * 7)) + 0x35) & 0xff
for t, size in ((30, 262144), (31, 524288), (32, 1048576), (42, 1048576), (61, 2097152), (64, 2097152), (75, 1048576)):
    body = bytes(pat(p) for p in range(size))
    head = b'CART' + t.to_bytes(4, 'big') + (sum(body) & 0xffffffff).to_bytes(4, 'big') + bytes(4)
    open('%s/BIG%d.CAR' % (sys.argv[1], t), 'wb').write(head + body)
PY
"$OUT/mkflashfs" "$HERE/sim/flashfs-big.img" "$OUT/BIG30.CAR" "$OUT/BIG31.CAR" "$OUT/BIG32.CAR" "$OUT/BIG42.CAR" "$OUT/BIG61.CAR" "$OUT/BIG64.CAR" "$OUT/BIG75.CAR" > /dev/null
# flashfs-rand*.img: BIGRAND of three types, each alone, and its CAR beside it: bcrun='s, whose program stays in a bank long enough for the
# buffer to fill (the scripted runs switch every few dozen cycles: core 1 never reads the flash in them)
# (the CARs need MADS, once: MADS=... python tests/mkbigtest.py --rand --types 12,30,108 --out tests/sim; run_all.sh says so if they aren't there)
for t in 12 30 108; do [ ! -f "$HERE/sim/BIGRAND$t.CAR" ] || "$OUT/mkflashfs" "$HERE/sim/flashfs-rand$t.img" "$HERE/sim/BIGRAND$t.CAR" > /dev/null; done
# flashfs-x.img: an XEX over the old 128K limit (v0.3.14: an XEX runs from flash, the feed's pages read ahead
# into the XIP cache by core 1), 135,468 bytes (its last page part of one), each byte BIGPAT of its place, alone
python3 - "$OUT" <<'PY'
import sys
open('%s/BIGXEX.XEX' % sys.argv[1], 'wb').write(bytes(((((p * 131) ^ ((p >> 9) * 29) ^ ((p >> 13) * 7)) + 0x35) & 0xff) for p in range(135468)))
PY
"$OUT/mkflashfs" "$HERE/sim/flashfs-x.img" "$OUT/BIGXEX.XEX" > /dev/null
# flashfs-4m.img: a made-up Flash MegaCart 4 MB (CAR type 63), the same pattern, alone: the largest image
python3 - "$OUT" <<'PY'
import sys
body = bytes(((((p * 131) ^ ((p >> 9) * 29) ^ ((p >> 13) * 7)) + 0x35) & 0xff) for p in range(4194304))
open(sys.argv[1] + '/BIG63.CAR', 'wb').write(b'CART' + (63).to_bytes(4, 'big') + (sum(body) & 0xffffffff).to_bytes(4, 'big') + bytes(4) + body)
PY
"$OUT/mkflashfs" "$HERE/sim/flashfs-4m.img" "$OUT/BIG63.CAR" > /dev/null
# flashfs-fam.img: a made-up CAR of every type up to 128K and of the new larger ones (bigcart.h: the 400/800 serves
# them all with one engine), F01.CAR to F111.CAR, and four files without a header (16K; 32K, 64K, 128K: XEGS by
# size). The same pattern; where the type shows $8000-$9FFF at power-on, 0 at the place the OS reads as $9FFC
# (the 400/800's patch: docs/DEVELOPMENT.md). Those without a header end in a start block, as a dump of their guess does
python3 - "$OUT" <<'PY'
import sys
pat = lambda p: (((p * 131) ^ ((p >> 9) * 29) ^ ((p >> 13) * 7)) + 0x35) & 0xff
FAM = [(1, 8), (2, 16), (3, 16), (8, 64), (9, 64), (10, 64), (11, 64), (12, 32), (13, 64), (14, 128), (15, 16), (17, 128), (18, 40), (22, 32), (23, 256), (24, 512), (25, 1024),
       (26, 16), (27, 32), (28, 64), (29, 128), (33, 32), (34, 64), (35, 128), (36, 256), (37, 512), (38, 1024), (39, 8), (40, 16), (41, 128), (43, 128), (44, 8), (45, 16), (46, 4),
       (50, 64), (51, 128), (52, 32), (54, 128), (55, 256), (56, 512), (57, 2), (58, 4),
       (21, 8), (53, 8), (59, 4), (67, 64), (69, 32), (70, 64), (104, 8), (105, 16), (106, 32), (107, 64), (108, 128), (109, 256), (110, 512), (111, 1024)]
LO = {2, 12, 13, 14, 18, 40, 67} | set(range(23, 39))
RIGHT = {21: 0x1ffc, 53: 0x1ffc, 59: 0x0ffc}		# an image at $8000 only: 0 at its $9FFC, as a right slot cartridge has it (never patched)
names = []
for t, k in FAM:
    body = bytearray(pat(p) for p in range(k * 1024))
    if t in LO:
        body[0x4ffc if t == 18 else 0x1ffc] = 0
    if t in RIGHT:		# ... and its init address at $9FFE: $8010 (the 4K: $9010)
        body[RIGHT[t]] = 0
        body[RIGHT[t] + 2:RIGHT[t] + 4] = bytes([0x10, 0x90 if t == 59 else 0x80])
    names.append('F%02d.CAR' % t)
    open('%s/%s' % (sys.argv[1], names[-1]), 'wb').write(b'CART' + t.to_bytes(4, 'big') + (sum(body) & 0xffffffff).to_bytes(4, 'big') + bytes(4) + body)
for k in (16, 32, 64, 128):
    body = bytearray(pat(p) for p in range(k * 1024))
    body[0x1ffc] = 0
    body[-6:] = bytes([0x10, 0xa0, 0, 4, 0x10, 0xa0])
    names.append('R%03d.ROM' % k)
    open('%s/%s' % (sys.argv[1], names[-1]), 'wb').write(body)
open(sys.argv[1] + '/fam.list', 'w').write('\n'.join(names))
PY
( cd "$OUT" && ./mkflashfs "$HERE/sim/flashfs-fam.img" $(cat fam.list) > /dev/null )
# flashfs-pick.img: a cartridge image is what its bytes say, whatever its name (bigcart.h; the spec
# docs/superpowers/specs/2026-12-18-cart-type-pick-design.md): a CAR named .BIN (H45.BIN: OSS 043M 16K) and one named .ROM
# (H33.ROM: Switchable XEGS 32K, 0 at the place the OS reads as $9FFC), and an 8K .BIN without a header (R008.BIN) made as
# a Low bank 8K image: 0 at its $9FFC, its start $8010 at $9FFE (the type list; the simulation picks 53). load_file's
# other ways, each a file without a header: 2K (R002.BIN: one type, 57, and the 2600's line), 3K (R003.ROM: no type that
# size), 16K named .CAR (R016.CAR, R016.ROM's bytes: the list, a .CAR too), 40K (R040.ROM: one type, Bounty Bob; with
# a right slot cartridge none: its refusal), 256K (R256.ROM: with a right slot cartridge J(atari)Cart alone, never
# started unpicked: the list, with the 2600's line); and W016.CAR, "CART" with type 2's header but 16K in all
# (16 + 16K wanted: "CAR file is wrong size", not the list). The same pattern; 16K and over 0 at the place the OS reads
# as $9FFC. The start block (v0.3.24): R016.CAR's as R016.ROM's; W064.ROM, 64K, has it at the end of its first 8K, where the 8K
# banks' types show it at power-on (Williams first of them); the others none
python3 - "$OUT" <<'PY'
import sys
pat = lambda p: (((p * 131) ^ ((p >> 9) * 29) ^ ((p >> 13) * 7)) + 0x35) & 0xff
for t, k, name in ((45, 16, 'H45.BIN'), (33, 32, 'H33.ROM')):
    body = bytearray(pat(p) for p in range(k * 1024))
    if t == 33:
        body[0x1ffc] = 0
    open('%s/%s' % (sys.argv[1], name), 'wb').write(b'CART' + t.to_bytes(4, 'big') + (sum(body) & 0xffffffff).to_bytes(4, 'big') + bytes(4) + body)
body = bytearray(pat(p) for p in range(8192))
body[0x1ffc] = 0
body[0x1ffe:0x2000] = bytes([0x10, 0x80])
open(sys.argv[1] + '/R008.BIN', 'wb').write(body)
for k, name in ((2, 'R002.BIN'), (3, 'R003.ROM'), (16, 'R016.CAR'), (40, 'R040.ROM'), (64, 'W064.ROM'), (256, 'R256.ROM')):
    body = bytearray(pat(p) for p in range(k * 1024))
    if k >= 16:
        body[0x1ffc] = 0
    if k in (16, 64):
        at = 0x3ffa if k == 16 else 0x1ffa
        body[at:at + 6] = bytes([0x10, 0xa0, 0, 4, 0x10, 0xa0])
    open('%s/%s' % (sys.argv[1], name), 'wb').write(body)
open(sys.argv[1] + '/W016.CAR', 'wb').write(b'CART' + (2).to_bytes(4, 'big') + bytes(8) + bytes(pat(p) for p in range(16368)))
PY
"$OUT/mkflashfs" "$HERE/sim/flashfs-pick.img" "$OUT/H33.ROM" "$OUT/H45.BIN" "$OUT/R002.BIN" "$OUT/R003.ROM" "$OUT/R008.BIN" "$OUT/R016.CAR" "$OUT/R040.ROM" "$OUT/R256.ROM" "$OUT/W016.CAR" "$OUT/W064.ROM" > /dev/null
# flashfs-16.img: the 8K CAR and a 16K ROM (all $FF, no header: the type
# list), for the right slot test: on an 800 with a cartridge there, the
# list has only the 16K types that leave $8000-$9FFF to it
# ($9FFC = 0 in it, as XL/XE carts have it: the 400/800 patch in load_file, launch16)
{ head -c 8188 /dev/zero | tr '\000' '\377'; printf '\000'; head -c 8195 /dev/zero | tr '\000' '\377'; } > "$OUT/BIG16K.ROM"
"$OUT/mkflashfs" "$HERE/sim/flashfs-16.img" "$OUT/ALPHA.CAR" "$OUT/BIG16K.ROM" > /dev/null
# flashfs-m.img: eleven small disk images (40 sectors), for the ten-disk drive list
# (every byte of disk n's sectors is n: the simulation's disktest tells the disks apart)
M=(); for i in 01 02 03 04 05 06 07 08 09 10 11; do { printf '\226\002\100\001\200\000'; head -c 10 /dev/zero; head -c 5120 /dev/zero | tr '\000' "\\$(printf '%03o' $((10#$i)))"; } > "$OUT/DISK$i.ATR"; M+=("$OUT/DISK$i.ATR"); done
# (disk 10: 720 sectors, 462 with the bytes that tell Mr. Robot's: disktest wants the cart's three changes there and nowhere else)
python3 -c "import sys; d = bytearray(b'\\n' * 92160); d[461 * 128 + 12:461 * 128 + 20] = d[460 * 128 + 12:460 * 128 + 20] = bytes.fromhex('eb0981c32d1fc471'); sys.stdout.buffer.write(bytes([0x96, 2, 0x80, 0x16, 0x80] + [0] * 11) + d)" > "$OUT/DISK10.ATR"
"$OUT/mkflashfs" "$HERE/sim/flashfs-m.img" "${M[@]}" > /dev/null
# flashfs-f.img (the formats: flashfs-t.img is the text reader's), for the simulation's tapetest: an ATX (tests/mkatx.py's), an
# ATR, a tape (tests/mkcas.py's) and a tape with an 'fsk ' chunk
python3 "$HERE/mkatx.py" "$OUT/PROT.ATX"
# (the tape's boot file, made up: header $00 $02 LOAD $3000 INIT $3006, then (11i + 3) & $FF; VOID.CAS: no boot file)
python3 -c "import sys; sys.stdout.buffer.write(bytes([0, 2, 0, 0x30, 6, 0x30] + [(11 * i + 3) & 255 for i in range(250)]))" > "$OUT/BOOT.bin"
python3 "$HERE/mkcas.py" "$OUT/TAPE.CAS" --boot "$OUT/BOOT.bin"
python3 "$HERE/mkcas.py" "$OUT/VOID.CAS"
{ cat "$OUT/TAPE.CAS"; printf 'fsk \004\000\000\000\001\002\003\004'; } > "$OUT/TURBO.CAS"
"$OUT/mkflashfs" "$HERE/sim/flashfs-f.img" "$OUT/ALPHA.CAR" "$OUT/PROT.ATX" "$OUT/SHORT.ATR" "$OUT/TAPE.CAS" "$OUT/TURBO.CAS" "$OUT/VOID.CAS" > /dev/null
echo "flash FS images for the bus simulation: tests/sim/flashfs.img, flashfs-r.img, flashfs-big.img, flashfs-4m.img, flashfs-fam.img, flashfs-pick.img, flashfs-16.img, flashfs-m.img, flashfs-f.img, flashfs-n.img"
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_atr_sio.c" "$FW/atr_sio.c" -o "$OUT/test_atr_sio"
"$OUT/test_atr_sio"
# the drive list (ten disks; the disk swap key and auto-flip move D1:'s), and the printer's records as text
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_atr_dev.c" "$FW/atr_dev.c" "$FW/atr_sio.c" -o "$OUT/test_atr_dev"
"$OUT/test_atr_dev"
# ... and its controls: the test must fail for each of six wrong drive lists
"$HERE/atr_dev_controls.sh" "$OUT"
# the print files on a FAT volume in memory (the repo's FatFs, as on the cart)
gcc -std=c11 -O1 -Wall -Wextra -Werror -I"$FW" -I"$FW/fatfs" -c "$HERE/test_prn_files.c" -o "$OUT/test_prn_files.o"
gcc -std=c11 -O1 -Wall -Wextra -Werror -I"$FW" -I"$FW/fatfs" -c "$FW/prn_files.c" -o "$OUT/prn_files.o"
gcc -std=c11 -O1 -Wall -Wextra -Werror -I"$FW" -c "$FW/atr_dev.c" -o "$OUT/atr_dev.o"
gcc -O1 -w -I"$FW/fatfs" -o "$OUT/test_prn_files" "$OUT/test_prn_files.o" "$OUT/prn_files.o" "$OUT/atr_dev.o" "$FW/atr_sio.c" "$FW/fatfs/ff.c" "$FW/fatfs/ffunicode.c"
"$OUT/test_prn_files"
gcc -std=c11 -O1 -Wall -Wextra -Werror -I"$FW" -I"$FW/fatfs" "$HERE/test_save.c" "$FW/save.c" "$FW/remember.c" "$OUT/ff.o" "$OUT/ffunicode.o" -o "$OUT/test_save"
"$OUT/test_save"
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$FW" "$HERE/test_savekey.c" "$FW/savekey.c" -o "$OUT/test_savekey"
"$OUT/test_savekey"
gcc -std=c11 -O1 -DA8_VERSION=\"v0\" -Wall -Wextra -Werror -I"$FW" -I"$FW/fatfs" "$HERE/test_runlog.c" "$FW/runlog.c" "$OUT/ff.o" "$OUT/ffunicode.o" -o "$OUT/test_runlog"
"$OUT/test_runlog"
# ATX (VAPI) images: the parser and the turning disk, on a made-up protected
# disk (tests/mkatx.py: duplicates, a missing sector, a CRC error, weak data)
python3 "$HERE/mkatx.py" "$OUT/prot.atx"
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_atx.c" "$FW/atx.c" -o "$OUT/test_atx"
"$OUT/test_atx" "$OUT/prot.atx"
# ... and the reads the test program made of that disk in Altirra, through the
# model of the cart (tests/altirra/formats.py): atx.c must answer them alike
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/atx_replay.c" "$FW/atx.c" -o "$OUT/atx_replay"
"$OUT/atx_replay" "$OUT/prot.atx" "$HERE/atx_altirra.trace"
# CAS (cassette) images: chunks, records, SIO's checksum, what is refused
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_cas.c" "$FW/cas.c" -o "$OUT/test_cas"
"$OUT/test_cas"
# ... and a tape in two parts against the real OS ROMs (yours, tests/altirra/roms: without them it isn't run), the boot ROM's
# tape code in a 6502: part 1 by CasBoot, part 2 through the OS's C: and SIOV with a VBI a frame
gcc -std=c11 -O2 -Wall -Wextra -Werror -I"$FW" "$HERE/test_tape.c" "$FW/cas.c" "$FW/atr_tpl.c" -o "$OUT/test_tape"
"$OUT/test_tape" "$HERE/altirra/roms"
# the work area routines, run in a small 6502 from the real boot ROM (rom.h)
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_atr_tpl.c" "$FW/atr_tpl.c" -o "$OUT/test_atr_tpl"
"$OUT/test_atr_tpl"
# the reset sled (what a 400/800 sees after the cart's reset button), run in a
# small 6502 from every address of it, from the real boot ROM (rom.h): thousands
# of cases, so only with SLED_TESTS=1 (the sled is done; run it when it or the
# menu ROM's ResetSled changes)
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_reset_sled.c" "$FW/reset_sled.c" -o "$OUT/test_reset_sled"
if [ "${SLED_TESTS:-0}" = 1 ]; then "$OUT/test_reset_sled"; else echo "test_reset_sled: skipped (SLED_TESTS=1 runs it)"; fi
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_basic_rom.c" "$FW/basic_rom.c" -o "$OUT/test_basic_rom"
"$OUT/test_basic_rom"
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_menu_names.c" "$FW/menu_names.c" -o "$OUT/test_menu_names"
"$OUT/test_menu_names"
# the menu's banner as the cart sends it (banner.c): its chunks, the version
# (version.inc's, as build.sh passes it) drawn into it; and one wider than
# its box, cut at the box's end
V=$(sed -n 's/^[[:space:]]*\.byte "[[:space:]]*\(v[^"]*\)".*/\1/p' "$HERE/../source/Atari Boot ROM/version.inc")
for v in "$V" v10.20.30; do
	gcc -std=c11 -Wall -Wextra -Werror -I"$FW" -DA8_VERSION="\"$v\"" "$HERE/test_banner.c" "$FW/banner.c" -o "$OUT/test_banner"
	"$OUT/test_banner"
done
# the text reader's rows: the wrap, the character sets, the moves through a file
gcc -std=c11 -O1 -Wall -Wextra -Werror -I"$FW" "$HERE/test_reader.c" "$FW/reader.c" -o "$OUT/test_reader"
"$OUT/test_reader"
# ... and for the bus simulation's readertest: a flash FS image with a text
# file (CR LF lines, a blank line, a line that wraps, a tab, 40 lines in
# all), and the page the reader must open it with, made by the code just
# tested (tests/sim/flashfs-t.img, reader-page.bin)
{ printf 'A8PicoCart Fu 9000: the text reader\r\n\r\nA line that is longer than forty columns, so it is wrapped at a blank.\r\n\tTab\tstops\r\n'
  for i in $(seq 5 40); do printf 'Line %d of NOTES.TXT\r\n' "$i"; done; } > "$OUT/NOTES.TXT"
"$OUT/mkflashfs" "$HERE/sim/flashfs-t.img" "$OUT/ALPHA.CAR" "$OUT/NOTES.TXT" > /dev/null
"$OUT/test_reader" --page "$OUT/NOTES.TXT" NOTES.TXT "$HERE/sim/reader-page.bin"
# Remember's record in its two flash sectors
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_remember.c" "$FW/remember.c" -o "$OUT/test_remember"
"$OUT/test_remember"
# big carts, phase 0: the decision table over the flash read measurement's results
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_flash_verdict.c" -o "$OUT/test_flash_verdict"
# big carts, phase 1: the cart types, the banks, the table with one entry per
# file sector, the hot sectors, the preflight's sums (bigcart.h)
gcc -std=c11 -O1 -Wall -Wextra -Werror -I"$FW" "$HERE/test_bigcart.c" -o "$OUT/test_bigcart"
"$OUT/test_bigcart"
"$OUT/test_flash_verdict"
# bank 3 RAM: the verdict on the machine's RAM from the menu's probe and the
# cart's log of its bus cycles (16K, 24K, 32K, 48K, a bad card, a log that
# isn't whole)
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_bank3.c" -o "$OUT/test_bank3"
"$OUT/test_bank3"
# the NES cartridge's conversions (nes_video.c): the display list, the HIP packer, the aspect view's, the narrow view's (key X) against the
# picture study's model, the sound level, its high-pass's corner by the step response, the iNES check,
# the boards (mappers 0, 1, 2, 3, 4, 7, 66 and nes/boards.h's: the program's flat view and the graphics view over a sector list, ROM or RAM,
# against a model of each board from its NESdev page under random writes; MMC1's serial loads, resets, every mode,
# read-modify-writes as the hardware's two writes; MMC3's scan line counter over whole frames), the busy-time statistics, the player's record pointers; the
# virtual pad (vpad.c): the record (the ten registers, Task E3) to both ports' pads (v0.0.20's rule with no Joy2B+,
# a Joy2B+'s buttons 2 and 3 on the pots: 228 down once the line read below it), a core's map, the keys
gcc -std=c11 -O2 -Wall -Wextra -Werror -I"$FW" "$HERE/test_nes.c" "$FW/nes_video.c" -o "$OUT/test_nes"
"$OUT/test_nes"
gcc -std=c11 -O2 -Wall -Wextra -Werror -I"$FW" "$HERE/test_vpad.c" "$FW/vpad.c" -o "$OUT/test_vpad"
"$OUT/test_vpad"
# the menu in a console game's pause (osd.c): its lines, stick, trigger and keys, the values, the band in the picture
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize=alignment -I"$FW" "$HERE/test_osd.c" "$FW/osd.c" "$FW/cvideo.c" "$FW/vpad.c" "$FW/video.c" "$FW/inflate.c" -lm -o "$OUT/test_osd"
"$OUT/test_osd"
# what the Game Boy and the 2600 share (cvideo.c: the lists, the records), their player (cplayer.asm: every write by value and
# cycle), then the cores (FW/gb, FW/vcs) on the host and as Cortex-M0+ code in rp2040js, the speed gate too: made-up games against
# models; the free test ROMs, the user's games (GB_DIR, A26_DIR): SKIP without them. The arm compiler and node: tests/cores/run.sh.
# The Master System's (FW/sms) the same way: its Z80 (ZEX: zexdoc and zexall), its core on the NES's hooks (SMS_ROM, SMS_DIR)
gcc -std=c11 -O2 -ffunction-sections -Wl,--gc-sections -Wall -Wextra -Werror -I"$FW" "$HERE/test_cvideo.c" "$FW/cvideo.c" "$FW/video.c" "$FW/inflate.c" -lm -o "$OUT/test_cvideo"
"$OUT/test_cvideo"
# the Atari 5200's session with a made-up game: the sizes, the field's stream, the buttons, ESC (the core's dense style: two warnings off)
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-parentheses -Wno-misleading-indentation -I"$HERE/a52shim" -I"$FW/a5200" -I"$FW" "$HERE/test_a52.c" \
	"$FW/a5200/a52.c" "$FW/a5200/a52_open.c" "$FW/a5200/a52_tab.c" "$FW/a5200/fields52.c" "$FW/remember.c" "$FW/vpad.c" "$FW/osd.c" "$FW/cvideo.c" "$FW/video.c" "$FW/inflate.c" -lm -o "$OUT/test_a52"
"$OUT/test_a52"
# the 7800's the same way: boards and headers, a sprite in the window, two buttons, the pause, a late core 0
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-parentheses -Wno-misleading-indentation -I"$HERE/a52shim" -I"$FW/a7800" -I"$FW/a5200" -I"$FW" "$HERE/test_a78.c" "$FW/a7800/a78.c" "$FW/a7800/a78_pic.c" \
	"$FW/a7800/a78_open.c" "$FW/a5200/a52_tab.c" "$FW/a5200/fields52.c" "$FW/remember.c" "$FW/savekey.c" "$FW/vpad.c" "$FW/osd.c" "$FW/cvideo.c" "$FW/video.c" "$FW/inflate.c" -lm -Wl,--wrap=pic_line -o "$OUT/test_a78"
"$OUT/test_a78"
python3 "$HERE/test_cplayer.py"
core() {
	local log="$OUT/core.${1//[^a-z]/_}.log"
	bash "$HERE"/$1 > "$log" 2>&1 || { echo "$1: FAIL"; cat "$log"; return 1; }
	grep SKIP "$log" || true
	echo "$1: PASS"
}
for t in "cores/run.sh self" gb/run_gb.sh vcs/run_vcs.sh sms/run_zex.sh sms/run_sms.sh; do
	par core "$t"
done
# ... and the emulator itself (nes/infones, nes/nes_port.cpp) on the host: the 6502 core's twelve read-modify-writes
# on a mapper register (nes/test_rmw.cpp, made-up files: MMC1 takes the old value, UxROM the new); MMC3's IRQ through it
# (nes/test_irq.cpp: every latch's line, the level, I, the acknowledge); a store to each other board's latch (nes/test_boards.cpp);
# the latches of MMC2 and MMC4 in the picture, the cycle counters to their line, 71's sprite 0 (nes/test_fetch.cpp); the sound's
# duties, triangle, note lengths and the halted triangle's step against NESdev's (nes/test_apu.cpp), a scan line's sample each voice's mean over it and the
# notes' pitch (nes/test_mean.cpp: the chip's voices stepped every CPU cycle); then a game of the user's,
# its sectors scattered: every picture's lines in order, a sound sample a scan line (NES_ROM names the game;
# SKIP without it); then the banked games of Tasks D3-D5, each by its size and CRC-32 (SKIP without it), 1,500
# frames (Start at 310, 610, 910, 1210: into play, a pause, play): NES_CONTRA, Contra (U) (mapper 2, graphics RAM),
# NES_SMBDH, Super Mario Bros - Duck Hunt (U) (mapper 66), NES_TETRIS, Tetris (U) [!] (mapper 1, MMC1), NES_SMB3, Super
# Mario Bros 3 (U) (PRG 1) (mapper 4, MMC3)
for u in nes_video cvideo video; do gcc -std=c11 -O2 -ffunction-sections -c "$FW/$u.c" -o "$OUT/${u}_rmw.o"; done
for t in test_rmw test_irq test_boards test_fetch test_apu test_mean; do
	g++ -std=gnu++17 -O2 -DNDEBUG -I"$HERE/nes/shim" -I"$FW/nes" -I"$FW/nes/infones" -I"$FW/nes/shim" -I"$FW" \
		"$FW/nes/infones/InfoNES.cpp" "$FW/nes/infones/K6502.cpp" "$FW/nes/infones/InfoNES_pAPU.cpp" \
		"$FW/nes/nes_mapper0.cpp" "$FW/nes/nes_port.cpp" "$HERE/nes/$t.cpp" "$OUT"/{nes_video,cvideo,video}_rmw.o -Wl,--gc-sections -o "$OUT/$t"
	"$OUT/$t"
done
par "$HERE/nes/run_nes_host.sh" "$OUT/nes"
par env NES_ROM="${NES_CONTRA:-}" NES_ID=131088:C50A8304 "$HERE/nes/run_nes_host.sh" "$OUT/contra" 1500
par env NES_ROM="${NES_SMBDH:-}" NES_ID=81936:666EE28E "$HERE/nes/run_nes_host.sh" "$OUT/smbdh" 1500
par env NES_ROM="${NES_TETRIS:-}" NES_ID=49168:0DD66846 "$HERE/nes/run_nes_host.sh" "$OUT/tetris" 1500
par env NES_ROM="${NES_SMB3:-}" NES_ID=393232:0B742B33 "$HERE/nes/run_nes_host.sh" "$OUT/smb3" 1500
# the video player: its deflate decoder against zlib's own streams; its file
# reader and its rate against made-up clips (tests/video/mkclip.py: two
# version 1 files, as release v0.3 made them, and eight version 2 files
# written by the converter's a8v.py, at 25, 29.97, 15 and 24 pictures a
# second, four of them with the sound packed (levels, 4 in 3 bytes: records
# of 523/524 and 622/623 samples, so the groups' spare samples too) and three
# in mode 2 (hi-res grey): no clip of anyone's in git); the player on a simulated Atari
# playing those clips, with each fault it must mend and each key that stops
# it; and the converter's file format and its upgrade of an old file (its
# other tests need numpy and OpenCV: tools/a8video/README.md)
python3 "$HERE/video/mkinflate.py" "$OUT/inflate.bin"
gcc -std=c11 -O1 -Wall -Wextra -Werror -I"$FW" "$HERE/test_inflate.c" "$FW/inflate.c" -o "$OUT/test_inflate"
"$OUT/test_inflate" "$OUT/inflate.bin"
python3 "$HERE/video/mkclip.py" "$OUT/clip"
python3 "$HERE/video/mkclip.py" "$OUT/clipp" pal
python3 "$HERE/video/mkclip.py" "$OUT/c25" fps=25
python3 "$HERE/video/mkclip.py" "$OUT/c30p" pal fps=30000/1001
python3 "$HERE/video/mkclip.py" "$OUT/c15" fps=15 frames=13
python3 "$HERE/video/mkclip.py" "$OUT/c24p" pal fps=24
python3 "$HERE/video/mkclip.py" "$OUT/k30" fps=30000/1001 packed
python3 "$HERE/video/mkclip.py" "$OUT/k25p" pal fps=25 packed
python3 "$HERE/video/mkclip.py" "$OUT/g30" fps=30000/1001 grey
python3 "$HERE/video/mkclip.py" "$OUT/g25p" pal fps=25 grey packed
gcc -std=c11 -Wall -Wextra -Werror -I"$FW" "$HERE/test_video.c" "$FW/inflate.c" -lm -o "$OUT/test_video"
"$OUT/test_video" "$OUT/clip" "$OUT/clipp" "$OUT/c25" "$OUT/c30p" "$OUT/c15" "$OUT/c24p" "$OUT/k30" "$OUT/k25p" "$OUT/g30" "$OUT/g25p" > "$OUT/test_video.log" || { grep FAIL "$OUT/test_video.log" | head -20; tail -1 "$OUT/test_video.log"; exit 1; }
tail -1 "$OUT/test_video.log"
# (vsim links the NES emulator too, for source=nes below: its five units as run_nes_host.sh builds them; and the other three cores)
mkdir -p "$OUT/vsimo"
for u in infones/InfoNES infones/K6502 infones/InfoNES_pAPU nes_mapper0 nes_port; do
	g++ -std=gnu++17 -O2 -DNDEBUG -I"$HERE/nes/shim" -I"$FW/nes" -I"$FW/nes/infones" -I"$FW/nes/shim" -I"$FW" \
		-c "$FW/nes/$u.cpp" -o "$OUT/vsimo/${u#*/}.o"
done
for u in "$HERE/video/vsim.c" "$FW/nes_video.c" "$FW/cvideo.c" "$FW/osd.c" "$FW/savekey.c" "$FW/vpad.c" "$FW/video.c" "$FW/inflate.c"; do
	gcc -std=c11 -O2 -Wall -Wextra -Werror -I"$FW" -c "$u" -o "$OUT/vsimo/$(basename "$u" .c).o"
done
for u in "$FW"/gb/*.c "$FW"/sms/*.c "$FW"/vcs/*.cpp; do gcc -O2 -Wall -Wextra -Werror -I"$FW" -c "$u" -o "$OUT/vsimo/$(basename "${u%.*}").o"; done
g++ "$OUT/vsimo"/*.o -lm -o "$OUT/vsim"
runs=0
vsim() {		# (put on a list; vsimgo runs it, as many at a time as there are processors, and ends the suite at the first that fails)
	printf '%q ' "$@" >> "$OUT/vsim.list"; echo >> "$OUT/vsim.list"
	runs=$((runs + 1))
}
vsimgo() {
	[ "$(wc -l < "$OUT/vsim.list")" = $runs ] && xargs -d '\n' -P "$(nproc)" -n 1 bash -c 'log=$(mktemp -p "$OUT")
		eval "\"\$OUT/vsim\" $1" > "$log" || { echo "vsim $1: FAIL"; cat "$log"; exit 255; }; rm "$log"' _ < "$OUT/vsim.list" || exit 1
	rm "$OUT/vsim.list"
}
# each run on four machines, with a clip of each version and standard: a
# file of either standard plays on an NTSC or a PAL ANTIC (its lines a field,
# VCOUNT as documented) with an NTSC or a PAL GTIA (its colours: a file of the
# other standard mapped by the cart's tables, checked a pixel at a time), the two mixed
# machines too, at the rate the cart measures
for clip in clip clipp c25 c30p; do
for machine in ntsc pal; do
for gtia in ntsc pal; do
while read -r args; do
	vsim "$OUT/$clip.A8V" $args machine=$machine gtia=$gtia
done <<'RUNS'
600
200 fault=missstart
200 fault=dropclock@60:100
200 fault=dupclock@61:150
200 fault=dropclock@60:230
200 fault=slip@100
200 fault=missplit@100
200 fault=dupsplit@100
200 fault=missend@100
300 reset=100
300 reset=100.120
300 reset=100.230
300 pause=100
200 key=p
200 quit=100
150 key=start held
150 key=select held
150 key=option held
150 key=key held
150 key=shift held
150 key=fire held
150 key=fire2 held
RUNS
done
done
done
# packed sound and mode 2 (hi-res grey: mode 9 on every line, nothing swapped;
# on the other standard's GTIA its luminances and tints mapped), on the four
# machines: 600 fields (the file round 11 times: no fade but the first
# field's), a slip mended, a key
for clip in k30 k25p g30 g25p; do
for machine in ntsc pal; do
for gtia in ntsc pal; do
	vsim "$OUT/$clip.A8V" 600 machine=$machine gtia=$gtia
	vsim "$OUT/$clip.A8V" 200 fault=dupclock@61:150 machine=$machine gtia=$gtia
	vsim "$OUT/$clip.A8V" 150 key=fire held machine=$machine gtia=$gtia
done
done
done
# the other frame rates, and machines 1% slow and fast (period: the field's
# microseconds; NTSC's is 16,688, PAL's 20,056)
while read -r args; do
	vsim "$OUT/"$args
done <<'RUNS'
c15.A8V 600 machine=ntsc
c15.A8V 600 machine=pal
c24p.A8V 600 machine=ntsc
c24p.A8V 600 machine=pal
clip.A8V 600 machine=ntsc period=16855
clip.A8V 600 machine=pal period=19855
clipp.A8V 600 machine=pal period=20256
c25.A8V 600 machine=ntsc period=16521
c25.A8V 600 machine=pal period=20256
c30p.A8V 600 machine=ntsc period=16855
c30p.A8V 600 machine=pal period=19855
k30.A8V 600 machine=pal period=19855
g25p.A8V 600 machine=ntsc period=16855
RUNS
# the repository's samples, colour and grey (no .expect: the structure alone): one start,
# no underrun, every block in its line, the display list and its DMA in every
# frame, the first field's sound from 0, the key's stop, the fade and the menu
for machine in ntsc pal; do for f in SAMPLE "SAMPLE GREY"; do vsim "$HERE/../video/$f.A8V" 600 noexpect machine=$machine; done; done
# the 6502 started on each cycle of a line (at=), on both ANTICs: the measure
# of the machine whatever cycle its VCOUNT reads land on (NTSC's 131 on line
# 261's cycle 111 among them; every other run starts on the same one)
for machine in ntsc pal; do for at in $(seq 0 113); do vsim "$OUT/clip.A8V" 30 machine=$machine at=$at; done; done
# the cart's button in mid-video (float=: every cart read a random byte for 3
# fields, the Pico in reset), from every 7th line of a field (each on its own
# cycle), on both ANTICs, the cart back as the menu, as the 400/800's reset
# sled and as the video still playing, with ANTIC on a garbage display list
# (fdma) and without: the 6502 never out of its RAM, POKEY not written after
# the mute, the cold start with the menu served within 8 fields of the return
floats=0
for machine in ntsc pal; do for ret in menu sled video; do for d in "" fdma; do
	for l in $(seq 0 7 $([ $machine = pal ] && echo 311 || echo 261)); do
		vsim "$OUT/clip.A8V" 2000 machine=$machine float=100.$l.$((l * 37 % 114)) ret=$ret $d
		floats=$((floats + 1))
	done
done; done; done
vsimgo
echo "vsim: PASS ($runs runs: version 1 and version 2 clips of both standards on NTSC and PAL ANTICs with NTSC and PAL GTIAs, every field's picture, colours and sound against the file and every display line, register and level against the field, slips and missed writes of each kind mended, RESET, P, seven keys: both ports' fire; packed sound and mode 2 (hi-res grey) clips on the same four machines; 15 to 29.97 pictures a second; machines 1% slow and fast; video/SAMPLE.A8V 600 fields on an NTSC and a PAL machine; the 6502 started on each of a line's 114 cycles on both ANTICs; $floats of them the cart's button in mid-video: the 6502 in its RAM, POKEY muted, the menu by itself)"
# the NES cartridge's session (FW/session.h) on the same Atari with the NES player (nplayer: the grey registers
# and COLBK once, PRIOR once a field from the cart, the record to $D5E0-$D5E9 one a blank line and POTGO, the sticks
# to $D5E0 every line, no key stop, the split, the tag again at the field's end), the
# emulator driving with a game of the user's (NES_ROM; vsim says SKIP without it): a field a NES frame in HIP (field
# A, GTIA 9, on even fields, B, GTIA 10, on odd), one to one over two slots (NTSC NES 8-231 on scan lines 16-239, PAL
# 0-238 on 8-246; the split in line 199), its pictures and sound, ESC's fade, on an NTSC and a PAL ANTIC (312 lines:
# the frame's 262 samples held to the field's end); RESET mid-game at a field's start and in its bottom half (the
# tag's step: a field of DMA off, then the top), core 1's record a line off in each half (dropclock, dupclock) and
# the 6502 a line late (slip: a resync, never a bottom view at the top), the image again, the same session on, and
# the cart's button (the menu by itself); a producer slower than the Atari (20 ms a frame): underruns;
# one near the field's time (16 ms): none (one field ahead holds it); the player gone at a marker it missed
# (QUIT with no stop): the emulator back within two fields, the menu by itself; P held 100 fields (one pause: the
# same picture, the sound faded out, the emulator stopped) and pressed again (on); P, then ESC while paused; the
# inputs through vid_in_irq's vpad_irq (vpad.h's vpad_in: the sticks a line, the record a field,
# SKSTAT with its KBCODE), to the pads (session.h, vpad.c): each stick direction, trigger, console key,
# SHIFT, a key (KBCODE) and a Joy2B+'s buttons 2 and 3 in each port (POKEY's pot scan modelled; button 3: x bit 1)
# held, none of them a stop (ESC after it); core 1 missing the split's $D5F4 or counting it twice (missplit,
# dupsplit), or missing the field end's (missend: the bottom's last record tagged too): the field end's tag check
# steps it to a top, a resync; the encoders (Task E4: vid_in_irq's decoders on the
# stick a line, vpad.c; vsim's own model of each device): a CX22 trak-ball rolled both ways and reversed at frame 300
# (NTSC and PAL), at 7,000 counts a second (a rising edge every 2.2 lines: the decoder's top rate), on port 2 (CONTROL
# T), at speed 3 (a step of 32 counts: none at 600 a second), and with no key (a stick: its lines the d-pad); a CX20
# at 64 and -3,000 changes a second (NTSC and PAL); in every case a press in the pads of the frame
# whose field is 2 or 3 after the one it was written in (ns_frame's two-field wait, v0.0.12), the sticks' too; the zoomed
# view (Z: key=key held, set=z): on, off and on in play, on in a pause: every picture whole in the view its keys left; the narrow
# view (X): on and off in play, with no say while zoomed, on in a pause, no stop and no pause; S
# (set=s): the two joystick ports changed over, the sticks, triggers, Joy2B+s and an encoder to the other pad, SHIFT and SPACE not; back; in a pause
for args in "600 key=esc" "600 machine=pal key=esc" "600 reset=300 key=esc" "600 reset=300.230 key=esc" "600 float=100.50.37" \
		"600 slow=20000 key=esc" "600 slow=16000 key=esc" "600 quit=100" "600 key=esc pause=400" "600 key=p" \
		"600 key=esc fault=dropclock@100:150" "600 key=esc fault=dupclock@100:230" "600 key=esc fault=slip@100" \
		"600 key=esc fault=missplit@100" "600 key=esc fault=dupsplit@100" "600 key=esc fault=missend@100" \
		"200 key="{up,down,left,right,up2,down2,left2,right2,fire,fire2,shift,start,select,space,key,joy2,joy3,joy2b,joy3b}" held" \
		"200 key="{up,right2,fire,fire2,shift,space,start,joy2,joy2b}" set=s" "200 key=fire set=s1s" "600 key=esc pause=400 set=s@505" "600 enc=t:600:-400@300 set=ts" \
		"600 enc=t:600:-400@300 set=t" "400 enc=t:7000:0 set=t" "600 enc=d:64 set=d" "400 enc=d:-3000 set=d" \
		"600 enc2=t:-500:300 set=^t" "600 enc=t:600:0 set=t3" "300 enc=t:600:0" "400 enc=d:64 set=d machine=pal" \
		"600 machine=pal enc=t:600:-400@300 set=t" "600 key=esc set=z1z8z@100" "600 machine=pal key=esc pause=300 set=z@405" \
		"600 key=esc set=x18x@100" "600 key=esc set=zxzx@100" "600 machine=pal key=esc pause=300 set=x@400" "600 key=esc pause=400.m" "600 key=esc menu="40{0,1}{,.p,.fire,.esc,.end}; do
	"$OUT/vsim" "$NES_ROM" $args source=nes > "$OUT/vsim.log" || { echo "vsim source=nes $args: FAIL"; cat "$OUT/vsim.log"; exit 1; }
	grep -v "^frame [0-9]*:" "$OUT/vsim.log" | head -1		# (a fault's case: its own frames' errors first)
done
# the Master System's on the same Atari (vsim.c, source=sms): the NES's player and checks with the real core, on made-up games: line
# interrupts, 224 lines, both pads and the 1 MB on the four machines; then, on both ANTICs, what source=nes has above, the aspect view, X and H too
mkdir "$OUT/cv"
python3 "$HERE/sms/mksms.py" "$OUT/cv" > /dev/null
runs=0
for machine in ntsc pal; do
	for gtia in ntsc pal; do for g in split tall drop keys pak4; do vsim "$OUT/cv/$g.sms" 600 key=esc source=sms machine=$machine gtia=$gtia; done; done
	for args in "600 key=esc "{reset=300{,.230},slow={20000,16000},pause=400,set=z1z8z@100,"pause=330 set=z@435",set=x18x@100,set=zxzx@100,"pause=330 set=x@430",fault={{drop,dup}clock@100:{150,230},slip@100,{missplit,dupsplit,missend}@100}} \
			"600 "{float=100.50.37,quit=100,key=p} "600 enc=t:600:-400@300 set=t" "600 enc=d:64 set=d" \
			"200 key="{up,down,left,right,up2,down2,left2,right2,fire,fire2,shift,start,select,space,key,joy2,joy3,joy2b,joy3b}" held" "200 key="{up2,fire,shift,space}" set=s"; do
		vsim "$OUT/cv/split.sms" $args source=sms machine=$machine
	done
	for args in "tall 105" drop\ {90..93}; do		# (Z with 224 lines; about drop's step to 192 in frame 93, whose next two pictures black the rows)
		vsim "$OUT/cv/${args% *}.sms" 600 key=esc set=z8z@${args#* } source=sms machine=$machine
	done
done
vsimgo
echo "vsim source=sms: PASS ($runs runs on both ANTICs, five games with both GTIAs)"
# the Game Boy's and the 2600's sessions on the same Atari (vsim.c, source=gb, a26): the real cores and session.h, the colour player,
# on made-up games. First four controls, a line of the firmware changed in a copy, each to fail with its own message: cv_start
# left out, two pictures in turn, two colours swapped in the records, the other zoom's list. Then both on the four machines, and on
# both ANTICs what source=nes has above, RESET, the button and the slips in the bottom half too, core 1's first VID_START missed,
# the core's keys: Z, - and = in play, Z in a pause
python3 "$HERE/gb/mkgb.py" "$OUT/cv" > /dev/null
python3 "$HERE/vcs/mka26.py" "$OUT/cv" > /dev/null
control() {		# FILE SED MESSAGE [GAME AND ARGUMENTS: the Game Boy's and the 2600's]
	[ $# -gt 3 ] || set -- "$@" "mbc5.gb 200 source=gb" "tia.a26 200 source=a26"
	rm -rf "$OUT/ctl"; mkdir "$OUT/ctl"; cp "$OUT/vsimo"/*.o "$OUT/ctl"; cp "$FW/cvideo.c" "$FW/video.c" "$OUT/ctl"; sed "$2" "$FW/$1" > "$OUT/ctl/$1"
	for u in "$HERE/video/vsim.c" "$OUT/ctl/cvideo.c" "$OUT/ctl/video.c"; do gcc -std=c11 -O2 -I"$OUT/ctl" -I"$FW" -c "$u" -o "$OUT/ctl/$(basename "$u" .c).o"; done
	g++ "$OUT/ctl"/*.o -lm -o "$OUT/ctl/vsim"
	for g in "${@:4}"; do
		if "$OUT/ctl/vsim" "$OUT/cv/"$g > "$OUT/vsim.log" || ! head -1 "$OUT/vsim.log" | grep -q "$3"; then
			echo "vsim's control $1 $2, $g: \"$3\" wanted: FAIL"; cat "$OUT/vsim.log"; exit 1
		fi
	done
}
control session.h '/cv_start(vid_win\[1\]/d' "cv isn't as the core's first frame needs it"
control session.h 's/(vid_cur + 1) % 3/(vid_cur + 1) % 2/' "is given to the core while field"
control cvideo.c 's/r\[0\] = c >> 8, r\[1\] = c >> 16/r[0] = c >> 16, r[1] = c >> 8/' 'D016 gets .* wanted'
control session.h 's/cv_dlist(cv.top + NES_DL_AT, cv.y0, cv.ny)/cv_dlist(cv.top + NES_DL_AT, 48, 144)/' "display list isn't cv_dlist's"
# ... four for a video: the two lines of a row never changed over, a line's colour from the other one, a pause that keeps the level, the
# clock never read
cp "$OUT"/clip.A8V "$OUT"/clip.expect "$OUT/cv"
v="clip.A8V 300 pause=100 period=16855"		# (a run that passes unbroken)
control video.c 's/swap ^= apac/swap = 0/' "isn't the picture's line" "$v"
control video.c 's/VID_SCREEN_BYTES + j\]/VID_SCREEN_BYTES + (j ^ 1)]/' "isn't the picture's line" "$v"
control video.c 's/if (!live)/if (0)/' "sound isn't the file's" "$v"
control video.c 's/if (cv.t)/if (0)/' "sound isn't the file's" "$v"
# ... two for the NES's and the Master System's key X: no X, X with a say while zoomed; one for the pause: the menu, unasked; three for the menu: its buffers taken back while they show, ESC forgotten, a filter it turned off still on
x="split.sms 600 key=esc set=zxzx@100 source=sms"
control session.h '/nes_narrow ^=/d' "the picture's views 1, the keys' 4" "$x"
control session.h 's/ && !nes_aspect;/;/' "the picture's views 4, the keys' 2" "$x"
control session.h 's/if (pause > 1) {/if (pause) {/' "a pause by p" "split.sms 600 key=esc pause=400 source=sms"
x="split.sms 600 key=esc menu=400"
control session.h 's/if (!shut++)/if (shut++)/' "display list isn't nes_dlist's" "$x source=sms"
control session.h 's/end |= k == 2/end = k == 2/' "didn't go back to the menu" "$x.esc source=sms"
control session.h 's/tone_set(ns_tone->f), //' "D20[1357] gets" "worst.gb 600 key=esc menu=400 source=gb"
runs=0
for machine in ntsc pal; do
	for gtia in ntsc pal; do for g in mbc1.gb mbc3.gb mbc5.gb worst.gb tia.a26 pal.a26 pots.a26 dpc.a26; do
		s=${g##*.}
		vsim "$OUT/cv/$g" 600 key=esc source=$s machine=$machine gtia=$gtia
	done; done
	for g in "worst.gb source=gb" "tia.a26 source=a26"; do
		for args in "600 key=esc "{reset=300{,.120,.230},slow={20000,16000},pause=400{,.m,\ set=z@505},menu=400{,.p,.fire,.esc,.end,\ set=z@505},fault={missstart,{drop,dup}clock@100:{150,230},slip@100{,:201},{missplit,dupsplit,missend}@100}} \
				"600 "{float={100.50.37,"100.210.90 ret=sled fdma","100.230.5 ret=video"},quit=100,key=p} "300 key=esc set="{z-z=l=r=c-,-l-l-z-l-z=r=} \
				"200 key="{up,down,left,right,up2,down2,left2,right2,fire,fire2,shift,start,select,space,key,joy2,joy3,joy2b,joy3b}" held" "200 key="{up2,fire,fire2}" set=s" "600 key=esc pause=400 set=s@505"; do
			vsim "$OUT/cv/${g% *}" $args ${g#* } machine=$machine
		done
	done
done
vsimgo
echo "vsim source=gb, source=a26: PASS ($runs runs on both ANTICs with both GTIAs; the four controls fail, a video's four, two of the key X, one of the pause, three of the settings menu)"
log=$(python3 -m unittest discover -s "$HERE/../tools/a8video/tests" -p "test_a8v*.py" 2>&1) || { echo "$log"; exit 1; }
echo "test_a8v.py, test_a8vupgrade.py (the converter's file format, an old file made new): PASS ($(echo "$log" | grep -o "Ran [0-9]*" | cut -d" " -f2) tests)"
python3 "$HERE/test_bench_ghdl.py" 2>/dev/null || { python3 "$HERE/test_bench_ghdl.py"; exit 1; }
echo "test_bench_ghdl.py (the bench's ghdl suite: its hosts, jobs and scripts): PASS"
log=$(python3 "$HERE/ghdl/test_check_video.py" 2>&1) || { echo "$log"; exit 1; }
echo "test_check_video.py (the GHDL trace's checker: VCOUNT as the HRM has it, an ideal trace of each standard, broken ones fail): PASS ($(echo "$log" | grep -o "Ran [0-9]*" | cut -d" " -f2) tests)"
python3 "$HERE/test_engine_identity.py"	# the identity check's four verdicts (no ELF, no toolchain)
# no personal paths or addresses in the tracked files (public repository)
python3 "$HERE/check_private.py" "$HERE/.."
pardone
rm -rf "$OUT"
