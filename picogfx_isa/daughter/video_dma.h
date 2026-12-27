/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PGFX_VIDEO_DMA_H
#define PGFX_VIDEO_DMA_H
#include <stdbool.h>
#include <stdint.h>
/* Initialize disabled PIO and claim three DMA channels. Schedule a repeating
 * stream of SRAM blocks, then start once. No line interrupts or CPU refills. */
void pgfx_video_dma_init(void);
void pgfx_video_dma_add(const uint32_t *words,unsigned count);
bool pgfx_video_dma_start(void);
#endif
