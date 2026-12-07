cmake_minimum_required(VERSION 3.13)

# initialize the SDK based on PICO_SDK_PATH
# note: this must happen before project()
include(pico_sdk_import.cmake)

project(a8_pico_cart C CXX ASM)

set(PICO_BOARD_HEADER_DIRS ${CMAKE_SOURCE_DIR}) 
set(PICO_BOARD myboard)

# initialize the Raspberry Pi Pico SDK
pico_sdk_init()

add_executable(a8_pico_cart)

# 16megs of flash on purple pico clones. Core 1 runs only a bus loop (~150
# bytes of stack with a HardFault): its 256 at SCRATCH_X's bottom leave core
# 0 the rest (memmap_custom.ld, tests/stack_room.sh)
target_compile_definitions(a8_pico_cart PRIVATE
    PICO_FLASH_SIZE_BYTES=16777216
    PICO_CORE1_STACK_SIZE=0x100
)

# -DA8_VERSION=v0.2: the firmware's version, in /TIMING.TXT's lines (timing_log.c).
# build.sh passes what source/Atari Boot ROM/version.inc has: the one place it is set
if (NOT A8_VERSION)
    set(A8_VERSION "v?")
endif()
target_compile_definitions(a8_pico_cart PRIVATE A8_VERSION="${A8_VERSION}")
# -DBIGCART_BUF16=1: the build "buf16": carts over 128K on a 400/800 with a 16K
# buffer in RAM for the bank in sight (bc800.S, BC8_BUF); without it, "nobuf"
if (BIGCART_BUF16)
    target_compile_definitions(a8_pico_cart PRIVATE BC8_BUF=1)
endif()
# -DA8_LOG=0: no log written to the cart's flash (/TIMING.TXT, timing_log.c),
# for a release; on by default (build.sh: A8_LOG=0 ./build.sh)
option(A8_LOG "the logs written to the cart's flash" ON)
if (A8_LOG)
    target_compile_definitions(a8_pico_cart PRIVATE A8_LOG=1)
else()
    target_compile_definitions(a8_pico_cart PRIVATE A8_LOG=0)
endif()

# boot2_a8picocart.S = SDK boot2_w25q080 + ring oscillator /2 for a faster power-on
pico_define_boot_stage2(a8_boot2 ${CMAKE_CURRENT_SOURCE_DIR}/boot2_a8picocart.S)
pico_set_boot_stage2(a8_pico_cart a8_boot2)

# memmap_custom.ld = SDK default + .ram_deferred (RAM code copied after start-up, see atari_cart.c)
pico_set_linker_script(a8_pico_cart ${CMAKE_CURRENT_SOURCE_DIR}/memmap_custom.ld)

target_sources(a8_pico_cart PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/main.c
    ${CMAKE_CURRENT_LIST_DIR}/atari_cart.c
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
    ${CMAKE_CURRENT_LIST_DIR}/timing_log.c
    ${CMAKE_CURRENT_LIST_DIR}/banner.c
    ${CMAKE_CURRENT_LIST_DIR}/flash_test.c
    ${CMAKE_CURRENT_LIST_DIR}/bigcart.c
    ${CMAKE_CURRENT_LIST_DIR}/bc800.S
    ${CMAKE_CURRENT_LIST_DIR}/fatfs/ff.c
    ${CMAKE_CURRENT_LIST_DIR}/fatfs/ffunicode.c
    ${CMAKE_CURRENT_LIST_DIR}/fatfs/diskio.c
) 

target_include_directories(a8_pico_cart PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/fatfs
)

# In addition to pico_stdlib required for common PicoSDK functionality, add dependency on tinyusb_device
# for TinyUSB device support
target_link_libraries(a8_pico_cart PUBLIC pico_stdlib pico_multicore pico_bootrom hardware_flash hardware_pwm tinyusb_device)

# create map/bin/hex/uf2 file in addition to ELF.
pico_add_extra_outputs(a8_pico_cart)