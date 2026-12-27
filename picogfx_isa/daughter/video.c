/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pico/stdlib.h"
#include "frameplan.h"
#include "video.h"
#include "video_dma.h"
/* One 32-bit word per unique visible pixel; two output lines reuse that row.
 * Porches and vertical blanking share static black waveforms. No deadline-
 * sensitive buffer fills in an IRQ, no PIO resets in the middle of a frame.
 * 307200 bytes expanded pixels + 153600 original RGB565 framebuffer. */
uint32_t gfx_video_words[PGFX_SCANOUT_PIXELS] __attribute__((aligned(16)));
static uint32_t blank[2][VGA_WORDS] __attribute__((aligned(16)));

void gfx_video_refresh(const gfx_surface *s,unsigned y0,unsigned y1){
    gfx_vga_expand(gfx_video_words,s,y0,y1);
    /* Tearing is possible while scanout is live. Sync bits never change. */
}

bool gfx_video_start(const gfx_surface *s){
    gfx_video_refresh(s,0,PGFX_H);
    gfx_scanline(blank[0],s,480);
    gfx_scanline(blank[1],s,490);
    pgfx_video_dma_init();
    gfx_vga_frame_plan(gfx_video_words,blank[0],blank[1],pgfx_video_dma_add);
    return pgfx_video_dma_start();
}
