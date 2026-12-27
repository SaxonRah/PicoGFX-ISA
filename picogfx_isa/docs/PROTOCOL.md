# Mailbox and command stream (protocol version 4, firmware v0.7)

ISA I/O port default base 0x2A0, adjustable by GFX_PORT at host compile. 10-bit ISA decode means addresses with equal low 10 bits can alias. This is NOT the VGA I/O register model, and no memory aperture at A0000/B8000 exists.

| Offset | Access | Function |
|---|---|---|
| 0 | R | ID D2 |
| 1 | R | status bits: 0 busy, 1 reply available, 2 error, 3 room for block data |
| 2 | W/R | write next TX byte / read next RX byte |
| 3 | W | 1 reset local mailbox if idle/reply; 2 submit; 3 acknowledge reply |
| 4 | R | staged TX count or unread RX count |
| 5 | R | protocol version 04 |
| 6 | R/W | link speed, 0-9 (see below); used from the next packet on |
| 7 | R | FF (reserved) |
| 8-15 | W | pixels of a BLOCK, all eight the same, so 16-bit writes to an even one work |

Sequence: clear local mailbox, write exactly 32 bytes to data, submit, poll status until reply with a bounded timeout, read all 32 bytes, acknowledge. Busy state blocks another submit. RESET/ACK while busy does not abort a transfer. No bus wait state is held during daughter rendering. Core 0 remains polled ISA port service; Core 1 deals with the link.

## Packet (32 bytes, request and response)

| Byte(s) | Value |
|---|---|
| 0 | A5 request; 5A response |
| 1 | request opcode / response status |
| 2 | sequence byte (echoed) |
| 3 | payload length 0–26 |
| 4–29 | data padded with zeros |
| 30–31 | CRC16-CCITT-FALSE (poly 1021, init FFFF, no xor-out), little endian, bytes 0..29 |

SPI mode 0, MSB first, driven by PIO on both boards (`common/link.pio`). The
host waits for READY high, lowers CS, sends one 32-byte frame and raises CS.
The daughter lowers READY when it has the frame, runs the command, loads the
reply and raises READY again. The host then sends a NOP frame to read the
reply. The host catches the READY fall by edge, so a short pulse is not lost.
Each wait is bounded; the status is F0 after a link failure. A frame that ends
early is dropped and the daughter re-arms, so no reset is needed. F0 does not
say whether the command ran, and nothing is repeated automatically.

## Link speed (offset 6)

| Value | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 |
|---|---|---|---|---|---|---|---|---|---|---|
| kHz | 100 | 500 | 1000 | 2000 | 5000 | 6250 | 8333 | 10000 | 12500 | 16667 |

The card starts at 6 (8.3 MHz; builds before 4 at 2) and forgets a change at power-off. `tools/pgspeed.c`
measures which values work with your wiring. `tests/link_sim.py` shows how much
wire delay the PIO programs accept at each speed.

## Commands

| Opcode | Payload | Effect |
|---|---|---|
| 00 NOP | empty | Poll reply; no draw |
| 01 INFO | empty | response: version, width LE16, height LE16, bpp (16), max payload |
| 02 CLEAR | color u8 | Fill all pixels |
| 03 RECT | x,y,w,h LE16; color u8 | Fill rectangle, clip right/bottom, reject invalid origin |
| 04 PIXELS | x,y LE16; 1..22 color bytes | Upload horizontal run within one row |
| 05 PATTERN | empty | Built-in VGA test pattern |

Extended commands (protocol version 2):

| Opcode | Payload | Effect |
|---|---|---|
| 06 CLEAR565 | RGB565 LE16 | Fill entire surface |
| 07 RECT565 | x,y,w,h LE16; color LE16 | Fill and clip right/bottom |
| 08 LINE565 | x0,y0,x1,y1 LE16; color LE16 | Draw line with MicroRender |
| 09 TRI565 | x0,y0,x1,y1,x2,y2 LE16; color LE16 | Fill triangle with MicroRender |
| 0A TEXT565 | x,y,color LE16; scale u8 (1–4); 1..19 printable ASCII bytes | Draw 5x7 text, clip to tile |
| 0B PIXELS565 | x,y LE16; 1..11 RGB565 LE16 pixels | Horizontal run, reject row overflow |
| 0C ECHO | 0..26 bytes | Reply holds the same bytes; for link tests |

LINE/TRI require every vertex to be within the frame. This avoids unbounded
raster work from malformed commands. RGB565 is red bits 15–11, green 10–5,
blue 4–0. Legacy opcodes 02–04 still accept RGB332 with red bits 7–5,
green 4–2 and blue 1–0 and expand them to RGB565. INFO now reports version
4 and 16 bpp; the frame format and CRC have not changed. Internal SRAM
surface: 320x240x16 = 153600 bytes. Writes are live and may visibly tear; no double buffering or frame synchronization yet.

## Blocks of pixels

| Opcode | Payload | Effect |
|---|---|---|
| 0D BLOCK | x,y,w,h LE16; format u8 (0 RGB565, 1 RGB332) | the pixels follow at ports 8-15, row by row |

After the submit, wait for status bit 3 (room), write the next 640 bytes or the
rest if that is less, and repeat until all w*h*2 (or w*h) bytes are written.
Then wait for the reply as usual. It holds the CRC16 of all pixel bytes LE16 and
the number of frames that had to be sent twice LE16. The block must lie fully
on the screen. After an error the card takes the remaining bytes and drops
them. A RESET (3 = 1) ends a block early; wait until busy is clear. The card also gives
up after 5 seconds without data. `pg_block` in `tools/pgfx_dos.h` is the client.

On the wires each 640 bytes are one longer frame: a normal packet with opcode
0E (the BLOCK payload, 0, offset LE32, count LE16), the bytes padded to a word,
and a word with their CRC16 and its complement. The PicoGUS fills one buffer
from the bus while it sends the other, and repeats a damaged frame.

Response status: 00 success; 01 bad packet; 02 bad opcode; 03 bad length; 04 out-of-range coordinates; 05 bad firmware image; 06 flash write failed; F0 transport failure.

## Commands the PicoGUS answers itself

Opcodes F0 and up never go to the daughter, so they work with no daughter connected.

| Opcode | Payload | Effect |
|---|---|---|
| F0 HOST_INFO | empty | response: PicoGUS firmware build LE16, link speed |
| F1 FW_BEGIN | size, CRC32 LE32 | start an update; the image is collected in RAM |
| F2 FW_DATA | offset LE32; 1..22 bytes | one part of the image; repeating a part is harmless |
| F3 FW_WRITE | empty | check size, CRC32, vectors and the PicoGFX marker, write and verify the flash, restart after the reply is read |

`tools/pgflash.c` is the client. Nothing in flash changes before F3 has accepted
the image. Losing power during the write itself needs a USB flash with BOOTSEL.

## Bandwidth target

A command is two 32-byte frames, 512 clocks: about 0.5 ms at 1 MHz and 0.06 ms at 8.3 MHz, plus drawing and the ISA accesses. One CLEAR or RECT covers large pixel regions locally; PIXELS565 carries only 11 pixels per command, so use BLOCK for pictures. There the ISA bus is the limit. At 20 MHz the raw line capacity is 2.5 MB/s; a full 320x240x16bpp frame at 60 Hz is 9.22 MB/s before framing, so command rendering and dirty-region uploads remain important. True VGA compatibility requires a new ISA memory-decode front end, not merely a faster serial link.
