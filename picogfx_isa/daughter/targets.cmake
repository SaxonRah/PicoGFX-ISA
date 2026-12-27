# Shared target definition for the root VS Code project and standalone CLI.
set(MR_GFX_INDEX8 OFF CACHE BOOL "RGB565 is required" FORCE)
set(MR_BUILD_ENGINE_HELPERS OFF CACHE BOOL "No game or actor layer" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../shared" "${CMAKE_CURRENT_BINARY_DIR}/shared-renderer")
target_compile_definitions(microrender_gfx PRIVATE GFX_PLATFORM_RP2350=1)
add_executable(picogfx_vga
    "${CMAKE_CURRENT_LIST_DIR}/main.c"
    "${CMAKE_CURRENT_LIST_DIR}/video.c"
    "${CMAKE_CURRENT_LIST_DIR}/../common/pgfx_commands.c")
target_include_directories(picogfx_vga PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../common")
target_compile_options(picogfx_vga PRIVATE -O2)
target_link_libraries(picogfx_vga microrender::gfx pico_stdlib pico_multicore hardware_spi hardware_pio hardware_dma hardware_irq hardware_clocks)
pico_generate_pio_header(picogfx_vga "${CMAKE_CURRENT_LIST_DIR}/video.pio")
pico_enable_stdio_uart(picogfx_vga 0)
pico_enable_stdio_usb(picogfx_vga 0)
pico_add_extra_outputs(picogfx_vga)
