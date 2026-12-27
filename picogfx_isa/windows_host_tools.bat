@echo off
rem Called by build_windows.bat under SETLOCAL. Do not SETLOCAL here: the
rem cleaned environment and host compiler must reach CMake's child builds.
rem No changes to machine-wide variables or the user's parent PowerShell.
rem The package layout matches raspberrypi/pico-vscode's pico-vscode.cmake.
for %%D in ("%PICO_SDK_PATH%\.") do set "PG_SDK_ROOT=%%~fD"
for %%D in ("%PG_SDK_ROOT%") do set "PG_SDK_VERSION=%%~nxD"
rem Custom package directories can be supplied via PG_PIOASM_DIR and
rem PG_PICOTOOL_DIR, e.g. for an SDK checkout outside the usual bundle.
if not defined PG_PIOASM_DIR if exist "%USERPROFILE%\.pico-sdk\tools\%PG_SDK_VERSION%\pioasm\pioasmConfig.cmake" set "PG_PIOASM_DIR=%USERPROFILE%\.pico-sdk\tools\%PG_SDK_VERSION%\pioasm"
if not defined PG_PICOTOOL_DIR if exist "%USERPROFILE%\.pico-sdk\picotool\%PG_SDK_VERSION%\picotool\picotoolConfig.cmake" set "PG_PICOTOOL_DIR=%USERPROFILE%\.pico-sdk\picotool\%PG_SDK_VERSION%\picotool"
if not defined PG_PIOASM_DIR goto probe_picotool
if not exist "%PG_PIOASM_DIR%\pioasmConfig.cmake" goto invalid_package
if not exist "%PG_PIOASM_DIR%\pioasm.exe" goto invalid_package
:probe_picotool
if not defined PG_PICOTOOL_DIR goto sanitize
if not exist "%PG_PICOTOOL_DIR%\picotoolConfig.cmake" goto invalid_package
if not exist "%PG_PICOTOOL_DIR%\picotool.exe" goto invalid_package
:sanitize
rem Clang/MSVC consult INCLUDE, LIB, LIBPATH; GCC/Clang also consult CPATH
rem and the language-specific include variables. Ignore inherited flags.
for %%V in (CC CXX CFLAGS CXXFLAGS CPPFLAGS LDFLAGS CL _CL_ LINK _LINK_ CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH LIBRARY_PATH GCC_EXEC_PREFIX COMPILER_PATH) do set "%%V="
if not defined PG_PIOASM_DIR goto native_tools
if not defined PG_PICOTOOL_DIR goto native_tools
rem Both native executables already installed; no C++ build required.
for %%V in (INCLUDE LIB LIBPATH) do set "%%V="
echo [picogfx] Prebuilt pioasm: "%PG_PIOASM_DIR%"
echo [picogfx] Prebuilt picotool: "%PG_PICOTOOL_DIR%"
exit /b 0
:native_tools
if defined PG_PIOASM_DIR echo [picogfx] Prebuilt pioasm: "%PG_PIOASM_DIR%"
if defined PG_PICOTOOL_DIR echo [picogfx] Prebuilt picotool: "%PG_PICOTOOL_DIR%"
echo [picogfx] One or both native tool packages absent; using MSVC for SDK tool builds.
rem If already in a valid x64 VS developer environment, preserve its
rem MSVC/Windows SDK paths, provided Watcom does not contaminate them.
if not defined VSCMD_VER goto init_vs
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" goto need_vs_prompt
if not defined INCLUDE goto need_vs_prompt
(set INCLUDE& set LIB& set LIBPATH) | findstr /i /l /c:"WATCOM" >nul
if not errorlevel 1 goto need_vs_prompt
goto check_vs
:init_vs
for %%V in (INCLUDE LIB LIBPATH) do set "%%V="
set "PG_VS_PATH="
set "PG_VS_INSTALLER=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
if not exist "%PG_VS_INSTALLER%\vswhere.exe" goto need_vs_prompt
pushd "%PG_VS_INSTALLER%"
if errorlevel 1 goto need_vs_prompt
for /f "delims=" %%D in ('vswhere.exe -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath') do set "PG_VS_PATH=%%D"
popd
if not defined PG_VS_PATH goto need_vs_prompt
if not exist "%PG_VS_PATH%\VC\Auxiliary\Build\vcvars64.bat" goto need_vs_prompt
call "%PG_VS_PATH%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 goto need_vs_prompt
:check_vs
where cl.exe >nul 2>nul
if errorlevel 1 goto need_vs_prompt
if not defined VCToolsInstallDir goto need_vs_prompt
if not exist "%VCToolsInstallDir%\bin\Hostx64\x64\cl.exe" goto need_vs_prompt
rem The SDK sets CMAKE_C/CXX_COMPILER for the ARM targets explicitly.
rem These environment variables choose the compiler for the separate
rem Windows-native ExternalProject configure processes only.
set "CC=cl"
set "CXX=cl"
echo [picogfx] Native compiler: MSVC cl.exe
exit /b 0
:invalid_package
echo ERROR: Missing executable or CMake config in a Pico tool package.
echo   PG_PIOASM_DIR="%PG_PIOASM_DIR%"
echo   PG_PICOTOOL_DIR="%PG_PICOTOOL_DIR%"
echo Check your Raspberry Pi Pico VS Code SDK installation or package overrides.
exit /b 1
:need_vs_prompt
echo ERROR: A clean x64 Visual Studio C++ tool environment is required.
echo Install the matching prebuilt Pico tools using the Pico VS Code extension,
echo or install MSVC Desktop development with C++ and a Windows SDK.
echo Open a fresh x64 Native Tools Command Prompt for VS and rerun.
echo Do not use a prompt that has Open Watcom's INCLUDE or LIB directories.
exit /b 1
