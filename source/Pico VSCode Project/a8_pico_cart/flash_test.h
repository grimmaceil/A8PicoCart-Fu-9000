/**
 * Flash read test over USB serial (send 'F'): reads the flash file system
 * area at the cart's 250MHz clock with each SSI RX sample delay, and compares
 * with reference reads at the safe 125MHz. See flash_test.c.
 */

#ifndef __FLASH_TEST_H__
#define __FLASH_TEST_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

uint32_t flash_jedec_id(void);			// manufacturer, type, capacity
uint32_t flash_rx_sample_dly(void);		// the SSI's RX sample delay now, in clk_sys cycles
void flash_read_test(void (*print)(const char *line));
void flash_byte_test(void (*print)(const char *line));	// 'T': one byte from flash, today's read and 8-bit frames, timed

#endif
