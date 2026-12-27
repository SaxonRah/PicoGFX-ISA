# A Pico extension workspace should use the native tools installed by the
# extension. On Windows, fail early rather than falling back to building C++
# tools with LLVM + inherited Open Watcom headers. The batch wrapper has its
# own MSVC-source-build fallback, selected by PGFX_BATCH_BUILD.
if(CMAKE_HOST_WIN32 AND NOT PGFX_BATCH_BUILD)
    if(NOT EXISTS "${pioasm_DIR}/pioasmConfig.cmake" OR
       NOT EXISTS "${pioasm_DIR}/pioasm.exe" OR
       NOT EXISTS "${picotool_DIR}/picotoolConfig.cmake" OR
       NOT EXISTS "${picotool_DIR}/picotool.exe")
        message(FATAL_ERROR
            "Pico VS Code native tools are missing. Let the Raspberry Pi Pico "
            "extension finish installing the project SDK and tools, then run "
            "Configure CMake again. Expected SDK/picotool version: 2.3.0. "
            "If the prebuilt tools are unavailable, use build_picogfx.bat.")
    endif()
endif()
