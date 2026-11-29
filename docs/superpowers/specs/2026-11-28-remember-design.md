# Remember (R), turbo/accurate modes

**Status 2026-11-28: Remember is built** and merged into `main`; R and the
start at power-on work on the user's 800 (`a801ff0`). After that test the
user decided that **the cart's button forgets Remember** (branch
`button-forgets`, the first item below). The turbo and timing-accurate disk
modes are not built. The draft below is kept as written; where the build
differs, this list counts:

- **The cart's button forgets Remember** (the user, 2026-11-28: "the
  button ... reset to menu anytime it is pressed, like before. The button
  forgets the 'remember' anytime and resets to menu default"; "only R
  works in menu but cart button should always do the same"). This replaces
  the decision below that the button doesn't turn Remember off. After
  every press (the Pico's reset cause is the RUN pin, not a watchdog
  reboot):
  - the Pico starts with Remember off, the BASIC switch off, no drive
    list and the root folder, as after a power-on with Remember off, and
    never starts anything (`remember_start` in `remember.c`: the record is
    read as at every start, its state dropped);
  - the record in flash is switched off (the same record R-off writes) at
    the menu's next `CART_CMD_REMEMBER`, which the menu sends once when it
    starts, after the bus timing scan: inside a handshaked menu command, as
    every other write, so never before the reset sled, never while the
    Atari still runs its program, never with core 1 serving the bus. No
    write if the record is off already (or there is none);
  - the next power-on therefore shows the plain menu, until R switches
    Remember on again (which stores the BASIC switch and the drive list as
    they are then, nothing to start yet).
  A watchdog reboot (a crash, a stalled command, a UF2) is not the button:
  Remember, the switch, the drive list and the folder stay, nothing starts.
  Power-on is unchanged. One limit: if the menu never comes back after the
  button (a program that doesn't touch the cartridge's addresses, and no
  RESET) and the power is switched off, nothing was written, and the
  power-on starts the item again.

- **Commands:** $09 was taken by the BASIC switch (`CART_CMD_BASIC`), which
  stays as it is. `CART_CMD_REMEMBER` is **$0A** ($D500 = 1 switches it
  over, 0 asks; $D501 bit 0 Remember, bit 1 BASIC, bit 2 auto-start
  pending, with the item's name at $D502). `CART_CMD_RESUME` is **$0B**;
  it answers as OPEN_ITEM (1 cartridge, 2 XEX, 3 disks, 4 error and
  message) and **5 for X=Boot**, after which the menu sends NO_CART as X
  does. RESUME is refused unless REMEMBER has just said "pending" (a
  misread command byte must not start anything). The menu asks with $0A
  once at its start, in place of its $09 query.
- **The record** is as drafted: 1300 bytes, the fields and offsets in
  `remember.h`. Programmed as 1536 bytes (whole flash pages, $FF after the
  record). With Remember off the record holds no BASIC flag, item or
  drives. Sequence numbers compare with wrap-around.
- **Written** inside these commands only, with Remember on: OPEN_ITEM after
  a file loaded, MOUNT_ATR_400 after the mount, NO_CART, BASIC when it
  switches, ADD_DRIVE and REMOVE_DRIVE when the list changed, and REMEMBER
  when R switches it (on: the BASIC switch and the drive list as they are,
  nothing to start yet; off: the cleared record). If a write doesn't read
  back it's done once more. RESET_FLASH erases both sectors.
- **No escape key** (the user's decision): no SELECT at power-on. Fire held
  (the flash reset prompt) still skips the start.
- **UI:** row 0 as drafted (BASIC at columns 17-21, REMEMBER at 27-34).
  Help line: `Ret </>=Drv B=Back X=Boot Esc=Find R=Rem`. The "Starting"
  line shows the item's long name as the list would (shortened to 31
  characters; for a drive list D1:'s; for X=Boot "no cartridge (X=Boot)").
  Errors: "Remembered file not found" for a CAR, ROM or XEX; the mount's
  own text for disks.
- **The item's folder** when the Pico starts with Remember on (a power-on
  whose start fails or is skipped, a watchdog reboot; not the button, which
  gives the root): the Pico starts with the folder as its current one. A
  ROOT_DIR that is the first command after the Pico started with a
  remembered folder is ignored (RESET in the menu sends one); a folder that
  is gone falls back to the root.
- **BASIC** needed nothing new: the switch, AW_SHOW bit 2 and the
  `/BASIC-ROM` image were already there. Remember only keeps
  `basic_wanted`. BASIC on without an image still boots without BASIC, as
  before (the draft's proposed message isn't built).
- **Tests** as the plan below (and for the button: `test_remember.c`'s
  "what the Pico starts with", the simulation's `rtest=button` and
  `rtest=off`, Altirra's "reset button ... Remember on" runs), except: rp2040js can't write flash, so the
  simulation stands in for the firmware's write routine; the Altirra runs
  have no SELECT case; BASIC reaching READY is covered by the existing
  BASIC runs, not repeated with Remember.

The draft (2026-11-28), by a Fable agent. User decisions at that point:
- Key R toggles Remember; remember everything: BASIC on/off, all disks and the
  drive list, cart/ROM, XEX, ATR, the works; the printer has no state (always on).
- BASIC is a menu toggle (a tap of OPTION), off by default (being built).
- The cart button returns to the menu; still fast boot, holding the Atari until set up.
- Disk loading: two modes, both wanted, the choice remembered: TURBO (the Pico
  streams LDA #/STA abs instructions through the window: ~6 cycles a byte, no
  polling) and TIMING-ACCURATE (other IRQs keep running while a sector is served,
  e.g. POKEY timer music; sector timings like a real drive), within the
  routines' expected space and time.
- Principle: as transparent to the Atari as possible; work on the Pico's ARM.

**Decisions, 2026-11-28 (later): the draft is approved with these answers.**
- Approach **(a)**: the menu starts the remembered item. Don't break the
  timing: the 6502 runs the menu ROM (and its RAM wait loop) on a stable
  bus from the start, the bus timing scan runs as now, then the auto-start.
- **The cart's button** is the way back: it already resets the Pico, and
  with RESET the machine returns to the menu. The button doesn't turn
  Remember off (R does); it just isn't a power-on, so there's no
  auto-start after it. (**Changed later the same day**, after the first
  hardware test: the button forgets Remember. See the top.) Users are to be taught the button. **Review the
  button + RESET path and make it reliable** (it reaches the menu about 1 in
  3 on the 800, depending on the last program run): e.g. a JMP the Pico
  serves in the $D5xx window where a hooked DOSINI or the trap's code would
  land, so a warm start after the button always gets back to the menu.
- **No second escape key** at power-on (question 3): the button is enough.
- **X=Boot is remembered** (question 4).
- **Remember EVERYTHING** (question 6: yes, also a BASIC or drive-list
  change without a start): BASIC, the drive list, the item, X=Boot.
- **The printer stays always on** (it's a service). A printer toggle only
  if a program needs it for compatibility, and then it's remembered too.
- Questions 5, 7, 8, 9 take the draft's proposals unless the user says
  otherwise: keep the record when a file is missing; `REMEMBER` in row 0
  (or shorter if it doesn't fit beside the new name); the menu opens in
  the remembered item's folder; BASIC applies to X=Boot as it does now.

Open questions are at the end of the draft below (answered above).

---

# Remember: the cart starts what it last started (design draft)

Draft, 2026-11-28, read against `main` at `6820416` (menu-names merged). Nothing here was built then; see the top for what is now.
Items marked **(proposal)** are my choices; the questions at the end are the user's to answer.

## Intent

With Remember on, the cart comes back after power-off exactly as it was last started: the same cartridge, XEX or disks (the whole drive list D1:-D4:), with the same BASIC choice. Key **R** in the menu turns it on and off. The cart's button brings the menu back.

**Goals**
- One key, one indicator. Every kind of start is remembered: CAR/ROM, XEX, ATR/XFD with the drive list, BASIC on/off.
- Power-on still meets the 400/800's deadlines, and the Atari is held (the menu's wait loop in RAM) until the cart is set up.
- BASIC becomes a menu toggle that defaults to off, instead of OPTION held through the restart.

**Non-goals**
- The printer has no state (always on).
- No save states: a game's own progress isn't kept.
- The disk swap key's rotation during play isn't remembered.
- No change to the XL/XE bus loops.

**Anti-goals**
- Never a state the user can't leave. There are two ways out (the button, and a key held at power-on).
- A missing, renamed or damaged file never hangs: it ends in the menu with a message.
- A crash while auto-starting never loops without the menu appearing.
- No flash write while core 1 serves the bus (ATR mode).

## Constraints found in the code

- **Power-on, 400/800.** RD5 must be high ~0.25 ms after the 6502 starts, itself ~35-40 ms after power (`atari_cart_power_on`, first thing in `main()`). The OS needs ROM data only at its cartridge check, ~329 ms later (docs/atr-400-800.md, "The OS's deadlines"). `measure_bus_timing` uses 200 ms of that after a power-on (stop at 250 ms).
- **The sample point comes from the menu.** On a 400/800 `do_bus_scan` (the menu's echo loop) finds it. Before the scan existed, loads and controls were glitchy. Anything that skips the menu skips the scan.
- **No hold line** (PORT finding 9): the only "hold" is `wait_for_cart` in RAM at $0680, with sequence numbers and re-sends after ~0.5 s.
- **Commands over 4 s** reboot the Pico through the watchdog (`cmd_watch`).
- **XL/XE loops** in `cart_engines.h` must stay identical to upstream (`tests/xl_identity.sh`). All of this design is in the command loop of `atari_cart_main`, a new host-testable module, and the 6502 menu.
- **Flash writes** run with XIP off: data must come from a RAM buffer, interrupts off (`flash_erase_sector` / `flash_write_sector` in `flash_fs.c`). In menu mode core 1 isn't running, so a write inside a command is as safe as FatFs writes are today.
- **FatFs writes aren't atomic:** `write_fs_map` erases a map sector and then writes it. Power lost between the two loses the map.
- **Flash layout.** The firmware ends near 0x1A000 (`.ram_deferred` loads at 0x10016DE8, 0x2C50 long, in `build/a8_pico_cart.elf.map`). The file system starts at 1 MB (`HW_FLASH_STORAGE_BASE`) and takes 3840 sectors, to the end of the 16 MB flash. So 0x1A000-0xFFFFF is unused, and a UF2 only writes the firmware's blocks.
- **16K machines:** no new code in Atari RAM. Auto-start reuses the menu's own launch code. The menu ROM has over 3K free below $BCFF.

## Approaches

**(a) The menu starts it.** Power-on is as now: menu ROM, bus scan. Then the menu asks the Pico for its state. If an auto-start is pending, it shows one line and sends one command that does what Return on that file would do, then takes the same exit (`reboot_to_selected_cart`, `launch_xex`, `launch_atr`).
- For: every deadline and the scan are as tested today; all kinds work; our 6502 code runs, so it can check an escape key and show errors; small change.
- Against: about one extra second (the menu's start, then a second cold start). Estimated 1.4 s on an XL/XE and 1.7 s on an 800 from power to the item's own start.

**(b) The Pico serves the remembered cart at power-on, no menu.**
- For: fastest (the OS's first cartridge check finds the game).
- Against: no bus scan on a 400/800; XEX still needs the menu ROM's loader; RD4/RD5 for the cart type must be set within 0.25 ms, before the file is known to exist, so a stale file has no clean way back to the menu; no escape key and no message. The only way out is the button, which works about 1 in 3 on the 800 (PORT next step 5).

**(c) Hybrid:** (b) for plain carts with the last scan result stored in the record, (a) for the rest. Two paths to test, and a stored sample point can go stale (temperature, another machine).

**Recommendation: (a).** Leave room in the record for (c) later.

## Power-on or not

`atari_cart_main` already works this out:

    bool wd_reboot = watchdog_caused_reboot();
    bool power_on = !wd_reboot &&
        !(vreg_and_chip_reset_hw->chip_reset & VREG_AND_CHIP_RESET_CHIP_RESET_HAD_RUN_BITS);

| Reset | Seen as | Auto-start |
|---|---|---|
| Power-on | `HAD_POR`, no watchdog reason | yes, if Remember is on and the record is valid |
| Cart button (RUN pin) | `HAD_RUN` | no: menu |
| Crash or stalled command (`diag_reboot`, `cmd_watch`) | `watchdog_caused_reboot()`, `DIAG_MAGIC` in `scratch[0]` | no: menu with the "Pico fault/stalled" message |
| After a UF2 or serial `B` | the bootloader reboots through the watchdog | no: menu |
| Atari RESET at the menu | the Pico isn't reset; the pending flag was used up | no |

The Pico keeps one RAM flag, `autostart_pending` = `power_on` && Remember && a startable record. The first state query clears it.

## Where the state lives

**Proposal: two raw 4K flash sectors just below the file system, at 0x0FE000 and 0x0FF000**, not a file. Reasons: readable without FatFs; survives firmware updates and `CART_CMD_RESET_FLASH` can clear it deliberately; its write is atomic where a FatFs write isn't. Add a linker `ASSERT` in `memmap_custom.ld` that the image ends below 0x0FE000.

Record (little-endian, 1300 bytes, one per sector):

| Field | Bytes | |
|---|---|---|
| magic | 4 | `A8RM` |
| version, length | 2 + 2 | version 1 |
| seq | 4 | the higher valid one wins |
| flags | 1 | bit 0 Remember, bit 1 BASIC on |
| kind | 1 | 0 nothing yet, 1 no cartridge (X=Boot), 2 CAR/ROM, 3 XEX, 4 disks |
| drive_count, reserved | 1 + 1 | 0-4 |
| item | 256 | full FAT path (kinds 2, 3; kind 4 with an empty list: the one image) |
| drives | 4 x 256 | `drive_list_t` paths (`DRIVE_PATH_MAX`) |
| crc32 | 4 | over everything before it |

The cart type isn't stored: `load_file` works it out again.

**Writing** (new `remember.c`/`.h`, free of SDK headers like `menu_names.c`; two raw helpers beside `flash_write_sector`): build the record in RAM; if it equals the newest valid one, write nothing; else erase the *other* sector, program it, read it back. Power lost mid-write leaves a bad CRC there and the old record still valid. Unknown version or bad CRC in both = Remember off, BASIC off.

**When** (always inside a handshaked command, never at `ACTIVATE_CART`):
- R pressed: at once (off also clears the item).
- With Remember on: at a successful start (`OPEN_ITEM` after `load_file`, `MOUNT_ATR_400` after `mount_drives`, `NO_CART`), and when BASIC or the drive list changes **(proposal:** so that what the menu shows is what comes back).
- With Remember off: never.

**Wear:** one erase per *changed* state, alternating sectors. Starting the same game every day writes nothing.

## Commands

- `CART_CMD_STATE` ($09), parameter in $D500: 0 read, 1 toggle Remember, 2 toggle BASIC. Returns $D501 = bit 0 Remember, bit 1 BASIC, bit 2 auto-start pending; $D502.. = the item's name for the screen.
- `CART_CMD_RESUME` ($0A): restores the drive list, then acts as `OPEN_ITEM` on the stored path. Same results in $D501 (1 cart, 2 XEX, 3 disks, 4 error + message), so `start` reuses the dispatch after `return_pressed_ok`.

At every Pico boot with a valid record and Remember on, `drive_list`, the BASIC flag and `curPath` (the item's folder, **proposal**) are restored, so the menu looks as it was left after the button too.

## UI

Row 0, both indicators in inverse, in the logo's gaps (BASIC stays at columns 17-21, REMEMBER at 27-34):

    0         1         2         3
    0123456789012345678901234567890123456789
       _   ___ ___ _ BASIC ___ REMEMBER _

- **R** toggles Remember (`r` is otherwise only used inside `reset_flash_prompt`).
- **BASIC toggle (proposal): a tap of OPTION**, edge-detected where `show_basic` reads CONSOL today. It keeps the Atari's own association and needs no letter (`b` is Back). The indicator then shows the flag, not the key.
- Help line, still 40 characters **(proposal)**: `Ret +/-=Drv B=Back X=Boot Esc=Find R=Rem`.
- Auto-start: the logo, then `Starting <name>` on the first list row. `wait_for_cart` holds the Atari meanwhile.
- **Escape (proposal):** SELECT held when the menu starts skips the auto-start. Fire held (the flash reset prompt) skips it too.
- Errors: `Remembered file not found`, or `D2: Can't open ATR file` (`mount_drives`' text), shown by `display_error_msg_from_cart`, then the menu. **Proposal:** Remember stays on and the record is kept (the file may be back after a USB session); the next start replaces it.

## Interactions

- **Drive list:** stored and restored as the menu built it.
- **Disk swap key (SELECT in ATR mode):** not stored. A power-on starts with disk 1 in D1:, which is what a multi-disk game boots from, and it avoids flash writes in ATR mode.
- **BASIC, XL/XE:** `AtrRamStub` reads `CONSOL` / `and #4` today. The firmware instead sets bit 2 of what `AW_SHOW` reads (`atr_win[AW_SHOW]` in `atr400_run`: 2 = image present, 4 = BASIC off), and the stub reads `AW_SHOW` with the same mask. BASICF still carries it through RESET.
- **BASIC, 400/800:** same bit; the `os800` branch tests bit 1 for the `/BASIC-ROM` image. BASIC on without an image: the mount answers with a message **(proposal)** instead of silently starting without BASIC.
- **XEX, carts:** BASIC flag unused (the loader's `BASICOff`, and a cart replaces BASIC), as today.
- **Atari RESET:** unchanged everywhere.
- **`CART_CMD_RESET_FLASH`:** also erases both state sectors.

## Test plan

1. **Host** (`tests/test_remember.c` in `run_tests.sh`): encode/decode, CRC, the newer of two, torn write (each prefix of a record programmed over 0xFF), unknown version, over-long paths, skip-if-equal.
2. **rp2040js** (`tests/sim`): a record placed at 0xFE000 in the flash image; `reset=por` must answer STATE with the pending bit and RESUME with the right kind, RD5 high from 1 ms and the menu served by 300 ms as now; a RUN reset and a watchdog reboot must not set pending; a missing file returns 4; the write goes to the other sector.
3. **Altirra** (`tests/altirra/run_all.py`): the menu auto-starts a cart, an XEX and a two-drive disk set on OS-A/B and the XL OS; SELECT skips; the error path lands in the menu; R and OPTION draw row 0; BASIC on reaches READY (XL, and 800 with the fake BASIC image).
4. **`tests/xl_identity.sh`** unchanged.
5. **Only real hardware:** that the reset cause bits read as expected on the user's Pico clone at a real power-on, a quick off/on and the button; state surviving power cut during use; timing on the 800 with the extra cold start; the button's 1-in-3 on the 800 (next step 5), which this feature leans on.

## Questions for the user (most important first)

1. Is the extra second at power-on acceptable (approach a), or is a direct start (b) worth losing the scan, the escape key and the messages?
2. BASIC toggle: a tap of OPTION, or a letter (which)?
3. Second way out: SELECT held at power-on, or another key, or the button only?
4. Is X=Boot (no cartridge) remembered? The cart would then stay invisible at every power-on until the button or the escape key.
5. Missing file: keep Remember on and the record (proposal), or turn it off?
6. Should a change of BASIC or the drive list without a start be remembered (proposal: yes), or only what was last started?
7. Indicator text: `REMEMBER`, or shorter? And the reworked help line?
8. After the button, should the menu open in the remembered item's folder?
9. Should the BASIC flag also apply to X=Boot (on a 400/800: the `/BASIC-ROM` image as a plain cartridge)?
