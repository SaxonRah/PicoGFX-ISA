/* SPDX-License-Identifier: GPL-2.0-or-later
 * The PicoGFX mailbox from DOS, for the programs in this folder (Open Watcom).
 * Only run these after assigning this ISA I/O range. */
#ifndef PGFX_DOS_H
#define PGFX_DOS_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <conio.h>
#include <time.h>
#include "../common/port.h"
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;
enum { PG_OK=0, PG_TIMEOUT=-1, PG_BAD_REPLY=-2, PG_BAD_DATA=-3 }; /* above 0: the card's status byte */
enum { OP_CLEAR565=6, OP_PIXELS565=11, OP_ECHO=12, OP_BLOCK=13, OP_HOST_INFO=0xf0, OP_FW_BEGIN=0xf1, OP_FW_DATA=0xf2, OP_FW_WRITE=0xf3 };
/* Every access to the card. A program can have its own, before it includes this: see quake/card.c. */
#ifndef PG_IN
#define PG_IN(port) inp(port)
#define PG_OUT(port,v) outp(port,v)
#define PG_OUTW(port,v) outpw(port,v)
#define PG_OUTSD(port,p,n) pg_outsd(port,p,n)
#endif
static FILE *pg_log;
static u8 pg_seq,pg_reply[26],pg_reply_len;
static u16 pg_table[256];

#ifndef PG_NO_SAY
static void say(const char *f,...){
    va_list a;
    va_start(a,f);vprintf(f,a);va_end(a);fflush(stdout);
    if(pg_log){va_start(a,f);vfprintf(pg_log,f,a);va_end(a);fflush(pg_log);}
}
#endif
static u16 pg_crc(const u8 *p,unsigned n){
    u16 c=0xffff;
    while(n--)c=(u16)((c<<8)^pg_table[(u8)((c>>8)^*p++)]);
    return c;
}
static void put16(u8 *p,u16 v){p[0]=(u8)v;p[1]=(u8)(v>>8);}
static void put32(u8 *p,u32 v){put16(p,(u16)v);put16(p+2,(u16)(v>>16));}
static u16 get16(const u8 *p){return (u16)(p[0]|((u16)p[1]<<8));}
static int pg_reset(void){
    clock_t t=clock();
    PG_OUT(GFX_PORT+GFX_REG_CONTROL,GFX_CTL_RESET);
    while(PG_IN(GFX_PORT+GFX_REG_STATUS)&GFX_ST_BUSY){
        if(clock()-t>3*CLOCKS_PER_SEC)return 0;
        PG_OUT(GFX_PORT+GFX_REG_CONTROL,GFX_CTL_RESET);
    }
    return 1;
}
/* 1 if the card answers */
static int pg_open(void){
    unsigned i,k;u16 c;
    for(i=0;i<256;i++){c=(u16)(i<<8);for(k=0;k<8;k++)c=(u16)((c<<1)^((c&0x8000)?0x1021:0));pg_table[i]=c;}
    if(PG_IN(GFX_PORT+GFX_REG_ID)!=GFX_ID)return 0;
    pg_reset(); /* a program that was stopped may have left a block unfinished */
    return 1;
}
/* Between two looks at the status port: nothing, or loops for a while. In DOSBox-X a look takes 5 us of real
 * time and next to none of the PC's own, so a program that only looks makes the PC's clock and sound go slow. */
static u32 pg_rest;
#ifdef PG_OUTD
static int pg_ahead; /* DOSBox-X writes while the program goes on, see port.h */
#else
#define pg_ahead 0
#endif
static volatile u32 pg_loops;
static void pg_loop(u32 n){while(n--)pg_loops=n;}
/* Wait for one of these status bits; 0 after that many seconds. */
static u8 pg_wait(u8 bits,unsigned seconds){
    unsigned i;clock_t start=0;u8 st;
    for(i=1;;i++){
        st=(u8)PG_IN(GFX_PORT+GFX_REG_STATUS);
        if(st&bits)return st;
        if(pg_rest&&i>4)pg_loop(pg_rest);
        if(!(i&63)){
            if(!start)start=clock();
            else if(clock()-start>(clock_t)seconds*CLOCKS_PER_SEC)return 0;
        }
    }
}
static void pg_submit(u8 op,const u8 *data,u8 n){
    u8 b[32];unsigned i;
    memset(b,0,32);b[0]=0xa5;b[1]=op;b[2]=++pg_seq;b[3]=n;
    if(n)memcpy(b+4,data,n);
    put16(b+30,pg_crc(b,30));
    PG_OUT(GFX_PORT+GFX_REG_CONTROL,GFX_CTL_RESET);
    for(i=0;i<32;i++)PG_OUT(GFX_PORT+GFX_REG_DATA,b[i]);
    PG_OUT(GFX_PORT+GFX_REG_CONTROL,GFX_CTL_SUBMIT);
}
/* read_reply 0: only the error bit of the status port is looked at, which
 * saves half of the port accesses. */
static int pg_finish(int read_reply,unsigned seconds){
    u8 b[32],st=pg_wait(GFX_ST_REPLY,seconds);unsigned i;
    if(!st)return PG_TIMEOUT;
    if(!read_reply && !(st&GFX_ST_ERROR)){PG_OUT(GFX_PORT+GFX_REG_CONTROL,GFX_CTL_ACK);return PG_OK;}
    for(i=0;i<32;i++)b[i]=(u8)PG_IN(GFX_PORT+GFX_REG_DATA);
    PG_OUT(GFX_PORT+GFX_REG_CONTROL,GFX_CTL_ACK);
    if(b[0]!=0x5a||b[2]!=pg_seq||b[3]>26||pg_crc(b,30)!=get16(b+30))return PG_BAD_REPLY;
    pg_reply_len=b[3];memcpy(pg_reply,b+4,26);
    return b[1];
}
static int pg_command(u8 op,const u8 *data,u8 n,int read_reply,unsigned seconds){
    pg_submit(op,data,n);
    return pg_finish(read_reply,seconds);
}
#if defined(__WATCOMC__)&&defined(__386__)
void pg_outsd(unsigned port,const void *p,unsigned dwords);
#pragma aux pg_outsd = "cld" "rep outsd" parm [edx] [esi] [ecx] modify [esi ecx];
static unsigned pg_386(void){return 1;}
#elif defined(__WATCOMC__)
void pg_outsd(unsigned port,const void *p,unsigned dwords);
#pragma aux pg_outsd = ".386" "cld" "rep outsd" parm [dx] [si] [cx] modify [si cx];
/* not 0: a 386 or later, which has OUTSD */
unsigned pg_386(void);
#pragma aux pg_386 = \
    "pushf" "pop ax" "mov cx,ax" "and ah,0fh" "push ax" "popf" "pushf" "pop ax" \
    "and ah,0f0h" "cmp ah,0f0h" "mov ax,0" "je done" \
    "mov ax,cx" "or ah,70h" "push ax" "popf" "pushf" "pop ax" "and ax,7000h" \
    "done: push cx" "popf" value [ax] modify [cx];
#endif
/* Bytes for the block ports, as few accesses as the CPU can: a 32-bit or 16-bit
 * write reaches the card as single bytes, in order. */
static void pg_bulk(const u8 *p,unsigned n){
    static int big=-1;
    unsigned i;
    if(big<0)big=pg_386()!=0;
    if(big&&n>=4){PG_OUTSD(GFX_PORT+GFX_REG_BULK,p,n/4);p+=n&~3u;n&=3;}
    for(i=0;i+1<n;i+=2)PG_OUTW(GFX_PORT+GFX_REG_BULK,get16(p+i));
    if(n&1)PG_OUT(GFX_PORT+GFX_REG_BULK,p[n-1]);
}
/* A block of pixels. fill() writes bytes at..at+n-1 of it to buf. */
#define PG_CHUNK 640u
static unsigned pg_again; /* frames that the PicoGUS had to send twice */
static u16 pg_sum; /* of what pg_stream_out sent */
/* All but the answer: PG_OK, and pg_stream_end() has to come before anything else is sent. The card works meanwhile. */
#ifdef PG_OUTD
static void pg_then(unsigned bits,unsigned bad){PG_OUTD(GFX_PORT+GFX_REG_THEN,(u32)(GFX_PORT+GFX_REG_STATUS)<<16|bad<<8|bits);}
#endif
static int pg_stream_out(const u8 *d,u32 total,void (*fill)(u8 *buf,u32 at,unsigned n)){
    static u8 buf[PG_CHUNK];
    u16 crc=0xffff;u32 at;unsigned n,i;int r;
    pg_submit(OP_BLOCK,d,9);
    for(at=0;at<total;at+=n){
        n=total-at<PG_CHUNK?(unsigned)(total-at):PG_CHUNK;
        fill(buf,at,n);
        for(i=0;i<n;i++)crc=(u16)((crc<<8)^pg_table[(u8)((crc>>8)^buf[i])]);
#ifdef PG_OUTD
        if(pg_ahead){pg_then(GFX_ST_ROOM|GFX_ST_REPLY,GFX_ST_REPLY);pg_bulk(buf,n);continue;}
#endif
        r=pg_wait(GFX_ST_ROOM|GFX_ST_REPLY,3);
        if(!r){pg_reset();return PG_TIMEOUT;}
        if(r&GFX_ST_REPLY)break; /* refused */
        pg_bulk(buf,n);
    }
    pg_sum=crc;
    return PG_OK;
}
static int pg_stream_end(void){
    const int r=pg_finish(1,3);
    if(r==PG_TIMEOUT)pg_reset();
    if(r!=PG_OK)return r;
    pg_again=get16(pg_reply+2);
    return get16(pg_reply)==pg_sum?PG_OK:PG_BAD_DATA;
}
static int pg_stream(const u8 *d,u32 total,void (*fill)(u8 *buf,u32 at,unsigned n)){
    const int r=pg_stream_out(d,total,fill);
    return r==PG_OK?pg_stream_end():r;
}
static int pg_block(u16 x,u16 y,u16 w,u16 h,u8 format,void (*fill)(u8 *buf,u32 at,unsigned n)){
    u8 d[9];
    put16(d,x);put16(d+2,y);put16(d+4,w);put16(d+6,h);d[8]=format;
    return pg_stream(d,(u32)w*h*(format?1:2),fill);
}
/* A packed picture for the 256-color screen (common/pgfx_pack.h makes them). */
static int pg_packed(u32 total,void (*fill)(u8 *buf,u32 at,unsigned n)){
    u8 d[9];
    memset(d,0,9);put32(d,total);d[8]=2;
    return pg_stream(d,total,fill);
}
/* the PicoGUS firmware's build number; 0: older than build 3, which had none */
static u16 pg_host_build(void){
    return pg_command(OP_HOST_INFO,0,0,1,3)==PG_OK && pg_reply_len==4?get16(pg_reply):0;
}
#endif
