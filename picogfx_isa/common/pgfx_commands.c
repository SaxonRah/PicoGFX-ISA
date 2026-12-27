/* SPDX-License-Identifier: GPL-2.0-or-later
 * PicoGFX command frontend. Drawing is provided by MicroRender's MIT
 * licensed RGB565 core (shared/src/gfx.c, gfx_triangle.c, gfx_font5x7.c).
 */
#include "pgfx_protocol.h"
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
    uint8_t status=GFX_OK,seq=req->b[2],len=req->b[3],reply[8]={0},replylen=0;
    const uint8_t *p=req->b+4;
    gfx_renderer_t r; init_renderer(&r,s);
    if(!gfx_packet_valid(req,GFX_REQ)) status=GFX_BAD_PACKET;
    else switch(req->b[1]) {
        case GFX_NOP: if(len) status=GFX_BAD_LENGTH; break;
        case GFX_INFO:
            if(len){status=GFX_BAD_LENGTH;break;}
            reply[0]=GFX_VERSION; gfx_put16(reply+1,PGFX_W);gfx_put16(reply+3,PGFX_H);
            reply[5]=16;reply[6]=GFX_PAYLOAD; replylen=7;break;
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
