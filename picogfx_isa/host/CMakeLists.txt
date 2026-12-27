cmake_minimum_required(VERSION 3.16)

# Open this folder separately in VS Code for the RP2040 PicoGUS.
# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.0)
set(toolchainVersion 14_2_Rel1)
set(picotoolVersion 2.3.0)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS "${picoVscode}" AND NOT PGFX_BATCH_BUILD)
    include("${picoVscode}")
endif()
# ====================================================================================

set(PICO_BOARD pico CACHE STRING "Board type")
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include("${CMAKE_CURRENT_LIST_DIR}/../cmake/require_vscode_tools.cmake")
include(pico_sdk_import.cmake)
project(picogfx_link_bench C CXX ASM)
pico_sdk_init()

if(NOT PICO_BOARD STREQUAL "pico")
    message(FATAL_ERROR "PicoGFX PicoGUS front end requires the RP2040 pico board configuration.")
endif()

set(GFX_PORT "0x2A0" CACHE STRING "10-bit ISA I/O base address")
foreach(t picogfx_link_bench picogfx_isa)
  add_executable(${t} main.c)
  target_include_directories(${t} PRIVATE ../common)
  target_compile_definitions(${t} PRIVATE GFX_PORT=${GFX_PORT})
  target_link_libraries(${t} pico_stdlib pico_multicore hardware_pio hardware_clocks hardware_sync)
  pico_generate_pio_header(${t} ${CMAKE_CURRENT_LIST_DIR}/isa_io.pio)
  pico_enable_stdio_uart(${t} 0)
  pico_add_extra_outputs(${t})
endforeach()
target_compile_definitions(picogfx_link_bench PRIVATE GFX_LINK_ONLY=1)
pico_enable_stdio_usb(picogfx_link_bench 1)
# Do not use USB interrupts during time-critical ISA polling.
pico_enable_stdio_usb(picogfx_isa 0)

# Independent GPIO/DMM diagnostic for a disconnected PicoGUS.
add_executable(picogfx_host_gpio_probe ../common/gpio_probe.c)
target_link_libraries(picogfx_host_gpio_probe pico_stdlib)
pico_enable_stdio_uart(picogfx_host_gpio_probe 0)
pico_enable_stdio_usb(picogfx_host_gpio_probe 1)
pico_add_extra_outputs(picogfx_host_gpio_probe)
