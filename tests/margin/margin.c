// How far is this Pico from failing at the cart's 250 MHz? RAM only: nothing is written to flash, unplugging ends it.
// The PC sends one step a line: "vco div1 vsel pads flashdiv delay ms core1"; the answer is one line. In a step both cores work:
// core 1 a multiply/shift/memory loop with a known answer; core 0 the same, then 4096 byte reads at random places of the
// flash through the uncached window, as a cartridge's. core1: 0 the loop; 1 random bytes to D0-D7 without a pause (the
// pins as the cart has them, 4 mA), 2 the same at 12 mA with fast edges (a harder load than nothing plugged in gives), 3 as 1
// and four bytes from flash now and then, as the cart's bank side does (its answers checked too). Known answers: made at 125 MHz, 1.10 V, flash / 4. A hang: the
// watchdog, the boot ROM, and 'back' (a few instructions in the 4K bank at 0x20040000): 1.10 V and the ROM's USB loader,
// where the PC loads this again. "q": the cart's own firmware again.
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/bootrom.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/watchdog.h"
#include "hardware/structs/ssi.h"
#include "hardware/structs/pads_qspi.h"
#include "hardware/structs/vreg_and_chip_reset.h"
#include "hardware/gpio.h"
#include "hardware/adc.h"
#include "hardware/structs/sio.h"

#define BLOCKS	32			// known answers: blocks of 4096 random reads
#define NOALLOC	0x13000000u
static uint32_t cpu, sum[BLOCKS], boot2[64], area[2][1024];
static volatile uint32_t go1, loops1, bad1;

static uint32_t __noinline work(uint32_t *a) {	// ~50,000 cycles, one answer
	uint32_t x = 0x12345678, h = 0;
	for (int i = 0; i < 1024; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; a[i] = x; }
	for (int k = 0; k < 3; k++) for (int i = 0; i < 1024; i++) { uint32_t v = a[i] * 0x9E3779B1u + h; a[i] = v ^ (v >> 15); h = (h << 7 | h >> 25) + ((uint8_t *)a)[(v >> 5) & 4095]; }
	return h;
}
static uint32_t __noinline reads(uint32_t block) {	// 4096 bytes, random places in 16 MB
	uint32_t x = 0xABCD1234u + block * 0x01000193u, h = 0;
	for (int i = 0; i < 4096; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; h = (h << 5 | h >> 27) ^ *(volatile uint8_t *)(NOALLOC + (x & 0xFFFFFF)); }
	return h;
}
static uint32_t word1(uint32_t b) { uint32_t x = 0x9876u + b, h = 0; for (int i = 0; i < 64; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; h = (h << 5 | h >> 27) ^ *(volatile uint32_t *)(NOALLOC + (x & 0xFFFFFC)); sio_hw->gpio_out = x >> 8 & 0xFFu << 13; } return h; }
static uint32_t sum1[BLOCKS];
static void core1(void) {
	uint32_t x = 1, b = 0;
	for (;;) {
		if (!go1) continue;
		if (go1 == 1) { if (work(area[1]) != cpu) bad1++; loops1++; continue; }
		for (int i = 0; i < 1000; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; sio_hw->gpio_out = x & 0xFFu << 13; sio_hw->gpio_out = ~x & 0xFFu << 13; sio_hw->gpio_out = x >> 9 & 0xFFu << 13; }
		if (go1 == 4) { if (word1(b) != sum1[b]) bad1++; b = (b + 1) % BLOCKS; }
		loops1++;
	}
}
static int bus_free(void) {	// nothing plugged in: GPIO 0-25 follow the Pico's pulls
	int no = 0; for (int up = 0; up < 2; up++) { for (int g = 0; g < 26; g++) { gpio_init(g); gpio_set_pulls(g, up, !up); } sleep_ms(2); for (int g = 13; g < 21; g++) no += gpio_get(g) != up; } return !no;
}
static void ssi(uint32_t div, uint32_t dly) {
	while (ssi_hw->sr & SSI_SR_BUSY_BITS) ;
	ssi_hw->ssienr = 0; ssi_hw->baudr = div; ssi_hw->rx_sample_dly = dly; ssi_hw->ssienr = 1;
}
static void flash_up(void) {	// as the SDK after a flash write: the chip out of any mode, then the cart's own boot code, kept in RAM
	uint32_t irq = save_and_disable_interrupts();
	((rom_connect_internal_flash_fn)rom_func_lookup_inline(ROM_FUNC_CONNECT_INTERNAL_FLASH))();
	((rom_flash_exit_xip_fn)rom_func_lookup_inline(ROM_FUNC_FLASH_EXIT_XIP))();
	((rom_flash_flush_cache_fn)rom_func_lookup_inline(ROM_FUNC_FLASH_FLUSH_CACHE))();
	if (!boot2[0]) { ((rom_flash_enter_cmd_xip_fn)rom_func_lookup_inline(ROM_FUNC_FLASH_ENTER_CMD_XIP))(); memcpy(boot2, (void *)XIP_BASE, 256); ((rom_flash_exit_xip_fn)rom_func_lookup_inline(ROM_FUNC_FLASH_EXIT_XIP))(); }
	((void (*)(void))((uintptr_t)boot2 + 1))(); restore_interrupts(irq);
}
static void pads(int fast) {
	static uint32_t was; if (!was) was = pads_qspi_hw->io[1];	// io[0] SCLK, 1-4 SD0-SD3, 5 SS
	for (int i = 1; i < 5; i++) pads_qspi_hw->io[i] = fast ? (was & ~PADS_QSPI_GPIO_QSPI_SD0_DRIVE_BITS) | 2u << PADS_QSPI_GPIO_QSPI_SD0_DRIVE_LSB | PADS_QSPI_GPIO_QSPI_SD0_SLEWFAST_BITS : was;
}
static void __attribute__((noinline, section(".scratch_x.back"))) back(void) {	// (the watchdog leaves the regulator as it was)
	vreg_and_chip_reset_hw->vreg = VREG_VOLTAGE_1_10 << VREG_AND_CHIP_RESET_VREG_VSEL_LSB | VREG_AND_CHIP_RESET_VREG_EN_BITS;
	((reset_usb_boot_fn)rom_func_lookup_inline(ROM_FUNC_RESET_USB_BOOT))(0, 0);
}
static int temp(void) {	// the chip's own sensor, tenths of a degree C (datasheet 4.9.5; rough: 1 % of the 3.3 V is 4 degrees)
	uint32_t v = 0; adc_select_input(4); for (int i = 0; i < 64; i++) v += adc_read();
	return 270 - (int)(((int64_t)v * 3300000 / 64 / 4096 - 706000) * 10 / 1721);
}
static void step(uint32_t vco, uint32_t d1, uint32_t vsel, uint32_t pad, uint32_t div, uint32_t dly, uint32_t ms, uint32_t c1) {
	if (c1) { if (!bus_free()) { printf("D0-D7 not free\n"); return; } for (int g = 13; g < 21; g++) { gpio_disable_pulls(g); gpio_set_drive_strength(g, c1 == 2 ? GPIO_DRIVE_STRENGTH_12MA : GPIO_DRIVE_STRENGTH_4MA); gpio_set_slew_rate(g, c1 == 2 ? GPIO_SLEW_RATE_FAST : GPIO_SLEW_RATE_SLOW); } sio_hw->gpio_oe_set = 0xFFu << 13; }
	uint32_t bad0 = 0, loops0 = 0, flash = 0, lost = 0, n = 0, seen = 0, seen_at = 0, died = 0, pc = (uintptr_t)back | 1; int t0 = temp();
#ifndef SIM	// (the emulator's package has one core)
	multicore_reset_core1(); multicore_launch_core1(core1);	// (a core 1 that died in the step before)
#endif
	watchdog_enable(4000, true);
	watchdog_hw->scratch[4] = 0xb007c0d3; watchdog_hw->scratch[5] = pc ^ -0xb007c0d3; watchdog_hw->scratch[6] = 0x20042000u; watchdog_hw->scratch[7] = pc;
	pads(pad); vreg_set_voltage(VREG_VOLTAGE_1_15); sleep_ms(5); set_sys_clock_pll(vco * 1000000u, d1, 1); ssi(div, dly);
	vreg_set_voltage(vsel); sleep_ms(5); loops1 = bad1 = 0; go1 = c1 + 1; watchdog_update(); uint32_t from = seen_at = time_us_32();
	for (uint32_t end = time_us_32() + ms * 1000, b = 0; (int32_t)(end - time_us_32()) > 0; b = (b + 1) % BLOCKS, n++) {
		bad0 += work(area[0]) != cpu; loops0++;
		if (reads(b) != sum[b]) { flash++; uint32_t c = (b + 1) % BLOCKS; if (reads(b) != sum[b] && reads(c) != sum[c]) { lost++; flash_up(); pads(pad); ssi(div, dly); } }
		uint32_t l = loops1, now = time_us_32(); if (l != seen) { seen = l; seen_at = now; } else if (!died && now - seen_at > 20000) died = (seen_at - from) / 1000 + 1;	// (a loop of core 1's: under 1 ms)
		watchdog_update();
	}
	go1 = 0; int t1 = temp(); busy_wait_us(1000); sio_hw->gpio_oe_clr = 0xFFu << 13; uint32_t l1 = loops1, b1 = bad1; vreg_set_voltage(VREG_VOLTAGE_1_15); sleep_ms(2);
	ssi(4, 1); set_sys_clock_khz(125000, true); vreg_set_voltage(VREG_VOLTAGE_1_10); pads(0); sleep_ms(5); watchdog_hw->ctrl = 0;
	int again = work(area[0]) != cpu; for (uint32_t b = 0; b < BLOCKS; b++) again += reads(b) != sum[b];
	printf("done cpu0 %lu/%lu cpu1 %lu/%lu flash %lu/%lu lost %lu after %d core1 %s %lu ms, chip %d.%d to %d.%d C\n", (unsigned long)bad0, (unsigned long)loops0, (unsigned long)b1, (unsigned long)l1, (unsigned long)flash, (unsigned long)n, (unsigned long)lost, again, died ? "DIED at" : "ran", (unsigned long)(died ? died : ms), t0 / 10, t0 % 10, t1 / 10, t1 % 10);
}
int main(void) {
	vreg_set_voltage(VREG_VOLTAGE_1_10); watchdog_hw->ctrl = 0; stdio_init_all(); flash_up(); adc_init(); adc_set_temp_sensor_enabled(true);
	cpu = work(area[0]); for (uint32_t b = 0; b < BLOCKS; b++) sum[b] = reads(b);
	for (uint32_t b = 0; b < BLOCKS; b++) sum1[b] = word1(b);
	int unsure = cpu != work(area[0]); for (uint32_t b = 0; b < BLOCKS; b++) unsure += (sum[b] != reads(b)) + (sum1[b] != word1(b));
	char l[64]; uint32_t n = 0;
	for (;;) {
		int c = getchar_timeout_us(100000); if (c < 0) continue;
		if (c != '\n') { if (n < sizeof l - 1) l[n++] = c; continue; }
		l[n] = 0; n = 0; unsigned a[8];
		if (l[0] == 'q') watchdog_reboot(0, 0, 10);
		else if (l[0] == '?') printf("margin2 unsure %d pads %02lx cpu %08lx\n", unsure, (unsigned long)pads_qspi_hw->io[1], (unsigned long)cpu);
		else if (sscanf(l, "%u %u %u %u %u %u %u %u", a, a + 1, a + 2, a + 3, a + 4, a + 5, a + 6, a + 7) == 8 && a[2] <= VREG_VOLTAGE_1_15) step(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
		else printf("bad line\n");
	}
}
