/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PICOGFX_PORT_H
#define PICOGFX_PORT_H
#ifndef GFX_PORT
#define GFX_PORT 0x2A0u
#endif
/* Offsets: 10-bit ISA decode, 8-byte range. Not a standard VGA aperture. */
#define GFX_REG_ID       0
#define GFX_REG_STATUS   1
#define GFX_REG_DATA     2
#define GFX_REG_CONTROL  3
#define GFX_REG_COUNT    4
#define GFX_REG_VERSION  5
#define GFX_ID           0xd2
#define GFX_ST_BUSY      1
#define GFX_ST_REPLY     2
#define GFX_ST_ERROR     4
#define GFX_CTL_RESET    1 /* local mailbox reset, not daughter reset */
#define GFX_CTL_SUBMIT   2
#define GFX_CTL_ACK      3
#endif
