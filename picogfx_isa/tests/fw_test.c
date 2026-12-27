/* SPDX-License-Identifier: GPL-2.0-or-later
 * The real host/fw_update.c with a simulated flash chip. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../host/fw_update.c"
uint8_t mock_flash[128*1024];
static unsigned erases,bad_writes;
uint32_t time_us_32(void){return 0;}
void flash_range_erase(uint32_t at,size_t n){
    assert(at%4096==0&&n%4096==0&&at+n<=sizeof mock_flash);memset(mock_flash+at,0xff,n);erases++;
}
void flash_range_program(uint32_t at,const uint8_t *p,size_t n){
    assert(at%256==0&&n%256==0&&at+n<=sizeof mock_flash);
    for(size_t i=0;i<n;i++)mock_flash[at+i]&=p[i];
    if(bad_writes){bad_writes--;mock_flash[at+77]^=1;}
}
static uint8_t img[20000];
static gfx_packet req,rsp;
static bool cmd(uint8_t op,const uint8_t *d,uint8_t n,uint8_t want_status){
    gfx_packet_make(&req,GFX_REQ,op,9,d,n);
    bool r=fw_command(&req,&rsp);
    assert(gfx_packet_valid(&rsp,GFX_RSP)&&rsp.b[2]==9);
    if(rsp.b[1]!=want_status){printf("op %02x: %u\n",op,rsp.b[1]);abort();}
    return r;
}
static void p32(uint8_t *p,uint32_t v){gfx_put16(p,(uint16_t)v);gfx_put16(p+2,(uint16_t)(v>>16));}
static void send(uint32_t n,uint32_t crc,uint32_t upto){
    uint8_t d[26];p32(d,n);p32(d+4,crc);cmd(GFX_FW_BEGIN,d,8,GFX_OK);
    for(uint32_t at=0;at<upto;at+=22){
        uint32_t k=upto-at<22?upto-at:22;p32(d,at);memcpy(d+4,img+at,k);
        cmd(GFX_FW_DATA,d,(uint8_t)(k+4),GFX_OK);
        if(at%7==0)cmd(GFX_FW_DATA,d,(uint8_t)(k+4),GFX_OK); /* a repeated packet */
    }
}
int main(void){
    uint8_t d[26]={0};
    for(unsigned i=0;i<sizeof img;i++)img[i]=(uint8_t)(rand()>>7);
    p32(img+0x100,0x20042000);p32(img+0x104,0x100001f7);
    memset(mock_flash,0x42,sizeof mock_flash);
    cmd(GFX_HOST_INFO,NULL,0,GFX_OK);assert(gfx_u16(rsp.b+4)==GFX_HOST_BUILD);
    cmd(GFX_FW_WRITE,NULL,0,GFX_BAD_IMAGE);
    uint32_t c=crc32(img,sizeof img);
    send(sizeof img,c,sizeof img);cmd(GFX_FW_WRITE,NULL,0,GFX_BAD_IMAGE);   /* no marker */
    memcpy(img+9000,marker,sizeof marker);c=crc32(img,sizeof img);
    send(sizeof img,c^1,sizeof img);cmd(GFX_FW_WRITE,NULL,0,GFX_BAD_IMAGE); /* wrong checksum */
    send(sizeof img,c,sizeof img-22);cmd(GFX_FW_WRITE,NULL,0,GFX_BAD_IMAGE);/* incomplete */
    p32(d,19998);cmd(GFX_FW_DATA,d,26,GFX_BAD_COORD);
    p32(d,97*1024);cmd(GFX_FW_BEGIN,d,8,GFX_BAD_IMAGE);
    cmd(0xff,NULL,0,GFX_BAD_OPCODE);
    assert(!erases&&mock_flash[0]==0x42);                                  /* never touched so far */
    bad_writes=1;
    send(sizeof img,c,sizeof img);assert(cmd(GFX_FW_WRITE,NULL,0,GFX_OK));
    assert(erases==2&&!memcmp(mock_flash,img,sizeof img)&&mock_flash[20480]==0x42);
    bad_writes=9;
    send(sizeof img,c,sizeof img);assert(!cmd(GFX_FW_WRITE,NULL,0,GFX_FLASH_FAILED));
    puts("PASS: update over ISA: good image, bad checksum, foreign or partial image, repeated packets, write retry");
    return 0;
}
