/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PICOGFX_PROTOCOL_H
#define PICOGFX_PROTOCOL_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define PGFX_W 320u
#define PGFX_H 240u
#define GFX_BYTES 32u
#define GFX_PAYLOAD 26u
#define GFX_REQ 0xa5u
#define GFX_RSP 0x5au
#define GFX_VERSION 2u
enum { GFX_NOP=0, GFX_INFO=1, GFX_CLEAR=2, GFX_RECT=3, GFX_PIXELS=4, GFX_PATTERN=5, GFX_CLEAR565=6, GFX_RECT565=7, GFX_LINE565=8, GFX_TRI565=9, GFX_TEXT565=10, GFX_PIXELS565=11 };
enum { GFX_OK=0, GFX_BAD_PACKET=1, GFX_BAD_OPCODE=2, GFX_BAD_LENGTH=3, GFX_BAD_COORD=4, GFX_LINK_ERROR=0xf0 };
typedef struct { uint8_t b[GFX_BYTES]; } gfx_packet;
typedef struct { uint16_t pix[PGFX_W*PGFX_H]; } gfx_surface;
static inline uint16_t gfx_u16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1]<<8)); }
static inline void gfx_put16(uint8_t *p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static inline uint16_t gfx_crc(const uint8_t *p, size_t n) {
    uint16_t c=0xffff;
    while(n--) { c ^= (uint16_t)*p++ << 8; for(unsigned i=0;i<8;i++) c=(uint16_t)((c<<1)^((c&0x8000)?0x1021:0)); }
    return c;
}
static inline void gfx_packet_make(gfx_packet *p,uint8_t magic,uint8_t code,uint8_t seq,const uint8_t *data,uint8_t len) {
    memset(p,0,sizeof *p); p->b[0]=magic; p->b[1]=code; p->b[2]=seq;
    if(len>GFX_PAYLOAD) len=0;
    p->b[3]=len; if(len && data) memcpy(p->b+4,data,len);
    gfx_put16(p->b+30,gfx_crc(p->b,30));
}
static inline int gfx_packet_valid(const gfx_packet *p,uint8_t magic) {
    return p->b[0]==magic && p->b[3]<=GFX_PAYLOAD && gfx_u16(p->b+30)==gfx_crc(p->b,30);
}
void gfx_draw_pattern(gfx_surface *s);
void gfx_execute(gfx_surface *s,const gfx_packet *req,gfx_packet *rsp);
#endif
