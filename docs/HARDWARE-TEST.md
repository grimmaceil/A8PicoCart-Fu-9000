# The hardware test: the same for every build

(A8PicoNES, 2026-12-22: a NES build's list is its TEST-LOG row's "To check", after its gate in
`superpowers/plans/2026-12-21-ram-then-nes-cartridges.md`; this list is the cart's.)

The user's 800 (32K, bank 3 on), then the 800XL. The right slot empty.
Every build runs the same list, so builds can be compared. Write down
anything odd, even if a retry passes.

## 0. Before

- Reseat the cart firmly; don't bump it during the test. The cart's
  contacts aren't gold: a bad contact can crash the menu or a game and
  look like a timing fault. If something fails, reseat and repeat it
  once; note both results.

## 1. Starts (the 800)

1. Power on 3 times. Each time: the menu comes up, the top line shows
   the version, K=48K in inverse.
2. RESET in the menu once: the menu comes back.
3. The cart's button in the menu once: back to the menu, or a power
   cycle needed (a known hardware limit: note which).

## 2. Disks and bank 3 (the 800)

1. Alice in Wonderland: loads, and the disk flip works.
2. Archon (needs 48K): loads and plays with bank 3.

## 3. Big carts (the 800)

From `/BIGTEST`, with K=48K on:

| Cart | Passes (aim: 10) | ERRORS | WRONG BANK | BAD SUM | Crash? (when, which bank) |
|---|---|---|---|---|---|
| BIGRAND30 | | | | | |
| BIGRAND31 | | | | | |
| BIGRAND32 | | | | | |
| BIGRAND64 | | | | | |
| BIGRAND75 | | | | | |

Then BIGRAND30 once more with K pressed (bank 3 off). Note "memo pad"
(the OS found no cart at the launch) apart from a crash during a run.

## 4. The 800XL

Power on, a disk, BIGRAND75 for a few passes.

## 5. After

Plug the cart into the PC (not BOOTSEL), so `/TIMING.TXT` can be read:
one line per menu start, with the version, the bus measurement and the
sample point.
