/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pgfx_screen.h"
#include "scanline.h"
enum { W=PGFX_W };
static uint8_t *indices(gfx_surface *s){return (uint8_t *)s->pix;}
#define out_row(v,r) ((unsigned)(v)->row[r]) /* row r+1 begins where r ends */
static void PGFX_FAST(show)(const gfx_screen *v,const uint8_t *px,gfx_out *out,uint32_t at,uint32_t n){
    unsigned r=at/W,x=at%W;
    while(n){
        unsigned k=n<W-x?n:W-x,y0=out_row(v,r),y1=out_row(v,r+1);
        const uint8_t *p=px+at;
        gfx_out *d=out+y0*W+x;
        for(unsigned i=0;i<k;i++)d[i]=(gfx_out)v->lut[p[i]];
        for(unsigned y=y0+1;y<y1;y++)memcpy(out+y*W+x,d,k*sizeof *d);
        at+=k;n-=k;x=0;r++;
    }
}
void gfx_screen_leave(gfx_screen *v,gfx_surface *s){
    if(!v->on)return;
    v->on=0;
    /* In place: rows and pixels from the end, so no index is overwritten before
     * its last use. Output row y never needs a picture row after y. */
    unsigned top=v->stretch?0:(PGFX_H-v->rows)/2;
    for(unsigned y=PGFX_H;y--;){
        unsigned r=v->stretch?y*v->rows/PGFX_H:y-top;
        int in=v->stretch||(y>=top&&y<top+v->rows);
        for(unsigned x=W;x--;)s->pix[y*W+x]=in?v->pal[indices(s)[r*W+x]]:0;
    }
}
/* One of the three codes, from its lengths: codes of a length count up, the short
 * ones first. */
enum { DO_PIXEL=4, DO_END=5 }; /* and GFX_CODE_SKIP to GFX_CODE_MATCH */
static int __attribute__((noinline)) code_table(uint32_t *t,unsigned bits,const uint8_t *len,unsigned n){
    unsigned at=0;
    for(unsigned l=1;l<=bits;l++)for(unsigned i=0;i<n;i++)if(len[i]==l){
        unsigned k=1u<<(bits-l),what=DO_PIXEL,least=i,more=0;
        if(at+k>1u<<bits)return 0;
        if(n==GFX_CODE_BACK||(i>=256&&i<GFX_CODE_END)){
            what=n==GFX_CODE_BACK?0:(i-256)/32;
            least=gfx_code_first(i%32)+(n==GFX_CODE_BACK?0:gfx_code_least(what));
            more=gfx_code_more(i%32);
        }else if(i==GFX_CODE_END)what=DO_END;
        while(k--)t[at++]=l<<28|what<<24|more<<20|least;
    }
    while(at<1u<<bits)t[at++]=0;
    return 1;
}
/* The frame's bytes from *i on hold the lengths, a half byte each; after a 0 how
 * many more zeros. */
static int __attribute__((noinline)) code_set(gfx_screen *v,const uint32_t *data,unsigned n,unsigned *i){
    uint8_t len[GFX_CODE_LENGTHS];
    unsigned h=2**i,k=0;
    v->coded=0;
#define HALF() (unsigned)(gfx_word_byte(data,h/2)>>(h&1?0:4)&15);h++
    while(k<GFX_CODE_LENGTHS){
        if(h>=2*n)return 0;
        unsigned l=HALF();
        if(l>GFX_CODE_BITS)return 0;
        len[k++]=(uint8_t)l;
        if(l)continue;
        if(h>=2*n)return 0;
        l=HALF();
        if(l>GFX_CODE_LENGTHS-k)return 0;
        while(l--)len[k++]=0;
    }
#undef HALF
    *i=(h+1)/2;
    for(unsigned j=GFX_CODE_SYMBOLS;j<GFX_CODE_LENGTHS;j++)if(len[j]>GFX_CODE_BACK_BITS)return 0;
    v->coded=code_table(v->symbol,GFX_CODE_BITS,len,GFX_CODE_SYMBOLS)&&
             code_table(v->back[0],GFX_CODE_BACK_BITS,len+GFX_CODE_SYMBOLS,GFX_CODE_BACK)&&
             code_table(v->back[1],GFX_CODE_BACK_BITS,len+GFX_CODE_SYMBOLS+GFX_CODE_BACK,GFX_CODE_BACK);
    return v->coded;
}
/* What is new in picture row r from x0 to x1 also goes to its other output rows. */
static inline void again(const gfx_screen *v,gfx_out *out,unsigned r,unsigned x0,unsigned x1){
    unsigned y0=out_row(v,r),y1=out_row(v,r+1);
    for(unsigned y=y0+1;y<y1;y++){
        const gfx_out *f=out+y0*W+x0;
        gfx_out *t=out+y*W+x0;
        for(unsigned j=x1-x0;j;j--)*t++=*f++;
    }
}
/* The next bits, first one on top. The word after the last one of the frame can be
 * read too: its CRC, or anything. */
static inline uint32_t peek(const uint32_t *data,unsigned bit){
    const uint32_t *w=data+bit/32;
    unsigned s=bit&31;
    return w[0]<<s|(w[1]>>1)>>(31-s);
}
/* The coded rest of a frame, from this bit on. A code and its number are at most 26
 * bits, both parts of a distance 31, so each needs one look at the frame. */
static uint8_t PGFX_FAST(code_run)(const gfx_screen *v,uint8_t *px,gfx_out *out,const uint32_t *data,unsigned bit,unsigned limit,uint32_t at,uint32_t end){
    const uint32_t *lut=v->lut;
    unsigned r=at/W,x=at%W,x0=x;          /* new in this row from x0 on */
    uint8_t *d=px+at;                     /* where the next pixel goes */
    gfx_out *o=out+out_row(v,r)*W+x;     /* the same in its first output row */
    uint8_t *const stop=px+end;
    uint8_t status=GFX_BAD_LENGTH;
#define NEXT_ROW() do{again(v,out,r,x0,W);r++;x=x0=0;o=out+out_row(v,r)*W;}while(0)
    while(bit<limit){
        uint32_t w=peek(data,bit),e=v->symbol[w>>(32-GFX_CODE_BITS)];
        unsigned l=e>>28,what=e>>24&15,m=e>>20&15,len=e&0xfffff,from;
        bit+=l+m;
        if(what==DO_PIXEL){
            if(d==stop){status=GFX_BAD_COORD;break;}
            *d++=(uint8_t)len;*o++=(gfx_out)lut[len];
            if(++x==W)NEXT_ROW();
            continue;
        }
        if(!l){status=GFX_BAD_OPCODE;break;}
        if(what==DO_END){status=GFX_OK;break;}
        len+=(w<<l>>1)>>(31-m);
        if(len>(unsigned)(stop-d)){status=GFX_BAD_COORD;break;}
        if(what==GFX_CODE_SKIP){
            if(x>x0)again(v,out,r,x0,x);
            d+=len;x+=len;
            while(x>=W){x-=W;r++;}
            x0=x;o=out+out_row(v,r)*W+x;
            continue;
        }
        from=what==GFX_CODE_ABOVE?W:1;
        if(what==GFX_CODE_MATCH){
            uint32_t rows,pixels;
            if(bit>=limit)break;
            w=peek(data,bit);
            e=v->back[0][w>>(32-GFX_CODE_BACK_BITS)];l=e>>28;m=e>>20&15;
            if(!l){status=GFX_BAD_OPCODE;break;}
            rows=(e&0xfffff)+((w<<l>>1)>>(31-m));
            bit+=l+m;w<<=l+m;
            e=v->back[1][w>>(32-GFX_CODE_BACK_BITS)];l=e>>28;m=e>>20&15;
            if(!l){status=GFX_BAD_OPCODE;break;}
            pixels=(e&0xfffff)+((w<<l>>1)>>(31-m));
            bit+=l+m;
            from=rows*W+(pixels&1?pixels/2+1:0u-pixels/2);
        }
        if(!from||from>(unsigned)(d-px)){status=GFX_BAD_COORD;break;}
        do{
            unsigned n=len<W-x?len:W-x;
            const uint8_t *f=d-from;
            len-=n;x+=n;
            for(;n>=4;n-=4){
                uint8_t b=*f++;*d++=b;*o++=(gfx_out)lut[b];
                b=*f++;*d++=b;*o++=(gfx_out)lut[b];
                b=*f++;*d++=b;*o++=(gfx_out)lut[b];
                b=*f++;*d++=b;*o++=(gfx_out)lut[b];
            }
            while(n--){uint8_t b=*f++;*d++=b;*o++=(gfx_out)lut[b];}
            if(x==W)NEXT_ROW();
        }while(len);
    }
    if(x>x0)again(v,out,r,x0,x);
    return bit>limit?GFX_BAD_LENGTH:status;
}
uint8_t PGFX_FAST(gfx_screen_run)(gfx_screen *v,gfx_surface *s,gfx_out *out,const uint32_t *data,unsigned n){
    uint8_t *px=indices(s);
    uint32_t at=0,end=v->on?(uint32_t)v->rows*W:0;
    unsigned i=0;
#define NEED(k) do{if(n-i<(unsigned)(k))return GFX_BAD_LENGTH;}while(0)
#define BYTE() gfx_word_byte(data,i++)
    while(i<n){
        uint8_t c=BYTE();
        unsigned len=c&31u;
        if(c<0x40){
            if(c==GFX_OP_END)return GFX_OK;
            if(c==GFX_OP_SEEK){
                NEED(3);at=BYTE();at|=(uint32_t)BYTE()<<8;at|=(uint32_t)BYTE()<<16;
                if(at>end)return GFX_BAD_COORD;
            }else if(c==GFX_OP_SCREEN){
                NEED(2);
                unsigned rows=BYTE(),flags=BYTE();
                if(!rows||rows>PGFX_H||flags>1)return GFX_BAD_COORD;
                v->rows=(uint16_t)rows;v->stretch=(uint8_t)flags;v->on=1;
                for(unsigned r=0;r<=rows;r++)v->row[r]=(uint8_t)(flags?(r*PGFX_H+rows-1)/rows:(PGFX_H-rows)/2+r);
                memset(px,0,sizeof s->pix);
                memset(v->pal,0,sizeof v->pal);
                for(unsigned k=0;k<256;k++)v->lut[k]=0;
                memset(out,0,W*PGFX_H*sizeof *out);
                at=0;end=rows*W;
            }else if(c==GFX_OP_PALETTE){
                NEED(2);
                unsigned first=BYTE(),count=BYTE()+1u;
                if(first+count>256||!end)return GFX_BAD_COORD;
                NEED(2*count);
                for(;count--;first++){
                    uint16_t rgb=BYTE();rgb=(uint16_t)(rgb|(BYTE()<<8));
                    v->pal[first]=rgb;v->lut[first]=gfx_vga_color565(rgb);
                }
            }else if(c==GFX_OP_SHOW){ /* after a new palette: everything */
                if(!end)return GFX_BAD_COORD;
                show(v,px,out,0,end);
            }else if(c==GFX_OP_TABLE){
                if(!code_set(v,data,n,&i))return GFX_BAD_LENGTH;
            }else if(c==GFX_OP_CODED){
                if(!v->coded||!end)return GFX_BAD_OPCODE;
                return code_run(v,px,out,data,8*i,8*n,at,end);
            }else return GFX_BAD_OPCODE;
            continue;
        }
        uint32_t from=0;
        switch(c>>5){
            case GFX_OP_SKIP>>5: len++;break;
            case GFX_OP_SKIPL>>5: NEED(1);len=(len<<8|BYTE())+1;break;
            case GFX_OP_COPY>>5: len++;NEED(len);break;
            case GFX_OP_RUN>>5: if(len==31){NEED(1);len+=BYTE();}len+=3;NEED(1);break;
            case GFX_OP_ABOVE>>5: if(len==31){NEED(1);len+=BYTE();}len+=2;from=W;break;
            default: if(len==31){NEED(1);len+=BYTE();}len+=4;NEED(2);from=BYTE();from|=(uint32_t)BYTE()<<8; /* GFX_OP_MATCH */
                if(!from)return GFX_BAD_COORD;
        }
        if(len>end-at||from>at)return GFX_BAD_COORD;
        if(c<GFX_OP_COPY){at+=len;continue;}
        uint8_t fixed=0;
        if(c>=GFX_OP_RUN&&!from)fixed=BYTE();
        while(len){ /* the indices and the first output row in one go, row by row */
            unsigned r=at/W,x=at%W,k=len<W-x?len:W-x,y0=out_row(v,r),y1=out_row(v,r+1);
            uint8_t *d=px+at;
            gfx_out *o=out+y0*W+x,*first=o;
            len-=k;at+=k;
            if(from){
                const uint8_t *f=d-from;
                for(unsigned j=k;j;j--){uint8_t b=*f++;*d++=b;*o++=(gfx_out)v->lut[b];}
            }else if(c<GFX_OP_RUN){
                for(unsigned j=k;j;j--){uint8_t b=BYTE();*d++=b;*o++=(gfx_out)v->lut[b];}
            }else{
                gfx_out w=(gfx_out)v->lut[fixed];
                for(unsigned j=k;j;j--){*d++=fixed;*o++=w;}
            }
            for(unsigned y=y0+1;y<y1;y++){
                gfx_out *t=out+y*W+x;const gfx_out *f=first;
                for(unsigned j=k;j;j--)*t++=*f++;
            }
        }
    }
    return GFX_OK;
}
