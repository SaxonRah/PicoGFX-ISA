/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef GFX_SCANLINE_H
#define GFX_SCANLINE_H
#include "pgfx_protocol.h"
#define VGA_WORDS 400u
#define VGA_LINES 525u
#define VGA_PIXEL_HZ 25175000u
#define VGA_H (1u<<16)
#define VGA_V (1u<<17)
/* Conventional RGB565 to the Demo Base's R5 gap G5 B5 wiring.
 * The green low bit (bit 5) is dropped; GP5 is SD_CLK, not video. */
static inline uint32_t gfx_vga_color565(uint16_t c){
    return ((uint32_t)c>>11)|((uint32_t)c&0x07c0u)|(((uint32_t)c&31u)<<11);
}
/* 320x240 framebuffer, pixel-doubled and line-doubled to 640x480.
 * RGB565 is converted to physical RGB555 and driven for two nominal pixels. */
static inline void gfx_scanline(uint32_t dst[VGA_WORDS],const gfx_surface *s,unsigned y){
    unsigned v=(y==490||y==491)?0:VGA_V;
    uint32_t blank=v|VGA_H,hs=v;
    if(y<480){
        /* The two RP2350 cores share SRAM. Read only complete aligned pixels.
         * Frame updates are live and may tear pending a future PRESENT API. */
        const volatile uint16_t *p=s->pix+(y>>1)*PGFX_W;
        for(unsigned i=0;i<320;i++)dst[i]=gfx_vga_color565(p[i])|VGA_H|VGA_V;
    } else for(unsigned i=0;i<320;i++)dst[i]=blank;
    for(unsigned i=320;i<328;i++)dst[i]=blank;
    for(unsigned i=328;i<376;i++)dst[i]=hs;
    for(unsigned i=376;i<400;i++)dst[i]=blank;
}
#endif
