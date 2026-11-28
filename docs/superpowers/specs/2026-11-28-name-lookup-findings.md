# Name-based disk choice: findings (verified in Altirra, 2026-11-28)

By a Fable research agent, with the user's own OS ROMs (OS-A, OS-B NTSC, XL
rev 2) and DOS 2.0S, DOS 2.5 (RespeQt's), MyDOS, DOS XL, SmartDOS; Alice in
Wonderland disk 1 (DOS 2.0S). Not yet built.

**Verdict.** During an OPEN on D:, at every SIO command the FMS issues
(including the first directory read), page zero still holds CIO's IOCB copy:
ICCOMZ ($22) = $03 and ICBALZ/ICBAHZ ($24/$25) -> the caller's "D:NAME.EXT"
(BASIC ends it with $9B). DSKINV and SIO never touch $20-$2F (all three
ROMs). CIO: OS-A/B $E4C4 (IOCB -> $20-$2B at $E4D8), XL $E4DF ($E4F3); SIOV
-> $E959 (A/B), $C933 -> $E971 (XL).

**Seen:** OPEN/ENTER/LOAD/RUN/SAVE ($03, name valid), XIO 35 lock ($23, name
valid; rename/delete/unlock take the same path), wildcard listings ("D:*.*":
only 361 inside OPEN, the rest during GET RECORD), Alice's own opens
(`D1:AUTORUN.SYS`, `D:MUS*.INT`, `D:MUS78.DAT`, `D:OBJECT`, `D:CHAR.SET`,
`D:MAIN`), a missing file (361-366 then error 170). MyDOS, DOS XL, SmartDOS
read sector 1 and status first, then 361; root directory at 361-368 for all.

**Pitfalls.** During boot ZIOCB is a stale E: open (ICCOMZ $03, ICHIDZ $06,
$24 -> "E:" in ROM); GET/PUT/CLOSE ($05/$07/$0C...) have $24 walking a data
buffer; programs calling SIOV/DSKINV/the FMS directly see whatever the last
CIO call left; $24 may point at ROM or I/O (reading through it at $D5xx would
move the cart's own data port); names may lack $9B; opens use wildcards
(`MUS*.INT`: DOS takes the first match).

**Recommendation.** On a D1: read of sector 361 (every FMS tested reads it
inside OPEN), with 2+ disks in the list: the Pico answers with a work-area
routine (two-step, like TplSend) that, if ICCOMZ = $03 and ICBAHZ < $C0,
sends $20-$2B (12 bytes) and 16 bytes from ($24) (32 for MyDOS paths) through
the data port. The Pico validates ('D', ':' or digit+':', unit = DUNIT,
ICHIDZ = HATABS offset of D:, name [A-Z0-9?*] up to 8.3, ICAX1Z 4/12/9, not
6/7 listing or 8 create), matches the pattern against each attached disk's
directory, and swaps D1: only when the current disk has no match and another
does; then answers the 361 read from the chosen disk. Risk: a file still
open on the other disk would read wrong sectors after a swap (none seen).

Scratch harness and logs (may be lost): the session scratchpad's work/,
disks/, runs/.
