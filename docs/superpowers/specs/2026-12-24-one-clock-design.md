# One clock for the whole cart

Branch `oneclock` (`e38b2e8`, from `cartclock`). Not for a cart yet. **Waits for the user's yes to this page.**

**Why.** The user, 2026-12-24: "Does it even make sense for the cart to keep changing clock speed? Optimize the code and reduce cycles is
preferred over over clocking. [...] If we run the minimum necessary clock with a little to spare then that would be optimal."

**What.** The core at 214.3 MHz from the start, never switched. The flash at 107.1 in a cartridge (clk_sys / 2), 53.6 everywhere else (/ 4).
Lower isn't on the table until the cartridges' read loop loses cycles: a flash byte is what sets it
([the engine's design](2026-12-24-cartridge-engine-214-design.md)).

**The other ways, and why not.** Two clocks, as v0.3.31 has them (250, and 214.3 in a cartridge): the core stays 25% over its rating
wherever no cartridge runs. 250 everywhere: the flash back at 125, over its rating, where it loses reads.

**Does a switch get out of step with the Atari?** Not by itself: every bus cycle is timed afresh from pin S's fall, and nothing is served in the
2 us of a switch. What it costs is numbers in two kinds of cycles, each a place for a mistake. With one clock there is one kind.

**What it asks for** (the bench, first run: 479 of 516 as expected; all 279 cartridge runs pass):

| Part | State at 214.3 MHz |
|---|---|
| Cartridges, both machines | pass; no change to the engine |
| The menu's scan, 400/800 | `SCAN_BACK` (42) lies past the first delay (38): 36 |
| The scan, XL/XE | its loop needs some 76 cycles after its safe look: the look at 44, the last step at 39 |
| Disks with bank 3's RAM, 400/800 | too slow after a command's write: decode the write before the cycle ends, where some 80 cycles are idle |
| The text reader | late bytes only with CCTL 120 ns late: look at its loop |
| NES, Game Boy, 2600, Master System | everything takes 1.17 times as long: SMB3's mean on the 800 11.65 ms, so 13.6 of 16.7 (INFERRED). Not run |
| The tests | forced sample points are in cycles of 250 MHz: 53 becomes 45 |

**The menu and the text reader work:** the user has never seen either fail (2026-12-24). They are no fault to fix; they change only as far as the
lower clock needs it.

**Order.** The cartridges first: v0.3.31 on the 800. This page's work only after it.
