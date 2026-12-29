/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <math.h>
#include "pgfx_tri.h"
enum { W=PGFX_W, H=PGFX_H, SPAN=16 /* pixels for a division */, FRAME=GFX_CHUNK_BYTES/4 };
/* What a row of pixels needs. z: 16.15; rb: red * 65536 + blue, both 8.8, as is g; u, v: 16.16 texels. */
typedef struct {
    gfx_out *out;uint16_t *z;
    const uint8_t *tex;
    const uint16_t *colors;       /* what the 8 bits of a texel stand for; NULL: it has 16 */
    uint32_t zv,dz,rb,drb,g,dg,a,da,u,du,v,dv;
    uint32_t across,down,bits;    /* masks, the second in place; log2 of w */
    uint32_t dither;              /* for the first pixel; the next one has the other half */
    uint32_t flags;
    int32_t add;                  /* to the depth, with TRI_W */
    uint32_t fog;
    unsigned n;
} span;
/* How a value changes across the triangle: at the first corner, and for each pixel to the right and down from there. */
typedef struct { float at,x,y; } slope;
/* A triangle, ready to be drawn from any row on: both cores can take rows of it. */
typedef struct {
    span m;
    void (*pixels)(const span *);
    slope z,red,green,blue,alpha,w,s,u;
    float px,py,qx,qy,whole,upper,lower,ax,ay; /* its corners from the top down, 1/16 pixels; the first one from the PC, pixels */
    int end,x0,x1,deep,flat,textured,colored;
} job;
typedef struct { /* in the code tables of the 256-color screen */
    gfx_out *out;
    uint32_t last;            /* the number of the frame before */
    uint32_t fog;             /* its color */
    uint8_t haze[64];
    tri_state state;
    const uint8_t *texture;const uint16_t *colors;
    int least;                /* the largest sizes that are not there yet */
    uint32_t pictures,triangles,pixels,drawing,waiting;
    tri_corner corner[TRI_PLACES];
    job now;int y;            /* what is drawn, from this row on */
    uint32_t meets;           /* how often both cores have met */
    int32_t behind;           /* us that core 1 let core 0 wait in this picture, less those that it waited itself */
    unsigned n,i,sub,subs;    /* words of the part, the next one, and the next triangle of a list or a fan */
    const uint8_t *list;unsigned fan;
    struct { uint32_t at,end,w,color;int x,y,s[2],t[2];uint8_t next,on,prev[3]; } pack; /* bits; the rest as in TRI_PACK */
    uint8_t who;              /* 1: core 1 */
    uint32_t d[FRAME];
} tri;
_Static_assert(sizeof(tri_corner)==16&&sizeof(tri_state)==20&&2*sizeof(tri)+7<=sizeof(((gfx_screen *)0)->symbol)+sizeof(((gfx_screen *)0)->back),"triangles");
static tri *here(gfx_screen *v){return (tri *)(void *)(((uintptr_t)v->symbol+7)&~(uintptr_t)7);} /* of core 0; [1] is that of core 1 */
/* 1/w, 31 bits for 1, as the W-buffer has w. */
static inline uint32_t __attribute__((always_inline)) far_off(uint32_t v){
    const uint32_t e=v>>16?(uint32_t)__builtin_clz(v):16;
    return e>15?65535:e<<12|~(v<<e<<1)>>20;
}
/* A texture times a color, with Z: nearly all there is in most games. u and v are in one
 * number here, 8.8 each. */
static inline uint32_t __attribute__((always_inline)) texel(const uint8_t *tex,const uint16_t *colors,uint32_t i){return colors?colors[tex[i]]:((const uint16_t *)(const void *)tex)[i];}
/* deep: 1/w keeps its exponent in all of these pixels, tri_near_...() sees to that: then the depth goes on by the same amount for each. white: the
 * texture as it is. */
static inline void __attribute__((always_inline)) lit_row(const span *k,const uint32_t flip,const uint32_t equal,const int solid,const int deep,const int any,const int fog,const int white,const uint16_t *const colors){
    gfx_out *out=k->out,*const end=out+k->n;
    const intptr_t zs=(uint8_t *)k->z-(uint8_t *)out;
    const uint8_t *const tex=k->tex;
    const uint32_t e=deep?(uint32_t)__builtin_clz(k->zv|1):0,far=e<<12|4095;
    const uint32_t mask=k->across<<8|k->down>>k->bits<<24,row=24-k->bits,dz=deep?k->dz<<e<<1:k->dz,drb=k->drb,dg=k->dg,duv=(k->dv>>8<<16)+(k->du>>8&0xffff);
    uint32_t z=deep?k->zv<<e<<1:k->zv,rb=k->rb,g=k->g,uv=(k->v>>8<<16)+(k->u>>8&0xffff),d=k->dither;
    const uint32_t fr=(k->fog>>16&255)*31*257>>8,fg=(k->fog>>8&255)*31*257>>8,fb=(k->fog&255)*31*257>>8,da=k->da;
    uint32_t a=k->a;
#define PIXEL do{ \
        const uint32_t zn=any?0:deep?far-(z>>20):z>>15,zb=any?1:*(uint16_t *)(void *)((uint8_t *)out+zs); \
        if(flip?equal?zn>=zb:zn>zb:equal?zn<=zb:zn<zb){ \
            const uint32_t at=uv&mask,t=texel(tex,colors,(at>>8&255)+(at>>row)); \
            if(!solid||t&TRI_THERE){ \
                if(!any)*(uint16_t *)(void *)((uint8_t *)out+zs)=(uint16_t)zn; \
                const uint32_t h=fog?(65280-a)>>8&255:0; \
                *out=(gfx_out)(white?t&~(uint32_t)TRI_THERE:((t&31)*(rb>>16)+d+(fog?fr*h:0))>>16|((t>>6&31)*g+d+(fog?fg*h:0))>>16<<6|((t>>11)*(rb&0xffff)+d+(fog?fb*h:0))>>16<<11); \
            } \
        } \
        out++;uv+=duv;if(!any)z+=dz;if(!white){rb+=drb;g+=dg;d^=0x8000;}if(fog)a+=da; \
    }while(0)
    if(k->n&1)PIXEL;
    while(out<end){PIXEL;PIXEL;}
#undef PIXEL
}
static inline void __attribute__((always_inline)) lit_pixels(const span *k,const uint32_t flip,const uint32_t equal,const int solid,const int deep,const int any,const int fog){
    const uint16_t *const colors=k->colors;
    if(colors)lit_row(k,flip,equal,solid,deep,any,fog,0,colors);else lit_row(k,flip,equal,solid,deep,any,fog,0,NULL);
}
static inline void __attribute__((always_inline)) white_pixels(const span *k,const uint32_t equal,const int solid,const int deep,const int any){
    const uint16_t *const colors=k->colors;
    if(colors)lit_row(k,0,equal,solid,deep,any,0,1,colors);else lit_row(k,0,equal,solid,deep,any,0,1,NULL);
}
static void PGFX_TOGETHER(2) tri_less(const span *k){lit_pixels(k,0,0,0,0,0,0);}
static void PGFX_TOGETHER(2) tri_less_equal(const span *k){lit_pixels(k,0,1,0,0,0,0);}
static void __attribute__((noinline)) tri_more(const span *k){lit_pixels(k,1,0,0,0,0,0);}
static void __attribute__((noinline)) tri_more_equal(const span *k){lit_pixels(k,1,1,0,0,0,0);}
static void PGFX_TOGETHER(2) tri_solid(const span *k){
    switch(k->flags&TRI_ANY){
        case TRI_LESS:lit_pixels(k,0,0,1,0,0,0);break;
        case TRI_LESS|TRI_EQUAL:lit_pixels(k,0,1,1,0,0,0);break;
        case TRI_MORE:lit_pixels(k,1,0,1,0,0,0);break;
        default:lit_pixels(k,1,1,1,0,0,0);
    }
}
/* The same with fog, for any way to compare: what it gives is in fb and fg, as in rb and g but 31 times as large. */
static void PGFX_TOGETHER(2) tri_fog(const span *k){
    const uint32_t f=k->flags,mask=k->across<<8|k->down>>k->bits<<24,row=24-k->bits,duv=(k->dv>>8<<16)+(k->du>>8&0xffff);
    gfx_out *out=k->out;uint16_t *zp=k->z;
    const uint32_t most=65280,fr=(k->fog>>16&255)*31*257>>8,fg=(k->fog>>8&255)*31*257>>8,fb=(k->fog&255)*31*257>>8;
    uint32_t z=k->zv,rb=k->rb,g=k->g,a=k->a,uv=(k->v>>8<<16)+(k->u>>8&0xffff),d=k->dither;
    for(unsigned n=k->n;n;n--){
        const uint32_t zn=f&TRI_W?far_off(z):z>>15,zb=*zp;
        if(f&(zn<zb?TRI_LESS:zn==zb?TRI_EQUAL:TRI_MORE)){
            const uint32_t at=uv&mask,t=texel(k->tex,k->colors,(at>>8&255)+(at>>row));
            if(t&TRI_THERE||!(f&TRI_SOLID)){
                const uint32_t h=(a<most?most-a:0)>>8;
                uint32_t r=(t&31)*(rb>>16)+fr*h+d,e=(t>>6&31)*g+fg*h+d,b=(t>>11)*(rb&0xffff)+fb*h+d;
                if(r>=32u<<16)r=31u<<16;
                if(e>=32u<<16)e=31u<<16;
                if(b>=32u<<16)b=31u<<16;
                if(f&TRI_Z)*zp=(uint16_t)zn;
                *out=(gfx_out)(r>>16|e>>16<<6|b>>16<<11);
            }
        }
        out++;zp++;z+=k->dz;rb+=k->drb;g+=k->dg;a+=k->da;uv+=duv;d^=0x8000;
    }
}
static void tri_any(const span *k);
static inline int __attribute__((always_inline)) same_exponent(const span *k){
    const uint32_t to=k->zv+(k->n-1)*k->dz;
    return k->zv>>16&&to>>16&&__builtin_clz(k->zv)==__builtin_clz(to);
}
#define NEAR(name,part,pixels) static void PGFX_TOGETHER(part) name(const span *k){if(same_exponent(k))pixels;else tri_any(k);}
NEAR(tri_near,1,lit_pixels(k,0,0,0,1,0,0))
NEAR(tri_near_equal,2,lit_pixels(k,0,1,0,1,0,0))
/* The usual ones with fog. The PC takes from the light of a corner what fog gives, so that both together are not more than all of it. */
NEAR(tri_near_fog,1,lit_pixels(k,0,0,0,1,0,1))
NEAR(tri_near_solid_fog,2,lit_pixels(k,0,0,1,1,0,1))
NEAR(tri_near_solid,2,lit_pixels(k,0,0,1,1,0,0))
NEAR(tri_near_equal_solid,2,lit_pixels(k,0,1,1,1,0,0))
NEAR(tri_near_white,1,white_pixels(k,0,0,1,0))
NEAR(tri_near_white_solid,2,white_pixels(k,0,1,1,0))
static void PGFX_TOGETHER(2) tri_flat(const span *k){lit_pixels(k,0,0,0,0,1,0);}
static void PGFX_TOGETHER(2) tri_flat_solid(const span *k){lit_pixels(k,0,0,1,0,1,0);}
static void PGFX_TOGETHER(1) tri_flat_white(const span *k){white_pixels(k,0,0,0,1);}
static void PGFX_TOGETHER(1) tri_flat_white_solid(const span *k){white_pixels(k,0,1,0,1);}
/* The usual ways to see through: as much of it as alpha says; onto: and the rest of what is there, or (light) all of that. */
static inline void __attribute__((always_inline)) mixed_pixels(const span *k,const int four,const int light){
    gfx_out *out=k->out;uint16_t *zp=k->z;
    const uint8_t *const tex=k->tex;const uint16_t *const colors=k->colors;
    const uint32_t f=k->flags,mask=k->across<<8|k->down>>k->bits<<24,row=24-k->bits,duv=(k->dv>>8<<16)+(k->du>>8&0xffff);
    uint32_t z=k->zv,rb=k->rb,g=k->g,a=k->a,uv=(k->v>>8<<16)+(k->u>>8&0xffff),d=k->dither;
    for(unsigned n=k->n;n;n--){
        const uint32_t zn=f&TRI_W?far_off(z):z>>15,zb=*zp,at=uv&mask;
        if(f&(zn<zb?TRI_LESS:zn==zb?TRI_EQUAL:TRI_MORE)){
            const uint32_t t=texel(tex,colors,(at>>8&255)+(at>>row)),p=four?(t>>12)*(a+(a>>8))*17>>13:t&TRI_THERE||!(f&TRI_SOLID)?(a+128)>>5:0; /* 0 to 2048 */
            if(p){
                uint32_t r,e,b;const uint32_t o=*out;
                if(four){r=(t>>8&15)*(rb>>16)*17>>8;e=(t>>4&15)*g*17>>8;b=(t&15)*(rb&0xffff)*17>>8;} /* 8.8 */
                else{r=(t&31)*(rb>>16)*33>>10;e=(t>>6&31)*g*33>>10;b=(t>>11)*(rb&0xffff)*33>>10;}
                /* 31 * 65536 is all */
                r=(r*p>>11)*31+(o&31)*(light?65536u:65536u-32*p);
                e=(e*p>>11)*31+(o>>6&31)*(light?65536u:65536u-32*p);
                b=(b*p>>11)*31+(o>>11)*(light?65536u:65536u-32*p);
                r+=d;e+=d;b+=d;
                if(r>=32u<<16)r=31u<<16;
                if(e>=32u<<16)e=31u<<16;
                if(b>=32u<<16)b=31u<<16;
                *out=(gfx_out)(r>>16|e>>16<<6|b>>16<<11);
            }
            if(f&TRI_Z&&(four||t&TRI_THERE||!(f&TRI_SOLID)))*zp=(uint16_t)zn;
        }
        out++;zp++;z+=k->dz;rb+=k->drb;g+=k->dg;a+=k->da;uv+=duv;d^=0x8000;
    }
}
static void __attribute__((noinline)) tri_mixed(const span *k){
    const int light=(k->flags>>TRI_ONTO&15)==4;
    if(k->flags&TRI_4444){if(light)mixed_pixels(k,1,1);else mixed_pixels(k,1,0);}
    else if(light)mixed_pixels(k,0,1);else mixed_pixels(k,0,0);
}
/* Without a texture and without a look at the depth: a fade over the picture, a panel, a sky. color: 5.8 bits, 31 is all. */
static inline uint32_t __attribute__((always_inline)) of31(uint32_t c){c>>=3;return c-(c>>5);}
static void __attribute__((noinline)) tri_plain(const span *k){
    gfx_out *out=k->out;
    uint32_t rb=k->rb,g=k->g,d=(k->dither&0xffff)>>8;
    if(!(k->drb|k->dg)){ /* one color: two pixels at once */
        const uint32_t r=of31(rb>>16),e=of31(g),b=of31(rb&0xffff),f=d^0x80,one=(r+d)>>8|(e+d)>>8<<6|(b+d)>>8<<11,two=(r+f)>>8|(e+f)>>8<<6|(b+f)>>8<<11;
        unsigned n=k->n;const int odd=((uintptr_t)out&2)!=0&&n;
        if(odd){*out++=(gfx_out)one;n--;}
        const uint32_t both=odd?two|one<<16:one|two<<16;uint32_t *w=(uint32_t *)(void *)out;
        for(;n>=8;n-=8,w+=4){w[0]=both;w[1]=both;w[2]=both;w[3]=both;}
        for(;n>=2;n-=2)*w++=both;
        if(n)*(gfx_out *)(void *)w=(gfx_out)both;
        return;
    }
    for(unsigned n=k->n;n;n--){
        *out++=(gfx_out)((of31(rb>>16)+d)>>8|(of31(g)+d)>>8<<6|(of31(rb&0xffff)+d)>>8<<11);
        rb+=k->drb;g+=k->dg;d^=0x80;
    }
}
static void __attribute__((noinline)) tri_veil(const span *k){ /* as much as alpha says, and the rest of what is there */
    gfx_out *out=k->out;
    uint32_t rb=k->rb,g=k->g,a=k->a,d=(k->dither&0xffff)>>8;
    if(!(k->drb|k->dg|k->da)){ /* one color: two parts at once */
        const uint32_t p=(a>>8)+(a>>15),left=256-p,e0=(of31(g)*p>>8)+d,both=(of31(rb>>16)*p>>8)|(of31(rb&0xffff)*p>>8)<<16;
        uint32_t two=both+(d|d<<16),e=e0;
        const uint32_t flip=(both+((d^0x80)|(d^0x80)<<16))^two,flipe=((of31(g)*p>>8)+(d^0x80))^e0;
        for(unsigned n=k->n;n;n--){
            const uint32_t o=*out,c=((o&31)|(o>>11)<<16)*left+two;
            *out++=(gfx_out)((c>>8&31)|((o>>6&31)*left+e)>>8<<6|c>>24<<11);
            two^=flip;e^=flipe;
        }
        return;
    }
    for(unsigned n=k->n;n;n--){
        const uint32_t p=(a>>8)+(a>>15&1),left=256-p,o=*out;
        *out++=(gfx_out)(((of31(rb>>16)*p>>8)+(o&31)*left+d)>>8|((of31(g)*p>>8)+(o>>6&31)*left+d)>>8<<6|((of31(rb&0xffff)*p>>8)+(o>>11)*left+d)>>8<<11);
        rb+=k->drb;g+=k->dg;a+=k->da;d^=0x80;
    }
}
static inline uint32_t wide5(uint32_t c){return c<<3|c>>2;}
static inline uint32_t part(unsigned how,uint32_t alpha,uint32_t other){ /* 0-256 */
    switch(how){
        case 1:return alpha+(alpha>>7);
        case 2:return other+(other>>7);
        case 3:case 4:return 256;
        case 5:return 256-(alpha+(alpha>>7));
        case 6:return 256-(other+(other>>7));
        default:return 0;
    }
}
static inline int32_t within(int32_t c,int32_t most){return c<0?0:c>most?most:c;}
/* Anything else. */
static inline uint32_t deeper(uint32_t z,int32_t add){const int32_t v=(int32_t)z+add;return v<0?0:v>65535?65535:(uint32_t)v;}
static void PGFX_TOGETHER(2) tri_any(const span *k){
    const uint32_t f=k->flags,w=k->across+1,h=(k->down>>k->bits)+1;
    uint32_t z=k->zv,alpha=k->a,rb=k->rb,g=k->g,u=k->u,v=k->v,d=k->dither;
    const uint32_t row=k->bits;
    for(unsigned i=0;i<k->n;i++,z+=k->dz,rb+=k->drb,g+=k->dg,u+=k->du,v+=k->dv,alpha+=k->da,d^=0x8000){
        const uint32_t zn=f&TRI_W?deeper(far_off(z),k->add):z>>15,zb=k->z[i];
        if(!(f&(zn<zb?TRI_LESS:zn==zb?TRI_EQUAL:TRI_MORE)))continue;
        uint32_t c[3]={255,255,255},a=255; /* 8 bits each */
        if(f&TRI_COLOR){c[0]=rb>>24;c[1]=g>>8;c[2]=rb>>8&255;a=alpha>>8;}
        if(f&TRI_TEXTURE){
            int32_t x=(int32_t)u>>16,y=(int32_t)v>>16;
            x=f&TRI_CLAMP_S?within(x,(int32_t)w-1):x&(int32_t)(w-1);
            y=f&TRI_CLAMP_T?within(y,(int32_t)h-1):y&(int32_t)(h-1);
            const uint32_t t=texel(k->tex,k->colors,(uint32_t)y<<row|(uint32_t)x);
            uint32_t q[3],qa=255;
            if(f&TRI_4444){q[0]=(t>>8&15)*17;q[1]=(t>>4&15)*17;q[2]=(t&15)*17;qa=(t>>12)*17;}
            else{
                if(f&TRI_SOLID&&!(t&TRI_THERE))continue;
                q[0]=wide5(t&31);q[1]=wide5(t>>6&31);q[2]=wide5(t>>11);
            }
            for(unsigned j=0;j<3;j++)c[j]=c[j]*(q[j]+(q[j]>>7))>>8;
            a=a*(qa+(qa>>7))>>8;
        }
        if(a<f>>TRI_LEAST)continue;
        if(f&TRI_BLEND){
            const uint32_t b=k->out[i],o[3]={wide5(b&31),wide5(b>>6&31),wide5(b>>11)};
            for(unsigned j=0;j<3;j++){
                const uint32_t x=(c[j]*part(f>>TRI_FROM&15,a,o[j])+o[j]*part(f>>TRI_ONTO&15,a,c[j]))>>8;
                c[j]=x>255?255:x;
            }
        }
        else if(f&TRI_FOG)for(unsigned j=0;j<3;j++){
            const uint32_t x=c[j]+((k->fog>>(16-8*j)&255)*(256-(a+(a>>7)))>>8);
            c[j]=x>255?255:x;
        }
        if(f&TRI_Z)k->z[i]=(uint16_t)zn;
        k->out[i]=(gfx_out)((c[0]*7967+d)>>16|(c[1]*7967+d)>>16<<6|(c[2]*7967+d)>>16<<11); /* 255 is 31 */
    }
}
typedef struct { float bx,by,cx,cy,ax,ay; } shape; /* the first four times 16 / area; the corner, from the middle of the pixel 0, 0 */
static inline slope slope_of(const shape *k,float a,float b,float c){
    slope r;
    b-=a;c-=a;
    r.x=b*k->cy-c*k->by;r.y=c*k->bx-b*k->cx;
    r.at=a;
    return r;
}
static inline float value(const slope *k,float x,float y){return k->at+k->y*y+k->x*x;} /* in this order: y is the same for a row */
static inline float above(float a,float b){return a>b?a:b;}
static inline float under(float a,float b){return a<b?a:b;}
static const float each[SPAN]={0,1,1/2.0f,1/3.0f,1/4.0f,1/5.0f,1/6.0f,1/7.0f,1/8.0f,1/9.0f,1/10.0f,1/11.0f,1/12.0f,1/13.0f,1/14.0f,1/15.0f};
static inline int pixel_from(float x){return (int)ceilf((x-8)*(1/16.0f));} /* the first one whose middle is not before x */
/* Colors are 8.8 and go on by a whole number of 1/256 for each pixel, so up to 160 of them are lost at the end of a row: they stay
 * that far from 0 and 65280, then no check is needed. */
static inline float color(uint32_t c,unsigned shift){return 160+(float)(c>>shift&255)*(64960/255.0f);}
static inline float depth(unsigned z){return 16384+(float)z*(32768*65534/65535.0f);}
static inline float far_from(const tri_corner *c){const float v=tri_deep(c->w,c->z);return 64+(v<1?v:1)*2147483264.0f;}
static inline int inside(int a,int b,int c,int most){return a>=0&&b>=0&&c>=0&&a<=most&&b<=most&&c<=most;}
static float step_w(int i){return (float)(1u<<(3+(i>>2)))/(float)(8-(i&3));}
/* The color of a corner with fog: see TRI_TABLE. */
static uint32_t PGFX_TOGETHER(1) hazy(const tri *t,const tri_corner *c){
    const float w1=tri_from_w(c->w);
    float h=t->haze[63];
    if(w1>1/65536.0f&&c->w){
        union { float f;uint32_t u; } q;
        const float w=1/w1;
        q.f=w;
        int i=((int)(q.u>>23)-127)*4;
        if(i<0){i=0;h=t->haze[0];}
        else{
            while(i<63&&step_w(i+1)<=w)i++;
            if(i<63){const float a=step_w(i),b=step_w(i+1);h=(float)t->haze[i]+((float)t->haze[i+1]-(float)t->haze[i])*(w-a)/(b-a);}
        }
    }
    const uint32_t k=(uint32_t)(h+0.5f),left=256-(k+(k>>7)),v=c->color;
    if(k<4)return t->state.flags&TRI_BLEND?v:v|0xff000000u;
    return (t->state.flags&TRI_BLEND?v&0xff000000u:(255-k)<<24)|((v&0xff00ff)*left>>8&0xff00ff)|((v&0xff00)*left>>8&0xff00);
}
/* Rows y to end-1. */
/* Where a texture ends, only pixels outside of it need the slow way. The quick ones can be off by 1/256 texel more with each pixel. */
static inline int __attribute__((always_inline)) inside_all(uint32_t at,uint32_t to,uint32_t last,uint32_t n){
    const uint32_t off=(n+2)<<8,most=(last+1)<<16;
    return 2*off<most&&at-off<most-2*off&&to-off<most-2*off;
}
static inline void __attribute__((always_inline)) pixels_of(const job *j,const span *m){
    const uint32_t f=m->flags,n=m->n-1;
    if((f&TRI_CLAMP_S&&!inside_all(m->u,m->u+n*m->du,m->across,n))||(f&TRI_CLAMP_T&&!inside_all(m->v,m->v+n*m->dv,m->down>>m->bits,n)))tri_any(m);
    else j->pixels(m);
}
static uint32_t PGFX_TOGETHER(1) tri_rows(const job *j,gfx_out *to,uint16_t *zbuf,int y,int end){
    span m=j->m;uint32_t count=0;
    const float wx=j->w.x,sx=j->s.x,tx=j->u.x; /* here, as the compiler has to take them from memory again after each call otherwise */
    const int colored=j->colored,divide=j->textured&&!j->flat;
    for(;y<end;y++){
        const float yy=(float)(y*16+8);
        int x0=pixel_from(j->px+j->whole*(yy-j->py));
        int x1=pixel_from(yy<j->qy?j->px+j->upper*(yy-j->py):j->qx+j->lower*(yy-j->qy));
        if(x0>x1){const int swap=x0;x0=x1;x1=swap;}
        if(x0<j->x0)x0=j->x0;
        if(x1>j->x1)x1=j->x1;
        if(x0>=x1)continue;
        count+=(uint32_t)(x1-x0);
        const float fy=(float)y-j->ay,fx=(float)x0-j->ax;
        m.out=to+y*W+x0;m.z=zbuf+y*W+x0;
        m.dither=(y&1?0xe000u:0x2000u)^(x0&1?0x8000u:0);
        m.zv=j->deep?(uint32_t)value(&j->z,fx,fy):(uint32_t)(int32_t)value(&j->z,fx,fy);
        if(colored){
            m.rb=(uint32_t)(int32_t)value(&j->red,fx,fy)*65536u+(uint32_t)(int32_t)value(&j->blue,fx,fy);
            m.g=(uint32_t)(int32_t)value(&j->green,fx,fy);m.a=(uint32_t)(int32_t)value(&j->alpha,fx,fy);
        }
        if(!divide){
            if(j->flat){m.u=(uint32_t)(int32_t)value(&j->s,fx,fy);m.v=(uint32_t)(int32_t)value(&j->u,fx,fy);}
            m.n=(unsigned)(x1-x0);
            pixels_of(j,&m);
            continue;
        }
        /* The first and the last pixel of each 16 are right. */
        float wa=value(&j->w,fx,fy),sa=value(&j->s,fx,fy),ta=value(&j->u,fx,fy),w0=1/above(wa,1e-6f),s0=sa*w0,t0=ta*w0;
        for(;;){
            const int n=x1-x0<=SPAN?x1-x0:SPAN,last=x0+n==x1;
            const float go=(float)(last?n-1:SPAN),by=last?each[n-1]:1.0f/SPAN;
            wa+=wx*go;sa+=sx*go;ta+=tx*go;
            const float w1=1/above(wa,1e-6f),s1=sa*w1,t1=ta*w1;
            m.u=(uint32_t)(int32_t)s0;m.du=(uint32_t)(int32_t)((s1-s0)*by);
            m.v=(uint32_t)(int32_t)t0;m.dv=(uint32_t)(int32_t)((t1-t0)*by);
            m.n=(unsigned)n;
            pixels_of(j,&m);
            if(last)break;
            x0+=SPAN;s0=s1;t0=t1;
            m.out+=SPAN;m.z+=SPAN;m.zv+=SPAN*m.dz;
            if(colored){m.rb+=SPAN*m.drb;m.g+=SPAN*m.dg;m.a+=SPAN*m.da;}
        }
    }
    return count;
}
/* Both cores go through all commands, each at its own speed, and each draws only its rows: four in a row are for the same core. So of
 * every 64 rows core 1 has share.split * 4. Where something else changes than the picture (the large memory, which picture it is), they meet:
 * core 0 waits until the other has come so far, does it alone, and then both go on. */
enum { FEW=4 };
static inline int both(const gfx_3d *g,const tri *t){return t->who||g->share.two;} /* core 1 can be the first with a part */
static inline int for_us(const gfx_3d *g,const tri *t,int y){return ((((unsigned)y/FEW*7)&15)<g->share.split)==(t->who!=0);}
/* 1: core 1 has done enough for now. */
static int PGFX_FAST(draw)(gfx_3d *g,tri *t,uint16_t *zbuf){
    const job *const j=&t->now;
    if(!both(g,t)){t->pixels+=tri_rows(j,t->out,zbuf,t->y,j->end);t->y=j->end;return 0;}
    for(int y=t->y,left=2;y<j->end;){
        const int to=(y/FEW+1)*FEW<j->end?(y/FEW+1)*FEW:j->end;
        if(for_us(g,t,y)){
            t->pixels+=tri_rows(j,t->out,zbuf,y,to);
            if(t->who&&!--left&&to<j->end){t->y=to;return 1;}
        }
        y=to;
    }
    t->y=j->end;
    return 0;
}
/* 1: it is up to us, done() has to follow; 0: core 0 has done it; -1: not yet. */
static int meet(gfx_3d *g,tri *t){
    if(!both(g,t))return 1;
    const uint32_t k=t->meets+1;
    if(t->who){
        if(__atomic_load_n(&g->share.arrived,__ATOMIC_RELAXED)!=k){g->share.when=g->clock?g->clock():0;__atomic_store_n(&g->share.arrived,k,__ATOMIC_RELEASE);}
        if(__atomic_load_n(&g->share.done,__ATOMIC_ACQUIRE)!=k)return -1;
        t->meets=k;
        return 0;
    }
    const uint32_t from=g->clock?g->clock():0;
    if(__atomic_load_n(&g->share.arrived,__ATOMIC_ACQUIRE)==k)t->behind-=(int32_t)(from-g->share.when);
    else{
        while(__atomic_load_n(&g->share.arrived,__ATOMIC_ACQUIRE)!=k){}
        t->behind+=(int32_t)((g->clock?g->clock():0)-from);
    }
    t->meets=k;
    return 1;
}
static void done(gfx_3d *g,const tri *t){if(g->share.two)__atomic_store_n(&g->share.done,t->meets,__ATOMIC_RELEASE);}
/* Makes t->now ready for the rows from t->y on, if there are any for us. */
static void PGFX_TOGETHER(1) triangle(const gfx_3d *g,tri *t,const tri_corner *a,const tri_corner *b,const tri_corner *c){
    uint32_t f=t->state.flags;
    const int64_t area=(int64_t)(b->x-a->x)*(c->y-a->y)-(int64_t)(c->x-a->x)*(b->y-a->y);
    if(!area||f&(area>0?TRI_FRONT:TRI_BACK))return;
    /* From the top corner down. Two triangles with a common edge go along it in the same way, so that no pixel is in both or in none. */
    const tri_corner *p=a,*q=b,*r=c,*o;
    if(q->y<p->y){o=p;p=q;q=o;}
    if(r->y<q->y){o=q;q=r;r=o;}
    if(q->y<p->y){o=p;p=q;q=o;}
    int y=(p->y+7)>>4,end=(r->y+7)>>4;
    if(y<t->state.y0)y=t->state.y0;
    if(end>t->state.y1)end=t->state.y1;
    if(y>=end)return;
    const int least=p->x<q->x?p->x<r->x?p->x:r->x:q->x<r->x?q->x:r->x,most=p->x>q->x?p->x>r->x?p->x:r->x:q->x>r->x?q->x:r->x;
    if((least+7)>>4>=t->state.x1||(most+7)>>4<=t->state.x0)return;
    t->triangles++;
    if(both(g,t)){
        int first=y;
        while(first<end&&!for_us(g,t,first))first=(first/FEW+1)*FEW;
        if(first>=end)return;
    }
    const float k=16/((float)(int32_t)(area>>32)*4294967296.0f+(float)(uint32_t)area);
    const shape form={(float)(b->x-a->x)*k,(float)(b->y-a->y)*k,(float)(c->x-a->x)*k,(float)(c->y-a->y)*k,(float)(a->x-8)*(1/16.0f),(float)(a->y-8)*(1/16.0f)};
    const int deep=(f&TRI_W)!=0;
    job *const j=&t->now;
    j->z=deep?slope_of(&form,far_from(a),far_from(b),far_from(c)):slope_of(&form,depth(a->z),depth(b->z),depth(c->z));
    span m;
    m.rb=m.drb=m.g=m.dg=m.a=m.da=m.u=m.du=m.v=m.dv=m.across=m.down=m.bits=m.n=0;m.tex=NULL;m.colors=NULL;
    m.out=NULL;m.z=NULL;m.zv=m.dither=0;m.add=0;
    int level=0,flat=0; /* flat: no division for each 16 pixels */
    const int textured=f&TRI_TEXTURE,hazed=(t->state.shape&TRI_TABLE)!=0;
    const uint32_t ca=hazed?hazy(t,a):a->color,cb=hazed?hazy(t,b):b->color,cc=hazed?hazy(t,c):c->color;
    m.dz=(uint32_t)(int32_t)j->z.x;
    if(f&TRI_COLOR){
        j->red=slope_of(&form,color(ca,16),color(cb,16),color(cc,16));
        j->green=slope_of(&form,color(ca,8),color(cb,8),color(cc,8));
        j->blue=slope_of(&form,color(ca,0),color(cb,0),color(cc,0));
        j->alpha=slope_of(&form,color(ca,24),color(cb,24),color(cc,24));
        m.drb=(uint32_t)(int32_t)j->red.x*65536u+(uint32_t)(int32_t)j->blue.x;m.dg=(uint32_t)(int32_t)j->green.x;m.da=(uint32_t)(int32_t)j->alpha.x;
    }
    if(textured){
        const float wa=tri_from_w(a->w),wb=tri_from_w(b->w),wc=tri_from_w(c->w);
        /* one size for all of it: about a texel for a pixel */
        const uint32_t shape=t->state.shape;
        float texels=fabsf((float)(b->s-a->s)*(float)(c->t-a->t)-(float)(c->s-a->s)*(float)(b->t-a->t))*(1/16.0f)*fabsf(k);
        const uint8_t *from=t->texture;
        int across=shape&15,down=shape>>4&15;
        const unsigned two=!(shape&TRI_INDEXED); /* bytes a texel, less 1 */
        if(inside(a->s,b->s,c->s,16<<across))f&=~(uint32_t)TRI_CLAMP_S;
        if(inside(a->t,b->t,c->t,16<<down))f&=~(uint32_t)TRI_CLAMP_T;
        for(;(texels>2||level<t->least)&&level+1<(int)(shape>>8&15);level++){
            from+=1u<<(across+down)<<two;
            if(across)across--;
            if(down)down--;
            texels*=0.25f;
        }
        m.tex=from;m.colors=two?NULL:t->colors;
        m.across=(1u<<across)-1;m.down=((1u<<down)-1)<<across;m.bits=(uint32_t)across;
        const float texel=4096.0f/(float)(1<<level); /* 1/16 texels to 16.16 */
        /* Straight on, a texel is off by at most a quarter of how much w changes times how many texels there are. */
        const float high=above(wa,above(wb,wc)),low=under(wa,under(wb,wc));
        const float wide=above(above(fabsf((float)(b->s-a->s)),fabsf((float)(c->s-a->s))),above(fabsf((float)(b->t-a->t)),fabsf((float)(c->t-a->t))));
        flat=(high-low)*wide*texel<=low*(4*0.15f*65536)&&most-least<32*16;
        if(flat){
            j->s=slope_of(&form,a->s*texel,b->s*texel,c->s*texel);j->u=slope_of(&form,a->t*texel,b->t*texel,c->t*texel);
            m.du=(uint32_t)(int32_t)j->s.x;m.dv=(uint32_t)(int32_t)j->u.x;
        }else{
            j->w=slope_of(&form,wa,wb,wc);
            j->s=slope_of(&form,a->s*wa*texel,b->s*wb*texel,c->s*wc*texel);
            j->u=slope_of(&form,a->t*wa*texel,b->t*wb*texel,c->t*wc*texel);
        }
    }
    void (*pixels)(const span *)=tri_any;
    const int white=(ca&cb&cc&0xffffff)==0xffffff;
    const uint32_t how=f&(TRI_TEXTURE|TRI_COLOR),test=f&TRI_ANY;
    if(how==(TRI_TEXTURE|TRI_COLOR)&&!(f>>TRI_LEAST)){
        if(f&TRI_BLEND){
            if(!(deep&&m.add)&&(f>>TRI_FROM&15)==1&&((f>>TRI_ONTO&15)==4||(f>>TRI_ONTO&15)==5))pixels=tri_mixed;
        }else if(f&TRI_4444)pixels=tri_any;
        else if(f&TRI_FOG&&(ca&cb&cc)>>24!=255&&!m.add)pixels=deep&&test==TRI_LESS&&f&TRI_Z&&f&TRI_SHARED?f&TRI_SOLID?tri_near_solid_fog:tri_near_fog:tri_fog;
        else if(test==TRI_ANY&&!(f&TRI_Z))pixels=white?f&TRI_SOLID?tri_flat_white_solid:tri_flat_white:f&TRI_SOLID?tri_flat_solid:tri_flat;
        else if(deep){
            if(f&TRI_Z&&!m.add&&(test==TRI_LESS||test==(TRI_LESS|TRI_EQUAL)))
                pixels=test==TRI_LESS?white?f&TRI_SOLID?tri_near_white_solid:tri_near_white:f&TRI_SOLID?tri_near_solid:tri_near:f&TRI_SOLID?tri_near_equal_solid:tri_near_equal;
        }else if(f&TRI_Z&&test&&test!=TRI_ANY&&test!=TRI_EQUAL&&test!=(TRI_LESS|TRI_MORE)){
            pixels=f&TRI_SOLID?tri_solid:test==TRI_LESS?tri_less:test==(TRI_LESS|TRI_EQUAL)?tri_less_equal:test==TRI_MORE?tri_more:tri_more_equal;
        }
    }
    else if(how==TRI_COLOR&&test==TRI_ANY&&!(f&TRI_Z)&&!(f>>TRI_LEAST)){
        if(!(f&(TRI_BLEND|TRI_FOG)))pixels=tri_plain;
        else if(f&TRI_BLEND&&(f>>TRI_FROM&15)==1&&(f>>TRI_ONTO&15)==5)pixels=tri_veil;
    }
    const int plain=pixels==tri_flat_white||pixels==tri_flat_white_solid||pixels==tri_near_white||pixels==tri_near_white_solid;
    if(plain){m.g=(uint32_t)color(255,0);m.rb=m.g*65537u;m.a=m.g;} /* the same everywhere */
    m.flags=f;m.add=(int32_t)t->state.shape>>16;m.fog=t->fog;
    j->m=m;j->pixels=pixels;
    j->px=(float)p->x;j->py=(float)p->y;j->qx=(float)q->x;j->qy=(float)q->y;
    j->whole=(float)(r->x-p->x)/(float)(r->y-p->y);
    j->upper=q->y>p->y?(float)(q->x-p->x)/(float)(q->y-p->y):0;j->lower=r->y>q->y?(float)(r->x-q->x)/(float)(r->y-q->y):0;
    j->ax=form.ax;j->ay=form.ay;
    j->end=end;j->x0=t->state.x0;j->x1=t->state.x1;j->deep=deep;j->flat=flat;j->textured=textured!=0;j->colored=f&TRI_COLOR&&!plain;
    t->y=y;
}
static int start(gfx_3d *g,gfx_screen *v){
    tri *t=here(v);
    memset(t,0,2*sizeof *t);
    memset(&g->share,0,sizeof g->share);g->share.split=6; /* core 1 has the link too */
    t->state.flags=TRI_COLOR|TRI_ANY;t->state.x1=W;t->state.y1=H;
    t->last=0xffffffffu;
    t->out=g->swap?g->swap(0):NULL;
    g->tri=t->out!=NULL;
    return g->tri;
}
static int PGFX_TOGETHER(2) set_state(const gfx_3d *g,tri *t,const uint32_t *d){
    tri_state n;
    memcpy(&n,d,sizeof n);
    if(n.x0>n.x1||n.x1>W||n.y0>n.y1||n.y1>H||!(n.flags&(TRI_TEXTURE|TRI_COLOR)))return 0;
    if(n.flags&TRI_TEXTURE){
        int across=n.shape&15,down=n.shape>>4&15;uint32_t size=0;
        const unsigned levels=n.shape>>8&15;
        if(across>8||down>8||!levels||levels>9||n.shape>>14&3||(n.shape&TRI_INDEXED?!t->colors:n.texture&1))return 0;
        for(unsigned i=0;i<levels;i++){size+=1u<<(across+down)<<!(n.shape&TRI_INDEXED);across-=across>0;down-=down>0;}
        if(!g->large||n.texture>=g3d_free(g)||size>g3d_free(g)-n.texture)return 0;
        t->texture=g->large+n.texture;
    }
    t->state=n;
    return 1;
}
static void all(uint16_t *p,unsigned v,unsigned n){
    if(n&&(uintptr_t)p&2){*p++=(uint16_t)v;n--;}
    uint32_t *w=(uint32_t *)(void *)p;const uint32_t two=v<<16|v;
    for(;n>=8;n-=8,w+=4){w[0]=two;w[1]=two;w[2]=two;w[3]=two;}
    for(p=(uint16_t *)(void *)w;n;n--)*p++=(uint16_t)v;
}
/* A texture of 16 bits a texel from one of 8, then each smaller size: the mean of what is there of 4 texels. */
static int __attribute__((noinline)) unpack(gfx_3d *g,const uint32_t *d){
    tri_unpack k;uint16_t color[256];
    memcpy(&k,d,sizeof k);
    unsigned across=k.shape&15,down=k.shape>>4&15,levels=k.shape>>8;
    uint32_t size=0;
    if(across>8||down>8||!levels||levels>1+(across<down?across:down)||k.to&1||k.palette&3)return 0;
    for(unsigned i=0;i<levels;i++)size+=2u<<(across+down-2*i);
    if(!g->large||k.from>=g3d_free(g)||k.to>=g3d_free(g)||k.palette>=g3d_free(g)||(1u<<(across+down))>g3d_free(g)-k.from||
        size>g3d_free(g)-k.to||1024>g3d_free(g)-k.palette)return 0;
    const uint32_t *p=(const uint32_t *)(const void *)(g->large+k.palette);
    for(unsigned i=0;i<256;i++){const uint32_t c=p[i]&0xffffff;color[i]=tri_texel(c>>16,c>>8&255,c&255,c!=k.key);}
    const uint8_t *in=g->large+k.from;uint16_t *out=(uint16_t *)(void *)(g->large+k.to);
    for(uint32_t n=1u<<(across+down);n;n--)*out++=color[*in++];
    for(const uint16_t *at=(const uint16_t *)(void *)(g->large+k.to);--levels;){
        const unsigned w=1u<<across;
        for(unsigned y=0;y<1u<<down;y+=2,at+=w)for(unsigned x=0;x<w;x+=2,at+=2){
            const uint32_t q[4]={at[0],at[1],at[w],at[w+1]};
            uint32_t sum=0,n=0; /* red, blue and green with 10 bits each */
            for(unsigned i=0;i<4;i++)if(q[i]&TRI_THERE){sum+=(q[i]&31)|(q[i]>>11)<<10|(q[i]>>6&31)<<20;n++;}
            if(!n)*out++=(uint16_t)q[0];
            else if(n==4){sum+=2u<<20|2u<<10|2;*out++=(uint16_t)((sum>>2&31)|(sum>>12&31)<<11|(sum>>22&31)<<6|TRI_THERE);}
            else *out++=(uint16_t)(((sum&1023)/n)|((sum>>10&1023)/n)<<11|((sum>>20)/n)<<6|(n>1?TRI_THERE:0));
        }
        across--;down--;
    }
    return 1;
}
/* The smaller sizes of a texture with 8 bits a texel, behind it: of each 4 texels the one that is most like all of them. */
static int __attribute__((noinline)) smaller(gfx_3d *g,const uint32_t *d){
    tri_unpack k;
    memcpy(&k,d,sizeof k);
    unsigned across=k.shape&15,down=k.shape>>4&15,levels=k.shape>>8;
    uint32_t size=0;
    if(across>8||down>8||!levels||levels>1+(across<down?across:down)||k.palette&1)return 0;
    for(unsigned i=0;i<levels;i++)size+=1u<<(across+down-2*i);
    if(!g->large||k.from>=g3d_free(g)||k.palette>=g3d_free(g)||size>g3d_free(g)-k.from||512>g3d_free(g)-k.palette)return 0;
    const uint16_t *const color=(const uint16_t *)(const void *)(g->large+k.palette);
    const uint8_t *at=g->large+k.from;uint8_t *out=g->large+k.from+(1u<<(across+down));
    while(--levels){
        const unsigned w=1u<<across;
        for(unsigned y=0;y<1u<<down;y+=2,at+=w)for(unsigned x=0;x<w;x+=2,at+=2){
            const uint8_t q[4]={at[0],at[1],at[w],at[w+1]};
            unsigned best=0;
            if(q[0]!=q[1]||q[0]!=q[2]||q[0]!=q[3]){
                int c[4][4],all[4]={0};int32_t least=0x7fffffff;
                for(unsigned i=0;i<4;i++){
                    const int v=color[q[i]];
                    c[i][0]=v&31;c[i][1]=v>>6&31;c[i][2]=v>>11;c[i][3]=v&TRI_THERE; /* all or nothing counts as much as black or white */
                    for(unsigned j=0;j<4;j++)all[j]+=c[i][j];
                }
                for(unsigned i=0;i<4;i++){
                    int32_t far=0;
                    for(unsigned j=0;j<4;j++)far+=(4*c[i][j]-all[j])*(4*c[i][j]-all[j]);
                    if(far<least){least=far;best=i;}
                }
            }
            *out++=q[best];
        }
        across--;down--;
    }
    return 1;
}
static void clear(const gfx_3d *g,tri *t,uint16_t *zbuf,unsigned what,unsigned z,uint32_t c){
    const unsigned x=t->state.x0,n=t->state.x1-x;
    for(unsigned y=t->state.y0;y<t->state.y1;y++){
        if(both(g,t)&&!for_us(g,t,(int)y))continue;
        if(what&1)all(t->out+y*W+x,tri_texel(c>>16&255,c>>8&255,c&255,0),n);
        if(what&2)all(zbuf+y*W+x,z,n);
    }
}
static uint32_t now(const gfx_3d *g){return g->clock?g->clock():0;}
enum { MORE=255 };
static uint8_t begin(tri *t,const uint32_t *data,unsigned bytes){
    const unsigned n=bytes/4;
    t->i=1;t->n=0;t->sub=t->subs=0;t->pack.on=0;t->y=t->now.end=0;
    if(bytes&3||n<2||n>FRAME)return GFX_BAD_LENGTH;
    const uint32_t number=__builtin_bswap32(data[0]);
    if(number==t->last)return GFX_OK; /* it has been here */
    t->last=number;t->n=n;
    for(unsigned j=1;j<n;j++)t->d[j]=__builtin_bswap32(data[j]);
    return GFX_OK;
}
static uint32_t PGFX_TOGETHER(1) bits(tri *t,unsigned n){ /* 0 at the end of all */
    const uint32_t at=t->pack.at,i=at>>5,k=at&31;
    t->pack.at=at+n;
    if(i>=t->pack.end)return 0;
    uint32_t v=t->d[i]>>k;
    if(k+n>32&&i+1<t->pack.end)v|=t->d[i+1]<<(32-k);
    return v&((1u<<n)-1);
}
static int less(tri *t,unsigned n){return (int)(bits(t,n)<<(32-n))>>(32-n);}
static int16_t PGFX_TOGETHER(1) along(tri *t,int *had){
    const uint32_t k=bits(t,2);
    if(k){const int v=k==1?had[1]:k==2?(int)bits(t,11):(int)bits(t,14)-8192;had[1]=had[0];had[0]=v;}
    return (int16_t)had[0];
}
static int PGFX_TOGETHER(2) pick(const gfx_3d *g,tri *t,uint32_t v,int least){
    const uint32_t k=v>>18,across=k/7,down=across+k%7-3;
    tri_state n=t->state;
    if(across>8||down>8)return 0;
    n.flags|=TRI_TEXTURE;n.texture=(v&0x3ffff)*32;n.shape=(n.shape&0xfffff000u)|across|down<<4|((across<down?across:down)+1)<<8;
    if(!set_state(g,t,(const uint32_t *)(const void *)&n))return 0;
    t->least=least;
    return 1;
}
static int PGFX_TOGETHER(2) colors(const gfx_3d *g,tri *t,uint32_t v){
    v*=512;
    if(!g->large||v>=g3d_free(g)||512>g3d_free(g)-v)return 0;
    t->colors=(const uint16_t *)(const void *)(g->large+v);
    return 1;
}
/* The next triangle of a TRI_PACK, or none if it ends. */
static uint8_t PGFX_TOGETHER(1) packed(const gfx_3d *g,tri *t){
    for(;;){
        const uint32_t what=bits(t,2);
        if(what<2){
            tri_corner *c[3];uint8_t at[3]={t->pack.prev[0],t->pack.prev[2],0};
            for(unsigned j=what?2:0;j<3;j++){
                const uint32_t k=bits(t,2);
                if(k==3){
                    static const uint8_t many[2][4]={{6,8,10,14},{7,10,13,19}};
                    unsigned n=many[0][bits(t,2)];
                    at[j]=t->pack.next++;c[j]=t->corner+at[j];
                    t->pack.x+=less(t,n);t->pack.y+=less(t,n);
                    n=many[1][bits(t,2)];t->pack.w=(t->pack.w+(uint32_t)less(t,n))&0x3ffff;
                    c[j]->x=(int16_t)t->pack.x;c[j]->y=(int16_t)t->pack.y;c[j]->z=(uint16_t)(t->pack.w<<14);c[j]->w=(uint16_t)(t->pack.w>>2);
                    c[j]->s=along(t,t->pack.s);c[j]->t=along(t,t->pack.t);
                    if(bits(t,1)){
                        uint32_t v=t->pack.color;
                        if(bits(t,1)){const uint32_t b=bits(t,18);v=(v&0xff000000u)|(b&63)<<18|(b>>6&63)<<10|(b>>12&63)<<2;}
                        else{const uint32_t b=bits(t,12);v=(v&0xff000000u)|((v>>18)+((b&15)^8)-8)<<26>>8|((v>>10)+((b>>4&15)^8)-8)<<26>>16|((v>>2)+((b>>8&15)^8)-8)<<26>>24;}
                        if(bits(t,1))v=(v&0xffffffu)|bits(t,8)<<24;
                        t->pack.color=v;
                    }
                    c[j]->color=t->pack.color|(t->pack.color>>6&0x030303);
                    continue;
                }
                if(k==0||(k==2&&bits(t,1))){const uint32_t b=bits(t,2);at[j]=t->pack.prev[b<3?b:0];}
                else at[j]=(uint8_t)bits(t,8);
                if(k==2){c[j]=t->corner+at[j];c[j]->s=along(t,t->pack.s);c[j]->t=along(t,t->pack.t);}
            }
            if(t->pack.at>32*t->pack.end)return GFX_BAD_LENGTH;
            memcpy(t->pack.prev,at,3);
            triangle(g,t,t->corner+at[0],t->corner+at[1],t->corner+at[2]);
            return GFX_OK;
        }
        const uint32_t k=what==2?bits(t,2):2;
        if(k==0){const int least=bits(t,1)?2:0;if(!pick(g,t,bits(t,24),least))return GFX_BAD_COORD;}
        else if(k==1){if(!colors(g,t,bits(t,14)))return GFX_BAD_COORD;}
        else{t->pack.on=0;return k==3&&t->pack.at<=32*t->pack.end?GFX_OK:GFX_BAD_LENGTH;}
    }
}
/* The commands of the part. Core 1 comes back with MORE after each triangle, as it has the link to look after. */
static uint8_t PGFX_TOGETHER(2) run(gfx_3d *g,tri *t,uint16_t *zbuf){
    const uint32_t *const d=t->d;const unsigned n=t->n;
    unsigned i=t->i;
    for(;;){
        if(t->y<t->now.end){
            const int more=draw(g,t,zbuf);
            if(t->who&&(more||t->sub<t->subs||t->pack.on||i<n)){t->i=i;return MORE;}
        }
        if(t->sub<t->subs){
            const unsigned j=t->sub++;const uint8_t *const p=t->list+3*j;
            if(t->list)triangle(g,t,t->corner+p[0],t->corner+p[1],t->corner+p[2]);
            else triangle(g,t,t->corner+t->fan,t->corner+t->fan+j+1,t->corner+t->fan+j+2);
            continue;
        }
        if(t->pack.on){
            const uint8_t status=packed(g,t);
            if(status!=GFX_OK)return status;
            continue;
        }
        if(i>=n)return GFX_OK;
        const uint32_t what=d[i]&255,count=d[i]>>8&255,more=d[i]>>16;
        const unsigned left=n-++i;
        if(what==TRI_END)return GFX_OK;
        if(what&TRI_ONE){
            const uint32_t how=d[i-1];
            tri_corner *c[3];
            unsigned j;
            for(j=0;j<3;j++){
                c[j]=t->corner+(how>>(TRI_AT+8*j)&255);
                if(how&TRI_NEW<<j){
                    if(n-i<3)break;
                    const uint32_t q=d[i],r=d[i+1],p=d[i+2],w=q>>26|(r&0xfff)<<6;
                    *c[j]=(tri_corner){(int16_t)((q&0x1fff)-1024),(int16_t)((q>>13&0x1fff)-1024),(uint16_t)(w<<14),(uint16_t)(w>>2),
                        (int16_t)((r>>12&0x3fff)-8192),(int16_t)((r>>26|(p&0xff)<<6)-8192),p>>8|0xff000000u};
                    i+=3;
                }else if(how&TRI_MOVED<<j){
                    if(i>=n)break;
                    c[j]->s=(int16_t)((d[i]&0x3fff)-8192);c[j]->t=(int16_t)((d[i]>>14&0x3fff)-8192);i++;
                }
            }
            if(j<3||(how&TRI_THIN&&i>=n))return GFX_BAD_LENGTH;
            if(how&TRI_THIN){const uint32_t a=d[i++];for(j=0;j<3;j++)c[j]->color=(c[j]->color&0xffffff)|(a>>8*j&255)<<24;}
            triangle(g,t,c[0],c[1],c[2]);
        }else if(what==TRI_STATE){
            if(left<sizeof(tri_state)/4||!set_state(g,t,d+i))return GFX_BAD_COORD;
            t->least=0;i+=sizeof(tri_state)/4;
        }else if(what==TRI_CORNERS){
            if(left<4*count||more+count>TRI_PLACES)return GFX_BAD_COORD;
            memcpy(t->corner+more,d+i,16*count);i+=4*count;
        }else if(what==TRI_FAN){
            if(more+count>TRI_PLACES)return GFX_BAD_COORD;
            t->list=NULL;t->fan=more;t->sub=0;t->subs=count>2?count-2:0;
        }else if(what==TRI_LIST){
            if(left<(3*count+3)/4)return GFX_BAD_LENGTH;
            t->list=(const uint8_t *)(d+i);t->sub=0;t->subs=count;
            i+=(3*count+3)/4;
        }else if(what==TRI_CLEAR){
            if(!left)return GFX_BAD_LENGTH;
            clear(g,t,zbuf,count,more,d[i++]);
        }else if(what==TRI_PACK){
            if(more>left)return GFX_BAD_LENGTH;
            memset(&t->pack,0,sizeof t->pack);
            t->pack.at=32*i;t->pack.end=i+more;t->pack.color=0xff000000u;t->pack.next=(uint8_t)count;t->pack.on=1;
            i+=more;
        }else if(what==TRI_COLORS){
            if(!colors(g,t,d[i-1]>>8))return GFX_BAD_COORD;
        }else if(what==TRI_PICK||what==TRI_SKETCH){
            if(!pick(g,t,d[i-1]>>8,what==TRI_SKETCH?2:0))return GFX_BAD_COORD;
        }else if(what==TRI_HAZE){
            if(left<(count?17u:1u))return GFX_BAD_LENGTH;
            t->fog=d[i++];
            if(count){memcpy(t->haze,d+i,64);i+=16;}
        }else if(what==TRI_BYTES||what==TRI_UNPACK||what==TRI_SWAP){
            if(what==TRI_BYTES&&(left<1+more||!g->large||d[i]>=g3d_free(g)||4*more>g3d_free(g)-d[i]))return GFX_BAD_COORD;
            if(what==TRI_UNPACK&&left<sizeof(tri_unpack)/4)return GFX_BAD_COORD;
            const int we=meet(g,t);
            if(we<0){t->i=i-1;return MORE;}
            if(we){
                g->share.bad=0;
                if(what==TRI_BYTES)memcpy(g->large+d[i],d+i+1,4*more);
                else if(what==TRI_UNPACK)g->share.bad=!(count?smaller:unpack)(g,d+i);
                else{
                    t->pictures++;
                    if(!(count&1)){
                        if(g->share.two){ /* the next picture's rows, so that both are ready at the same time */
                            if(t->behind>300&&g->share.split>2)g->share.split--;
                            else if(t->behind<-300&&g->share.split<12)g->share.split++;
                            t->behind=0;
                        }
                        const uint32_t then=now(g);
                        t->out=g->swap(1);
                        t->waiting+=now(g)-then;
                    }
                }
                done(g,t);
            }else if(what==TRI_SWAP)t->out=t[-1].out;
            if(g->share.bad)return GFX_BAD_COORD;
            i+=what==TRI_BYTES?1+more:what==TRI_UNPACK?sizeof(tri_unpack)/4:0;
        }else return GFX_BAD_OPCODE;
    }
}
uint8_t tri_stream(gfx_3d *g,gfx_screen *v,gfx_surface *s,const uint32_t *data,unsigned bytes){
    tri *t=here(v);
    if(bytes&3||bytes<8||bytes>4*FRAME)return GFX_BAD_LENGTH;
    if(!g->tri&&!start(g,v))return GFX_BAD_IMAGE;
    const uint32_t from=now(g),waited=t->waiting;
    uint8_t status=begin(t,data,bytes);
    if(status==GFX_OK)status=run(g,t,s->pix);
    t->drawing+=now(g)-from-(t->waiting-waited);
    if(!g->share.two){ /* core 1 was not there: it goes on from here */
        const uint32_t pixels=t[1].pixels;
        t[1]=t[0];t[1].who=1;t[1].pixels=pixels;t[1].n=0;t[1].i=1;t[1].pack.on=0;
    }
    return status;
}
int tri_other(gfx_3d *g,gfx_screen *v,gfx_surface *s,const uint32_t *data,unsigned bytes){
    tri *t=here(v)+1;
    if(!g->share.part){
        if(begin(t,data,bytes)!=GFX_OK)return 1;
        g->share.part=1;
    }
    const uint32_t i=t->i,sub=t->sub;const int y=t->y;
    if(run(g,t,s->pix)!=MORE){g->share.part=0;return 1;}
    return t->i==i&&t->sub==sub&&t->y==y?-1:0;
}
uint8_t tri_count(gfx_3d *g,gfx_screen *v,const uint8_t *p,unsigned len,uint8_t *reply,uint8_t *replylen){
    tri *t=here(v);
    if(len!=1)return GFX_BAD_LENGTH;
    if(!g->on||!g->tri)return GFX_BAD_IMAGE;
    gfx_put32(reply,t->pictures);gfx_put32(reply+4,t->triangles);gfx_put32(reply+8,t->pixels+t[1].pixels);gfx_put32(reply+12,t->drawing);gfx_put32(reply+16,t->waiting);gfx_put32(reply+20,now(g));
    *replylen=24;
    if(p[0]&1)t->pictures=t->triangles=t[1].pixels=t->pixels=t->drawing=t->waiting=0;
    return GFX_OK;
}
