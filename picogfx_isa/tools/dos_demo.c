/* Open Watcom DOS demonstration. Do not use on Windows protected mode.
 * Build: wcl -bt=dos -ms -ox dos_demo.c
 * Only run after assigning/validating this ISA I/O range.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include <conio.h>
#include <time.h>
#include <string.h>
#include "../common/port.h"
typedef unsigned char u8;
typedef unsigned short u16;
static u8 seq;
static u16 crc(const u8 *p,unsigned n) {
    u16 c=0xffff;unsigned i;
    while(n--){c^=(u16)*p++<<8;for(i=0;i<8;i++)c=(u16)((c<<1)^((c&0x8000)?0x1021:0));}
    return c;
}
static void u16put(u8 *p,u16 v){p[0]=(u8)v;p[1]=(u8)(v>>8);}
static int command(u8 op,const u8 *data,u8 n){
    u8 b[32];unsigned i;clock_t start;u8 status;
    if(n>26)return 0;
    memset(b,0,32);b[0]=0xa5;b[1]=op;b[2]=++seq;b[3]=n;
    if(n)memcpy(b+4,data,n);
    u16put(b+30,crc(b,30));
    if(inp(GFX_PORT+GFX_REG_STATUS)&GFX_ST_BUSY){puts("busy; reset both MCUs if persistent");return 0;}
    outp(GFX_PORT+GFX_REG_CONTROL,GFX_CTL_RESET);
    for(i=0;i<32;i++)outp(GFX_PORT+GFX_REG_DATA,b[i]);
    outp(GFX_PORT+GFX_REG_CONTROL,GFX_CTL_SUBMIT);
    start=clock();
    do {status=(u8)inp(GFX_PORT+GFX_REG_STATUS);
        if(status&GFX_ST_REPLY)break;
    } while(clock()-start<3*CLOCKS_PER_SEC);
    if(!(status&GFX_ST_REPLY)){puts("mailbox timeout");return 0;}
    for(i=0;i<32;i++)b[i]=(u8)inp(GFX_PORT+GFX_REG_DATA);
    outp(GFX_PORT+GFX_REG_CONTROL,GFX_CTL_ACK);
    if(b[0]!=0x5a||b[2]!=seq||b[3]>26||crc(b,30)!=(u16)(b[30]|((u16)b[31]<<8))){puts("invalid reply");return 0;}
    printf("op=%u status=%02x len=%u\n",op,b[1],b[3]);
    if(op==1 && b[1]==0 && b[3]>=7)printf("width=%u height=%u bpp=%u\n",b[5]+256u*b[6],b[7]+256u*b[8],b[9]);
    return b[1]==0;
}
int main(void){
    u8 b[14],c=3;
    if(inp(GFX_PORT+GFX_REG_ID)!=GFX_ID){puts("PicoGFX ID not found. Check selected port/window.");return 1;}
    if(!command(1,0,0)||!command(2,&c,1))return 1;
    u16put(b,32);u16put(b+2,24);u16put(b+4,256);u16put(b+6,192);b[8]=0xe0;
    if(!command(3,b,9))return 1;
    u16put(b,80);u16put(b+2,185);u16put(b+4,160);u16put(b+6,40);
    u16put(b+8,240);u16put(b+10,185);u16put(b+12,0x07e0);
    if(!command(9,b,14))return 1;
    puts("Expected: blue background, red rectangle, green triangle. Press a key for test pattern.");
    getch();return command(5,0,0)?0:1;
}
