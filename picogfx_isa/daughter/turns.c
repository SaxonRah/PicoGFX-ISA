/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pico/stdlib.h"
#include "hardware/sync.h"
#include "turns.h"
enum { FREE, PENDING, PACKET_WORDS=GFX_BYTES/4 };
static uint32_t frames[2][GFX_FRAME_WORDS]; /* core 1 fills one; core 0 has the other while PENDING */
static unsigned filling,work_frame,work_words;
static gfx_packet answer;                   /* of the last frame that core 0 drew */
static volatile uint32_t state=FREE;
static uint8_t late;                        /* that one had its answer before it was drawn */
void turns_start(void){gfx_crc_start();}
uint32_t *turns_frame(void){return frames[filling];}
void turns_take(unsigned words,gfx_packet *tx){
    const uint32_t *w=frames[filling];
    gfx_packet p;
    int early=0;
    if(words==PACKET_WORDS){
        for(unsigned i=0;i<PACKET_WORDS;i++)gfx_put_word(&p,i,w[i]);
        if(p.b[1]==GFX_NOP&&gfx_packet_valid(&p,GFX_REQ)){ /* only fetches an answer: do not wait for core 0 */
            gfx_packet_make(tx,GFX_RSP,GFX_OK,p.b[2],NULL,0);
            return;
        }
    }else early=gfx_chunk_early(w,words,tx);
    while(state!=FREE)tight_loop_contents();
    __dmb();
    if(late&&answer.b[1]!=GFX_OK){ /* the frame before was not good after all */
        gfx_packet_make(tx,GFX_RSP,answer.b[1],(uint8_t)(w[0]>>8),NULL,0);
        late=0;
        return;
    }
    late=(uint8_t)early;
    work_frame=filling;work_words=words;
    __dmb();state=PENDING;
    if(early){filling^=1;return;}
    while(state!=FREE)tight_loop_contents();
    __dmb();*tx=answer;
}
int turns_work(gfx_surface *s,gfx_screen *v,uint32_t *out,gfx_packet *rq,gfx_packet *rsp,unsigned *y0,unsigned *y1){
    if(state!=PENDING)return 0;
    __dmb();
    const uint32_t *w=frames[work_frame];
    *y0=*y1=0;
    for(unsigned i=0;i<PACKET_WORDS;i++)gfx_put_word(rq,i,w[i]);
    if(work_words==PACKET_WORDS){
        gfx_dirty_rows(rq,y0,y1);
        if(*y1>*y0)gfx_screen_leave(v,s); /* it draws */
        *y0=*y1=0;
        gfx_execute(s,rq,rsp);
        if(rsp->b[1]==GFX_OK)gfx_dirty_rows(rq,y0,y1);
    }else gfx_execute_chunk(s,v,out,w,work_words,rsp,y0,y1);
    return 1;
}
void turns_done(const gfx_packet *rsp){
    answer=*rsp;
    __dmb();state=FREE;
}
