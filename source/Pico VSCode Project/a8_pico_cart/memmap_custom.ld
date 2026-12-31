/* A8PicoCart linker script: the Pico SDK 1.5.1 memmap_default.ld plus RAM
   code by state, TinyUSB's .bss and the menu's work area in the arena, the
   games' RAM code past .bss (search for A8PicoCart).
   Selected in CMakeLists.txt. */

/* Based on GCC ARM embedded samples.
   Defines the following symbols for use by code:
    __exidx_start
    __exidx_end
    __etext
    __data_start__
    __preinit_array_start
    __preinit_array_end
    __init_array_start
    __init_array_end
    __fini_array_start
    __fini_array_end
    __data_end__
    __bss_start__
    __bss_end__
    __end__
    end
    __HeapLimit
    __StackLimit
    __StackTop
    __stack (== StackTop)
*/

MEMORY
{
    FLASH(rx) : ORIGIN = 0x10000000, LENGTH = 2048k
    RAM(rwx) : ORIGIN =  0x20000000, LENGTH = 256k
    SCRATCH_X(rwx) : ORIGIN = 0x20040000, LENGTH = 4k
    SCRATCH_Y(rwx) : ORIGIN = 0x20041000, LENGTH = 4k
}

ENTRY(_entry_point)

SECTIONS
{
    /* Second stage bootloader is prepended to the image. It must be 256 bytes big
       and checksummed. It is usually built by the boot_stage2 target
       in the Raspberry Pi Pico SDK
    */

    .flash_begin : {
        __flash_binary_start = .;
    } > FLASH

    .boot2 : {
        __boot2_start__ = .;
        KEEP (*(.boot2))
        __boot2_end__ = .;
    } > FLASH

    ASSERT(__boot2_end__ - __boot2_start__ == 256,
        "ERROR: Pico second stage bootloader must be 256 bytes in size")

    /* The second stage will always enter the image at the start of .text.
       The debugger will use the ELF entry point, which is the _entry_point
       symbol if present, otherwise defaults to start of .text.
       This can be used to transfer control back to the bootrom on debugger
       launches only, to perform proper flash setup.
    */

    .text : {
        __logical_binary_start = .;
        KEEP (*(.vectors))
        KEEP (*(.binary_info_header))
        __binary_info_header_end = .;
        KEEP (*(.reset))
        /* TODO revisit this now memset/memcpy/float in ROM */
        /* bit of a hack right now to exclude all floating point and time critical (e.g. memset, memcpy) code from
         * FLASH ... we will include any thing excluded here in .data below by default
         * (A8PicoCart: the game cores' files are left out here, in .rodata and in .data: .ov_gb, .ov_vcs and .ov_sms take them) */
        *(.init)
        *(.at_start*)	/* (A8PicoCart: what a game core runs once, a7800/a78.h) */
        *(EXCLUDE_FILE(*libgcc.a: *libc.a:*lib_a-mem*.o *libm.a: *gb_core.c.obj *gb_apu.c.obj *vcs_core.cpp.obj *sms_core.c.obj *sms_z80.c.obj *mos/mos.c.obj *vgm/vgm.c.obj *vgm/fm.c.obj *ay/ay.c.obj *ay/z80run.c.obj *gbs/gbs.c.obj *spc/spc.c.obj *mp3/mp3.c.obj *a5200/a52.c.obj *a7800/a78.c.obj *a7800/a78_pic.c.obj *nes/nes.c.obj *nes/apu.c.obj) .text*)
        *(.fini)
        /* Pull all c'tors into .text */
        *crtbegin.o(.ctors)
        *crtbegin?.o(.ctors)
        *(EXCLUDE_FILE(*crtend?.o *crtend.o) .ctors)
        *(SORT(.ctors.*))
        *(.ctors)
        /* Followed by destructors */
        *crtbegin.o(.dtors)
        *crtbegin?.o(.dtors)
        *(EXCLUDE_FILE(*crtend?.o *crtend.o) .dtors)
        *(SORT(.dtors.*))
        *(.dtors)

        *(.eh_frame*)
        . = ALIGN(4);
    } > FLASH

    .rodata : {
        *(EXCLUDE_FILE(*libgcc.a: *libc.a:*lib_a-mem*.o *libm.a: *gb_core.c.obj *gb_apu.c.obj *vcs_core.cpp.obj *sms_core.c.obj *sms_z80.c.obj *mos/mos.c.obj *vgm/vgm.c.obj *vgm/fm.c.obj *ay/ay.c.obj *ay/z80run.c.obj *gbs/gbs.c.obj *spc/spc.c.obj *mp3/mp3.c.obj *a5200/a52.c.obj *a7800/a78.c.obj *a7800/a78_pic.c.obj *nes/nes.c.obj *nes/apu.c.obj) .rodata*)
        . = ALIGN(4);
        *(SORT_BY_ALIGNMENT(SORT_BY_NAME(.flashdata*)))
        . = ALIGN(4);
    } > FLASH

    .ARM.extab :
    {
        *(.ARM.extab* .gnu.linkonce.armextab.*)
    } > FLASH

    __exidx_start = .;
    .ARM.exidx :
    {
        *(.ARM.exidx* .gnu.linkonce.armexidx.*)
    } > FLASH
    __exidx_end = .;

    /* Machine inspectable binary information */
    . = ALIGN(4);
    __binary_info_start = .;
    .binary_info :
    {
        KEEP(*(.binary_info.keep.*))
        *(.binary_info.*)
    } > FLASH
    __binary_info_end = .;
    . = ALIGN(4);

   .ram_vector_table (NOLOAD): {
        *(.ram_vector_table)
    } > RAM

    /* A8PicoCart: RAM code by state (docs/superpowers/specs/2026-12-19-cart-ram-shrink-design.md §13). Two slots
       (the games' two are past .bss), each an OVERLAY: its sets share its address and load from their own place in
       flash; ov_load (atari_cart.h) copies a set in before any of it runs, never while code of that slot runs on
       either core. A set is picked by its functions' input sections (__not_in_flash_func's .time_critical.<f>;
       __ram_deferred_func's, BC_RAM's, FT_RAM's and bc800.S's .ram_deferred.<f>) or, a game core's, its files. ld
       gives a section to its first match: the slots come before .data, whose *(.time_critical*) *(.ram_deferred*)
       keep the rest resident, crt0's copy: the fault path, the SDK's flash writes and mutexes (they run with XIP
       off), bc_ssi, bc_leave, bc8_preflight (a cart's, an XEX's and a game's load, USB's flash test), and a RAM function given
       no set here (the games' slots come after .data, so .data leaves their files out). NOCROSSREFS: a call from one
       set into another of its slot fails the link. Every input section here is 4-aligned (every bus loop's also
       a multiple of 4 long): each function keeps its address mod 4, so every pc-relative offset (tests/engine_identity.py) */
    OVERLAY : NOCROSSREFS {
        /* the menu slot. The menu's loops (boot ROM, bus scans, RAM probe, K's self-test, reader, sled): loaded
           by atari_cart_main after setup's measure_bus_timing, never written again in an Atari's run (a video's
           and a game session's end come back to it). USB (TinyUSB's interrupt and endpoints, by file and
           .time_critical.tinyusb; the flash test): a boot that never runs the Atari's states, loaded before
           tud_init (main.c). An SDK that renames TinyUSB's files puts its code back in .data:
           bigger, not broken (the map says) */
        .ov_menu { __slot_ov_menu = .; *(.time_critical.emulate_boot_rom*) *(.time_critical.bus_scan_loop*) *(.time_critical.scan_xl_cycles)
            *(.ram_deferred.ram_probe_loop) *(.ram_deferred.bank3_selftest_loop) *(.ram_deferred.emulate_reader*) *(.ram_deferred.reader_core1)
            *(.ram_deferred.emulate_reset_sled*) }
        .ov_setup { __slot_ov_setup = .; *(.time_critical.measure_bus_timing) }
        .ov_usb { __slot_ov_usb = .; *dcd_rp2040.c.obj(.time_critical*) *rp2040_usb.c.obj(.time_critical*) *(.time_critical.tinyusb)
            *(.time_critical.hash_blocks) *(.ram_deferred.ft_*) }
    } > RAM AT > FLASH
    OVERLAY : NOCROSSREFS {
        /* the run slot: one run state's loops, loaded by the command that picks it, core 1 in reset (OPEN_ITEM:
           a cartridge, an XEX, a tape, a video, a console's game; RESUME, MOUNT_ATR_400, NO_CART). ACTIVATE copies
           nothing: a 400/800's OS wants bank 3's RAM 0.18 ms after the menu's jump. The video's holds vid_in_irq:
           replaced only with SIO_IRQ_PROC0's handler removed (game_run's end) */
        .ov_cart { __slot_ov_cart = .; *(.ram_deferred.bc8_enter) *(.ram_deferred.bc_read) }
        .ov_feed { __slot_ov_feed = .; *(.ram_deferred.bc_xex_enter) *(.ram_deferred.feed_XEX_loader*) *(.ram_deferred.emulate_bank3) }
        .ov_disks { __slot_ov_disks = .; *(.ram_deferred.atr400_core1) *(.ram_deferred.emulate_atr400*) }
        .ov_video { __slot_ov_video = .; *(.ram_deferred.video_core1) *(.ram_deferred.emulate_video*) *(.time_critical.vid_in_irq) }
    } > RAM AT > FLASH

    .data : {
        __data_start__ = .;
        *(vtable)

        *(.time_critical*)
        *(.ram_deferred*)	/* A8PicoCart: what no set above took (bigcart.c's bc_ssi, bc_leave, bc8_preflight): resident */

        /* remaining .text and .rodata; i.e. stuff we exclude above because we want it in RAM */
        *(EXCLUDE_FILE(*gb_core.c.obj *gb_apu.c.obj *vcs_core.cpp.obj *sms_core.c.obj *sms_z80.c.obj *mos/mos.c.obj *vgm/vgm.c.obj *vgm/fm.c.obj *ay/ay.c.obj *ay/z80run.c.obj *gbs/gbs.c.obj *spc/spc.c.obj *mp3/mp3.c.obj *a5200/a52.c.obj *a7800/a78.c.obj *a7800/a78_pic.c.obj *nes/nes.c.obj *nes/apu.c.obj) .text*)
        . = ALIGN(4);
        *(EXCLUDE_FILE(*gb_core.c.obj *gb_apu.c.obj *vcs_core.cpp.obj *sms_core.c.obj *sms_z80.c.obj *mos/mos.c.obj *vgm/vgm.c.obj *vgm/fm.c.obj *ay/ay.c.obj *ay/z80run.c.obj *gbs/gbs.c.obj *spc/spc.c.obj *mp3/mp3.c.obj *a5200/a52.c.obj *a7800/a78.c.obj *a7800/a78_pic.c.obj *nes/nes.c.obj *nes/apu.c.obj) .rodata*)
        . = ALIGN(4);

        *(.data*)

        . = ALIGN(4);
        *(.after_data.*)
        . = ALIGN(4);
        /* preinit data */
        PROVIDE_HIDDEN (__mutex_array_start = .);
        KEEP(*(SORT(.mutex_array.*)))
        KEEP(*(.mutex_array))
        PROVIDE_HIDDEN (__mutex_array_end = .);

        . = ALIGN(4);
        /* preinit data */
        PROVIDE_HIDDEN (__preinit_array_start = .);
        KEEP(*(SORT(.preinit_array.*)))
        KEEP(*(.preinit_array))
        PROVIDE_HIDDEN (__preinit_array_end = .);

        . = ALIGN(4);
        /* init data */
        PROVIDE_HIDDEN (__init_array_start = .);
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array))
        PROVIDE_HIDDEN (__init_array_end = .);

        . = ALIGN(4);
        /* finit data */
        PROVIDE_HIDDEN (__fini_array_start = .);
        *(SORT(.fini_array.*))
        *(.fini_array)
        PROVIDE_HIDDEN (__fini_array_end = .);

        *(.jcr)
        . = ALIGN(4);
        /* All data end */
        __data_end__ = .;
    } > RAM AT> FLASH
    /* __etext is (for backwards compatibility) the name of the .data init source pointer (...) */
    __etext = LOADADDR(.data);

    .uninitialized_data (NOLOAD): {
        . = ALIGN(4);
        *(.uninitialized_data.cart_ram)	/* A8PicoCart: the arena first, its end for .usb_bss's check */
        __arena_end = .;
        *(.uninitialized_data*)
    } > RAM

    /* A8PicoCart: TinyUSB's .bss (usb_descriptors.c's and msc_disk.c's too) in the arena's USB row (arena.h), by
       file as .ov_usb: a USB boot runs no Atari state, an Atari boot no USB. Not crt0's .bss: main.c zeroes it
       before tud_init. At 80K: above every arena place a pinned function names (bank 3's RAM, 68,928), so
       tests/engine_identity.py names those words <cart_ram+n> as before. No region: RAM's next place stays after .uninitialized_data, for .bss (ld
       checks no VMA overlap in a script with overlays) */
    .usb_bss (cart_ram + 81920) (NOLOAD) : {
        __usb_bss_start = .;
        *dcd_rp2040.c.obj(.bss*) *rp2040_usb.c.obj(.bss*) *usbd.c.obj(.bss*) *usbd_control.c.obj(.bss*)
        *cdc_device.c.obj(.bss*) *msc_device.c.obj(.bss*) *usb_descriptors.c.obj(.bss*) *msc_disk.c.obj(.bss*)
        __usb_bss_end = .;
    }
    ASSERT(__usb_bss_end <= __arena_end, "TinyUSB's .bss runs past the arena (.usb_bss)")

    /* A8PicoCart: the menu's work area (atari_cart.c's errorBuf, fno, atr_buf, namePath: section .arena_work) at the
       arena's end (arena.h's AR_WORK; 3664 its AR_WORK_SIZE, asserted to end the arena), not crt0's to zero. Above
       every arena place a pinned function names, as .usb_bss; real symbols: a bus loop's word for atr_buf keeps its
       name */
    .arena_work (__arena_end - 3664) (NOLOAD) : { *(.arena_work) __arena_work_end = .; }
    ASSERT(__arena_work_end == __arena_end, "the menu's work area must end at the arena's end (arena.h's AR_WORK_SIZE)")

    /* A8PicoCart: a music session's (music.h): the file's sector list at AR_CV_SEC, mu at AR_NES_HEAP (arena.h; asserted here against the two
       numbers), behind it the loaded core's static variables, by file, every core's at the one address (music.c clears them before its
       open), then to the arena's end the core's memory. In .bss they would push the 2600's overlay past RAM's end */
    .mu_list (cart_ram + 24576) (NOLOAD) : { *(.mu_list) }
    .mu_state (cart_ram + 44352) (NOLOAD) : { *(.mu_state) . = ALIGN(8); __mu_end = .; }
    .mu_trk __mu_end (NOLOAD) : { __mu_trk_start = .; *trk/*.obj(.bss* COMMON) . = ALIGN(8); __mu_trk_end = .; }
    .mu_mos __mu_end (NOLOAD) : { __mu_mos_start = .; *mos/*.obj(.bss* COMMON) . = ALIGN(8); __mu_mos_end = .; }
    .mu_vgm __mu_end (NOLOAD) : { __mu_vgm_start = .; *vgm/*.obj(.bss* COMMON) . = ALIGN(8); __mu_vgm_end = .; }
    ASSERT(__mu_vgm_end <= __arena_end, "VGM: the unpacker's window and the core's variables")
    .mu_ay __mu_end (NOLOAD) : { __mu_ay_start = .; *ay/*.obj(.bss* COMMON) . = ALIGN(8); __mu_ay_end = .; }
    ASSERT(__mu_ay_end + 65536 <= __arena_end, "AY and KSS: a machine's 64K behind the core's variables")
    .mu_spc __mu_end (NOLOAD) : { __mu_spc_start = .; *spc/*.obj(.bss* COMMON) . = ALIGN(8); __mu_spc_end = .; }
    ASSERT(__mu_spc_end + 65540 <= __arena_end, "SPC: the machine's 64K behind the core's variables")
    .mu_mp3 __mu_end (NOLOAD) : { __mu_mp3_start = .; *mp3/*.obj(.bss* COMMON) . = ALIGN(8); __mu_mp3_end = .; }
    ASSERT(__mu_mp3_end <= __arena_end, "MP3: the core's variables")
    ASSERT(__mu_mos_end + 65536 <= __arena_end, "SID, SAP and NSF: a machine's 64K behind the core's variables")
    .mu_gbs __mu_end (NOLOAD) : { __mu_gbs_start = .; *gbs/*.obj(.bss* COMMON) . = ALIGN(8); __mu_gbs_end = .; }
    ASSERT(__mu_gbs_end + 65536 <= __arena_end, "GBS: 64K (gbs.h's GBS_RAM) behind the core's variables")
    ASSERT(__mu_trk_end + 60000 <= __arena_end, "a music core's memory")

    /* A8PicoCart: a 5200 session's (a5200/): both fields, the machine's memory and state, from the arena's start on, below the menu's work area
       (the open's errorBuf, FatFs's fno). a52_open clears them */
    .f52_ram cart_ram (NOLOAD) : { __a52_start = .; *a5200/fields52.c.obj(.bss* COMMON) . = ALIGN(4); __f52_end = .; }
    .a52_ram __f52_end (NOLOAD) : { *a5200/*.obj(.bss* COMMON) . = ALIGN(4); __a52_end = .; }
    ASSERT(__a52_end <= __arena_end - 3664, "a 5200 session runs into the menu's work area")
    /* a 7800 session's (a7800/): the same fields, its own variables behind them; a78_open keeps the file's sector list (2,050 bytes) behind those while it clears them */
    .a78_ram __f52_end (NOLOAD) : { *a7800/*.obj(.bss* COMMON) . = ALIGN(4); __a78_end = .; }
    ASSERT(__a78_end + 2052 <= __arena_end - 3664, "a 7800 session runs into the menu's work area")
    ASSERT(__a78_end <= cart_ram + 85396, "a 7800 session runs into the memory card (arena.h's AR_CARD)")

    /* a NES session's (nes/): the core's variables, the machine's memory among them, at arena.h's AR_NES_HEAP, below the bottoms (AR_NES_BOT). nes_start clears them */
    .nes_state (cart_ram + 44352) (NOLOAD) : { *nes/nes.c.obj(.bss* COMMON) *nes/apu.c.obj(.bss* COMMON) . = ALIGN(4); __nes_end = .; }
    ASSERT(__nes_end <= cart_ram + 44352 + 27440, "a NES session's state runs into its pictures (arena.h's AR_NES_BOT)")

    /* Start and end symbols must be word-aligned */
    .scratch_x : {
        __scratch_x_start__ = .;
        *(.scratch_x.*)
        . = ALIGN(4);
        __scratch_x_end__ = .;
    } > SCRATCH_X AT > FLASH
    __scratch_x_source__ = LOADADDR(.scratch_x);

    .scratch_y : {
        __scratch_y_start__ = .;
        *(.scratch_y.*)
        . = ALIGN(4);
        __scratch_y_end__ = .;
    } > SCRATCH_Y AT > FLASH
    __scratch_y_source__ = LOADADDR(.scratch_y);

    .bss  : {
        . = ALIGN(4);
        __bss_start__ = .;
        *(SORT_BY_ALIGNMENT(SORT_BY_NAME(.bss*)))
        *(COMMON)
        . = ALIGN(4);
        __bss_end__ = .;
    } > RAM

    .heap (NOLOAD):
    {
        __end__ = .;
        end = __end__;
        KEEP(*(.heap*))
        __HeapLimit = .;
    } > RAM

    /* A8PicoCart: the games' two slots, as the two above, in RAM past .bss and the empty heap (PICO_HEAP_SIZE 0: no
       malloc, so nothing grows into it): HIP's set, then one machine's, copied from flash by game_open (ov_load, atari_cart.h),
       not by crt0 (its copy runs at the ring oscillator's clock before the 400/800's cartridge check): only that
       machine's session runs them, never between bc_ssi and a bus loop. Calls into flash (the NES's boards, the SDK's
       divide and memset, the once-a-frame code) go through ld's veneers, which ld puts in the set that calls */
    OVERLAY : {
        /* the line, sound and clock of HIP's picture (nes_video.h's NES_RAM), the NES's and the Master System's: a slot of its own in front of the
           machines', since sets of one slot may not call each other */
        .ov_hip { __slot_ov_hip = .; *(.nes_ram.nes_line*) *(.nes_ram.nes_pack*) *(.nes_ram.nes_sound) *(.nes_ram.nes_level) . = ALIGN(4); }
        .ov_c52 { __slot_ov_c52 = .; *(.a52_run) . = ALIGN(4); }	/* core 1's loop for the 5200's and the 7800's fields: with either one's set, which has no HIP */
    } > RAM AT > FLASH
    OVERLAY : NOCROSSREFS {
        /* the NES's core whole, and what of its boards runs in a line (nes_video.h's NES_RAM: input sections .nes_ram.<f>, a name
           neither .text*'s nor .data's *(.time_critical*) takes) */
        .ov_nes { __slot_ov_nes = .; *nes/nes.c.obj(.text* .rodata*) *nes/apu.c.obj(.text* .rodata*) *(.nes_ram.*) . = ALIGN(4); }
        /* the Game Boy's, the 2600's and the Master System's cores whole, code and constants, by file as .ov_usb (so left out of .text,
           .rodata and .data above). Their variables are everyone's (.data, .bss: crt0 sets them once, not each
           session); no C++ constructor: crt0 would run it before the set is in */
        .ov_gb { __slot_ov_gb = .; *gb_core.c.obj(.text* .rodata*) *gb_apu.c.obj(.text* .rodata*) . = ALIGN(4); }
        .ov_vcs { __slot_ov_vcs = .; *vcs_core.cpp.obj(.text* .rodata*) . = ALIGN(4); }
        .ov_sms { __slot_ov_sms = .; *sms_core.c.obj(.text* .rodata*) *sms_z80.c.obj(.text* .rodata*) . = ALIGN(4); }
        .ov_trk { __slot_ov_trk = .; *(.trk_ram*) . = ALIGN(4); }	/* (music: what runs every field, by trk.h's name for it; the rest of trk/ stays in flash) */
        .ov_mos { __slot_ov_mos = .; *mos/mos.c.obj(.text* .rodata*) . = ALIGN(4); }
        .ov_vgm { __slot_ov_vgm = .; *vgm/vgm.c.obj(.text* .rodata*) *vgm/fm.c.obj(.text* .rodata*) . = ALIGN(4); }
        .ov_ay { __slot_ov_ay = .; *ay/ay.c.obj(.text* .rodata*) *ay/z80run.c.obj(.text* .rodata*) . = ALIGN(4); }	/* (the mix table of both, vgm/ay_mix.c, stays in flash) */
        .ov_spc { __slot_ov_spc = .; *spc/spc.c.obj(.text* .rodata*) . = ALIGN(4); }
        .ov_mp3 { __slot_ov_mp3 = .; *mp3/mp3.c.obj(.text* .rodata*) . = ALIGN(4); }
        .ov_gbs { __slot_ov_gbs = .; *gbs/gbs.c.obj(.text* .rodata*) . = ALIGN(4); }
        .ov_a52 { __slot_ov_a52 = .; *a5200/a52.c.obj(.text* .rodata*) . = ALIGN(4); }	/* (its tables, a52_tab.c, stay in flash) */
        .ov_a78 { __slot_ov_a78 = .; *a7800/a78.c.obj(.text* .rodata*) *a7800/a78_pic.c.obj(.text* .rodata*) . = ALIGN(4); }
    } > RAM AT > FLASH
    /* (. after an overlay is its largest set's end, whichever that is) */
    ASSERT(. <= ORIGIN(RAM) + LENGTH(RAM), "a game's RAM code (.ov_hip, then .ov_nes, .ov_gb, .ov_vcs, .ov_sms, .ov_trk, .ov_mos, .ov_gbs, .ov_vgm, .ov_ay, .ov_spc, .ov_mp3, .ov_a52 or .ov_a78) runs past RAM into SCRATCH_X: core 1's and core 0's stacks")

    /* .stack*_dummy section doesn't contains any symbols. It is only
     * used for linker to calculate size of stack sections, and assign
     * values to stack symbols later
     *
     * stack1 section may be empty/missing if platform_launch_core1 is not used */

    /* by default we put core 0 stack at the end of scratch Y, so that if core 1
     * stack is not used then all of SCRATCH_X is free.
     */
    .stack1_dummy (NOLOAD):
    {
        *(.stack1*)
    } > SCRATCH_X
    .stack_dummy (NOLOAD):
    {
        KEEP(*(.stack*))
    } > SCRATCH_Y

    .flash_end : {
        PROVIDE(__flash_binary_end = .);
    } > FLASH

    /* A8PicoCart: the drive's journal is at 0x0E0000-0x0F0FFF (flash_fs.c),
       Remember's two flash sectors at 0x0FE000 and 0x0FF000 (remember.h),
       just below the file system at 1MB: the firmware must end before them */
    ASSERT(__flash_binary_end <= 0x100E0000, "the firmware runs into the drive's journal (flash_fs.c)")

    /* stack limit is poorly named, but historically is maximum heap ptr */
    __StackLimit = ORIGIN(RAM) + LENGTH(RAM);
    __StackTop = ORIGIN(SCRATCH_Y) + LENGTH(SCRATCH_Y);
    /* A8PicoCart: core 1's stack is the bottom of SCRATCH_X (.stack1_dummy,
       PICO_CORE1_STACK_SIZE in CMakeLists.txt), not its top: core 0's
       stack grows down from SCRATCH_Y's top through the rest of SCRATCH_X,
       ~7.9K, without reaching core 1's frames. With core 1's stack at the
       top, core 0 had 4K, and a flash write that copies a sector
       (flash_fs.c's 4K buffer, ~6.4K deep in ATR mode) overwrote the bus
       loop's pointers on core 1's stack: the Atari crashed after a print
       file's sync (docs/400-800-PORT.md, "Lessons"; tests/stack_room.sh) */
    __StackOneBottom = ADDR(.stack1_dummy);
    __StackOneTop = __StackOneBottom + SIZEOF(.stack1_dummy);
    ASSERT(__StackOneBottom == ORIGIN(SCRATCH_X), "core 1's stack must be at the bottom of SCRATCH_X")
    __StackBottom = __StackTop - SIZEOF(.stack_dummy);
    PROVIDE(__stack = __StackTop);

    /* Check if data + heap + stack exceeds RAM limit */
    ASSERT(__StackLimit >= __HeapLimit, "region RAM overflowed")

    ASSERT( __binary_info_header_end - __logical_binary_start <= 256, "Binary info must be in first 256 bytes of the binary")
    /* todo assert on extra code */
}

