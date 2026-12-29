# Reversible WaveBlaster breakout — rev 2.0 only

## Verify before any modification

The published chip-down schematic (not a physical inspection of the 2023 PCB) shows the U10 PCM5100, U13 M62429L, and J8 WaveBlaster header. Confirm the silkscreen, pin-one orientation, and continuity using a DMM with both boards disconnected from USB/ISA and discharged. In particular, J8 pins 2, 8, 12, and 16 are marked not connected in the schematic. Pin 13 is also NC but is a mechanical key on many WaveBlaster connectors; don't use it. Actual PCB stuffing and revision may differ. **Stop if any proposed NC pad has continuity to power, ground, or another net.**

The ACTIVE daughter board is the Pico Plus 2 on the VGA SD/audio Demo Base. During development we wire the full-size demo base externally through a small harness, not a manufactured mezzanine PCB. The same net assignments can become a direct-plug PCB later. The SD slot is repurposed, so REMOVE any SD card and do not use SD software. Do not use the audio outputs or press the buttons during this test.

## IRQ and DMA jumpers of the PicoGUS: all off

This firmware uses no interrupt and no DMA, and drives the IRQ and DRQ pins low. Through the jumpers that reaches the ISA bus and works against another card on the same line, such as a second PicoGUS or a network card. With the DACK jumper off, the board's own pull-up keeps DACK inactive, so other cards' DMA does not reach it. Taken from the PicoGUS v1.2 schematic, because the one for 2.0 is not public. Next to a PicoGUS, a network card and a floppy controller, all idle, `pgfx.ps1 speed` passed on 2026-12-29.

## Stage A: direct bench wiring, no permanent header modifications needed

First test using five temporary, short jumper wires from the existing PicoGUS signal access points to the daughter board. Use an appropriately strain-relieved harness with common DIGITAL ground. Inspect solder joints at magnification. Never connect a daughter output to an active PicoGUS output.

| Signal | PicoGUS source/target | Optional J8 destination (Stage B) | Pico Plus 2 GPIO | Pico 40-pin header position | Direction |
|---|---|---|---|---|---|
| MOSI | GP16, U10 pin 14 DIN | 2 (NC) | GP20 / SPI0 RX, SD_DAT1 | 26 | PicoGUS -> daughter |
| SCK | GP17, U10 pin 13 BCK | 8 (NC) | GP18 / SPI0 SCK, SD_CMD | 24 | PicoGUS -> daughter |
| CSn | GP18, U10 pin 15 LRCK | 12 (NC) | GP21 / SPI0 CSn, SD_DAT2 | 27 | PicoGUS -> daughter |
| MISO | GP24, U13 pin 4 DATA | 16 (NC) | GP19 / SPI0 TX, SD_DAT0 | 25 | daughter -> PicoGUS |
| READY | GP28, existing J8 pin 4 UART_TX | 4 (existing) | GP22, SD_DAT3 | 29 | daughter -> PicoGUS |
| DGND | Digital ground at verified SWD/GND or other digital point | auxiliary ground lead | GND | 28 (nearest) | common |

IMPORTANT: The four links initially tap logic INPUT pins of the original DAC and volume controller (not analog outputs). Leave the original DAC and volume chip in place for now, no component removal, and unplug speakers, MIDI and any original wavetable module. With custom firmware GP24 and GP28 are inputs; stock sound/MIDI firmware may drive these lines as outputs. Disconnect the daughter before restoring stock firmware or resetting into an unknown application. Neither ±12 V pin is needed.

Recommended initial harness:
- 68–100 ohm series at MOSI/SCK/CS source for damping.
- 470 ohm–1 kohm series at daughter MISO and READY source for limited accidental contention during bench tests.
- Short wires (start under 10 cm), ground alongside clock/data. Logic signaling only 3.3 V. Do NOT connect an ISA 5 V logic signal to an RP GPIO.
- Do not hot-plug a WaveBlaster connector or connect signals when one chip is unpowered. Use a common switched power setup or otherwise verify both 3.3 V rails/power sequencing. Avoid tying two USB 5 V sources together.
- If borrowing J8 +5 V later: schematic pins 6, 10, 14 are +5 V; connect to the daughter **VSYS** only via a verified supply/power-isolation arrangement, never to 3V3 or GPIO. Verify the rail is present and suitably rated, especially if the PicoGUS is USB-powered out of its ISA slot. Pins 18 and 22 carry +12 V and -12 V: leave unconnected. Header odd ground pins are shown tied to AGND (analog ground); do not rely on that route alone for fast digital return or power. Provide dedicated DGND return/strap and verify continuity. For bench: use your normal regulated USB power to each board, no J8 power tie; power both together with common digital ground and current-limited series resistors. Later PCB power design requires a proper power budget, protection and disconnect/OR-ing if USB can be attached.

## Stage B: header retrofit

Once the direct bench test passes, add the four jumpers from the existing signal nodes to J8 pins 2, 8, 12 and 16 respectively. Existing pin 4 is READY in this firmware. A mating keyed 2x13 socket can then carry the interface; include a separate DGND lead until a return-path audit is done. Mark both ends NONSTANDARD — NOT FOR AUDIO WAVETABLE MODULES. Re-test continuity, adjacent pads, and no shorts to +5V/±12V before powering. Reverse changes by removing four jumpers. Do not plug an original wavetable board into the modified header.

## Daughter VGA pinout: PIM553 / reference base

**GPIO numbers are NOT physical 40-pin header positions.** Example: GP16 is HSYNC on physical pin 21; physical pin 16 is GP12 (blue). Do not use VGA GP16/17 as daughter SPI pins. J8 pin numbers refer only to the PicoGUS 26-pin WaveBlaster header.

| Pico Plus 2 GPIO | Video signal |
|---|---|
| 0–4 | Red bits 0–4 |
| 5 | SD clock, left input/unused |
| 6–10 | Green bits 0–4 |
| 11–15 | Blue bits 0–4 |
| 16 | HSYNC |
| 17 | VSYNC |
| 18–22 | Link wires in table above |
| 26–28 | Audio circuit; unused |

The existing demo board's resistor DAC and DE-15 connector do all video analog conversion; no separate resistor network is needed. The v0.2 framebuffer stores RGB565. The base presents RGB555 by dropping the least significant green bit; legacy RGB332 packet colors are converted on receipt. That first firmware used no PSRAM. Since v0.22 the RP2350B runs at 348 MHz with 1.25 V (its data sheet: 150 MHz), the flash at 87 MHz and the PSRAM at 116 MHz; `PGFX_CARD_MHZ` in `daughter/targets.cmake` set to 150 brings back the clocks after power-on.

## Logic analyzer setup

First capture CSn, SCK, MOSI, MISO, READY and GND at the daughter, SPI mode 0, 8-bit MSB first. Each CSn assertion clocks 32 bytes (256 SCK pulses), or up to 676 bytes for a block of pixels. READY is high before transfer and goes low from the end of a frame until the reply is loaded. The clock is 8.3 MHz after power-on and is set by the speed register (PROTOCOL.md). PIO1 receives the frame on the daughter. The wiring and GPIO assignments are unchanged. At idle check READY=high, CSn=high, SCK=low at both ends. Expected MOSI starts A5, response starts 5A. The response for command N appears during the following transaction, with matching sequence and CRC. Use the highest speed that PGSPEED passes without errors.
