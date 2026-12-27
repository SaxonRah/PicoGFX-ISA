/* SPDX-License-Identifier: GPL-2.0-or-later
 * Whose turn it is on the daughter: core 1 receives frames, core 0 draws them.
 * A part of a packed picture gets its answer as soon as its checksum is right,
 * and is drawn while the next one comes in. */
#ifndef PGFX_TURNS_H
#define PGFX_TURNS_H
#include "pgfx_screen.h"
void turns_start(void);                      /* before the other core runs */
/* Core 1: where the next frame goes (GFX_FRAME_WORDS), and what to do with one
 * that has arrived. tx becomes the answer. */
uint32_t *turns_frame(void);
void turns_take(unsigned words,gfx_packet *tx);
/* Core 0: draws a frame if there is one, and returns 1. rq is its packet, rows
 * y0..y1-1 of the surface have changed. After it, turns_done. */
int turns_work(gfx_surface *s,gfx_screen *v,uint32_t *out,gfx_packet *rq,gfx_packet *rsp,unsigned *y0,unsigned *y1);
void turns_done(const gfx_packet *rsp);
#endif
