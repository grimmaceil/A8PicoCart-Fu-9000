/* libxmp's extras.c with MED's alone */
#include "common.h"
#include "player.h"
#include "med_extras.h"
void libxmp_release_module_extras(struct context_data *ctx) {}
int libxmp_new_channel_extras(struct context_data *ctx, struct channel_data *xc) { return HAS_MED_MODULE_EXTRAS(ctx->m) ? libxmp_med_new_channel_extras(xc) : 0; }
void libxmp_release_channel_extras(struct context_data *ctx, struct channel_data *xc) {}
void libxmp_reset_channel_extras(struct context_data *ctx, struct channel_data *xc) { if (HAS_MED_CHANNEL_EXTRAS(ctx->m)) libxmp_med_reset_channel_extras(xc); }
static int med(struct context_data *ctx, struct channel_data *xc) { return xc->ins < ctx->m.mod.ins && HAS_MED_INSTRUMENT_EXTRAS(ctx->m.mod.xxi[xc->ins]); }
void libxmp_play_extras(struct context_data *ctx, struct channel_data *xc, int chn) { if (med(ctx, xc)) libxmp_med_play_extras(ctx, xc, chn); }
int libxmp_extras_get_volume(struct context_data *ctx, struct channel_data *xc) { return med(ctx, xc) ? MED_CHANNEL_EXTRAS(*xc)->volume * xc->volume / 64 : xc->volume; }
int libxmp_extras_get_period(struct context_data *ctx, struct channel_data *xc) { return HAS_MED_CHANNEL_EXTRAS(*xc) ? libxmp_med_change_period(ctx, xc) : 0; }
int libxmp_extras_get_linear_bend(struct context_data *ctx, struct channel_data *xc) { return HAS_MED_CHANNEL_EXTRAS(*xc) ? libxmp_med_linear_bend(ctx, xc) : 0; }
void libxmp_extras_process_fx(struct context_data *ctx, struct channel_data *xc, int chn, uint8 note, uint8 ins, uint8 fxt, uint8 fxp, int fnum)
{ if (HAS_MED_CHANNEL_EXTRAS(*xc)) libxmp_med_extras_process_fx(ctx, xc, chn, note, ins, fxt, fxp, fnum); }
