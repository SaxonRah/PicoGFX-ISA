# PicoGFX-ISA v0.7: MicroRender frontend

Two-processor experimental ISA graphics coprocessor based on:
- PicoGUS 2.0 RP2040, rev 2023, as an ISA I/O frontend.
- Pimoroni Pico Plus 2 RP2350B as the GPU.
- Pimoroni Pico VGA SD/audio Demo Base PIM553 (or Raspberry Pi reference-compatible pinout).

This overlay was made against the current public MicroRender main source
accessed via the GitHub repository connector. The renderer and its existing
platform projects are not replaced. The new RP2350 application directly
links the repository's `microrender::gfx` CMake target, including the
real renderer, line, triangle and 5x7 font routines. Do not use the
old standalone v0.1 PowerShell build script inside this project.

## Other ISA cards next to it

A network card, a floppy controller and a PicoGUS for sound can stay in the backplane. Take **all IRQ and DMA jumpers off the
PicoGFX's own PicoGUS board** first. It uses neither, but holds those lines low, which works against the card that has the same
line. The PicoGUS for sound keeps its jumpers. The PicoGFX answers only at ports 2A0h-2AFh. See `docs/WIRING.md`.

## DOS games on the PicoGFX

DOSBox-X from the ISA8888 repository can send whatever a DOS program shows to
this card (`screen = picogfx`), at link speed 8, or slower if the card reports
errors. `demo/game.conf` is a config for it:

    .\pgfx.ps1 dos                               # a C: prompt, for any DOS program
    .\pgfx.ps1 dos C:\GAMES                      # the same, with your own folder as C:
    .\pgfx.ps1 game                              # Doom from the ISA8888 test folder
    .\pgfx.ps1 game C:\GAMES\KEEN KEEN4E.EXE     # your own game
    .\pgfx.ps1 game C:\GAMES\KEEN KEEN4E.EXE -Frameskip 1   # a more even pace, for a heavy game
    .\pgfx.ps1 bench                             # Quake's timedemo with several DOSBox-X settings

The C: prompt, Doom and Quake pass on the card, at about 27 to 35 pictures a second. The
freezes before that were DOSBox-X crashing, from a fault now fixed. When the PC
stops during a game, PicoGUS build 12 writes the last access on the card's
monitor; `.\pgfx.ps1 watch` shows that text without a freeze.

PicoGUS build 9 and daughter v0.8.1 unpack faster: the unpacking code runs from
RAM and writes the output picture as it goes. The PicoGUS makes its checksums
from a table. The protocol is the same. On the card: 35 pictures
a second of that walk, 30 before.

## Triangles from the PC, as for a 3dfx card

    .\pgfx.ps1 flash-pico            # once, firmware v0.32; PicoGUS build 12 stays
    .\pgfx.ps1 triangles             # 1 minute, Esc stops it

A test for what comes next, a Glide driver for DOS games. The PC works out every corner and sends it; the card draws 16-bit
textures, Z-buffer and see-through glows: a ring of 1024 triangles, a tunnel, and both. Each is shown in step with the monitor and
then as fast as it can. `demo\PGTRI.TXT` has the triangles and pictures a second and what the card and the bus took.

## Redguard, a game for 3dfx cards

    .\pgfx.ps1 flash-pico            # once, firmware v0.32; PicoGUS build 12 stays
    .\pgfx.ps1 redguard              # from Downloads\REDGUARD, or name the folder

The Elder Scrolls Adventures: Redguard has a version for 3dfx cards, RGFX.EXE. It draws through Glide, the driver of those
cards, which it loads from GLIDE2X.OVL. `demo\GLIDE2X.OVL` is one of our own (`glide/`): it has the same calls, and sends the triangles and
textures to the PicoGFX. The script copies it into the game's folder; a GLIDE2X.OVL that was there becomes GLIDE2X.3DF. The game runs without the
Play Disc, but has no films then; a third word names an image or folder of that disc. Leave the game with Esc and QUIT: then
PGGLIDE.TXT in the game's folder says how many pictures a second there were. The card draws 320x240 of the game's 640x480. Not
there yet: smooth (bilinear) textures, and pictures of the scene in the menu, which are black.

Redguard is silent, without a word about it, when its sound was never set up. The script then writes SOUND\DIG.INI for the Sound Blaster of
DOSBox-X. Its music is on the Play Disc:

    .\pgfx.ps1 redguard <folder> <the .cue of disc 2>

## Screamer 2 and Extreme Assault

    .\pgfx.ps1 screamer              # from Downloads\SCREAMER, or name the folder
    .\pgfx.ps1 extreme               # from Downloads\EXTREME

Both have a 3dfx version too, S2_3DFX.EXE and XA_3DFX.EXE, and need firmware v0.32 like Redguard. The script looks for the
installed game in that folder (`S2` and `BLUEBYTE\EXTREME` in it) and for its disc, a .cue or .iso; a third word names the disc if it is somewhere
else. After 20 seconds, and when the game is left by its menu, PGGLIDE.TXT in the game's folder has the times.

These two write their menus, numbers and gauges to the screen as pixels of their own, for each picture. The driver keeps the last 64 pieces of
those in the card and sends only what changed. Screamer 2 changes its palette about a hundred times in a picture: a texture goes
to the card once without its colors, a palette once too, and the card puts them together while it draws. When a picture needs more new
textures than fit in its time, the driver sends small versions of them first and the full ones with the next pictures, so a game does not
stop for them; they are coarse for a moment. All of this is for any game that uses Glide, not for these three.

All three are faster with an ISA8888 build of DOSBox-X from 2026-12-29 or later: the game goes on while its triangles are on their way to
the card. The last line of PGGLIDE.TXT says if yours does that. From firmware v0.29 on, the PicoGUS never waits so long that it gives
up, which ended Screamer 2 with error 240. With v0.30 each of the card's two processors draws its own rows of every triangle; v0.31 takes them in fewer bytes;
v0.32 does not light what is fully lit.

If music and sounds stutter: build DOSBox-X again with the present `isa8888.cpp` (ISA8888, `software\emulators\dosbox-x\build.ps1`). It rests while
a game waits for the card, so the sound keeps up. The script also gives DOSBox-X more sound in reserve (`mixer prebuffer=60`).

## Quake on the card

    .\pgfx.ps1 flash-pico            # once, firmware v0.32; PicoGUS build 12 stays
    .\pgfx.ps1 quake                 # the menu and Quake's own demos
    .\pgfx.ps1 quake "+map e1m1"     # straight into a level

The real game, from the PAK0.PAK of your own Quake, with firmware v0.25 or later. The PC runs the game and
its sound; everything to see is on the card's monitor: walls, doors, monsters, items, the weapon, and
sparks, blood, smoke, explosions, flashes and flickering light, moving water, lava and sky, and over
them the status bar, messages, menus and console, with the red and underwater tints. Click into
the DOSBox-X window once, so that it gets the mouse and the keys. Leave the game by its menu: then
`demo\QSAVE\PGQUAKE.TXT` has the times of the pictures, and how fast the PC's clock went: much below 100
percent the game and its sound are too slow. Settings and saved games are in
`demo\QSAVE` too; your Quake folder is only read.

The PC sends a level once: walls, textures, light, models and the tree that divides it, and each picture
and the letters of the status bar and menus when they are first needed. For each picture it then sends only
where the camera is and what has changed: which monster has moved to where, or "this number there" for the
status bar. The card does everything that has to do with drawing: it finds the walls, monsters and items
that can be seen, lights them, and draws them and what lies over them. The PC still runs the game itself:
rules, monsters' minds, sound, keys and mouse.

To see if the card draws what Quake would, let both draw the same moments of a demo:

    .\pgfx.ps1 compare               # demo1; or: compare demo3, or: compare "+map e1m2"

`PGCHECK.EXE` is the same game with id's own renderer in it as well. Every two seconds of the demo it reads the finished
picture back from the card. `demo\QSAVE\PGCHECK.TXT` says how much is the same, and `CHECK00.BMP` and so on have
Quake's own picture, that of the card, and the difference next to each other. Sparks and smoke are left out, as they fly by
chance.

`quake\` has what is new for this; everything else is id's own source, unchanged, which
`quake/build.sh` compiles with Open Watcom: https://github.com/id-Software/Quake, commit
bf4ac424ce754894ac8f1dae6a3981954bc9852d. `PGQUAKE.EXE` is under the GPL, version 2, as that is.

## v0.16 a Quake level with its monsters

    .\pgfx.ps1 flash-pico      # once; PicoGUS build 12 stays
    .\pgfx.ps1 level

`PGLEVEL` reads a level and a recorded demo from the PAK0.PAK of your own Quake (in the ISA8888
test folder, or name another) and sends the level, its monsters, items and weapons to the card once
(about 2.4 MB). Then it flies through it as the demo does: as fast as it can with only the walls,
the same with everything, and at its own speed in step with the monitor. That takes two to three
minutes. After that you can fly around (arrow keys or W A S D, Page Up and Down, Shift, Esc ends);
the monsters stand still then. No sound, status bar, explosions or sparks: it measures if the card
is fast enough for a Quake port. `PGLEVEL.TXT` has the times, what the card and the PC spent them
on, and the same for the pictures that came late. The DOS program is 32-bit and builds with
`wcl386 -bt=dos -l=causeway -ox -fp5 -fpi87 pglevel.c`.

`pgfx.ps1 level` runs DOSBox-X at a fixed speed. With `cycles = max` it makes its processor much slower while a
program waits for the real card. If your PC cannot keep up with 100000 cycles, or can do more, name another:
`.\pgfx.ps1 level -Cycles "fixed 60000"`.

## v0.11 scenes in the 8 MB memory

The Pico Plus 2 has 8 MB of PSRAM, which is slower than its own memory. A 3D scene can be there
now, and the card keeps the textures in use in the fast memory. `.\pgfx.ps1 room` checks the 8 MB
and then flies the same way through the same room with it in the fast memory, in the 8 MB, with
the textures copied for every picture, and with the textures kept. That takes about two minutes;
`PGROOM.TXT` has the times. On the card: 30.0 pictures a second in step with the monitor, and
drawing takes 3 percent longer than from the fast memory. PicoGUS build 12 stays.

## v0.10 3D on the card

    .\pgfx.ps1 flash-pico      # once; PicoGUS build 12 stays
    .\pgfx.ps1 room

The card draws a textured room with a Z-buffer by itself. `PGROOM` sends the room once (49 KB)
and then only the camera and two moving things. It flies through the room, in step with the
monitor and as fast as it can, writes the times that the card measured to
`PGROOM.TXT`, and then lets you walk (arrow keys or W A S D, Esc ends). On the
card: 29.9 pictures a second, 44.8 without waiting for the monitor. Existing games do not use this; see the [roadmap](docs/ROADMAP.md) and the
[protocol](docs/PROTOCOL.md). The DOS program builds with `wcl -bt=dos -ms -ox -fpi pgroom.c`.

## v0.9 coded pictures

The packed pictures are Huffman coded now, which takes about a third off their bytes, and the
daughter draws one part while it receives the next ([protocol](docs/PROTOCOL.md)). Only the
Pico Plus 2 needs new firmware; PicoGUS build 12 stays. DOSBox-X uses it by itself if the
daughter has v0.9.

## v0.8 packed 256-color pictures

A BLOCK can also hold a packed picture: only what changed, with repeats taken
from what the card has already, for a 320x200 or 320x240 screen with a palette
([protocol](docs/PROTOCOL.md)). It needs PicoGUS build 8 and the v0.8 daughter
firmware. `PGSPEED` plays `PGWALK.DAT`, 60 pictures of a computed 3D walk.

## v0.7 blocks of pixels

BLOCK uploads a rectangle as plain bytes with a checksum, 640 bytes at a time
instead of 22 ([protocol](docs/PROTOCOL.md)). It needs PicoGUS build 6 and the
v0.7 daughter firmware; everything else also works with one of them older. It uses
ports up to base+15, so DOSBox-X needs `ports = 2a0-2af:86a0`.
With `wide ports = 2a8-2af` (ISA8888 from 2026-12-27) it sends four bytes per access.
PicoGUS build 7 takes these bytes without holding up the ISA bus. DMA is not used: on the
ISA8888 it measured about 120 KB/s with a GUS, these writes about 570 KB/s.

## v0.6 fast link and updates over ISA

The two boards need this version **together**: v0.6 does not talk to v0.5.

- The link runs on PIO at both ends, from 100 kHz to 16.7 MHz, 8.3 MHz
  after power-on. `PGSPEED.EXE` finds the fastest value without errors.
- After a command only the changed rows are prepared again for the monitor.
- The PicoGUS firmware runs from RAM at 200 MHz with PicoGUS's own power-up
  settings, and updates itself over the ISA bus (`PGFLASH.EXE`).

`demo/pgfx.ps1` runs it all on an ISA8888 PC:

    .\pgfx.ps1 speed            # results also in PGSPEED.TXT
    .\pgfx.ps1 flash-picogus    # demo\PICOGUS.BIN over ISA
    .\pgfx.ps1 flash-pico       # demo\PICO.UF2 over the Pico Plus 2's USB cable
    .\pgfx.ps1 demo

After a build, copy `host/build/picogfx_isa.bin` to `demo/PICOGUS.BIN` and
`build/picogfx_vga.uf2` to `demo/PICO.UF2`. The DOS programs build with
Open Watcom: `wcl -bt=dos -ms -ox pgspeed.c`.

## v0.5.1 multimeter diagnostics

Two new standalone GPIO probes are available through the existing VS Code
projects. See the root README for exact phase tables, build instructions
and DMM measurements. Keep the PicoGUS and daughter disconnected while
running these probes. The usual firmware sources are untouched. Native
tests verify that only intended output GPIOs are driven; return inputs
remain inputs, with weak pull-up/down selection.

## v0.5 link bring-up

The v0.4 startup pattern and sync test worked on the user's real monitor,
including the connected harness. The host still reported F0. The new
software slave runs on daughter core 1, the existing autonomous scanout
is untouched, and core 0 renders and logs. The host bench logs specific
READY and response validation errors. A 50 kHz maximum clock, complete
32-byte CS assertion, bounded edge timeouts, and >=2 ms READY-low time
make the link more observable. The same harness and protocol are used.
Rebuild and flash **both** images (see the root README); the host and
daughter USB logs are both required to diagnose remaining faults.
Native mock GPIO tests check the real receiver code's byte/bit ordering
and recovery; target compilation and hardware v0.5 tests remain pending.

## v0.4 VGA bring-up (retained)

See the root overlay README for the two independent VS Code build targets.
The new sync-only diagnostic (`picogfx_vga_sync_test.uf2`) has a USB CDC
heartbeat, a blinking user LED, and fixed PIO sync on GP16/GP17. This image
does not implement the SPI link, so only use it with the daughter disconnected.

The full GPU (`picogfx_vga.uf2`) now feeds PIO from a cyclic scatter/gather DMA
schedule with 1005 blocks, totaling 210000 words per complete VGA frame.
Three DMA channels provide data transfer, AL3 control descriptors and rewind.
Visible RGB565 pixels are converted to their 32-bit physical output words
in SRAM after graphics updates. Each expanded row is reused for two lines.
Blank/porch words are shared. No CPU is required to meet per-line deadlines.
The USB CDC peripheral is enabled, with a repeating diagnostic and a solid GP25
LED when the initial DMA FIFO has been filled. Tear-free present is not yet
implemented. Native tests validate the complete schedule versus the original
scanline encoding, not actual hardware behavior. No PSRAM initialization.

## v0.3: native Raspberry Pi Pico VS Code projects

The repository root now has the official Pico extension's CMake detection
header, SDK import marker, versions, board selection, VS Code settings,
IntelliSense compile database configuration, and Compile/Run Project tasks.
Open the root as a single folder for the RP2350 VGA daughterboard. No
project creation, importing or copying of source files is necessary.

For the RP2040 PicoGUS frontend, open `picogfx_isa/host` separately.
The extension supports single-folder workspaces; the two chips cannot
share one SDK configure cache. The root and host builds output:

- `build/picogfx_vga.uf2` (root folder, RP2350B)
- `picogfx_isa/host/build/picogfx_link_bench.uf2` (RP2040)
- `picogfx_isa/host/build/picogfx_isa.uf2` (RP2040)

The host project name matches the link bench executable so the normal
Pico Run Project (USB) command selects the safer bench by default.
Compile Project builds both host images; manually choose the ISA UF2
only after isolated link testing succeeds. Do not connect a daughter
when running stock PicoGUS firmware.

If the extension reports missing native tools, allow SDK installation
to finish and configure again. Its project settings use the extension's
managed CMake 3.31.5 and Ninja 1.12.1, together with SDK 2.3.0 and GCC
14_2_Rel1 (the version in the prior working MicroRender environment).
USB Run Project is configured; no SWD probe launch settings are supplied.

The original batch entry point remains functional in principle, including
the v0.2.1 MSVC fallback. Its build caches and UF2 output paths are unchanged.
The root and CLI daughter CMake entry points share exactly one target
definition in daughter/targets.cmake. Firmware C and PIO sources are
unchanged in v0.3.

## v0.2.1 Windows build fix

The v0.2 log showed ARM GCC 14.2.1 and SDK 2.3.0 configured successfully,
but the separate native pioasm build selected LLVM Clang 18.1.8 and read
`C:\WATCOM\H`. The new wrapper passes the SDK tool package directories
explicitly and chooses MSVC for any needed native source builds, while
keeping target compilation on ARM GCC. All environment changes are local
to the batch script. No firmware source changed in this revision.

For SDK 2.3.0, the conventional prebuilt directories are:

- `%USERPROFILE%\.pico-sdk\tools\2.3.0\pioasm`
- `%USERPROFILE%\.pico-sdk\picotool\2.3.0\picotool`

You can set `PG_PIOASM_DIR` and `PG_PICOTOOL_DIR` to the directories
containing the matching executable and CMake package config if elsewhere.
If either package is missing, the script uses an existing clean x64
Visual Studio developer shell or locates installed MSVC with vswhere.
If Visual Studio C++ is missing, install the Desktop development with
C++ workload and Windows SDK, or install the matching prebuilt tools via
the Pico VS Code extension.

Important: after extracting over v0.2, delete only the failed PicoGFX
build cache, not the MicroRender source or other build directories:

    if (Test-Path .\picogfx_isa\build) { Remove-Item .\picogfx_isa\build -Recurse -Force }
    .\build_picogfx.bat daughter

## What changed from v0.1

- Automatic Windows SDK and toolchain discovery via MicroRender's
  `microrender/pico_env_auto.bat`, `scripts/mr_tools.bat` and imported
  `microrender/pico_sdk_import.cmake`. Dedicated output caches.
- 320x240 RGB565 framebuffer (150 KiB internal SRAM). Colors expand
  into physical RGB555 (32,768 display colors) for VGA. The green low
  bit is discarded. 640x480 nominal 60 Hz sync timing, 2x pixel/line
  replication. Autonomous PIO and chained DMA scan out; core 0 renders and core 1 handles the link in v0.5.
- Retained RGB332 command opcodes 00–05 (wire framing unchanged).
- Extended native RGB565 commands: clear, rect, horizontal pixel run,
  full-screen-bounded line and triangle, printable ASCII 5x7 text.
- Daughter boot self-test displays bars, a multilevel grayscale gradient,
  triangle, line and PicoGFX/MicroRender text.
- The link bench issues INFO, blue CLEAR, red RECT and green TRI commands
  then restores the self-test pattern. No ISA bus activity in this target.

**Status:** Portable C tests compiled and passed against actual MicroRender
sources, including ASan/UBSan (LeakSanitizer disabled because the environment
does not support its process inspection). The user verified the v0.4 monitor output. ARM SDK/toolchain and hardware
tests of v0.5 are not yet run here. No actual monitor FPS or electrical timing claim.
The VGA backend is newly implemented, not the pre-existing MicroRender LCD
backend. Independent scanout and rendering permit live tearing until a
future present/swap scheme. PSRAM is not initialized in v0.5; it is since v0.11.

## Build (optional Windows batch alternative)

From the MicroRender clone root with the extracted overlay:

    .\build_picogfx.bat daughter
    .\build_picogfx.bat host

Or:

    .\build_picogfx.bat all

To choose a different sixteen-aligned ISA port (verify the range is unused):

    .\build_picogfx.bat host 0x2A0

Expected outputs:
- picogfx_isa/build/daughter/picogfx_vga.uf2 — Pico Plus 2, RP2350B.
- picogfx_isa/build/host/picogfx_link_bench.uf2 — PicoGUS, RP2040.
- picogfx_isa/build/host/picogfx_isa.uf2 — PicoGUS, RP2040.

The script uses explicit separate board and platform options in independent
CMake caches. If a build directory moved or a previous SDK/toolchain cache is
stale, delete only `picogfx_isa\build` and rerun. Existing MicroRender LCD
builds and `mr.bat` are unaffected.

If discovery truly fails, set the path that actually exists, for example:
    
    $env:PICO_SDK_PATH = "$env:USERPROFILE\.pico-sdk\sdk\2.3.0"
    .\build_picogfx.bat all

You can list installed SDKs with
`Get-ChildItem "$env:USERPROFILE\.pico-sdk\sdk" -Directory`.

## Bring-up

1. **Daughter only**. Seat the Pico Plus 2 on the VGA base; remove all SD cards;
   no PicoGUS connections. Flash only `picogfx_vga.uf2` using BOOTSEL.
   Expected: color bars, gray gradient, triangle, diagonal line, text.
   If blank, capture GP16 (HSYNC ~31.47 kHz) and GP17 (VSYNC ~59.94 Hz).
   GP16 = physical Pico pin 21, GP17 = pin 22. Physical Pico pin 16 is GP12
   and is a blue-channel bit, not HSYNC. Verify the specific Demo Base pinout.
2. **Isolated link**. Read docs/WIRING.md before modifying anything. Program
   only the spare PicoGUS with `picogfx_link_bench.uf2` OUT of the ISA slot.
   Back up stock firmware and settings first; keep original recovery UF2.
   Ensure stock MIDI and volume outputs are not driving return lines. Link
   the boards with the specified harness and common digital ground.
   USB CDC should report INFO version 4, 320x240 RGB16, successful commands.
   Expected image changes: blue clear, red rect, green triangle, then pattern.
3. **ISA integration**. If step 2 succeeds, disconnect and power down both
   boards before flashing the spare PicoGUS with `picogfx_isa.uf2`, then
   reconnect safely. First read custom logical ISA base+0 == D2 and base+5
   == 04. On Windows 10 map logical ISA 0x2A0–0x2AF via ISA8888 driver; actual
   host port window differs per system. Avoid any conflicts/10-bit aliases.
4. Use the included Open Watcom source `tools/dos_demo.c` for a DOS proof
   or the published mailbox API for your authorized ISA8888 tool.
   This is not an ordinary VGA memory/BIOS card.
5. Validate the signals/throughput before increasing SPI speed. Do not
   attach a daughter while restoring stock PicoGUS firmware.

## Tests

On a host with a C compiler and POSIX shell:

    sh picogfx_isa/tests/run.sh
    sh picogfx_isa/tests/run_link.sh
    sh picogfx_isa/tests/run_gpio_probe.sh

The script directly builds MicroRender's shared `gfx.c`, `gfx_triangle.c`,
and `gfx_font5x7.c` against the PicoGFX commands. An optional first argument
selects a different `shared/src` directory. Optional SANITIZE flags may be
passed. Test results in `tests/RESULTS.txt`.

## License / upstream

This separate application is licensed GPL-2.0-or-later because it carries
the PicoGUS ISA PIO code (Ian Scott, 2022–2024). The rest of MicroRender
remains MIT licensed; this overlay does not overwrite its LICENSE.
Credit source: https://github.com/polpo/picogus/blob/main/sw/isa/isa_io.pio
blob 1dd7c1368626186bde94e52d848608b58ea9293c, retained verbatim.
`COPYING` contains the GPL text. The existing MIT core is used through its
existing source paths rather than redistributed in this overlay.

Read [wiring](docs/WIRING.md), [protocol](docs/PROTOCOL.md),
and [roadmap](docs/ROADMAP.md) before modifying the physical boards.
