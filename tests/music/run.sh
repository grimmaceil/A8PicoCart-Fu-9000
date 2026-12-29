#!/bin/bash
# A tune as the cart plays it, on the PC: the firmware's own music.c, vis.c, trk/, mos/ and cvideo.c (host.c), field by field, for video_sim.mjs's host=
#   run.sh IMG /TUNE.MOD FRAMES OUT    IMG tests/mkflashfs.c's flash image; OUT host.c's records. Exits 3 when the core refuses the file
# From the environment, as tests/cores/run.sh's:
#   SCRIPT  the inputs, "FRAME:WHAT=HEX ...": p cv.pad (from that frame on), k cv.key (in it alone). Default: none
#   MACH    the Atari, VID_M_* in hex: 4 (default) NTSC, 1 PAL ANTIC and GTIA, 0 and 5 the mixed ones
#   BIN     keep the built program here and use it again while it is there
#   SAVER   a number: the menu's screen saver by that chance, no tune
#   HOST    skip.c: run.sh IMG /TUNE... compares a tune played through with one skipped into (the seek of the music player)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
FW="$HERE/../../source/Pico VSCode Project/a8_pico_cart"
D="$(mktemp -d)"; trap 'rm -rf "$D"' EXIT
BIN="${BIN:-$D/host}"
if [ ! -e "$BIN" ]; then
	# the cores (trk.h before each file, as in the firmware), their .bss renamed mu_trk, host.c's section, and first in it: __mu_trk_start to __mu_trk_end (both cores':
	# an open clears the other's too, which on the cart lie in the same place)
	mapfile -t SRC < <(find "$FW/trk" -name '*.c' ! -name hvl_core.c)		# (hvl.c has it)
	(cd "$D" && gcc -O2 -w -fno-pie -fsingle-precision-constant -include "$FW/trk/trk.h" -I"$FW" -I"$FW/trk" -c "${SRC[@]}" && gcc -O2 -w -fno-pie -I"$FW" -I"$FW/fatfs" -c "$FW"/{mos,gbs,vgm,ay,spc,mp3}/*.c && for o in *.o; do objcopy --rename-section .bss=mu_trk,alloc,load,contents,data "$o"; done)
	gcc -std=gnu11 -O2 -Wall -Wextra -Wno-stringop-truncation -fno-pie -no-pie -I"$FW" -I"$FW/fatfs" -Wl,--defsym=__mu_trk_start=__start_mu_trk,--defsym=__mu_mos_start=__start_mu_trk,--defsym=__mu_mos_end=__mu_trk_end,--defsym=__mu_gbs_start=__start_mu_trk,--defsym=__mu_gbs_end=__mu_trk_end,--defsym=__mu_vgm_start=__start_mu_trk,--defsym=__mu_vgm_end=__mu_trk_end,--defsym=__mu_ay_start=__start_mu_trk,--defsym=__mu_ay_end=__mu_trk_end,--defsym=__mu_spc_start=__start_mu_trk,--defsym=__mu_spc_end=__mu_trk_end,--defsym=__mu_mp3_start=__start_mu_trk,--defsym=__mu_mp3_end=__mu_trk_end,--defsym=__arena_end=__stop_mu_trk \
		-o "$BIN" "$D"/*.o "$HERE/${HOST:-host.c}" "$FW"/{list,reader,save,remember,vis,cvideo,video,inflate,vpad,menu_names}.c "$FW"/fatfs/{ff,ffunicode}.c -lm
fi
[ -z "$HOST" ] || { "$BIN" "$@"; exit; }
"$BIN" "$1" "$2" "$3" "${MACH:-4}" "${SCRIPT:-}" "$4" $SAVER
