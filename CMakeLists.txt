cmake_minimum_required(VERSION 3.16)

# PicoGFX-ISA: opening the repository root selects the VGA daughterboard.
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
if (EXISTS "${picoVscode}")
    include("${picoVscode}")
endif()
# ====================================================================================

set(PICO_BOARD pimoroni_pico_plus2_rp2350 CACHE STRING "Board type")
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include("${CMAKE_CURRENT_LIST_DIR}/picogfx_isa/cmake/require_vscode_tools.cmake")
include(pico_sdk_import.cmake)
project(picogfx_vga C CXX ASM)
pico_sdk_init()

if(NOT PICO_BOARD STREQUAL "pimoroni_pico_plus2_rp2350")
    message(FATAL_ERROR "PicoGFX VGA prototype requires pimoroni_pico_plus2_rp2350. Open picogfx_isa/host separately for RP2040.")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/picogfx_isa/daughter/targets.cmake")
