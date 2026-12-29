/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef GFX_SCANLINE_H
#define GFX_SCANLINE_H
#include "pgfx_protocol.h"
#define VGA_LINES 525u
#define VGA_PIXEL_HZ 25175000u
#define VGA_H (1u<<16)
#define VGA_V (1u<<17)
/* Conventional RGB565 to the Demo Base's R5 gap G5 B5 wiring.
 * The green low bit (bit 5) is dropped; GP5 is SD_CLK, not video. */
static inline uint32_t gfx_vga_color565(uint16_t c){
    return ((uint32_t)c>>11)|((uint32_t)c&0x07c0u)|(((uint32_t)c&31u)<<11);
}
static inline void gfx_vga_expand(gfx_out *dst,const gfx_surface *s,unsigned y0,unsigned y1){
    for(unsigned i=y0*PGFX_W;i<y1*PGFX_W;i++)dst[i]=(gfx_out)gfx_vga_color565(s->pix[i]);
}
/* What the program gfx_sync (daughter/video.pio) gets for a line: 480 visible ones, 10, 2 with VSYNC, 33. Both syncs are low. */
enum { VGA_VISIBLE=480, VGA_IRQ_SET_4=0xc004, VGA_NOP=0xa042 };
static inline uint32_t gfx_vga_sync(unsigned line){
    const uint32_t v=line==490||line==491?0:2;
    return (line<VGA_VISIBLE?VGA_IRQ_SET_4:VGA_NOP)|(v|1)<<16|v<<18|(v|1)<<20;
}
#endif
