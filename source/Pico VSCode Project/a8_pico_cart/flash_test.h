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

// Big carts, phase 0 (USB serial 'M' and 'S'): flash read times and errors
// by method, clock and RX sample delay, with a stress read of stress_reads
// reads each way per setting. See flash_measure.c.
#define FLASH_MEASURE_READS		(4u * 1024 * 1024)		// 'M'
#define FLASH_MEASURE_SOAK		(64u * 1024 * 1024)		// 'S'
void flash_measure(void (*print)(const char *line), uint32_t stress_reads);
// where the last run stopped, if a reboot ended it (once): false if none
bool flash_measure_last(char *s, size_t n);

#endif
