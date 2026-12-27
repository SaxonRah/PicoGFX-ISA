# v0.2 mailbox and command stream

ISA I/O port default base 0x2A0, adjustable by GFX_PORT at host compile. 10-bit ISA decode means addresses with equal low 10 bits can alias. This is NOT the VGA I/O register model, and no memory aperture at A0000/B8000 exists.

| Offset | Access | Function |
|---|---|---|
| 0 | R | ID D2 |
| 1 | R | status bits: 0 busy, 1 reply available, 2 error |
| 2 | W/R | write next TX byte / read next RX byte |
| 3 | W | 1 reset local mailbox if idle/reply; 2 submit; 3 acknowledge reply |
| 4 | R | staged TX count or unread RX count |
| 5 | R | protocol version 02 |
| 6–7 | R | FF (reserved) |

Sequence: clear local mailbox, write exactly 32 bytes to data, submit, poll status until reply with a bounded timeout, read all 32 bytes, acknowledge. Busy state blocks another submit. RESET/ACK while busy does not abort a transfer. No bus wait state is held during daughter rendering. A reset of both MCUs is required after a truncated serial transaction in this prototype. Core 0 remains polled ISA port service; Core 1 deals with SPI.

## Packet (32 bytes, request and response)

| Byte(s) | Value |
|---|---|
| 0 | A5 request; 5A response |
| 1 | request opcode / response status |
| 2 | sequence byte (echoed) |
| 3 | payload length 0–26 |
| 4–29 | data padded with zeros |
| 30–31 | CRC16-CCITT-FALSE (poly 1021, init FFFF, no xor-out), little endian, bytes 0..29 |

SPI mode 0 MSB first. Host must check READY high, hold off 30 us (preload), perform one 32-byte transaction, wait READY low, then wait high to read response in next transaction (NOP). Daughter holds READY low >=2 ms in v0.5. The receiver aborts and re-arms after premature CS release, an extra clock, or a 100 ms edge/release timeout. A timeout is bounded (500 ms per ready wait). Status F0 is host-local link error, not a report of whether a timed-out command executed. No automatic retry of potentially executed commands.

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

LINE/TRI require every vertex to be within the frame. This avoids unbounded
raster work from malformed commands. RGB565 is red bits 15–11, green 10–5,
blue 4–0. Legacy opcodes 02–04 still accept RGB332 with red bits 7–5,
green 4–2 and blue 1–0 and expand them to RGB565. INFO now reports version
2 and 16 bpp; the frame format and CRC have not changed. Internal SRAM
surface: 320x240x16 = 153600 bytes. Writes are live and may visibly tear; no double buffering or frame synchronization yet.

Response status: 00 success; 01 bad packet; 02 bad opcode; 03 bad length; 04 out-of-range coordinates; F0 transport failure. A new protocol version will add larger bulk packets, absolute VRAM addressing, asynchronous queues, blit and frame present, and later ISA DMA.

## Bandwidth target

The v0.5 bring-up remains intentionally command-limited (bitbang <=50 kHz, 32-byte command + 32-byte reply transaction). One CLEAR or RECT covers large pixel regions locally; bulk uploads are intentionally slow. Later switch the host to PIO SPI with DMA (target 8–20 MHz only after signal-integrity testing), and introduce streamed DMA/bulk transfer with CRC verification. At 20 MHz the raw line capacity is 2.5 MB/s; a full 320x240x16bpp frame at 60 Hz is 9.22 MB/s before framing, so command rendering and dirty-region uploads remain important. True VGA compatibility requires a new ISA memory-decode front end, not merely a faster serial link.
