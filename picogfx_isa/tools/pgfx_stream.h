/* SPDX-License-Identifier: GPL-2.0-or-later
 * Triangles from DOS to the PicoGFX: puts the commands of common/pgfx_tri.h together in parts of 640 bytes. After pgfx_dos.h.
 * An error stays in ps_wrong, and nothing more is sent. */
#ifndef PGFX_STREAM_H
#define PGFX_STREAM_H
#include "pgfx_dos.h"
enum { OP_TRI_COUNT=20, PS_PART=PG_CHUNK/4, PS_PARTS=16 };
enum { PS_END, PS_STATE, PS_CORNERS, PS_FAN, PS_LIST, PS_CLEAR, PS_SWAP, PS_UNPACK, PS_PICK, PS_HAZE, PS_BYTES, PS_COLORS, PS_SKETCH, PS_PACK, PS_ONE=128 };
enum { PS_TEXTURE=1, PS_COLOR=2, PS_LESS=4, PS_EQUAL=8, PS_MORE=16, PS_ANY=28, PS_Z=32, PS_SOLID=64, PS_CLAMP_S=128, PS_CLAMP_T=256,
    PS_FRONT=512, PS_BACK=1024, PS_4444=2048, PS_BLEND=4096, PS_W=8192, PS_FOG=16384, PS_SHARED=32768, PS_TABLE=4096, PS_INDEXED=8192 /* both in the size */, PS_FROM=16, PS_ONTO=20, PS_LEAST=24, PS_THERE=32 };
typedef struct { short x,y;u16 z,w;short s,t;u32 color; } ps_corner;
#include "pgfx_tripack.h"
static u32 ps_word[PS_PART*PS_PARTS],ps_number,ps_bytes; /* ps_bytes: all that has been sent */
static unsigned ps_used,ps_open;       /* words; ps_open: the ones left in the part */
static int ps_wrong;
static void ps_fill(u8 *b,u32 at,unsigned n){memcpy(b,(const u8 *)ps_word+at,n);if(pg_rest&&!pg_ahead)pg_loop(pg_rest*8);}
/* The answer to what ps_send() sent last. */
static int ps_waits;
#ifdef PG_OUTD
/* With pg_ahead the answers are looked at in DOSBox-X, as part of the line; the sum of what arrived only here, now and then. */
static unsigned ps_sends;static u32 ps_mark;
static int ps_later(void){
    if(!pg_ahead||!(++ps_sends&255))return 0;
    pg_then(GFX_ST_REPLY,GFX_ST_ERROR);PG_OUT(GFX_PORT+GFX_REG_CONTROL,GFX_CTL_ACK);
    return 1;
}
/* A read of the card holds DOSBox-X, with its clock and sound, until all that waits in the line has gone. So wait for that here first. */
static void ps_quiet(void){
    u32 n;
    if(pg_ahead)while((n=PG_IND(GFX_PORT+GFX_REG_THEN))!=0&&!(n>>31))pg_loop(pg_rest+1);
}
/* At the end of a picture: go on when the one before it has left. */
static void ps_pace(void){
    const u32 most=(ps_bytes-ps_mark)/4+256;u32 n;
    ps_mark=ps_bytes;
    if(!pg_ahead||ps_wrong)return;
    while(!((n=PG_IND(GFX_PORT+GFX_REG_THEN))>>31)&&n>most)pg_loop(pg_rest+1);
    if(n>>31){ps_waits=0;ps_wrong=pg_finish(1,3);if(!ps_wrong)ps_wrong=PG_BAD_DATA;}
}
#else
#define ps_later() 0
#define ps_quiet()
#endif
static void ps_end(void){if(ps_waits){ps_quiet();ps_waits=0;ps_wrong=pg_stream_end();}}
static void ps_closed(void){if(pk.head){const unsigned n=pk_close();ps_used+=n;ps_open-=n;}}
/* The last answer is left for later, so that the PC goes on while the card draws. Before anything but ps_send(): ps_end(). */
static void ps_send(void){
    ps_closed();
    if(ps_open){ps_word[ps_used++]=PS_END;ps_open=0;}
    if(ps_used&&!ps_wrong)ps_end();
    if(ps_used&&!ps_wrong){
        u8 d[9];
        put16(d,0);put16(d+2,0x600);put16(d+4,(u16)(4*ps_used));put16(d+6,1);d[8]=3;
        ps_wrong=pg_stream_out(d,4ul*ps_used,ps_fill);ps_waits=!ps_wrong&&!ps_later();ps_bytes+=4ul*ps_used;
    }
    ps_used=0;
}
/* Room for a command of so many words, at most PS_PART-2. */
static u32 *ps_room(unsigned words){
    u32 *p;
    ps_closed();
    if(ps_open<words+1){
        if(ps_open){ps_word[ps_used]=PS_END;ps_used+=ps_open;ps_open=0;}
        if(ps_used==PS_PART*PS_PARTS)ps_send();
        ps_word[ps_used++]=++ps_number;ps_open=PS_PART-1;
    }
    p=ps_word+ps_used;ps_used+=words;ps_open-=words;
    return p;
}
/* Room in a pack for one more triangle and what belongs to it. */
static void ps_packed(void){
    if(pk.head&&(unsigned)(pk.to-pk.head)+PK_ROOM<ps_open)return;
    ps_closed();
    if(ps_open<2*PK_ROOM){ps_room(PS_PART-2);ps_used-=PS_PART-2;ps_open+=PS_PART-2;} /* the next part */
    pk_open(ps_word+ps_used);
}
static u32 ps_code(int what,unsigned n,unsigned more){return what|(u32)n<<8|(u32)more<<16;}
static void ps_state(u32 flags,u32 texture,unsigned across,unsigned down,unsigned sizes){ /* across, down: log2 */
    u32 *p=ps_room(6);
    p[0]=ps_code(PS_STATE,0,0);p[1]=flags;p[2]=texture;p[3]=across|down<<4|sizes<<8;p[4]=0;p[5]=320ul|240ul<<16;
}
static void ps_corners(const ps_corner *c,unsigned n,unsigned place){u32 *p=ps_room(1+4*n);p[0]=ps_code(PS_CORNERS,n,place);memcpy(p+1,c,16*n);}
static void ps_fan(const ps_corner *c,unsigned n){u32 *p=ps_room(2+4*n);p[0]=ps_code(PS_CORNERS,n,0);memcpy(p+1,c,16*n);p[1+4*n]=ps_code(PS_FAN,n,0);}
static void ps_list(const u8 *place,unsigned n){u32 *p=ps_room(1+(3*n+3)/4);p[0]=ps_code(PS_LIST,n,0);memcpy(p+1,place,3*n);}
static void ps_clear(unsigned z,u32 color){u32 *p=ps_room(2);p[0]=ps_code(PS_CLEAR,3,z);p[1]=color;}
static void ps_swap(int go_on){*ps_room(1)=ps_code(PS_SWAP,go_on,0);}
static u16 ps_w(float w){
    union { float f;u32 u; } v;
    v.f=w;
    if(!(w>1/65536.0f))return 0;
    if(w>=65535.0f)return 0xffff;
    v.u+=1ul<<11;
    return (u16)((v.u>>12)-(111ul<<11));
}
static u16 ps_texel(unsigned r,unsigned g,unsigned b){return (u16)(r>>3|g>>3<<6|b>>3<<11|PS_THERE);}
/* Bytes to the large memory, such as a texture. */
static const u8 *ps_from;
static void ps_part(u8 *b,u32 at,unsigned n){memcpy(b,ps_from+at,n);if(pg_rest&&!pg_ahead)pg_loop(pg_rest*8);}
static void ps_store(u32 at,const void *p,u32 n){
    ps_send();ps_end();ps_from=(const u8 *)p;
    while(n&&!ps_wrong){
        u16 c=(u16)(n<32768ul?n:32768ul);
        u8 d[9];
        put16(d,(u16)at);put16(d+2,(u16)((at>>16)+0x100));put16(d+4,c);put16(d+6,1);d[8]=3;
        ps_wrong=pg_stream_out(d,c,ps_part);
        if(!ps_wrong&&!ps_later())ps_wrong=pg_stream_end();
        ps_bytes+=c;
        at+=c;ps_from+=c;n-=c;
    }
}
/* Pictures, triangles, pixels, us of drawing, us of waiting for the monitor since the last time, and the card's clock. */
static void ps_count(u32 *to){
    static const u8 again=1;int i,n;
    ps_send();ps_end();ps_quiet();
    for(n=0;!ps_wrong;n++){ps_wrong=pg_command(OP_TRI_COUNT,&again,1,1,3);if(ps_wrong!=7||n==20)break;ps_wrong=0;} /* 7: it still draws */
    for(i=0;i<6;i++)to[i]=ps_wrong?1:get16(pg_reply+4*i)|(u32)get16(pg_reply+4*i+2)<<16;
}
#endif
