/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pico/stdlib.h"
#include "hardware/sync.h"
#include "scanline.h"
#include "video.h"
#include "video_dma.h"
/* 16 bits for each pixel, twice 153600 bytes. Two output lines read the same row. No deadline-sensitive
 * buffer fills in an IRQ, no PIO resets in the middle of a frame. */
static gfx_out pictures[2][PGFX_W*PGFX_H] __attribute__((aligned(16)));
static unsigned newest;
gfx_out *gfx_video_newest(void){return pictures[newest];}
void gfx_video_refresh(const gfx_surface *s,unsigned y0,unsigned y1){
    gfx_vga_expand(pictures[newest],s,y0,y1);
    /* Tearing is possible while scanout is live. */
}
gfx_out *gfx_video_back(void){
    while(pgfx_video_dma_from()!=newest)tight_loop_contents();
    return pictures[newest^1];
}
uint32_t gfx_video_flip(void){
    __dmb();
    newest^=1;pgfx_video_dma_show(newest);
    const uint32_t t=time_us_32();
    const unsigned line=pgfx_video_dma_line();
    return t+(VGA_LINES*(1+(line>=VGA_VISIBLE))-line)*1017/32; /* 31.78 us a line; in the blank ones the next round has its rows already */
}
bool gfx_video_start(const gfx_surface *s){
    gfx_video_refresh(s,0,PGFX_H);
    return pgfx_video_dma_start(pictures[0],pictures[1]);
}
