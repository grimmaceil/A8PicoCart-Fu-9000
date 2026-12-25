# Is the board short of power? Less current, and one test on the 800 (2026-12-24)

**The user's question and go-ahead:** the board may be short of power when it works hard; what is unused may be switched off if it starts again without trouble; a low-voltage
stress test in the Atari can rule power in or out. What is known: [the desk's margins](../../measurements/2026-12-24-margin.txt), the review's report 6.

**1. The unused parts are off** (`atari_cart_main`, v0.3.33). No Atari mode uses USB and its PLL, the ADC, the RTC, UART, SPI, I2C, PIO, DMA, PWM or TBMAN: 15 blocks, by CLOCKS
WAKE_EN0/1 and the four clocks' enables. Starting again: nothing to do, any reset (power, the button, the watchdog) puts them on; the ring oscillator stays on because the
watchdog's reset doesn't. On the PC (USB) nothing is switched off. An access to a block without its clock hangs the bus: the bus simulation ends any run that does it, and its
`gates` run fails if none is off. The review's estimate is 11 mA less; not measured.

**2. The low-voltage test: v0.3.33 with the core at 1.10 V, one build, BIGRAND108 for an hour on the 800.** The core's supply is the one the firmware can lower. The cart runs at
1.15 V. On the desk at 214 MHz ([measured](../../measurements/2026-12-24-margin-214.txt)) under a load harder than the cart's own 1.15 V ran clean for 30 minutes, 1.10 V hung
within 10 and 1.05 V at once; under the cart's own load 1.00 V was still clean (30 s). So at 1.10 V the 800's bus is told apart from the desk's hard load, at 1.05 V it isn't. A clean hour at 1.10 V means 50 mV of room with the 800's own bus load and noise:
the core's supply is ruled out. A stop, where 1.15 V ran clean: the 800 loads the chip about as hard as the desk's hard load, and 1.15 V has less than 50 mV to spare there: the supply, or the load, needs work. Only after BIGRAND108 has run
clean at 1.15 V on the 800: before that a failure says nothing.
The build: the one constant in `atari_cart_clock`, `0x0C` to `0x0B`, and the version `v0.3.33L`; it is not kept in the repository, and not for play.

**Not covered:** the board's 3.3 V, which feeds the flash and the pins. The firmware can't lower it, and the chip's own detector watches the core's supply. If the test at 1.15 V
still shows bad sums, that rail is next: the regulator's marking (the hand-off's question), then a meter on it.
