@echo off
setlocal EnableExtensions DisableDelayedExpansion
for %%D in ("%~dp0..") do set "MR_ROOT=%%~fD"
set "PG_ROOT=%~dp0"
set "WHAT=%~1"
if "%WHAT%"=="" set "WHAT=all"
set "ISA_PORT=%~2"
if "%ISA_PORT%"=="" set "ISA_PORT=0x2A0"
if /i "%WHAT%"=="help" goto help
if /i "%WHAT%"=="daughter" goto verify
if /i "%WHAT%"=="host" goto verify
if /i "%WHAT%"=="all" goto verify
echo ERROR: Unknown target "%WHAT%". Use daughter, host, or all.
exit /b 1
:verify
if not exist "%MR_ROOT%\shared\src\gfx.c" (
    echo ERROR: Extract this overlay into a MicroRender repository checkout.
    exit /b 1
)
if not exist "%MR_ROOT%\microrender\pico_env_auto.bat" (
    echo ERROR: MicroRender's Pico environment helper is missing.
    exit /b 1
)
rem Same preferred SDK as current MicroRender; if absent, a valid installed 2.x
rem SDK is an explicit fallback. Environment override takes precedence.
if defined PICO_SDK_PATH goto have_sdk
if exist "%USERPROFILE%\.pico-sdk\sdk\2.3.0\pico_sdk_init.cmake" goto have_sdk
for /f "delims=" %%D in ('dir /b /ad /o-n "%USERPROFILE%\.pico-sdk\sdk\2.*" 2^>nul') do (
    if not defined PICO_SDK_PATH if exist "%USERPROFILE%\.pico-sdk\sdk\%%D\pico_sdk_init.cmake" set "PICO_SDK_PATH=%USERPROFILE%\.pico-sdk\sdk\%%D"
)
:have_sdk
call "%MR_ROOT%\microrender\pico_env_auto.bat"
if errorlevel 1 exit /b 1
rem CMake often lives in the VS Code Raspberry Pi SDK bundle, not global PATH.
where cmake.exe >nul 2>nul
if not errorlevel 1 goto have_cmake
if exist "%ProgramFiles%\CMake\bin\cmake.exe" set "PATH=%ProgramFiles%\CMake\bin;%PATH%"
where cmake.exe >nul 2>nul
if not errorlevel 1 goto have_cmake
set "PG_CMAKE_DIR="
for /f "delims=" %%D in ('dir /b /ad /o-n "%USERPROFILE%\.pico-sdk\cmake\*" 2^>nul') do (
    if not defined PG_CMAKE_DIR if exist "%USERPROFILE%\.pico-sdk\cmake\%%D\bin\cmake.exe" set "PG_CMAKE_DIR=%USERPROFILE%\.pico-sdk\cmake\%%D\bin"
)
if defined PG_CMAKE_DIR set "PATH=%PG_CMAKE_DIR%;%PATH%"
:have_cmake
call "%MR_ROOT%\scripts\mr_tools.bat" cmake
if errorlevel 1 exit /b 1
rem Use the Raspberry Pi VS Code extension's precompiled Windows tools first.
rem If either package is absent, configure an MSVC host compiler instead of
rem letting CMake select LLVM with Open Watcom's DOS headers.
call "%PG_ROOT%windows_host_tools.bat"
if errorlevel 1 exit /b 1
for %%D in ("%NINJA_EXE%") do set "PATH=%%~dpD;%PICO_TOOLCHAIN_PATH%\bin;%PATH%"
rem Use different CMake caches for RP2040 and RP2350B. Existing MicroRender
rem settings and build outputs are left alone. Explicitly override authority
rem of any board/platform/SDK inferred from another VS Code project.
set "PICO_COMPILER="
set "PICO_PLATFORM="
set "PG_OUT=%PG_ROOT%build"
echo [picogfx] SDK "%PICO_SDK_PATH%"
if /i "%WHAT%"=="host" goto host
:daughter
echo [picogfx] RP2350B VGA Demo Base daughter...
"%MR_CMAKE%" -S "%PG_ROOT%daughter" -B "%PG_OUT%\daughter" -G Ninja ^
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_MAKE_PROGRAM:FILEPATH="%NINJA_EXE%" ^
    -DPICO_SDK_PATH:PATH="%PICO_SDK_PATH%" -DPICO_TOOLCHAIN_PATH:PATH="%PICO_TOOLCHAIN_PATH%" ^
    "-Dpioasm_DIR:PATH=%PG_PIOASM_DIR%" "-Dpicotool_DIR:PATH=%PG_PICOTOOL_DIR%" ^
    -DPICO_BOARD=pimoroni_pico_plus2_rp2350 -DPICO_PLATFORM=rp2350 -DPICO_COMPILER=pico_arm_cortex_m33_gcc
if errorlevel 1 goto build_failed
"%MR_CMAKE%" --build "%PG_OUT%\daughter" --parallel
if errorlevel 1 goto build_failed
if /i "%WHAT%"=="daughter" goto ok
:host
echo [picogfx] RP2040 PicoGUS front end, ISA port %ISA_PORT%...
"%MR_CMAKE%" -S "%PG_ROOT%host" -B "%PG_OUT%\host" -G Ninja ^
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_MAKE_PROGRAM:FILEPATH="%NINJA_EXE%" ^
    -DPICO_SDK_PATH:PATH="%PICO_SDK_PATH%" -DPICO_TOOLCHAIN_PATH:PATH="%PICO_TOOLCHAIN_PATH%" ^
    "-Dpioasm_DIR:PATH=%PG_PIOASM_DIR%" "-Dpicotool_DIR:PATH=%PG_PICOTOOL_DIR%" ^
    -DPGFX_BATCH_BUILD=ON -DPICO_BOARD=pico -DPICO_PLATFORM=rp2040 -DPICO_COMPILER=pico_arm_cortex_m0plus_gcc "-DGFX_PORT=%ISA_PORT%"
if errorlevel 1 goto build_failed
"%MR_CMAKE%" --build "%PG_OUT%\host" --parallel
if errorlevel 1 goto build_failed
:ok
echo.
echo [picogfx] build successful, in "%PG_OUT%"
dir /s /b "%PG_OUT%\*.uf2" 2>nul
exit /b 0
:build_failed
echo [picogfx] Build failed. If you previously built native tools with LLVM/Watcom,
echo or the checkout moved or you switched toolchains,
echo delete only picogfx_isa\build and rerun. Original MicroRender builds are unaffected.
exit /b 1
:help
echo build_picogfx.bat [daughter ^| host ^| all] [ISA base for host, e.g. 0x2A0]
echo Example: build_picogfx.bat daughter
echo Example: build_picogfx.bat all 0x2A0
exit /b 0
