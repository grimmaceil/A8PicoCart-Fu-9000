// Upstream's settings (pico_shared): the core reads one flag, InfoNES_DrawLine's sprite limit. All 0
// (nes_mapper0.cpp): 8 sprites a line, as the NES has
#ifndef __SETTINGS_H__
#define __SETTINGS_H__
struct settings_t { struct { bool removeSpriteLimit; } flags; };
extern const settings_t settings;
#endif
