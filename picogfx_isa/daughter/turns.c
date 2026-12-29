/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pico/stdlib.h"
#include "hardware/sync.h"
#include <string.h>
#include "turns.h"
#include "pgfx_tri.h"
enum { FREE, PENDING, PACKET_WORDS=GFX_BYTES/4 };
static uint32_t frames[2][GFX_FRAME_WORDS]; /* core 1 fills one; core 0 has the other while PENDING */
static unsigned filling,work_frame,work_words;
static gfx_packet answer;                   /* of the last frame that core 0 drew */
static volatile uint32_t state=FREE;
static uint8_t late;                        /* that one had its answer before it was drawn */
static gfx_surface *surface;static gfx_screen *screen;static gfx_3d *space;
/* Triangles of the PC (pgfx_tri.h) wait in the PSRAM, so the PC does not have to while core 0 draws. Core 1 adds, core 0 takes; both only
 * count up. Anything else comes after them, and what was in frames[] before them. */
static volatile uint32_t added,taken,helped; /* helped: by core 1, which draws its rows of each: pgfx_tri.c */
static volatile uint8_t spoiled;            /* the status of one that was not good: goes into the next answer */
static volatile uint32_t ends_added,ends_taken; /* the same for parts that are not full: with them a picture ends */
static uint8_t told;static uint32_t told_to[5]; /* an error in the answer to this part of a block: when that is lost, the part comes again */
static int from_queue;                      /* core 0: what it draws */
static uint32_t since,cost;                 /* core 0: when it began with one, and what one takes on average, in 1/8 us */
static volatile uint32_t most=G3D_WAITING;  /* that may wait: the PicoGUS gives up after 0.5 s, so all of them have to be drawn sooner */
enum { WAITING_WORDS=G3D_WAITING_SIZE/G3D_WAITING/4 }; /* the last one is how many there are */
_Static_assert(GFX_FRAME_WORDS<WAITING_WORDS,"queue");
static uint32_t *waiting(uint32_t i){return (uint32_t *)(void *)(space->large+space->large_size-G3D_WAITING_SIZE+i%G3D_WAITING*4*WAITING_WORDS);}
static uint32_t clock_us(void){return time_us_32();}
void turns_start(gfx_surface *s,gfx_screen *v,gfx_3d *g){surface=s;screen=v;space=g;g->clock=clock_us;g3d_start(g);gfx_crc_start();}
int turns_help(void){
    if(helped==added)return 0;
    const uint32_t *w=waiting(helped);gfx_packet h;
    gfx_put_word(&h,4,w[4]);
    const int r=tri_other(space,screen,surface,w+PACKET_WORDS,gfx_u16(h.b+18));
    if(r>0){__dmb();helped=helped+1;}
    return r>=0;
}
static void help(void){if(!turns_help())g3d_help(space,screen,surface);tight_loop_contents();}
static uint32_t queued(void){const uint32_t a=added-taken,b=added-helped;return a>b?a:b;}
static void wait_free(void){while(state!=FREE||queued())help();}
/* Until there is room for one more. The PicoGUS gives up after 0.5 s, so this never waits for more than what fills it: when the ones that
 * wait turn out to be slow, one drawn is enough to take the next. And no more than two pictures wait, or what the player does comes late. */
static void wait_room(void){
    const uint32_t was=added-queued(),from=time_us_32();
    while(queued()>=G3D_WAITING||(queued()>=most&&added-queued()==was)||(ends_added-ends_taken>=2&&time_us_32()-from<300000))help();
}
uint32_t *turns_frame(void){return frames[filling];}
static void tell(uint8_t status,const uint32_t *w,unsigned words,gfx_packet *tx){
    gfx_packet_make(tx,GFX_RSP,status,(uint8_t)(w[0]>>8),NULL,0);
    told=words>PACKET_WORDS?status:0;
    memcpy(told_to,w+1,16);told_to[4]=w[words-1]; /* the place and the sum: only its number is another then */
}
/* Both cores have to come to the same end with it, so what one of them would refuse at once does not go there. */
static int good_part(const uint32_t *w){
    gfx_packet h;
    for(unsigned i=1;i<5;i++)gfx_put_word(&h,i,w[i]);
    const unsigned n=gfx_u16(h.b+18);
    return !(n&3)&&n>=8&&g3d_room(space,gfx_u32(h.b+4),gfx_block_bytes(h.b+4));
}
void turns_take(unsigned words,gfx_packet *tx){
    const uint32_t *w=frames[filling];
    gfx_packet p;
    int early=0;
    if(words==PACKET_WORDS){
        for(unsigned i=0;i<PACKET_WORDS;i++)gfx_put_word(&p,i,w[i]);
        if(p.b[1]==GFX_NOP&&gfx_packet_valid(&p,GFX_REQ)){ /* only fetches an answer: do not wait for core 0 */
            gfx_packet_make(tx,GFX_RSP,GFX_OK,p.b[2],NULL,0);
            /* The answer to the camera is out: help with its picture before READY lets the next frame in. */
            while(__atomic_load_n(&space->drawing,__ATOMIC_ACQUIRE)&&!(space->how&G3D_LATE)){g3d_help(space,screen,surface);tight_loop_contents();}
            return;
        }
    }else early=gfx_chunk_early(w,words,tx);
    if(told){
        if(words>PACKET_WORDS&&!memcmp(told_to,w+1,16)&&told_to[4]==w[words-1]){tell(told,w,words,tx);return;}
        if(early||(words==PACKET_WORDS&&gfx_packet_valid(&p,GFX_REQ)))told=0; /* it went on; a damaged one says nothing */
    }
    if(words>PACKET_WORDS&&!early&&!late&&(uint8_t)(w[3]>>24)==GFX_MEMORY&&((uint8_t)w[1]==G3D_LIST>>24||(uint8_t)w[1]==G3D_OVER>>24||(uint8_t)w[1]==G3D_FX>>24||(uint8_t)w[1]==G3D_SHORT>>24)&&space->on){
        /* The list of the next picture, or what lies over it. One that has been drawn needs it no more, so this core
         * takes it while the other waits for the monitor and shows that one. */
        unsigned y0,y1;
        wait_free();
        while(__atomic_load_n(&space->drawing,__ATOMIC_ACQUIRE)){g3d_help(space,screen,surface);tight_loop_contents();}
        gfx_execute_chunk(surface,screen,space,NULL,w,words,tx,&y0,&y1);
        return;
    }
    const int stream=early&&(uint8_t)(w[3]>>24)==GFX_MEMORY&&(uint8_t)w[1]==G3D_STREAM>>24;
    if(stream&&late){ /* the one before has to be drawn first, and good */
        wait_free();
        __dmb();
        if(answer.b[1]==GFX_OK)late=0;
    }
    if(stream&&!late&&space->tri&&g3d_free(space)&&good_part(w)){
        wait_room();
        if(!spoiled){
            uint32_t *to=waiting(added);
            memcpy(to,w,4*words);to[WAITING_WORDS-1]=words;
            __dmb();
            if(words<GFX_FRAME_WORDS)ends_added=ends_added+1;
            added=added+1;
            return;
        }
    }
    if(words==PACKET_WORDS){ /* the answer has to come in time, so rather none yet */
        const uint32_t from=time_us_32();
        while((state!=FREE||queued())&&time_us_32()-from<250000)help();
        if(queued()){gfx_packet_make(tx,GFX_RSP,GFX_BUSY,(uint8_t)(w[0]>>8),NULL,0);return;}
    }
    wait_free();
    __dmb();
    if(spoiled){
        tell(spoiled,w,words,tx);
        spoiled=0;late=0;
        return;
    }
    if(late&&answer.b[1]!=GFX_OK){ /* the frame before was not good after all */
        tell(answer.b[1],w,words,tx);
        late=0;
        return;
    }
    late=(uint8_t)early;
    work_frame=filling;work_words=words;
    __dmb();state=PENDING;
    if(early){filling^=1;return;}
    wait_free();
    __dmb();*tx=answer;
    if(words>PACKET_WORDS&&answer.b[1]!=GFX_OK&&answer.b[1]!=GFX_BAD_PACKET)tell(answer.b[1],w,words,tx);
}
int turns_work(gfx_surface *s,gfx_screen *v,gfx_3d *g,gfx_out *out,gfx_packet *rq,gfx_packet *rsp,unsigned *y0,unsigned *y1){
    if(state!=PENDING&&added==taken)return 0;
    __dmb();
    from_queue=state!=PENDING;
    if(from_queue)since=time_us_32();
    g->share.two=(uint32_t)from_queue;
    const uint32_t *w=from_queue?waiting(taken):frames[work_frame];
    const unsigned words=from_queue?w[WAITING_WORDS-1]:work_words;
    *y0=*y1=0;
    for(unsigned i=0;i<PACKET_WORDS;i++)gfx_put_word(rq,i,w[i]);
    if(words==PACKET_WORDS){
        uint8_t op=rq->b[1];
        if(op>=GFX_3D_SCENE&&op<=GFX_TRI_COUNT&&gfx_packet_valid(rq,GFX_REQ)){
            uint8_t reply[GFX_PAYLOAD]={0},n=0;
            uint32_t t=time_us_32();
            uint8_t status=g3d_command(g,v,s,op,rq->b+4,rq->b[3],reply,&n);
            if(op==GFX_3D_MEMORY)gfx_put32(reply+4,time_us_32()-t);
            gfx_packet_make(rsp,GFX_RSP,status,rq->b[2],reply,n);
            return 1;
        }
        int all=0;
        gfx_dirty_rows(rq,y0,y1);
        if(*y1>*y0){all=g3d_leave(g,s);gfx_screen_leave(v,s);} /* it draws */
        *y0=*y1=0;
        gfx_execute(s,rq,rsp);
        if(rsp->b[1]==GFX_OK)gfx_dirty_rows(rq,y0,y1);
        if(all){*y0=0;*y1=PGFX_H;}
    }else gfx_execute_chunk(s,v,g,out,w,words,rsp,y0,y1);
    return 1;
}
void turns_done(const gfx_packet *rsp){
    if(from_queue){
        if(rsp->b[1]!=GFX_OK)spoiled=rsp->b[1];
        cost+=time_us_32()-since-cost/8;
        const uint32_t n=1000000/(cost+1);  /* twice the average, 0.25 s */
        most=n<1?1:n>G3D_WAITING?G3D_WAITING:n;
        if(waiting(taken)[WAITING_WORDS-1]<GFX_FRAME_WORDS)ends_taken=ends_taken+1;
        __dmb();taken=taken+1;
        return;
    }
    answer=*rsp;
    __dmb();state=FREE;
}
