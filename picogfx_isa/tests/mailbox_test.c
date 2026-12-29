/* SPDX-License-Identifier: GPL-2.0-or-later
 * The DOS client (tools/pgfx_dos.h), the real host/mailbox.c on a second
 * thread as core 1, and the real renderer with both of its cores (daughter/turns.c)
 * behind a link that damages frames. */
#include <assert.h>
#include <pthread.h>
#include "../tools/pgfx_dos.h"
#include "../host/mailbox.h"
#include "pgfx_code.h"
#include "pgfx_tri.h"
#include "../daughter/turns.h"
#include "../host/fw_update.h"
volatile uint32_t link_speed=6;
void bus_watch(void){}
static _Alignas(8) gfx_surface screen;static gfx_surface want;
static gfx_screen indexed;
static gfx_3d space;
static gfx_out shown[PGFX_W*PGFX_H];
static gfx_packer packer;
static gfx_coder coder;
static volatile int stop,bad_every,dead,lose_every;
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
    if(bad_every&&frames_sent%bad_every==0){
        if(n>GFX_BYTES/4&&rand()&1){unsigned i=(unsigned)rand()%(n-1);if(i<GFX_BYTES/4)i=GFX_BYTES/4;memmove(w+i,w+i+1,(n-1-i)*4);n--;} /* a word is lost */
        else w[rand()%n]^=1u<<(rand()&31);
    }
    turns_take(n,rsp);
    if(lose_every&&frames_sent%lose_every==0)gfx_packet_make(rsp,GFX_RSP,GFX_LINK_ERROR,seq,NULL,0); /* its answer is lost, so it comes again */
}
static void *draw(void *p){
    static gfx_surface before;
    while(!stop){
        unsigned y0,y1;gfx_packet q,r;
        int was=indexed.on||space.on;
        if(!was)before=screen;
        if(!turns_work(&screen,&indexed,&space,shown,&q,&r,&y0,&y1))continue;
        if(!was&&!indexed.on&&!space.on)for(unsigned y=0;y<PGFX_H;y++)if(y<y0||y>=y1)assert(!memcmp(before.pix+y*PGFX_W,screen.pix+y*PGFX_W,PGFX_W*2));
        if(rand()%64==0)for(uint32_t t=time_us_32();time_us_32()-t<300;){} /* a slow one */
        turns_done(&r);
        if(space.wanted){
            g3d_draw(&space,&indexed,&screen);g3d_show(&space,&indexed,&screen,shown,0);
            __atomic_fetch_add(&space.frames,1,__ATOMIC_SEQ_CST);
        }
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
/* A scene over the link, and many cameras one after the other: while core 1 waits it
 * draws too, and the picture must be the same as one that a single core draws. */
static void put_camera(u8 *p,unsigned i){
    memset(p,0,21);put32(p,(u32)((int)(i%9)-4)*65536);put32(p+4,110000);put32(p+8,(u32)((int)(i%7)-3)*65536);
    put16(p+12,(u16)(i*5003));put16(p+18,170);p[20]=1;
}
static void world(int big){ /* big: the scene in the large memory, its textures copied */
    static _Alignas(8) uint8_t large[2*G3D_PART+G3D_RESERVED];
    space.large=large;space.large_size=sizeof large;
    static u8 room[G3D_SCENE_MAX];static _Alignas(8) gfx_surface one;static gfx_screen v;static gfx_3d g;
    static uint32_t w[G3D_SCENE_MAX/4];unsigned again=0,bad=bad_every;
    FILE *f=fopen("../demo/PGROOM.DAT","rb");assert(f);
    unsigned n=(unsigned)fread(room,1,sizeof room,f);uint8_t p[26],r[26],m;fclose(f);
    memcpy(pixels,room,n);
    for(unsigned i=0;i<n;i++)((u8 *)w)[i^3]=room[i];
    assert(!g3d_write(&g,&v,&one,0,w,n));put32(p,n);assert(!g3d_command(&g,&v,&one,GFX_3D_SCENE,p,4,r,&m));
    assert(pg_block(0,big?256:0,(u16)n,1,3,fill)==PG_OK);again=pg_again;if(bad)assert(again>5);
    bad_every=0;
    put32(p,n);put32(p+4,G3D_LARGE);p[8]=G3D_KEEP|(big>1?G3D_FORGET:0);assert(pg_command(15,p,big?9:4,1,3)==PG_OK);
    if(!big){ /* the check of the large memory, which this scene is not in */
        u8 d[5]={2};put32(d+1,G3D_PART);assert(pg_command(18,d,5,1,3)==PG_OK&&pg_reply_len==12&&get16(pg_reply+2)==sizeof large>>16&&!get16(pg_reply+8));
        assert(pg_command(17,p,21,1,3)==5);put32(p,n);assert(pg_command(15,p,4,1,3)==PG_OK);
    }
    packer.rows=coder.k.rows=0; /* the 256-color screen is gone */
    for(unsigned i=0;i<150;i++){
        put_camera(p,i);assert(pg_command(17,p,21,1,3)==PG_OK&&pg_reply_len==26&&get16(pg_reply)==i);
        if(i%10)continue;
        assert(pg_command(16,p,3,1,3)==3); /* answered after the picture is done */
        assert(!g3d_command(&g,&v,&one,GFX_3D_CAMERA,p,21,r,&m));g3d_draw(&g,&v,&one);
        assert(!memcmp(screen.pix,one.pix,320*240));
    }
}
/* Triangles of the PC, which wait in the large memory while the other core draws: the pictures are those of a card that draws each part as it
 * comes, and a wrong command is reported by a later answer. */
static struct { gfx_out pic[2][PGFX_W*PGFX_H];unsigned shown; } far_side,here;
static gfx_out *far_swap(int show){far_side.shown^=show!=0;return far_side.pic[far_side.shown^1];}
static gfx_out *here_swap(int show){here.shown^=show!=0;return here.pic[here.shown^1];}
static uint32_t parts[16*160]; /* u32 of pgfx_dos.h can have 8 bytes here */
static void fill_parts(u8 *b,u32 at,unsigned n){memcpy(b,(u8 *)parts+at,n);}
static void triangles(void){
    static _Alignas(8) uint8_t large[1<<20],mine[1<<20];static _Alignas(8) gfx_surface one;static gfx_screen v;static gfx_3d g;static u32 number;
    space.large=large;space.large_size=sizeof large;space.swap=far_swap;
    g3d_start(&g);g.large=mine;g.large_size=sizeof mine;g.swap=here_swap;
    memset(&far_side,0,sizeof far_side);memset(&here,0,sizeof here);
    int waits=0,wrong=0;number+=1000;
    for(int t=0;t<400;t++){
        const unsigned n=1+(unsigned)rand()%16,spoil=t%50==49?1+(unsigned)rand()%n:0;
        memset(parts,0,sizeof parts);
        for(unsigned k=0;k<n;k++){
            uint32_t *p=parts+160*k,used=0;
            p[used++]=++number;
            if(!k){p[used++]=TRI_STATE;p[used++]=TRI_COLOR|TRI_ANY;p[used++]=0;p[used++]=0;p[used++]=0;p[used++]=320|240ul<<16;p[used++]=TRI_CLEAR|3<<8;p[used++]=0;}
            for(int i=0;i<10;i++){
                p[used++]=TRI_CORNERS|3<<8;
                for(int j=0;j<3;j++){
                    tri_corner c={(int16_t)(rand()%5120),(int16_t)(rand()%3840),0,0,0,0,0xff000000u|(uint32_t)rand()};
                    memcpy(p+used,&c,16);used+=4;
                }
                p[used++]=TRI_FAN|3<<8;
            }
            if(k==n-1)p[used++]=TRI_SWAP;
            p[used]=spoil==k+1?100:TRI_END;
            uint32_t w[160];
            for(int i=0;i<160;i++)w[i]=__builtin_bswap32(p[i]);
            const uint8_t r=g3d_write(&g,&v,&one,G3D_STREAM,w,640);
            assert(!r==(spoil!=k+1));
        }
        u8 d[9];put32(d,G3D_STREAM);put32(d+4,640*n);put16(d+4,(u16)(640*n));put16(d+6,1);d[8]=3;
        if(waits){const int r=pg_stream_end();wrong+=r!=PG_OK;}
        assert(pg_stream_out(d,640*n,fill_parts)==PG_OK);waits=1;
        if(spoil||t%10==9){
            int r=pg_stream_end();waits=0;
            const u8 again=0;
            const int first=r,bad=bad_every,lose=lose_every;bad_every=lose_every=0; /* only the parts of a block are sent again */
            r|=pg_command(GFX_TRI_COUNT,&again,1,1,3); /* after all that waited */
            if(!spoil!=!r){printf("triangles: block %d spoil %u: %d %d\n",t,spoil,first,r);abort();}
            if(spoil)assert(pg_command(GFX_TRI_COUNT,&again,1,1,3)==PG_OK);
            bad_every=bad;lose_every=lose;
            if(!spoil&&memcmp(far_side.pic[far_side.shown],here.pic[here.shown],sizeof here.pic[0])){printf("triangles: other pictures after block %d\n",t);abort();}
        }
    }
    assert(!wrong);
    space.swap=NULL;
}
int main(void){
    pthread_t t,u;
    setvbuf(stdout,NULL,_IONBF,0);
    turns_start(&screen,&indexed,&space);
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
    world(0);
    packed(200,1);world(1);assert(pg_block(0,0,4,4,4,fill)==3);
    { /* a drawing command after 3D starts on black */
        u8 d[10]={0};put16(d+4,2);put16(d+6,2);put16(d+8,0x1234);assert(pg_command(7,d,10,1,3)==PG_OK);
        assert(!space.on&&screen.pix[0]==0x1234&&!screen.pix[2]&&!screen.pix[76799]);memcpy(&want,&screen,sizeof want);
    }
    triangles();bad_every=11;triangles();bad_every=0;lose_every=5;triangles();lose_every=0;
    bad_every=7;world(2);bad_every=9;world(0);memset(&want,0,sizeof want);block(3,3,9,9,0);
    packed(200,1);packed(240,0);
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
    puts("PASS: DOS client, mailbox and block transfer: random blocks, damaged frames, bad blocks, a stopped program, 3D by both cores, triangles that wait");
    return 0;
}
