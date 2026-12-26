/* The core of GBS (FW/gbs) outside the cart, for run_gbs.sh: mos_host.c with its commands and its checks, the core another */
#define mos_open gbs_open
#define mos_song gbs_song
#define mos_play gbs_play
#include "mos_host.c"
#include "gbs/gbs.h"
mos_t mos;		/* (its command l's: nothing of a GBS's) */
