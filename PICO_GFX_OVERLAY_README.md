# PicoGFX-ISA MicroRender overlay — v0.3

This is an **additive ZIP overlay** for a fresh local clone of
https://github.com/SaxonRah/microrender . Extract all contents directly into
the clone root. It adds a root Pico VS Code project (`CMakeLists.txt`, `pico_sdk_import.cmake`, and `.vscode/`), the existing overlay entry point and README, and `picogfx_isa/`. The upstream root did not contain those new project files.
Existing `mr.bat`, LCD demos, DOS/Raylib targets, shared renderer files,
and their build directories are NOT modified.

## Open directly in VS Code (recommended)

With the official Raspberry Pi Pico extension installed, open the clone
root (File > Open Folder, or `code C:\PicoGFX-ISA`). Accept workspace trust
if you trust the checked-out source. The extension detects the root CMake
project and automatically checks its pinned SDK, toolchain and native tools.
There is no need to run New Pico Project or Import Pico Project.

- **Root:** Pimoroni Pico Plus 2 (RP2350B), VGA GPU daughter. Use the
  Raspberry Pi Pico sidebar's Configure CMake (if not already configured)
  and Compile Project. Output: `build/picogfx_vga.uf2`.
- **Host:** open `picogfx_isa/host` as a separate VS Code window, not an
  additional folder in a multi-root workspace. Board: pico (RP2040).
  Compile Project builds `build/picogfx_link_bench.uf2` and
  `build/picogfx_isa.uf2` relative to that host folder.
  Run Project (USB) defaults to the isolated link bench ELF, not ISA mode.

Both windows use SDK 2.3.0, ARM GCC 14_2_Rel1, picotool 2.3.0,
Ninja 1.12.1 and CMake 3.31.5. The extension can install any missing
managed tools. The native CMake flow explicitly requires prebuilt pioasm
and picotool on Windows to prevent the Open Watcom/Clang conflict.
The Pico extension handles CMake rather than the separate CMake Tools
extension. USB run is provided; SWD debugger launch is not configured.

If updating v0.2 or v0.2.1, extract over the same clone and reload VS Code.
If either IDE project has an earlier unsuccessful CMake configuration,
use the extension's Clean CMake command and then Configure CMake again.
Each IDE project has an independent build directory; it never reuses the
old CLI CMake cache.

## Optional: update the Windows batch build from v0.2

Extract over the existing clone, overwriting overlay files. In PowerShell,
from the clone root, remove the old PicoGFX build cache once:

    if (Test-Path .\picogfx_isa\build) { Remove-Item .\picogfx_isa\build -Recurse -Force }
    .\build_picogfx.bat daughter

v0.2.1 fixed the Windows-native SDK tools setup; v0.3 retains that fix. It prefers the VS Code
Pico SDK's matching prebuilt pioasm and picotool packages; if either is
missing, it uses the Visual Studio x64 C++ tool environment. Inherited
Open Watcom and other compiler flags are isolated inside the batch process.
Only the firmware build scripts have changed, not the GPU or ISA protocol.
The old CMake cache must be removed because it remembers Clang.

## Windows installation / batch alternative

    cd C:\
    git clone https://github.com/SaxonRah/microrender.git PicoGFX-ISA
    cd PicoGFX-ISA

Extract the overlay here (not into another subdirectory). Check that
`shared\src\gfx.c`, `microrender\pico_env_auto.bat` and
`build_picogfx.bat` are all in the expected places. No Raylib submodule
is required for this build.

    .\build_picogfx.bat daughter
    .\build_picogfx.bat host

Or run ` .\build_picogfx.bat all ` to build them both. It uses MicroRender's
existing SDK discovery helper and looks for the SDK, ARM GCC and Ninja
like its other Pico projects. Preferred SDK is 2.3.0; if that is absent,
the script also looks for another installed 2.x SDK. An explicit
`PICO_SDK_PATH` environment setting wins. It also looks for CMake on PATH,
in Program Files, or the usual VS Code Pico SDK bundle.

Read [picogfx_isa/README.md](picogfx_isa/README.md) for the exact bring-up and
[pinout](picogfx_isa/docs/WIRING.md) before wiring. **First flash daughter
ONLY, with no PicoGUS connection and no SD card, to verify VGA locally.**

The source targets a Pico Plus 2 on the Raspberry Pi reference-compatible
VGA SD/audio Demo Base. It uses MicroRender's existing MIT RGB565 rendering
library, and a new experimental VGA PIO/DMA frontend. Physical output is
15-bit RGB555 via the base's resistor DAC. The standalone daughter proof
pattern exercises MicroRender primitives. The existing LCD backend is not
used for VGA and is not changed.

No UF2 is packaged: native tests passed using the real current repository
renderer source, but Pico SDK cross-compilation and real hardware
validation are still pending. Nothing has been pushed to GitHub.
