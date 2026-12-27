/* SPDX-License-Identifier: GPL-2.0-or-later
 * The DOS client (tools/pgfx_dos.h), the real host/mailbox.c on a second
 * thread as core 1, and the real renderer with both of its cores (daughter/turns.c)
 * behind a link that damages frames. */
#include <assert.h>
#include <pthread.h>
#include "../tools/pgfx_dos.h"
#include "../host/mailbox.h"
#include "pgfx_code.h"
#include "../daughter/turns.h"
#include "../host/fw_update.h"
volatile uint32_t link_speed=6;
void bus_watch(void){}
static gfx_surface screen,want;
static gfx_screen indexed;
static uint32_t shown[PGFX_W*PGFX_H];
static gfx_packer packer;
static gfx_coder coder;
static volatile int stop,bad_every,dead;
static unsigned frames_sent;

uint32_t time_us_32(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint32_t)(t.tv_sec*1000000ll+t.tv_nsec/1000);}
unsigned inp(unsigned port){return port_read(port-GFX_PORT);}
void outp(unsigned port,unsigned v){port_write(port-GFX_PORT,(uint8_t)v);}
void outpw(unsigned port,unsigned v){outp(port,v&255);outp(port+1,v>>8);}
void pg_outsd(unsigned port,const void *p,unsigned n){
    const u8 *b=p;
    while(n--){for(unsigned i=0;i<4;i++)outp(port+i,b[i]);b+=4;}
}
unsigned pg_386(void){return 1;}
bool fw_command(const gfx_packet *q,gfx_packet *r){gfx_packet_make(r,GFX_RSP,GFX_OK,q->b[2],NULL,0);return false;}
void link_send(const uint32_t *f,unsigned n,uint8_t seq,gfx_packet *rsp){
    uint32_t *w=turns_frame();
    assert(n<=GFX_FRAME_WORDS);memcpy(w,f,n*4);
    frames_sent++;
    if(dead||(bad_every&&frames_sent%bad_every==1)){gfx_packet_make(rsp,GFX_RSP,GFX_LINK_ERROR,seq,NULL,0);return;}
    if(bad_every&&frames_sent%bad_every==0)w[rand()%n]^=1u<<(rand()&31);
    turns_take(n,rsp);
}
static void *draw(void *p){
    static gfx_surface before;
    while(!stop){
        unsigned y0,y1;gfx_packet q,r;
        int was=indexed.on;
        if(!was)before=screen;
        if(!turns_work(&screen,&indexed,shown,&q,&r,&y0,&y1))continue;
        if(!was&&!indexed.on)for(unsigned y=0;y<PGFX_H;y++)if(y<y0||y>=y1)assert(!memcmp(before.pix+y*PGFX_W,screen.pix+y*PGFX_W,PGFX_W*2));
        if(rand()%64==0)for(uint32_t t=time_us_32();time_us_32()-t<300;){} /* a slow one */
        turns_done(&r);
    }
    return p;
}
static void *core1(void *p){while(!stop)mailbox_work();return p;}
static u8 pixels[320*240*2];
static void fill(u8 *b,u32 at,unsigned n){memcpy(b,pixels+at,n);}
static uint16_t from332(u8 v){unsigned r=v>>5,g=(v>>2)&7,b=v&3;return (uint16_t)(((r<<2|r>>1)<<11)|((g<<3|g)<<5)|(b<<3|b<<1|b>>1));}
static void block(unsigned x,unsigned y,unsigned w,unsigned h,int fmt){
    for(unsigned i=0;i<w*h*2;i++)pixels[i]=(u8)(rand()>>5);
    for(unsigned i=0;i<w*h;i++)want.pix[(y+i/w)*320+x+i%w]=fmt?from332(pixels[i]):get16(pixels+2*i);
    int r=pg_block((u16)x,(u16)y,(u16)w,(u16)h,(u8)fmt,fill);
    if(r){printf("block %u,%u %ux%u format %d: %d\n",x,y,w,h,fmt,r);abort();}
    assert(!memcmp(&screen,&want,sizeof want));
}
static u8 pack_out[PGFX_PACK_MAX];
static void fill_packed(u8 *b,u32 at,unsigned n){memcpy(b,pack_out+at,n);}
static void packed(unsigned rows,int coded){
    static uint16_t pal[256];
    for(int n=rand()%4000;n--;)pixels[(unsigned)rand()%(rows*320)]=(u8)rand();
    pal[rand()&255]=(uint16_t)rand();
    if(coded)packer.rows=0;else coder.k.rows=0;
    u32 len=coded?gfx_code(&coder,pack_out,pixels,pal,rows,1):gfx_pack(&packer,pack_out,pixels,pal,rows,1);
    if(!len)return;
    int r=pg_packed(len,fill_packed);
    if(r){printf("packed %lu bytes: %d\n",(unsigned long)len,r);abort();}
    assert(!memcmp(screen.pix,pixels,rows*320)&&!memcmp(indexed.pal,pal,sizeof pal));
}
int main(void){
    pthread_t t,u;
    turns_start();
    pthread_create(&t,NULL,core1,NULL);
    pthread_create(&u,NULL,draw,NULL);
    assert(pg_open());
    assert(pg_command(1,0,0,1,3)==PG_OK&&pg_reply[0]==GFX_VERSION);
    block(0,0,320,240,0);block(0,0,320,240,1);block(319,239,1,1,1);block(5,7,3,1,1);block(0,100,319,3,0);
    for(int i=0;i<150;i++){
        unsigned w=1+(unsigned)rand()%320,h=1+(unsigned)rand()%(i%8?20:240);
        block((unsigned)rand()%(321-w),(unsigned)rand()%(241-h),w,h,i&1);
        assert(!pg_again);
    }
    bad_every=7;unsigned again=0;
    for(int i=0;i<20;i++){block(10,20,300,(unsigned)(20+i),i&1);again+=pg_again;}
    assert(again>20);bad_every=0;
    assert(pg_block(300,0,30,2,0,fill)==4);              /* over the right edge */
    assert(pg_block(0,0,5,0,0,fill)==3);                 /* empty */
    assert(pg_block(0,0,4,4,2,fill)==3);                 /* unknown format */
    dead=1;assert(pg_block(0,0,320,100,0,fill)==0xf0);dead=0;
    for(int i=0;i<120;i++)packed(i%60<30?200:240,i/10&1);
    bad_every=9;again=0;for(int i=0;i<60;i++){packed(200,i/10&1);again+=pg_again;}assert(again>5);bad_every=0;
    pack_out[0]=0x3f;assert(pg_packed(1,fill_packed)==2);
    assert(pg_packed(2000,fill_packed)==2); /* wrong in an early frame: a later answer says so */
    packed(200,1);packed(200,0);
    assert(pg_packed(0,fill_packed)==3);
    block(0,0,320,240,1); /* ends the 256-color screen */
    assert(!indexed.on);
    /* a program that stops in the middle of a block, and the next one */
    u8 d[9]={0};put16(d+4,320);put16(d+6,240);pg_submit(OP_BLOCK,d,9);
    assert(pg_wait(GFX_ST_ROOM,3));pg_outsd(GFX_PORT+8,pixels,50);
    assert(pg_open());block(0,0,320,240,0);
    /* a byte too few is a timeout, a byte without room an error */
    outp(GFX_PORT+8,1);assert(inp(GFX_PORT+1)&GFX_ST_ERROR);
    block(1,1,50,50,0);
    stop=1;pthread_join(t,NULL);pthread_join(u,NULL);
    puts("PASS: DOS client, mailbox and block transfer: random blocks, damaged frames, bad blocks, a stopped program");
    return 0;
}
