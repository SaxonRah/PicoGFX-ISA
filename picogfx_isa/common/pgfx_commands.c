/* SPDX-License-Identifier: GPL-2.0-or-later
 * PicoGFX command frontend. Drawing is provided by MicroRender's MIT
 * licensed RGB565 core (shared/src/gfx.c, gfx_triangle.c, gfx_font5x7.c).
 */
#include "pgfx_protocol.h"
#include "pgfx_3d.h"
#include "gfx.h"
_Static_assert(sizeof(gfx_color_t)==sizeof(uint16_t), "PicoGFX requires RGB565 MicroRender");
static uint16_t rgb332_to_565(uint8_t v){
    unsigned r=(v>>5)&7,g=(v>>2)&7,b=v&3;
    return (uint16_t)((((r<<2)|(r>>1))<<11)|(((g<<3)|g)<<5)|((b<<3)|(b<<1)|(b>>1)));
}
static void init_renderer(gfx_renderer_t *r,gfx_surface *s) {
    gfx_init(r,PGFX_W,PGFX_H,s->pix,PGFX_H,NULL,NULL);
}
static int in_bounds(unsigned x,unsigned y){return x<PGFX_W&&y<PGFX_H;}
void gfx_draw_pattern(gfx_surface *s) {
    gfx_renderer_t r;
    init_renderer(&r,s);
    static const uint16_t bars[]={0xffff,0xffe0,0x07ff,0x07e0,0xf81f,0xf800,0x001f,0x0000};
    for(unsigned i=0;i<8;i++)gfx_fill_rect(&r,(int)i*40,0,40,136,bars[i]);
    /* Full RGB555 gradient including levels not representable by RGB332. */
    for(unsigned x=0;x<PGFX_W;x++){
        unsigned n=x*31/(PGFX_W-1);
        uint16_t c=(uint16_t)((n<<11)|(n<<6)|n);
        gfx_draw_vline(&r,(int)x,136,48,c);
    }
    gfx_fill_rect(&r,0,184,320,56,0x0020);
    gfx_fill_triangle(&r,5,235,35,190,65,235,0xfd20);
    gfx_draw_line(&r,70,235,120,190,0x07ff);
    gfx_draw_text5x7(&r,125,192,"PicoGFX-ISA",0xffff,2);
    gfx_draw_text5x7(&r,125,210,"MICRORENDER RGB565",0x07e0,1);
}
/* x,y,w,h are unsigned little-endian 16-bit. Clamp to tile before calling
 * the renderer. Line/triangle vertices are restricted to the screen so
 * malformed packets cannot cause huge raster loops or coordinate overflow. */
void gfx_execute(gfx_surface *s,const gfx_packet *req,gfx_packet *rsp) {
    uint8_t status=GFX_OK,seq=req->b[2],len=req->b[3],reply[GFX_PAYLOAD]={0},replylen=0;
    const uint8_t *p=req->b+4;
    gfx_renderer_t r; init_renderer(&r,s);
    if(!gfx_packet_valid(req,GFX_REQ)) status=GFX_BAD_PACKET;
    else switch(req->b[1]) {
        case GFX_NOP: if(len) status=GFX_BAD_LENGTH; break;
        case GFX_INFO:
            if(len){status=GFX_BAD_LENGTH;break;}
            reply[0]=GFX_VERSION; gfx_put16(reply+1,PGFX_W);gfx_put16(reply+3,PGFX_H);
            reply[5]=16;reply[6]=GFX_PAYLOAD; replylen=7;break;
        case GFX_ECHO: memcpy(reply,p,len);replylen=len;break; /* link test */
        case GFX_CLEAR:
        case GFX_CLEAR565:{
            int native=req->b[1]==GFX_CLEAR565;
            if(len!=(native?2:1)){status=GFX_BAD_LENGTH;break;}
            gfx_clear_tile(&r,native?gfx_u16(p):rgb332_to_565(p[0]));break;
        }
        case GFX_RECT:
        case GFX_RECT565:{
            int native=req->b[1]==GFX_RECT565;
            if(len!=(native?10:9)){status=GFX_BAD_LENGTH;break;}
            unsigned x=gfx_u16(p),y=gfx_u16(p+2),w=gfx_u16(p+4),h=gfx_u16(p+6);
            if(!in_bounds(x,y)){status=GFX_BAD_COORD;break;}
            if(w>PGFX_W-x)w=PGFX_W-x;
            if(h>PGFX_H-y)h=PGFX_H-y;
            gfx_fill_rect(&r,(int)x,(int)y,(int)w,(int)h,native?gfx_u16(p+8):rgb332_to_565(p[8]));break;
        }
        case GFX_PIXELS:
        case GFX_PIXELS565:{
            int native=req->b[1]==GFX_PIXELS565;
            if(len<(native?6:5)||(native&&((len-4)&1))){status=GFX_BAD_LENGTH;break;}
            unsigned x=gfx_u16(p),y=gfx_u16(p+2),n=(len-4)/(native?2u:1u);
            if(!in_bounds(x,y)||n>PGFX_W-x){status=GFX_BAD_COORD;break;}
            for(unsigned i=0;i<n;i++)gfx_draw_pixel(&r,(int)(x+i),(int)y,native?gfx_u16(p+4+2*i):rgb332_to_565(p[4+i]));
            break;
        }
        case GFX_PATTERN:
            if(len){status=GFX_BAD_LENGTH;break;}
            gfx_draw_pattern(s);break;
        case GFX_LINE565:
        case GFX_TRI565:{
            int tri=req->b[1]==GFX_TRI565;
            if(len!=(tri?14:10)){status=GFX_BAD_LENGTH;break;}
            unsigned x0=gfx_u16(p),y0=gfx_u16(p+2),x1=gfx_u16(p+4),y1=gfx_u16(p+6);
            if(!in_bounds(x0,y0)||!in_bounds(x1,y1)){status=GFX_BAD_COORD;break;}
            if(tri){
                unsigned x2=gfx_u16(p+8),y2=gfx_u16(p+10);
                if(!in_bounds(x2,y2)){status=GFX_BAD_COORD;break;}
                gfx_fill_triangle(&r,x0,y0,x1,y1,x2,y2,gfx_u16(p+12));
            }else gfx_draw_line(&r,x0,y0,x1,y1,gfx_u16(p+8));
            break;
        }
        case GFX_TEXT565:{
            if(len<8){status=GFX_BAD_LENGTH;break;}
            unsigned x=gfx_u16(p),y=gfx_u16(p+2),scale=p[6];
            if(!in_bounds(x,y)||scale<1||scale>4){status=GFX_BAD_COORD;break;}
            char text[20]; unsigned n=len-7;
            for(unsigned i=0;i<n;i++){
                if(p[7+i]<32||p[7+i]>126){status=GFX_BAD_PACKET;break;}
                text[i]=(char)p[7+i];
            }
            if(status!=GFX_OK)break;
            text[n]=0;gfx_draw_text5x7(&r,x,y,text,gfx_u16(p+4),scale);break;
        }
        default:status=GFX_BAD_OPCODE;
    }
    gfx_packet_make(rsp,GFX_RSP,status,seq,reply,replylen);
}
static unsigned lower(unsigned a,unsigned b){return a<b?a:b;}
static unsigned higher(unsigned a,unsigned b){return a>b?a:b;}
void gfx_dirty_rows(const gfx_packet *req,unsigned *y0,unsigned *y1) {
    const uint8_t *p=req->b+4;
    unsigned a=0,b=PGFX_H;
    switch(req->b[1]) {
        case GFX_NOP: case GFX_INFO: case GFX_ECHO: b=0;break;
        case GFX_RECT: case GFX_RECT565: a=gfx_u16(p+2);b=a+gfx_u16(p+6);break;
        case GFX_PIXELS: case GFX_PIXELS565: a=gfx_u16(p+2);b=a+1;break;
        case GFX_LINE565: a=lower(gfx_u16(p+2),gfx_u16(p+6));b=higher(gfx_u16(p+2),gfx_u16(p+6))+1;break;
        case GFX_TRI565:
            a=lower(lower(gfx_u16(p+2),gfx_u16(p+6)),gfx_u16(p+10));
            b=higher(higher(gfx_u16(p+2),gfx_u16(p+6)),gfx_u16(p+10))+1;break;
        case GFX_TEXT565: a=gfx_u16(p+2);b=a+8u*p[6];break;
        default:break; /* clear, pattern: everything */
    }
    *y0=a;*y1=lower(b,PGFX_H);
}
/* As gfx_crc_word, for whole frames: its table is in RAM, one step per byte. */
static uint16_t crc_table[256];
void gfx_crc_start(void){for(unsigned i=0;i<256;i++)crc_table[i]=gfx_crc_add(0,(uint8_t)i);}
static uint32_t PGFX_FAST(crc_frame)(const uint32_t *w,unsigned n){
    uint32_t c=0xffff;
    if(!crc_table[1])gfx_crc_start();
    for(unsigned i=0;i<n;i++)c=(c<<8&0xffff)^crc_table[c>>8^gfx_word_byte(w,i)];
    return c<<16|(~c&0xffff);
}
int PGFX_FAST(gfx_chunk_early)(const uint32_t *w,unsigned words,gfx_packet *rsp){
    gfx_packet h;
    const uint8_t *p=h.b+4;
    for(unsigned i=0;i<GFX_BYTES/4;i++)gfx_put_word(&h,i,w[i]);
    uint32_t at=gfx_u32(p+10),n=gfx_u16(p+14);
    if(!gfx_packet_valid(&h,GFX_REQ)||h.b[1]!=GFX_CHUNK||h.b[3]!=16||(p[8]!=GFX_PACKED&&(p[8]!=GFX_MEMORY||p[3]!=6))||
       !n||n>GFX_CHUNK_BYTES||words!=GFX_BYTES/4+(n+3)/4+1||at+n>=gfx_block_bytes(p)+(p[8]==GFX_MEMORY)||crc_frame(w+GFX_BYTES/4,n)!=w[words-1])return 0;
    gfx_packet_make(rsp,GFX_RSP,GFX_OK,h.b[2],NULL,0);
    return 1;
}
void PGFX_FAST(gfx_execute_chunk)(gfx_surface *s,gfx_screen *v,gfx_3d *g,gfx_out *out,const uint32_t *w,unsigned words,gfx_packet *rsp,unsigned *y0,unsigned *y1) {
    gfx_packet h;
    const uint8_t *p=h.b+4;
    const uint32_t *data=w+GFX_BYTES/4;
    uint8_t status=GFX_OK;
    *y0=*y1=0;
    for(unsigned i=0;i<GFX_BYTES/4;i++)gfx_put_word(&h,i,w[i]);
    unsigned x=gfx_u16(p),y=gfx_u16(p+2),bw=gfx_u16(p+4),bh=gfx_u16(p+6),bpp=p[8]==GFX_RGB565?2:1,packed=p[8]==GFX_PACKED;
    uint32_t at=gfx_u32(p+10),n=gfx_u16(p+14);
    if(!gfx_packet_valid(&h,GFX_REQ))status=GFX_BAD_PACKET;
    else if(h.b[1]!=GFX_CHUNK)status=GFX_BAD_OPCODE;
    else if(h.b[3]!=16||!n||n>GFX_CHUNK_BYTES||p[8]>GFX_MEMORY||(at|n)%bpp)status=GFX_BAD_LENGTH;
    else if(words!=GFX_BYTES/4+(n+3)/4+1||crc_frame(data,n)!=w[words-1])status=GFX_BAD_PACKET;
    else if(packed||p[8]==GFX_MEMORY){
        uint32_t total=gfx_block_bytes(p),to=gfx_u32(p);
        if(at>=total||n>total-at)status=GFX_BAD_LENGTH;
        else if(packed){
            status=gfx_screen_run(v,s,out,data,n);
            if(v->on)g->on=0; /* it began with SCREEN */
        }else status=!g3d_room(g,to,total)?GFX_BAD_COORD:g3d_write(g,v,s,to+at,data,n);
    }else if(!bw||!bh||bw>PGFX_W||bh>PGFX_H||x>PGFX_W-bw||y>PGFX_H-bh)status=GFX_BAD_COORD;
    else {
        uint32_t total=gfx_block_bytes(p);
        if(at>=total||n>total-at)status=GFX_BAD_LENGTH;
        else {
            int all=g3d_leave(g,s);
            gfx_screen_leave(v,s);
            unsigned col=at/bpp%bw,row=at/bpp/bw;
            *y0=y+row;
            for(unsigned i=0;i<n;i+=bpp){
                s->pix[(y+row)*PGFX_W+x+col]=bpp==2?(uint16_t)(gfx_word_byte(data,i)|(gfx_word_byte(data,i+1)<<8)):
                                                    rgb332_to_565(gfx_word_byte(data,i));
                if(++col==bw){col=0;row++;}
            }
            *y1=y+row+(col!=0);
            if(all){*y0=0;*y1=PGFX_H;}
        }
    }
    gfx_packet_make(rsp,GFX_RSP,status,h.b[2],NULL,0);
}
