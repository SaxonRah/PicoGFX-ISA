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
    "${CMAKE_CURRENT_LIST_DIR}/../common/pgfx_screen.c")
target_include_directories(picogfx_vga PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../common")
target_compile_options(picogfx_vga PRIVATE -O2)
target_compile_definitions(picogfx_vga PRIVATE PGFX_IN_RAM=1)
target_link_libraries(picogfx_vga microrender::gfx pico_stdlib pico_multicore hardware_sync hardware_pio hardware_dma hardware_irq hardware_clocks)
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
