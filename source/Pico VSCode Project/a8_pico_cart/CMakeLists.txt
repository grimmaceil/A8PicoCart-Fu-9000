cmake_minimum_required(VERSION 3.13)

# initialize the SDK based on PICO_SDK_PATH
# note: this must happen before project()
include(pico_sdk_import.cmake)

project(a8_pico_cart C CXX ASM)

set(PICO_BOARD_HEADER_DIRS ${CMAKE_SOURCE_DIR}) 
set(PICO_BOARD myboard)

# initialize the Raspberry Pi Pico SDK
pico_sdk_init()

# the NES core (nes/infones) is C++17; set before the target is made: it only initialises targets made after it
set(CMAKE_CXX_STANDARD 17)

add_executable(a8_pico_cart)

# 16megs of flash on purple pico clones. Core 1 runs only a bus loop (~150
# bytes of stack with a HardFault): its 256 at SCRATCH_X's bottom leave core
# 0 the rest (memmap_custom.ld, tests/stack_room.sh). No heap: nothing calls
# malloc (nm: no __malloc_av_ in the ELF; the map names it only among the
# discarded sections), and the SDK's _sbrk would grow one from .bss's end to
# 0x20040000, over anything later placed after .heap (Task C1's RAM code)
target_compile_definitions(a8_pico_cart PRIVATE
    PICO_FLASH_SIZE_BYTES=16777216
    PICO_CORE1_STACK_SIZE=0x100
    PICO_HEAP_SIZE=0
    PICO_PRINTF_SUPPORT_FLOAT=0			# no format string has %f, %e or %g: the SDK's printf without _ftoa and _etoa
    PICO_PRINTF_SUPPORT_EXPONENTIAL=0
)

# -DA8_VERSION=v0.2: the firmware's version, in the menu's banner (banner.c).
# build.sh passes what source/Atari Boot ROM/version.inc has: the one place it is set
if (NOT A8_VERSION)
    set(A8_VERSION "v?")
endif()
target_compile_definitions(a8_pico_cart PRIVATE A8_VERSION="${A8_VERSION}")
# boot2_a8picocart.S = SDK boot2_w25q080 + ring oscillator /2 for a faster power-on
pico_define_boot_stage2(a8_boot2 ${CMAKE_CURRENT_SOURCE_DIR}/boot2_a8picocart.S)
pico_set_boot_stage2(a8_pico_cart a8_boot2)

# memmap_custom.ld = SDK default + RAM code by state (four slots, a set loaded when its state starts: atari_cart.h's ov_load)
pico_set_linker_script(a8_pico_cart ${CMAKE_CURRENT_SOURCE_DIR}/memmap_custom.ld)

# the music player's trackers (trk/UPSTREAM.md): for size, but for what trk.h puts into the overlay
set(TRK trk.c trk_mix.c trk_loop.S hvl.c player.c read_event.c effects.c virtual.c lfo.c period.c flow.c filter.c med_extras.c extras.c
    rng.c scan.c load_helpers.c loaders/common.c loaders/mod_load.c loaders/st_load.c loaders/flt.c loaders/xm_load.c loaders/s3m_load.c
    loaders/it_load.c loaders/mmd_common.c loaders/mmd1_load.c loaders/mmd3_load.c loaders/med4_load.c)
list(TRANSFORM TRK PREPEND ${CMAKE_CURRENT_LIST_DIR}/trk/)
set_source_files_properties(${TRK} PROPERTIES COMPILE_OPTIONS "-Os;-include;${CMAKE_CURRENT_LIST_DIR}/trk/trk.h;-fsingle-precision-constant;-w")
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/trk/trk_loop.S PROPERTIES COMPILE_OPTIONS "")

target_sources(a8_pico_cart PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/main.c
    ${CMAKE_CURRENT_LIST_DIR}/atari_cart.c
    ${CMAKE_CURRENT_LIST_DIR}/session.c
    ${CMAKE_CURRENT_LIST_DIR}/save.c
    ${CMAKE_CURRENT_LIST_DIR}/savekey.c
    ${CMAKE_CURRENT_LIST_DIR}/osd.c
    ${CMAKE_CURRENT_LIST_DIR}/runlog.c
    ${CMAKE_CURRENT_LIST_DIR}/atr_sio.c
    ${CMAKE_CURRENT_LIST_DIR}/atr_dev.c
    ${CMAKE_CURRENT_LIST_DIR}/prn_files.c
    ${CMAKE_CURRENT_LIST_DIR}/atr_tpl.c
    ${CMAKE_CURRENT_LIST_DIR}/atx.c
    ${CMAKE_CURRENT_LIST_DIR}/cas.c
    ${CMAKE_CURRENT_LIST_DIR}/basic_rom.c
    ${CMAKE_CURRENT_LIST_DIR}/menu_names.c
    ${CMAKE_CURRENT_LIST_DIR}/remember.c
    ${CMAKE_CURRENT_LIST_DIR}/reset_sled.c
    ${CMAKE_CURRENT_LIST_DIR}/video.c
    ${CMAKE_CURRENT_LIST_DIR}/reader.c
    ${CMAKE_CURRENT_LIST_DIR}/inflate.c
    ${CMAKE_CURRENT_LIST_DIR}/msc_disk.c
    ${CMAKE_CURRENT_LIST_DIR}/usb_descriptors.c
    ${CMAKE_CURRENT_LIST_DIR}/fatfs_disk.c
    ${CMAKE_CURRENT_LIST_DIR}/flash_fs.c
    ${CMAKE_CURRENT_LIST_DIR}/banner.c
    ${CMAKE_CURRENT_LIST_DIR}/flash_test.c
    ${CMAKE_CURRENT_LIST_DIR}/bigcart.c
    ${CMAKE_CURRENT_LIST_DIR}/bc800.S
    ${CMAKE_CURRENT_LIST_DIR}/fatfs/ff.c
    ${CMAKE_CURRENT_LIST_DIR}/fatfs/ffunicode.c
    ${CMAKE_CURRENT_LIST_DIR}/fatfs/diskio.c
    ${CMAKE_CURRENT_LIST_DIR}/nes_video.c
    ${CMAKE_CURRENT_LIST_DIR}/cvideo.c
    ${CMAKE_CURRENT_LIST_DIR}/music.c
    ${CMAKE_CURRENT_LIST_DIR}/vis.c
    ${CMAKE_CURRENT_LIST_DIR}/list.c
    ${TRK}
    ${CMAKE_CURRENT_LIST_DIR}/mos/mos.c
    ${CMAKE_CURRENT_LIST_DIR}/mos/mos_open.c
    ${CMAKE_CURRENT_LIST_DIR}/mos/mos_mod.c
    ${CMAKE_CURRENT_LIST_DIR}/mos/mos_wave.c
    ${CMAKE_CURRENT_LIST_DIR}/vgm/vgm.c
    ${CMAKE_CURRENT_LIST_DIR}/vgm/fm.c
    ${CMAKE_CURRENT_LIST_DIR}/vgm/vgm_open.c
    ${CMAKE_CURRENT_LIST_DIR}/vgm/ay_mix.c
    ${CMAKE_CURRENT_LIST_DIR}/ay/ay.c
    ${CMAKE_CURRENT_LIST_DIR}/ay/z80run.c
    ${CMAKE_CURRENT_LIST_DIR}/ay/ay_open.c
    ${CMAKE_CURRENT_LIST_DIR}/ay/ym.c
    ${CMAKE_CURRENT_LIST_DIR}/ay/pt3.c
    ${CMAKE_CURRENT_LIST_DIR}/spc/spc.c
    ${CMAKE_CURRENT_LIST_DIR}/spc/spc_open.c
    ${CMAKE_CURRENT_LIST_DIR}/mp3/mp3.c
    ${CMAKE_CURRENT_LIST_DIR}/mp3/mp3_open.c
    ${CMAKE_CURRENT_LIST_DIR}/gbs/gbs.c
    ${CMAKE_CURRENT_LIST_DIR}/gbs/gbs_open.c
    ${CMAKE_CURRENT_LIST_DIR}/vpad.c
    ${CMAKE_CURRENT_LIST_DIR}/a5200/a52.c
    ${CMAKE_CURRENT_LIST_DIR}/a5200/a52_tab.c
    ${CMAKE_CURRENT_LIST_DIR}/a5200/a52_open.c
    ${CMAKE_CURRENT_LIST_DIR}/a5200/fields52.c
    ${CMAKE_CURRENT_LIST_DIR}/a7800/a78.c
    ${CMAKE_CURRENT_LIST_DIR}/a7800/a78_pic.c
    ${CMAKE_CURRENT_LIST_DIR}/a7800/a78_open.c
    ${CMAKE_CURRENT_LIST_DIR}/nes/infones/InfoNES.cpp
    ${CMAKE_CURRENT_LIST_DIR}/nes/infones/K6502.cpp
    ${CMAKE_CURRENT_LIST_DIR}/nes/infones/InfoNES_pAPU.cpp
    ${CMAKE_CURRENT_LIST_DIR}/nes/nes_mapper0.cpp
    ${CMAKE_CURRENT_LIST_DIR}/nes/nes_port.cpp
    ${CMAKE_CURRENT_LIST_DIR}/gb/gb_core.c
    ${CMAKE_CURRENT_LIST_DIR}/gb/gb_apu.c
    ${CMAKE_CURRENT_LIST_DIR}/vcs/vcs_core.cpp
    ${CMAKE_CURRENT_LIST_DIR}/sms/sms_core.c
    ${CMAKE_CURRENT_LIST_DIR}/sms/sms_z80.c
) 

# the music player's pictures: 7K smaller than -O3's and no slower (measured)
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/vis.c PROPERTIES COMPILE_OPTIONS "-O2")
# SID, SAP, NSF and the Atari trackers (mos/UPSTREAM.md): the core in RAM (.ov_mos) as its times were measured (tests/music/run_mos.sh), the loaders small
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/mos/mos.c PROPERTIES COMPILE_OPTIONS "-O2")
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/mos/mos_open.c ${CMAKE_CURRENT_LIST_DIR}/mos/mos_mod.c PROPERTIES COMPILE_OPTIONS "-Os")
# GBS (gbs/UPSTREAM.md): gb/'s processor and sound a second time, in RAM (.ov_gbs) as its times were measured (tests/music/run_gbs.sh)
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/gbs/gbs.c PROPERTIES COMPILE_OPTIONS "-O2")
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/gbs/gbs_open.c PROPERTIES COMPILE_OPTIONS "-Os")

# SPC (spc/UPSTREAM.md): the core in RAM (.ov_spc), measured so (tests/music/run_spc.sh arm)
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/spc/spc.c PROPERTIES COMPILE_OPTIONS "-O2")
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/spc/spc_open.c PROPERTIES COMPILE_OPTIONS "-Os")

# Atari 5200 (a5200/): the core in RAM (.ov_a52), for size: -O2 is 7K over the slot, and -Os's 12 ms at most fit a field (.superpowers/a5200-build/arm.sh)
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/a5200/a52.c ${CMAKE_CURRENT_LIST_DIR}/a5200/a52_open.c ${CMAKE_CURRENT_LIST_DIR}/a5200/fields52.c PROPERTIES COMPILE_OPTIONS "-Os")
# Atari 7800 (a7800/): in RAM too (.ov_a78): the machine for size but for its drawing loop (a78.c), the picture for speed
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/a7800/a78.c ${CMAKE_CURRENT_LIST_DIR}/a7800/a78_open.c PROPERTIES COMPILE_OPTIONS "-Os")
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/a7800/a78_pic.c PROPERTIES COMPILE_OPTIONS "-O2")

# MP3 (mp3/UPSTREAM.md): the decoder in RAM (.ov_mp3), measured so (tests/music/run_mp3.sh arm)
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/mp3/mp3.c PROPERTIES COMPILE_OPTIONS "-O2")
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/mp3/mp3_open.c PROPERTIES COMPILE_OPTIONS "-Os")

# VGM, YM, VTX, PT3, AY, KSS (ay/UPSTREAM.md): the two cores in RAM (.ov_vgm, .ov_ay), measured so (tests/music/run_ay.sh arm); the loaders and Pro Tracker small
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/vgm/vgm.c ${CMAKE_CURRENT_LIST_DIR}/vgm/fm.c ${CMAKE_CURRENT_LIST_DIR}/ay/ay.c ${CMAKE_CURRENT_LIST_DIR}/ay/z80run.c PROPERTIES COMPILE_OPTIONS "-O2")
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/vgm/vgm_open.c ${CMAKE_CURRENT_LIST_DIR}/ay/ay_open.c ${CMAKE_CURRENT_LIST_DIR}/ay/ym.c ${CMAKE_CURRENT_LIST_DIR}/ay/pt3.c PROPERTIES COMPILE_OPTIONS "-Os")

# the emulator's units as upstream builds them: NDEBUG and its four warnings off (its CMakeLists.txt)
set_source_files_properties(
    ${CMAKE_CURRENT_LIST_DIR}/nes/infones/InfoNES.cpp
    ${CMAKE_CURRENT_LIST_DIR}/nes/infones/K6502.cpp
    ${CMAKE_CURRENT_LIST_DIR}/nes/infones/InfoNES_pAPU.cpp
    ${CMAKE_CURRENT_LIST_DIR}/nes/nes_mapper0.cpp
    ${CMAKE_CURRENT_LIST_DIR}/nes/nes_port.cpp
    PROPERTIES COMPILE_DEFINITIONS NDEBUG
    COMPILE_OPTIONS "-Wno-unused-parameter;-Wno-unused-function;-Wno-cast-function-type;-Wno-maybe-uninitialized"
)
# the 6502's registers and clock (PC, A, X, Y, SP, F, g_wPassedClocks ...) as one .bss block reached from one base
# (a section anchor) in place of a literal each: K6502.cpp alone (the cycle notes, option 2). Its .bss leaves
# SORT_BY_NAME's per-variable order for one input section: every RAM address after it may move (engine_identity)
set_property(SOURCE ${CMAKE_CURRENT_LIST_DIR}/nes/infones/K6502.cpp APPEND PROPERTY COMPILE_OPTIONS "-fno-data-sections;-fsection-anchors")

# the Game Boy's, the 2600's and the Master System's cores lie wholly in RAM (.ov_gb, .ov_vcs, .ov_sms): -O2, as their speed gates build them
# (tests/cores/run.sh, tests/sms/run_sms.sh), not the release build's -O3, which the gates don't measure
set_source_files_properties(
    ${CMAKE_CURRENT_LIST_DIR}/gb/gb_core.c
    ${CMAKE_CURRENT_LIST_DIR}/gb/gb_apu.c
    ${CMAKE_CURRENT_LIST_DIR}/vcs/vcs_core.cpp
    ${CMAKE_CURRENT_LIST_DIR}/sms/sms_core.c
    ${CMAKE_CURRENT_LIST_DIR}/sms/sms_z80.c
    PROPERTIES COMPILE_OPTIONS "-O2"
)

target_include_directories(a8_pico_cart PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/fatfs
    ${CMAKE_CURRENT_LIST_DIR}/nes
    ${CMAKE_CURRENT_LIST_DIR}/nes/infones
    ${CMAKE_CURRENT_LIST_DIR}/nes/shim
)

# In addition to pico_stdlib required for common PicoSDK functionality, add dependency on tinyusb_device
# for TinyUSB device support
target_link_libraries(a8_pico_cart PUBLIC pico_stdlib pico_multicore pico_bootrom hardware_flash hardware_pwm tinyusb_device)

# create map/bin/hex/uf2 file in addition to ELF.
pico_add_extra_outputs(a8_pico_cart)