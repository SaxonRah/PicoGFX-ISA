/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PGFX_FRAMEPLAN_H
#define PGFX_FRAMEPLAN_H
#include "scanline.h"

#define PGFX_SCANOUT_PIXELS (PGFX_W*PGFX_H)
#define PGFX_DMA_BLOCKS (480u*2u+45u)

static inline void gfx_vga_expand(uint32_t *dst,const gfx_surface *s,unsigned y0,unsigned y1){
    for(unsigned i=y0*PGFX_W;i<y1*PGFX_W;i++)
        dst[i]=gfx_vga_color565(s->pix[i])|VGA_H|VGA_V;
}

/* Each of 480 visible output lines is two DMA blocks; each blank line one.
 * Reuse the same expanded source row twice and shared horizontal porches.
 * Callback receives a stable SRAM pointer and a nonzero word count. */
typedef void (*gfx_vga_span_fn)(const uint32_t *,unsigned);
static inline void gfx_vga_frame_plan(const uint32_t *visible,
        const uint32_t *blank_hi,const uint32_t *blank_lo,gfx_vga_span_fn emit){
    for(unsigned y=0;y<VGA_LINES;y++){
        if(y<480){
            emit(visible+(y>>1)*PGFX_W,PGFX_W);
            emit(blank_hi+PGFX_W,VGA_WORDS-PGFX_W);
        }else{
            emit((y==490||y==491)?blank_lo:blank_hi,VGA_WORDS);
        }
    }
}
#endif
