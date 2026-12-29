# Shared target definition for the root VS Code project and standalone CLI.
set(MR_GFX_INDEX8 OFF CACHE BOOL "RGB565 is required" FORCE)
set(MR_BUILD_ENGINE_HELPERS OFF CACHE BOOL "No game or actor layer" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../shared" "${CMAKE_CURRENT_BINARY_DIR}/shared-renderer")
target_compile_definitions(microrender_gfx PRIVATE GFX_PLATFORM_RP2350=1)
add_executable(picogfx_vga
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/turns.c"
    "${CMAKE_CURRENT_LIST_DIR}/video.c"
    "${CMAKE_CURRENT_LIST_DIR}/video_dma.c"
    "${CMAKE_CURRENT_LIST_DIR}/../common/pgfx_commands.c"
    "${CMAKE_CURRENT_LIST_DIR}/../common/pgfx_screen.c"
    "${CMAKE_CURRENT_LIST_DIR}/../common/pgfx_3d.c"
    "${CMAKE_CURRENT_LIST_DIR}/../common/pgfx_tri.c")
target_include_directories(picogfx_vga PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../common")
target_compile_options(picogfx_vga PRIVATE -O2)
# The SDK sets the PSRAM up before main, if it finds the chip.
target_compile_definitions(picogfx_vga PRIVATE PGFX_IN_RAM=1 PICO_AUTO_DETECT_PSRAM_SIZE=1
    PICO_HEAP_SIZE=0 PICO_STACK_SIZE=0x1000 PICO_CORE1_STACK_SIZE=0x800)
# The data sheet of the RP2350 promises 150 MHz; daughter/main.c sets this clock, 1.25 V, and what flash and PSRAM
# need for it. Set it to 150 to leave all of that as it is after power-on.
set(PGFX_CARD_MHZ 348 CACHE STRING "Clock of the Pico Plus 2 in MHz: 150, or 348 (12 MHz * 116 / 4, just under 350)")
target_compile_definitions(picogfx_vga PRIVATE PGFX_CARD_MHZ=${PGFX_CARD_MHZ})
target_link_libraries(picogfx_vga microrender::gfx pico_stdlib pico_multicore hardware_sync hardware_pio hardware_dma hardware_irq hardware_clocks hardware_psram hardware_vreg)
pico_generate_pio_header(picogfx_vga "${CMAKE_CURRENT_LIST_DIR}/video.pio")
pico_generate_pio_header(picogfx_vga "${CMAKE_CURRENT_LIST_DIR}/../common/link.pio")
pico_enable_stdio_uart(picogfx_vga 0)
pico_enable_stdio_usb(picogfx_vga 1)
pico_add_extra_outputs(picogfx_vga)


# Diagnostic: no DMA, no MicroRender, no link and no second core.
add_executable(picogfx_vga_sync_test "${CMAKE_CURRENT_LIST_DIR}/sync_test.c")
target_include_directories(picogfx_vga_sync_test PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../common")
target_link_libraries(picogfx_vga_sync_test pico_stdlib hardware_pio hardware_clocks)
pico_generate_pio_header(picogfx_vga_sync_test "${CMAKE_CURRENT_LIST_DIR}/sync_test.pio")
pico_enable_stdio_uart(picogfx_vga_sync_test 0)
pico_enable_stdio_usb(picogfx_vga_sync_test 1)
pico_add_extra_outputs(picogfx_vga_sync_test)

# Standalone DMM diagnostic for the disconnected daughter harness.
# Does not start VGA, DMA, or the normal link application.
add_executable(picogfx_daughter_gpio_probe "${CMAKE_CURRENT_LIST_DIR}/../common/gpio_probe.c")
target_compile_definitions(picogfx_daughter_gpio_probe PRIVATE PGFX_PROBE_DAUGHTER=1)
target_link_libraries(picogfx_daughter_gpio_probe pico_stdlib)
pico_enable_stdio_uart(picogfx_daughter_gpio_probe 0)
pico_enable_stdio_usb(picogfx_daughter_gpio_probe 1)
pico_add_extra_outputs(picogfx_daughter_gpio_probe)
