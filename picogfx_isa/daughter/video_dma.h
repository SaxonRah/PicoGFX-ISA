/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PGFX_VIDEO_DMA_H
#define PGFX_VIDEO_DMA_H
#include <stdbool.h>
#include "pgfx_protocol.h"
/* The monitor's signals without interrupts or refills by the CPU: five DMA channels and two PIO state machines.
 * It begins with the first of two pictures. */
bool pgfx_video_dma_start(const gfx_out *first,const gfx_out *second);
void pgfx_video_dma_show(unsigned picture); /* from the next round on, always a whole one */
unsigned pgfx_video_dma_from(void);         /* the picture whose rows are being read. For the other one: not again before _show */
unsigned pgfx_video_dma_line(void);         /* the one of the 525 that goes out now; 480 on are not visible */
#endif
