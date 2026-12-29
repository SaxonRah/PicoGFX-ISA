# Mailbox and command stream (protocol version 22, firmware v0.32)

ISA I/O port default base 0x2A0, adjustable by GFX_PORT at host compile. 10-bit ISA decode means addresses with equal low 10 bits can alias. This is NOT the VGA I/O register model, and no memory aperture at A0000/B8000 exists.

| Offset | Access | Function |
|---|---|---|
| 0 | R | ID D2 |
| 1 | R | status bits: 0 busy, 1 reply available, 2 error, 3 room for block data |
| 2 | W/R | write next TX byte / read next RX byte |
| 3 | W | 1 reset local mailbox if idle/reply; 2 submit; 3 acknowledge reply |
| 4 | R | staged TX count or unread RX count |
| 5 | R | protocol version 05 |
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
5 and 16 bpp; the frame format and CRC have not changed. Internal SRAM
surface: 320x240x16 = 153600 bytes. Writes are live and may visibly tear; no double buffering or frame synchronization yet.

## Blocks of pixels

| Opcode | Payload | Effect |
|---|---|---|
| 0D BLOCK | x,y,w,h LE16; format u8 (0 RGB565, 1 RGB332, 2 packed) | the pixels follow at ports 8-15, row by row |

After the submit, wait for status bit 3 (room), write the next 640 bytes or the
rest if that is less, and repeat until all w*h*2 (or w*h) bytes are written.
Then wait for the reply as usual. It holds the CRC16 of all pixel bytes LE16 and
the number of frames that had to be sent twice LE16. The block must lie fully
on the screen. After an error the card takes the remaining bytes and drops
them. A RESET (3 = 1) ends a block early; wait until busy is clear. The card also gives
up after 5 seconds without data. `pg_block` in `tools/pgfx_dos.h` is the client.

## The 256-color screen and packed blocks (version 5)

BLOCK with format 2 carries operations instead of pixels; its payload is the
length in bytes LE32, four zeros and the format. They work on a second kind of
screen: 320 pixels wide, 1 to 240 rows, one byte per pixel and a palette. It
shares its memory with the RGB565 surface. The first packed block starts it, and
any other drawing command turns what it shows into RGB565 and ends it.

A block is cut into frames of 640 bytes, and each must hold whole operations and
start with SEEK, because a damaged frame is sent again. Fill up with END.
`common/pgfx_pack.h` makes them from a picture and what the card shows already.

| Byte | Operation |
|---|---|
| 00 | END, the rest of the frame is not looked at |
| 01 + LE24 | SEEK to this pixel (row * 320 + column) |
| 02 + rows, flags | SCREEN: start with this many rows, all black; flag 1 stretches them to 240, as a monitor does with 200 |
| 03 + first, count-1, RGB565 LE16 each | PALETTE |
| 04 | SHOW: everything again, after a PALETTE |
| 010nnnnn | SKIP n+1 pixels that stay as they are |
| 011nnnnn + low byte | SKIP n*256+low+1 |
| 100nnnnn + pixels | COPY n+1 |
| 101nnnnn + color | RUN of n+3 |
| 110nnnnn | ABOVE: n+2 pixels from the row above |
| 111nnnnn + distance LE16 | MATCH: n+4 pixels from this far back |

In the last three n = 31 means that one more byte follows, which is added (in RUN and
MATCH before the color or distance).

### Coded operations (version 6)

| Byte | Operation |
|---|---|
| 05 + code lengths | TABLE: three Huffman codes, for this frame and all later ones |
| 06 + bits | CODED: the rest of the frame is a stream of bits, the first bit on top |

TABLE has 449 lengths of a half byte each, the upper half first: 385 symbols (at most 12
bits), 32 classes for the rows back and 32 for the pixels back (at most 9 bits). A 0 is
followed by how many more zeros come. Codes of one length count up, the short ones first.

Symbols 0-255 are a pixel of that color. 256 + 32*what + class is SKIP (what 0, at least 1
pixel), RUN of the pixel before (1, at least 2), ABOVE (2, at least 1) or MATCH (3, at least
3); the class holds how many more. 384 ends the frame. A class c is the number c for c < 4,
otherwise (2 + c%2) << (c/2 - 1) plus as many more bits as that shift. A MATCH goes on with
the class of the rows back and its bits, then the class of the pixels back (0, 1, -1, 2,
-2...) and its bits. `common/pgfx_code.h` writes this and `common/pgfx_screen.c` reads it.

The daughter answers a part of a packed picture as soon as its checksum is right, except the
last one, and draws it while the next one comes in. If a part was wrong in another way, a
later answer of the same picture says so.

## 3D (version 7, the 8 MB from version 8, levels from version 9)

The scene goes to the card once. After that a picture is one CAMERA command, and one OBJECT
command for each thing that moves. The PicoGUS firmware does not change for this.

BLOCK with format 3 writes its w*h bytes to the 3D memory, 51200 bytes, at address
x + y*65536. The first one takes the memory of the RGB565 surface; the monitor keeps the old
picture until the first CAMERA. Any other drawing command ends 3D and starts on black.
Addresses from 01000000h on are in the 8 MB of PSRAM, if the card has found it.

| Opcode | Payload | Effect |
|---|---|---|
| 0F SCENE | length LE32 | checks the scene at address 0, takes its palette and first objects. 05 if it is damaged |
| 0F SCENE | length, address LE32; flags | the same at any address that is a multiple of 8 |
| 10 OBJECT | number, mesh, shown, 0; x, y, z LE32; yaw, pitch, roll LE16 | places one of 16 objects |
| 11 CAMERA | x, y, z LE32; yaw, pitch, roll LE16; focus LE16; flags; from version 9 also how many numbers of the list LE16, or nothing | draws a picture |
| 13 READ | what, first pixel LE32 | a part of the last picture |
| 12 MEMORY | empty, or what to do, place LE32 | the size of the PSRAM, or one step of a check of it |

Positions are signed, 65536 to a unit; x is right, y up, z ahead. Angles are 65536 to a turn.
Focus is the distance of the screen in pixels, 40 to 2000: 160 is a view of 90 degrees. Flag 1:
do not wait for the monitor, for measurements; the picture can tear. From version 10, only to compare:
flag 2, one core works out the walls; flag 4, the second core helps only while a command waits.

CAMERA is answered before the picture is drawn, and the next command waits until it is on the
monitor. So the PC can compute the next camera meanwhile, and never gets ahead by more than one.
The answer is about the picture before: how many have been drawn since SCENE LE32, how long
the drawing took and how long since the one before it, in microseconds LE32, how many triangles
it had and how many were left out because their memory was full, LE16, and how many bytes
of textures were copied for it LE32. From version 10 the answer is 26 bytes long, with three times in
microseconds LE16 at its end, all part of the drawing: working out the walls, their order and
textures, and waiting for the other core at the end. From version 11 the bytes of textures are LE16,
and the two bytes after them are such a time as well: working out the corners of the things.

A scene in the PSRAM uses the fast memory at address 0 for the light table and for textures, so
a scene that was there is gone. Flag 1 keeps the textures in use in the fast memory, 41 KB, each
only in the sizes that are visible (up to 62 KB from v0.12 on, less what the triangles of the picture need); what finds no room is read from the PSRAM, which gives the
same picture, only later. Without flag 1 all textures are read from the PSRAM. Flag 2, with flag
1, copies them again for every picture, to measure that.

A scene in the PSRAM can also have a level: walls with any number of corners up to 24, each with
its own texture, light and direction (`g3d_wall`). The card draws none of them by itself. For each
picture the PC writes a list of 16-bit wall numbers with BLOCK to address 02000000h, at most 1024,
and CAMERA says how many. FFFF and three more numbers move the walls after it, for a door. The
objects are drawn as well. About 700 walls fit in a picture; walls of a list that do not are left out,
so the near ones should come first.

From version 11 a level can have models too, for monsters and items (`g3d_model`): points that are in
another place in each frame, and small triangles between them, with one texture. After the walls'
offsets the scene then has the number of models and their offsets; 0 if there are none. In the list,
FFFE shows one: which model, which of its frames, light 0-255 (+ 256: held in front of the eye, so
that x, y and z start there), x, y, z in 1/256 units (held: 1/2048), yaw, pitch and roll. At most 48 in a picture. They
share the memory of a picture with the walls, which come first. The list can be sent as soon as the
picture before has been drawn, while that one waits for the monitor.

From version 13 something flat can lie over the picture, such as a status bar or a menu, in tiles of 8x8
pixels. BLOCK writes it to address 03000000h: first 16 bits LE for each of the 1200 places, 40 in a row:
which of the 8192 tiles that the card keeps, and in the upper two bits 0 for nothing there, 1 for some
pixels, 2 for all; then 256 colors, RGB565; from 2944 on the tiles, 64 bytes each, where a pixel of 255 is
not drawn. So a tile that the card has had before needs only its number. The scene must have been
written before. It stays until it is written again, also with another scene. CAMERA flag 8 draws it, and
flag 16 uses the colors there for everything. Where 16 rows from a multiple of 16 on are all covered, the
card does not draw what is behind. One more byte at the end of CAMERA, 8 to 120, is the row of what is
straight ahead, 120 if it is missing; below twice this row there are no walls. The last 527232 bytes of the
PSRAM are for this, and 95056 before them for what follows, so a scene cannot be there. (Version 12 had the tiles in place of their numbers.)

From version 14 a level can have things that change with time, which the card works out by itself. BLOCK
writes them to address 04000000h, all or a part (`g3d_fx`), and CAMERA flag 32 uses them: the time in ms;
up to 16 lights, each a place and a radius, that light walls near them; how bright each of 64 light styles
is, 66 for normal, where `style` and `share` of a wall say which one changes how much of its light; which
texture to use in place of each, for animated ones, and the same once more for the walls after FFFD in the
list, up to the next FFFF, such as a pressed button; and a ring of 256 bursts of dots for sparks, blood,
smoke and explosions. The PC sends a burst once, 32 bytes, and the card lets its dots fly, fall and fade, up
to 1500 in a picture. A texture with `how` 1 goes in waves with the time, for water and lava; 2 is a sky in
two layers, of which `front` is the one that is nearer. After the models the scene can have the number of
flat pictures and their offsets (`g3d_picture`), at most 1024 pixels wide and high. FFFC in the list shows
one, facing the camera: which one, x, y, z. A scene without all this is drawn as before.

From version 15 the card can find the walls of a level by itself. After the pictures the scene can have 1 and
the offset of a tree (`g3d_map`): planes with a box around all that is behind them, which walls are on
each, the leaves, the walls at each leaf, and which leaves can be seen from each, packed as in Quake's files.
A node comes after its parent, or the scene is refused. CAMERA flag 128 (only with 32) uses it. Then the list is at address
05000000h, up to 4096 numbers, and has only what is not in the tree: things and pictures as before, FFFB for a door
(x, y, z, its first wall, how many, + 32768 for their other textures), and FFFA for something new in `g3d_fx`
(where, how many numbers, those numbers), so that a picture takes one BLOCK and CAMERA. Up to 2560
walls can be found; how many fit in a picture has not changed. A wall with `style` 255 has its light after its corners
(`g3d_spots`): a value for each 16 texels both ways, for each of up to 4 light styles, and how sharp its shadows are (`rough`, 0-255). CAMERA flag 64 makes the picture sway,
as under water, but not what lies over it. Things that find no room in the fast memory are now kept in the PSRAM.

From version 16 the card draws what lies over the picture by itself, and chooses what of a level is in view.
FFF9 in the list at 05000000h, how many numbers, and then those: commands that draw over the picture, before it
is drawn. What they draw stays for the next pictures. The first number of each says what it does (`G3D_FLAT_FILL` and
the others in `common/pgfx_3d.h`): 1 fills a rectangle (color 255: nothing is there any more), 2 puts a picture
there, with or without its pixels of 255, and with other colors in place of 16-31 and 96-111 if wanted, 3 repeats a small
picture over a rectangle, 4 writes letters of 8x8 pixels, 5 makes three of four pixels black, 6 lets a picture come down
from above, such as Quake's console. The pictures and letters are in the memory from 0301 3780h on, a byte for a
pixel, up to 447488 bytes, at multiples of 8; BLOCK writes them there once. A command that reaches out of the screen or
of that memory ends the commands of this picture and counts as one thing left out. For CAMERA flag 128 no longer needs a level, so
a console can be shown before there is one.

`g3d_fx` now ends with a table of 256 places for what is somewhere in the level (`g3d_here`, 16 bytes): a model, walls
that move together, or a flat picture; which one, which frame, x, y, z, yaw, pitch, roll. How many are in use is in its
header; a place whose first byte is 0 is empty. The PC writes only what changes, with FFFA. For each picture the card leaves out what is
not in view, takes the near ones first, up to 48 models, and finds how bright each model is: the light of the floor
below it, with flicker, and the lights near it. The walls that move together are a last part of the scene, after the
tree: how many, then for each its first wall, how many, and the box around them (`g3d_group`).

From version 17 READ sends a finished picture back, to compare it: what 0 is 26 pixels as they were drawn, a byte
each, a number in the palette; 1 is 13 pixels as they went to the monitor, LE16, red in the lowest five bits, green in
bits 6 to 10, blue in 11 to 15, which also has the sway under water. Pixels count from 0 at the upper left, 320 in a
row. It is answered when the picture of the last CAMERA is done, and needs a scene.

Also from version 17 the light on models follows Quake's own rules: the fourth byte of a point of a model is the
direction it faces, a number in `common/pgfx_normals.h` (255: none), and the light always comes from the same side of the
level. Something held in front of the eye is placed in 1/2048 units and can be turned. A triangle that goes on behind
the eye is cut there. The lights near a wall light it from behind too, and do nothing to a wall with `style` 254.

MEMORY answers with the size of the PSRAM (0: none), the time in microseconds and the number of
wrong words, LE32. It works on 256 KB at a place counted from the start of the PSRAM: 0 writes a
pattern, 1 compares it, 2 and 3 do so with all bits the other way. SCENE is needed again after it.

`common/pgfx_3d.h` has the layout of a scene: points, triangles with a texture, a light level and
texture coordinates per point, meshes, objects, square 256-color textures of 8 to 256 pixels with
smaller copies for the distance, 32 light levels and a palette. `tests/make_room.c` writes one and
`tools/pgroom.c` shows it.

### Triangles from the PC (version 18, more in 19 and 20)

A block of format MEMORY to the address 06000000 is not kept but carried out: triangles for one picture in 16-bit color. It
needs no scene. All numbers are little endian, and each 640 bytes of a block stand alone: first a 32-bit number that differs from the
one before, as a frame can arrive twice, then whole commands. A command is a 32-bit number, what + n * 256 + more * 65536, and
what belongs to it:

| what | then | |
|---|---|---|
| 0 END | | the rest of the 640 bytes is not looked at |
| 1 STATE | 20 bytes | flags, texture, its size, limits, for all that follows |
| 2 CORNERS | n * 16 bytes | for the places more, more+1... of 256 (64 in version 18): x, y in 1/16 pixels, z, 1/w, s, t in 1/16 texels, color |
| 3 FAN | | n corners from place more on: triangles of the first and each two neighbors |
| 4 LIST | n * 3 bytes, filled up to 4 | places of the corners of n triangles |
| 5 CLEAR | 4 bytes, the color | n: 1 color, 2 Z, to more |
| 6 SWAP | | the picture goes to the monitor; n 1: drawing goes on in the same one |
| 7 UNPACK | 20 bytes | from version 19 on, as is all below: a texture of 8 bits a texel with a palette becomes one of 16 bits with its smaller sizes, in the PSRAM. n 1, from version 21 on: it stays at 8 bits and gets only its smaller sizes |
| 8 PICK | | another texture, its place and size in the 24 bits of n and more |
| 9 HAZE | 4 bytes, the color; n not 0: then 64 bytes | the color of the fog; from version 20 on also how much of it there is at each step of w. With TRI_TABLE in its STATE a triangle has its fog from there, and the PC sends only w |
| 10 BYTES | 4 bytes, then more * 4 | the place in the PSRAM, then what goes there |
| 11 COLORS | | from version 21 on, as are 12 and 13: 256 colors of 16 bits, their place / 512 in the 24 bits of n and more; for textures of 8 bits a texel, TRI_INDEXED in the size |
| 12 SKETCH | | as PICK, but the two largest sizes are not there yet |
| 13 PACK | more * 4 bytes | triangles, PICK, SKETCH and COLORS as a row of bits: what is new of a corner, as far as it differs from the last one. About 13 bytes a triangle where ONE takes 21 |
| 128 to 255 ONE | 0 to 40 bytes | a triangle: the lower 7 bits say which of its corners are new (12 bytes), only move in the texture (4) or are as before; the upper 24 bits are their places |

`common/pgfx_tri.h` has all bits, and the flags: which Z is drawn, depth as in a 3dfx card's W-buffer, fog, how to mix with what is there, clamping, back sides. Textures are
16 bits a texel, or 8 with COLORS, with smaller sizes behind the largest one, anywhere in the PSRAM, where MEMORY blocks or BYTES put them. The Z-buffer is in the
memory of the RGB565 surface. A block is answered as soon as it is there, before it is drawn. From version 20 on up to 64 parts of 640
bytes wait for that in the last 44 KB of the PSRAM, fewer if they take long to draw, so that all are drawn in about 0.25 s: the PicoGUS gives
up after 0.5. If one is wrong, a later answer says so. Any other command comes after all that wait.

Command 14 TRI_COUNT, one byte (1: then start again from 0), answers six LE32: pictures, triangles and pixels
drawn, microseconds of drawing, of waiting for the monitor, and the card's clock. `tools/pgfx_stream.h` is the PC's side.

## Blocks on the wires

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
