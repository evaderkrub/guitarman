cmake_minimum_required(VERSION 3.13)

# FreeWili 2 board header (PICO_RP2350A=0 -> RP2350B / 48 GPIO, 16MB flash).
# build.ps1 must NOT pass -DPICO_BOARD (would override this with pico2).
set(PICO_BOARD freewili2 CACHE STRING "Board type")
list(APPEND PICO_BOARD_HEADER_DIRS "${CMAKE_CURRENT_LIST_DIR}/wilibsp/bsp/boards")
set(PICO_PIO_USB_PATH "${CMAKE_CURRENT_LIST_DIR}/wilibsp/bsp/third_party/Pico-PIO-USB")

include(wilibsp/pico_sdk_import.cmake)

project(guitarman C CXX ASM)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
pico_sdk_init()
add_subdirectory(wilibsp/bsp)

# GuitarMan uses the BSP's native USB-MSC stack. Do not link the optional
# PIO-USB host backend as well: TinyUSB exports the same hcd_init symbol for
# both backends. The BSP remains available for every other shared driver.
get_target_property(FW2_BSP_INTERFACE_LIBS freewili2_bsp INTERFACE_LINK_LIBRARIES)
list(REMOVE_ITEM FW2_BSP_INTERFACE_LIBS tinyusb_pico_pio_usb)
set_property(TARGET freewili2_bsp PROPERTY INTERFACE_LINK_LIBRARIES "${FW2_BSP_INTERFACE_LIBS}")
get_target_property(FW2_BSP_SOURCES freewili2_bsp SOURCES)
list(FILTER FW2_BSP_SOURCES EXCLUDE REGEX ".*/hcd_pio_usb\\.c$")
set_property(TARGET freewili2_bsp PROPERTY SOURCES "${FW2_BSP_SOURCES}")

# --- LVGL (point it at our lv_conf.h) ---
set(LV_CONF_PATH ${CMAKE_CURRENT_LIST_DIR}/src/lvgl_port/lv_conf.h CACHE STRING "" FORCE)
add_subdirectory(third_party/lvgl)

# Generated ROM song sources (tools/gen_rom_songs.ps1).
file(GLOB ROM_SONG_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/src/songs_rom/*.c)

add_executable(guitarman
    src/main.c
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
    ${ROM_SONG_SRCS}
)

target_include_directories(guitarman PRIVATE src src/lvgl_port src/songfmt src/ui src/songs_rom src/catalog src/storage)
target_compile_definitions(guitarman PRIVATE BUFFER_SIZE_UP=4096 PICO_BUILD=1)

target_link_libraries(guitarman PRIVATE
    freewili2_bsp
    lvgl
)

pico_enable_stdio_usb(guitarman 0)
pico_enable_stdio_uart(guitarman 0)
# LVGL exceeds the SRAM-only /apps image budget. The fw2_psram_app wrapper
# keeps its bootstrap in SRAM and puts the application image in live PSRAM.
fw2_psram_app(guitarman
    VERSION 001
    DESCRIPTION "Touch-controlled guitar karaoke with scrolling songs"
    REPOSITORY "https://github.com/freewili/guitarman")
