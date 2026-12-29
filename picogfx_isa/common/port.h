/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PICOGFX_PORT_H
#define PICOGFX_PORT_H
#ifndef GFX_PORT
#define GFX_PORT 0x2A0u
#endif
/* Offsets: 10-bit ISA decode, 16-byte range. Not a standard VGA aperture. */
#define GFX_REG_ID       0
#define GFX_REG_STATUS   1
#define GFX_REG_DATA     2
#define GFX_REG_CONTROL  3
#define GFX_REG_COUNT    4
#define GFX_REG_VERSION  5
#define GFX_REG_SPEED    6 /* index into GFX_LINK_KHZ; 8.3 MHz after power-on */
#define GFX_REG_BULK     8 /* 8-15 all take the pixels of a GFX_BLOCK, so 16-bit writes work */
/* DOSBox-X with isa8888.cpp can write to the card while the program goes on. A 16-bit read here says so and turns it on; from the card
 * itself it gives something else. From then on all writes wait in line there, and a read comes after them. A 32-bit write to
 * GFX_REG_THEN is a wait in that line for one of some status bits: bits + bad bits * 256 + port * 65536. After a bad one, or 3 s,
 * all is dropped up to the next read. A 32-bit read there does not wait: the writes in line, and bit 31 if they are being dropped. */
#define GFX_REG_AHEAD    14
#define GFX_AHEAD        0xa888u
#define GFX_REG_THEN     12
#define GFX_PORTS        16
#define GFX_ID           0xd2
#define GFX_ST_BUSY      1
#define GFX_ST_REPLY     2
#define GFX_ST_ERROR     4
#define GFX_ST_ROOM      8 /* the next 640 bytes of the block, or its rest, may be written */
#define GFX_CTL_RESET    1 /* local mailbox reset, not daughter reset; ends a block */
#define GFX_CTL_SUBMIT   2
#define GFX_CTL_ACK      3
#define GFX_CTL_WATCH    4 /* from here on the PC looks at us at least once a second */
#define GFX_CTL_NO_WATCH 5
/* Clock of the wires to the daughter: 200 MHz / 4 / divider, whole dividers. */
#define GFX_LINK_DIV     {500,100,50,25,10,8,6,5,4,3}
#define GFX_LINK_KHZ     {100,500,1000,2000,5000,6250,8333,10000,12500,16667}
#define GFX_LINK_SPEEDS  10
#define GFX_LINK_DEFAULT 6
#endif
