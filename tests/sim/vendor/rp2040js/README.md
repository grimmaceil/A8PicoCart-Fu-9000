# rp2040js with a second core (vendored)

The JavaScript build (`dist/esm`, the ES modules only) of
[rp2040js](https://github.com/wokwi/rp2040js), Wokwi's RP2040 emulator, MIT
(`LICENSE`, Uri Shaked's), with a second core. `../../bus_sim.mjs` and
`../../usb_sim.mjs` import it by path (`./vendor/rp2040js/dist/esm/index.js`)
and read the boot ROM from `demo/bootrom.ts` (rp2040js's copy of the RP2040
B1 boot ROM, Raspberry Pi's [pico-bootrom](https://github.com/raspberrypi/pico-bootrom),
BSD-3-Clause). So a fresh checkout runs the bus simulation with no `npm
install` and no download, and a copy of `tests/` without its `node_modules`
(the bench's) has it too. No npm release of rp2040js has a second core.

What it's for: the big-cart engine's two loops (`bc800.S`) run on the
emulator's own core 1, which starts in the real boot ROM and takes the
firmware's own launch (`bigcart.c`'s `bc8_word`: the inter-core FIFO, SEV
and WFE), and the PSM's FRCE_OFF resets it (`multicore_reset_core1`). See
`bigcart=` in `../../bus_sim.mjs` and `tests/README.md`.

## What it is

- **Base:** rp2040js **1.4.3** (tag `v1.4.3`, a4068f7).
- **PR #112, "Implement core1"**
  ([wokwi/rp2040js#112](https://github.com/wokwi/rp2040js/pull/112), by
  mingpepe; its branch at 23bf9d3, 2023-03-21, written against rp2040js
  0.17.8, never merged upstream): two `CortexM0Core`s (`core0`, `core1`);
  the SIO per core (`sio-core.ts`: each core's divider, interpolators and
  side of the inter-core FIFO, FIFO_ST/FIFO_WR/FIFO_RD, the SIO_PROC0/1
  interrupts), CPUID 0 or 1; the PPB per core (`readUint32ViaCore`);
  SYSCFG's PROC1_NMI_MASK; `onSEV` (one core's SEV wakes the other from
  WFE or sets its event register); `onBreak` per core;
  `setInterruptCore`.
- **The hand merge onto 1.4.3** (merge commit f1d9ee4): 1.4.3 runs the
  cores from its `Simulator` class, which the PR predates, so the PR's
  `RP2040.execute()` was left out; `sio-core.ts`'s imports got their `.js`
  (1.4.3 builds ES modules); the PR's tests and test driver moved to
  `core0`. And, in the same commit:
  1. **per-core time:** `Simulator.execute()` steps both cores. The clock
     follows core 0; core 1 runs whenever it is behind core 0
     (`core1Lag`), or alone, with the clock, while core 0 waits.
     `RP2040.step()` runs core 1 too unless it is held in reset or waits
     in WFE. Each access knows its core by `rp2040.isCore0Running`.
  2. **core 1's reset:** PSM FRCE_OFF's PROC1 bit holds core 1 in reset
     (`rp2040.core1InReset`, `setCore1Reset`); clearing it starts the core
     from its reset vector (`CortexM0Core.hardReset()`: registers, flags,
     NVIC state, VTOR, the event register). So `multicore_reset_core1()`
     works and core 1 runs the boot ROM's wait for the launch.
  3. **core routing:** the one-core API, `sio.readUint32(offset)` /
     `writeUint32(offset, value)` and `ppb.readUint32` / `writeUint32`,
     goes to the running core's registers (its default core from
     `isCore0Running`), not always core 0's.
  4. **`rp2040.core` compatibility:** a getter for `core0`, so code
     written for one core (`bus_sim.mjs`, `usb_sim.mjs`, the GDB server)
     runs unchanged.
- **Fixed after the merge** (each with tests):
  5. 843c20b: a write to FIFO_ST cleared WOF and ROE whatever was written
     (`value | WOF`, always true); now only the bits written as 1 clear
     their flag (`&`), as on the chip (write-1-to-clear).
  6. fd92369: reading the RX FIFO's last word left SIO_PROCn pending; it
     now falls there unless WOF or ROE still holds it (the interrupt is
     VLD or WOF or ROE).
  7. f3c3af6: SEV set only the other core's event register; it now sets
     its own too (ARMv6-M: every processor's), so `__sev(); __wfe();` on
     one core falls through, as on the chip.
  8. 976e1de: prettier on the two new spec files.

  Tests: 340 pass (1.4.3's 332, with the PR's move to `core0`, and 8 new
  ones: `src/sio-core.spec.ts`, `src/multicore.spec.ts`).

- **Known gaps** (not fixed here):
  - one SysTick for both cores, its interrupt to core 0 only, counting
    with the clock (core 0's time). `bus_sim.mjs` models core 1's own
    SysTick itself (`ppbsystick` uses this one instead, for comparison);
  - no per-core GPIO interrupt lines (IO_BANK0's PROC1_INTE/INTF/INTS);
  - GDB sees core 0 only;
  - `Simulator.execute()` counts cycles at a fixed 125 MHz, as 1.4.3 does.

## Files

- `dist/esm/**/*.js`: the build (`tsc`, the package's first build step),
  nothing else of `dist` (no CommonJS, no `.d.ts`);
- `package.json`: written here (`type: module`, the entry point); not
  rp2040js's own;
- `LICENSE`: rp2040js's MIT licence;
- `demo/bootrom.ts`: rp2040js's, as it was downloaded before (the same
  words);
- `core1.patch`: the whole change from 1.4.3 as one diff (`git diff
  v1.4.3 pr112-on-main`): the PR, the merge, the fixes and their tests.

## Rebuilding it

The source is the branch `pr112-on-main` of a clone of rp2040js (the
maintainer's is `~/source/A8PicoCart/rp2040js-pr112`, beside this repository), or
1.4.3 with `core1.patch`:

```sh
git clone https://github.com/wokwi/rp2040js && cd rp2040js
git checkout v1.4.3
git apply <A8PicoCart>/tests/sim/vendor/rp2040js/core1.patch
npm ci --ignore-scripts            # the dev tools: typescript, vitest
npx vitest run                     # 340 tests
npx tsc                            # dist/esm
```

Then, from the A8PicoCart checkout, with `R` the rp2040js folder:

```sh
V=tests/sim/vendor/rp2040js
rm -rf $V/dist && (cd $R/dist && find esm -name '*.js' | while read f; do
  mkdir -p "$OLDPWD/$V/dist/$(dirname "$f")"; cp "$f" "$OLDPWD/$V/dist/$f"; done)
git -C $R diff v1.4.3 HEAD > $V/core1.patch      # with the clone on pr112-on-main
```

The build from `v1.4.3` plus `core1.patch` is byte for byte this
`dist/esm` (checked 2026-12-12). A change to rp2040js goes on that branch
first, with a test, then here.
