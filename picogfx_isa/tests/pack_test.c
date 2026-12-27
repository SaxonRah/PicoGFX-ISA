/* SPDX-License-Identifier: GPL-2.0-or-later
 * common/pgfx_pack.h and pgfx_code.h against common/pgfx_screen.c: every packed picture must
 * arrive exactly, also when frames are repeated; damaged ones must do no harm. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "pgfx_code.h"
#include "pgfx_screen.h"
#include "scanline.h"
static gfx_packer k;
static gfx_coder kc;
static int coded;
static struct {uint32_t pre;gfx_surface s;uint32_t post;} g;
static struct {uint32_t pre,w[PGFX_W*PGFX_H],post;} o;
static gfx_screen v;
static uint8_t buf[PGFX_PACK_MAX],px[PGFX_W*PGFX_H];
static uint16_t pal[256];
static uint8_t run(uint32_t at,uint32_t len){
    uint32_t w[GFX_CHUNK_BYTES/4+1]={0}; /* and the CRC's place */
    unsigned n=len-at<GFX_CHUNK_BYTES?len-at:GFX_CHUNK_BYTES;
    for(unsigned i=0;i<n;i++)((uint8_t *)w)[i^3]=buf[at+i];
    return gfx_screen_run(&v,&g.s,o.w,w,n);
}
static uint32_t send(unsigned rows,unsigned stretch){
    uint32_t len=coded?gfx_code(&kc,buf,px,pal,rows,stretch):gfx_pack(&k,buf,px,pal,rows,stretch);
    assert(len<PGFX_PACK_MAX);
    for(uint32_t at=0;at<len;at+=GFX_CHUNK_BYTES){
        assert(!run(at,len));
        if(rand()%3==0)assert(!run(at,len));
    }
    assert(!memcmp(g.s.pix,px,rows*PGFX_W)&&!memcmp(v.pal,pal,sizeof pal));
    unsigned top=stretch?0:(PGFX_H-rows)/2;
    for(unsigned y=0;y<PGFX_H;y++)for(unsigned x=0;x<PGFX_W;x++){
        unsigned r=stretch?y*rows/PGFX_H:y-top;
        uint32_t c=stretch||(y>=top&&y<top+rows)?gfx_vga_color565(pal[px[r*PGFX_W+x]]):0;
        assert(o.w[y*PGFX_W+x]==(c|VGA_H|VGA_V));
    }
    assert(g.pre==1&&g.post==2&&o.pre==3&&o.post==4);
    return len;
}
static void pictures(void){
    unsigned rows=200;
    for(int t=0;t<400;t++){
        if(t%50==0){rows=t%100?240:200;if(t==150)rows=1;if(t==250)rows=137;}
        uint32_t end=rows*PGFX_W;
        switch(rand()%8){
            case 0:for(uint32_t i=0;i<end;i++)px[i]=(uint8_t)(rand()>>7);break;           /* noise */
            case 1:memset(px,rand()&255,end);break;
            case 2:for(uint32_t i=0;i<end;i++)px[i]=(uint8_t)(i%PGFX_W*7+i/PGFX_W/16);break;  /* rows alike */
            case 3:memmove(px,px+(rows>9?PGFX_W*9+5:3),end-(rows>9?PGFX_W*9+5:3));break;    /* scrolled */
            case 4:for(int i=0;i<256;i++)pal[i]=(uint16_t)rand();break;
            case 5:pal[rand()&255]^=0x1234;break;
            case 6:break;
            default:for(int n=rand()%200;n--;){uint32_t a=(uint32_t)rand()%end,m=(uint32_t)rand()%300;while(m--&&a<end)px[a++]=(uint8_t)(rand()&3);}
        }
        send(rows,(unsigned)(t/50)&1);
        if(rand()%20==0){ /* something else drew in between */
            static uint32_t before[PGFX_W*PGFX_H];memcpy(before,o.w,sizeof before);
            gfx_screen_leave(&v,&g.s);assert(!v.on);
            for(unsigned i=0;i<PGFX_W*PGFX_H;i++)assert((gfx_vga_color565(g.s.pix[i])|VGA_H|VGA_V)==before[i]);
            k.rows=kc.k.rows=0;
        }
    }
    send(rows,1);assert(send(rows,1)==0);
}
int main(void){
    g.pre=1;g.post=2;o.pre=3;o.post=4;
    pictures();
    coded=1;k.rows=0;pictures();
    unsigned bad=0,rows=200;
    for(int t=0;t<20000;t++){ /* anything at all: it stays inside its memory */
        for(int i=0;i<640;i++)buf[i]=(uint8_t)(rand()>>6);
        if(t&1){buf[0]=GFX_OP_SCREEN;buf[1]=(uint8_t)(1+rand()%240);buf[2]=(uint8_t)(rand()&1);}
        bad+=run(0,(uint32_t)(1+rand()%640))!=0;
        assert(g.pre==1&&g.post==2&&o.pre==3&&o.post==4);
    }
    assert(bad>1000);
    bad=0;
    for(int t=0;t<800;t++){ /* coded ones with a few wrong bits */
        for(uint32_t i=0;i<rows*PGFX_W;i++)if(rand()%9==0)px[i]=(uint8_t)(rand()%(1+t%256));
        kc.k.rows=0;
        uint32_t len=gfx_code(&kc,buf,px,pal,rows,1);
        for(int i=rand()%4;i>=0;i--)buf[(uint32_t)rand()%len]^=(uint8_t)(1<<rand()%8);
        for(uint32_t at=0;at<len;at+=GFX_CHUNK_BYTES)bad+=run(at,len)!=0;
        assert(g.pre==1&&g.post==2&&o.pre==3&&o.post==4);
    }
    assert(bad>400);
    puts("PASS: packed and coded pictures arrive exactly, repeated frames, damaged operations");
    return 0;
}
