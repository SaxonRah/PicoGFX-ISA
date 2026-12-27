# PicoGFX-ISA MicroRender overlay — v0.5.1

This is an **additive ZIP overlay** for a fresh local clone of
https://github.com/SaxonRah/microrender . Extract all contents directly into
the clone root. It adds a root Pico VS Code project (`CMakeLists.txt`, `pico_sdk_import.cmake`, and `.vscode/`), the existing overlay entry point and README, and `picogfx_isa/`. The upstream root did not contain those new project files.
Existing `mr.bat`, LCD demos, DOS/Raylib targets, shared renderer files,
and their build directories are NOT modified.

## v0.5.1 standalone multimeter GPIO probes

The host's v0.5 serial log reported GP16=0, GP17=0, GP18=1 and GP28=0,
but the measured J8 levels on the isolated board did not agree. This
release adds two small, independent diagnostic firmware targets; the
normal v0.5 host, daughter and VGA sync sources are untouched. Do not
connect the two boards while either GPIO probe is running.

First test only the PicoGUS, out of its ISA slot, with the harness and
all sound/MIDI accessories removed. Build the host project's
picogfx_host_gpio_probe target (PicoGFX: Build GPIO probe in VS Code),
and flash picogfx_isa/host/build/picogfx_host_gpio_probe.uf2.
Open its USB serial port. It automatically cycles through six steady
15-second phases; send a single digit 0-5 to hold that phase indefinitely.
Send a to restart the automatic cycle or n to advance one phase and hold.

Set the DMM to DC voltage, 20 V range. Use the confirmed digital ground
at J2 pin 2. Confirm pin-one orientation from the PCB, not from an assumed
view of the connector. Carefully measure each accessible J8 signal pad.
Avoid the nearby supply pins and do not bridge contacts. The GPIOs
remain 3.3 V logic. The serial output announces the phase and actual
digital readings at all five GPIOs once per second.

| Phase | Host change vs phase 0 | Expected J8 pin |
|---|---|---|
| 0 | All outputs low, both inputs weakly pulled down | 2, 8, 12 low; 16/4 input |
| 1 | GP16 drive high | 2 high |
| 2 | GP17 drive high | 8 high |
| 3 | GP18 drive high | 12 high |
| 4 | GP24 weak pull-up (input only) | 16 may rise |
| 5 | GP28 weak pull-up (input only) | 4 may rise |

On phase 1-3 the other outputs remain low. The return inputs are never
actively driven; board components may override their weak internal pulls.
If the expected J8 pin fails to change, measure the other signal pads
during that phase to map the actual jumper destinations. Do not infer
continuity from one static voltage. Check resistance only with both
boards unpowered, including USB and ISA, and no stored charge.
If serial pad readings disagree with commanded output states, stop and
inspect for shorts or external drivers rather than continuing.

Optionally repeat on the daughter alone, with the harness unplugged from
the PicoGUS and no SD card. Build the root picogfx_daughter_gpio_probe
target, flash build/picogfx_daughter_gpio_probe.uf2. There is intentionally
no VGA output in this mode. Probe accessible contacts of the detached
harness using the daughter-side digital ground lead; secure insulated
test leads with power off before powering. Phases are 0 all low/pulldown,
1 GP19/MISO drive high (J8-16), 2 GP22/READY drive high (J8-4),
3 GP20/MOSI weak pull-up (J8-2), 4 GP18/SCK weak pull-up (J8-8),
5 GP21/CS weak pull-up (J8-12). Only outputs are driven; the SD base's
resistors may override weak input pulls.

Both GPIO probe phase tables and pin directions passed native mock SDK
tests. Physical electrical behavior and ARM compilation remain untested
here. Restore the normal link bench and VGA GPU UF2s before reconnecting.

## v0.5 wired-link bring-up

Hardware report from v0.4: both sync test and full GPU showed a stable
monitor image, even with the harness connected. The host bench repeatedly
reported F0 and the pattern remained static. F0 alone cannot distinguish
wires, READY handshake, frame reception or reply validation.

This update preserves the exact v0.4 VGA PIO, DMA and framebuffer
implementation and existing connector/GPIO assignments. The daughter
now uses core 1 as a dedicated software SPI mode-0 slave; core 0 serves
USB diagnostics and executes drawing commands. The host deliberately clocks
at <=50 kHz (10 us half-period), holds CS low for all 32 bytes, and observes
READY-high before each frame and READY-low afterward. Both images must be
updated; the packet format (including CRC and sequence) remains unchanged.
The old PL022 blocking call has been removed. This is a bring-up change,
not a throughput optimization.

### Rebuild and flash

Extract this ZIP over the existing MicroRender clone. Use the same two
Pico extension windows. Build the GPU in the root and the host link bench
in picogfx_isa/host. Flash **with the wiring disconnected**, then shut off
both boards before reconnecting the harness. Test out of the ISA slot,
with no SD card or speakers/MIDI/wavetable device attached, common verified
digital ground and no J8 power pins connected. Use both USB connections
as before.

- Daughter: root/build/picogfx_vga.uf2
- Host: picogfx_isa/host/build/picogfx_link_bench.uf2
- Do not use the sync-only image or ISA-only image for this test.

Open the two serial ports. The host prints a precise reason for each
F0. The daughter repeats an independent VGA/link heartbeat once a second,
even if it has never received a packet. Healthy idle after initialization
is READY=1, CS=1, SCK=0, state=WAIT_CS. During traffic the frame count
should increase twice per successful command, including the NOP readback.
The startup test pattern should cycle to blue, red rectangle, green
triangle, and back. Successful INFO reads version 2, 320x240 RGB16.

### Diagnostic interpretation

| Host log | Meaning / next check |
|---|---|
| READY_HIGH_TIMEOUT | Host GP28 never saw the daughter GP22 high. Compare voltages at both ends; check daughter state and CS/SCK idle levels. |
| READY_DROPPED_BEFORE_CS | READY unexpectedly dropped before CS assertion. Check READY noise/shorts and daughter log. |
| READY_LOW_TIMEOUT | Host transmitted but did not see READY fall. Probe CS/SCK at the daughter and READY at each end. The logged rx header is useful. |
| BAD_MAGIC / BAD_LENGTH | Malformed reply header; inspect daughter frame count and MISO. |
| BAD_CRC / BAD_SEQUENCE | Integrity or pipeline matching failed; share both logs. |

Daughter heartbeat reports state, five signal levels, frames (complete
32-byte frames), ok/bad (valid/invalid request packets), framing errors,
bit count, most recent receive result/bit count, last complete receive
header and CRCs, status, and cmd=last non-NOP opcode/sequence/status.
WAIT_IDLE with CS=0 or SCK=1 is an idle-level fault. WAIT_CS with
frames=0 means it has not captured any completed frame; framing and last
distinguish a short frame, stuck clock, extra clock or CS that did not
release. Last header is normally a NOP after a complete exchange.

If needed, measure READY at daughter GP22 (physical 29) and at J8 pin 4
with both running custom firmware, referenced to the shared digital ground.
The idle level should be near 3.3 V. Compare CSn, SCK and MOSI at both
ends with a logic analyzer; 256 rising edges per CS-low frame, MSB-first,
MOSI starts A5, MISO starts 5A. READY pulses low for at least 2 ms after
the frame. No harness or VGA changes are required by this update.

Native renderer/scanout and actual receiver logic simulation passed.
ARM SDK compilation and physical v0.5 link validation are still pending.

## v0.4 VGA sync diagnostic (retained)

The independent, unchanged sync test target is
picogfx_vga_sync_test. Flash it on the disconnected daughter only if a
VGA problem returns. It uses two PIO state machines, no DMA, no renderer,
no link; it displays a synchronized black screen and USB heartbeat.
The main GPU still uses the hardware-cycled three-channel DMA schedule
validated by the user's v0.4 monitor test.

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
validation of v0.5 are still pending. Nothing has been pushed to GitHub.
