cmake_minimum_required(VERSION 3.13)

# FreeWili 2 board header (PICO_RP2350A=0 -> RP2350B / 48 GPIO, 16MB flash).
# build.ps1 must NOT pass -DPICO_BOARD (would override this with pico2).
set(PICO_BOARD freewili2 CACHE STRING "Board type")
list(APPEND PICO_BOARD_HEADER_DIRS "${CMAKE_CURRENT_LIST_DIR}/src/boards")

include(pico_sdk_import.cmake)

project(guitarman C CXX ASM)
pico_sdk_init()

# --- LVGL (point it at our lv_conf.h) ---
set(LV_CONF_PATH ${CMAKE_CURRENT_LIST_DIR}/src/lvgl_port/lv_conf.h CACHE STRING "" FORCE)
add_subdirectory(third_party/lvgl)

# Generated ROM song sources (tools/gen_rom_songs.ps1).
file(GLOB ROM_SONG_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/src/songs_rom/*.c)

add_executable(guitarman
    src/main.c
    src/platform/board.c
    src/platform/backlight_pwm.c
    src/platform/ioexp_pcal6524.c
    src/display/st7796.c
    src/display/font5x7.c
    src/touch/ft6336.c
    src/lvgl_port/lvgl_port.c
    src/songfmt/song_parse.c
    src/ui/transport.c
    src/ui/gm_mono_20.c
    src/ui/lyric_layout.c
    src/ui/ui_perform.c
    src/ui/ui_menu.c
    src/ui/ui_nav.c
    src/catalog/playlist.c
    src/catalog/setlist.c
    src/catalog/song_catalog.c
    src/storage/song_store.c
    src/storage/diskio.c
    src/storage/fatfs/ff.c
    src/storage/fatfs/ffunicode.c
    src/storage/fatfs/ffsystem.c
    src/usb/usb_core.c
    src/usb/usb_hcd.c
    src/usb/usb_hub.c
    src/usb/usb_msc.c
    src/usb/usb_parse.c
    ${ROM_SONG_SRCS}
    third_party/segger_rtt/SEGGER_RTT.c
    third_party/segger_rtt/SEGGER_RTT_printf.c
)

target_include_directories(guitarman PRIVATE src src/lvgl_port src/songfmt src/ui src/touch src/songs_rom src/catalog src/storage src/storage/fatfs src/usb third_party/segger_rtt)
target_compile_definitions(guitarman PRIVATE BUFFER_SIZE_UP=4096 PICO_BUILD=1)

target_link_libraries(guitarman PRIVATE
    pico_stdlib
    hardware_clocks
    hardware_gpio
    hardware_spi
    hardware_dma
    hardware_irq
    hardware_pwm
    hardware_i2c
    hardware_resets
    lvgl
)

pico_enable_stdio_usb(guitarman 0)
pico_enable_stdio_uart(guitarman 0)
# Run from flash (XIP): LVGL .text is too large to copy into the 520KB SRAM. SPI1
# (display) is independent of the QSPI XIP bus, so there is no bus contention.
pico_set_binary_type(guitarman default)
pico_add_extra_outputs(guitarman)
