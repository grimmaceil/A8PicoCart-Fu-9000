// The SDK's <pico.h> on the host (run_nes_host.sh): InfoNES.cpp, K6502.cpp and K6502_rw.h include it and use
// nothing of it now their __not_in_flash_func are gone (nes/infones/UPSTREAM.md, edit 1)
#pragma once
#include <stdint.h>
