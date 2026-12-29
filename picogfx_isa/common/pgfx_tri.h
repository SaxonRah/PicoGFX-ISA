/* SPDX-License-Identifier: GPL-2.0-or-later
 * Triangles that the PC sends for each picture, in 16-bit color with a Z-buffer, as a 3dfx card draws them. They are
 * for games that work out their corners themselves. The picture is drawn into the one of the two for the monitor
 * that is not shown (daughter/video.c), and the Z-buffer takes the memory of the RGB565 surface.
 *
 * The PC writes 32-bit numbers, little endian, to G3D_STREAM as blocks of format GFX_MEMORY. Each 640 bytes of a block stand
 * alone. They begin with a number that differs from the one before, as a frame can arrive twice, and then
 * hold whole commands. A command begins with what + n * 256 + more * 65536. */
#ifndef PGFX_TRI_H
#define PGFX_TRI_H
#include "pgfx_3d.h"
enum {
    TRI_END,      /* the rest of the 640 bytes is not looked at */
    TRI_STATE,    /* a tri_state follows, for all that comes after it */
    TRI_CORNERS,  /* n tri_corner follow, for places more, more+1... of 256 */
    TRI_FAN,      /* a triangle of the corners more, more+1, more+2, one of more, more+2, more+3... n corners in all */
    TRI_LIST,     /* n triangles: three bytes each follow, places of corners; filled up to 4 bytes */
    TRI_CLEAR,    /* what is inside of the limits; n: 1: color, 2: Z, to more. The color follows, as in tri_corner */
    TRI_SWAP,     /* to the monitor with it, without a tear. n: 1: it goes on in the same picture, for measurements */
    TRI_UNPACK,   /* a tri_unpack follows: makes a texture of 16 bits a texel and its smaller sizes from one of 8 bits with a palette. n: 1: only
                   * the smaller sizes, of 8 bits too, behind it; palette is then one for TRI_COLORS, and to and key are not looked at */
    TRI_PICK,     /* another texture: n and more together are its place / 32 in the large memory + 262144 * (log2 of w * 7 + log2 of h - log2 of w + 3),
                   * with all smaller sizes that TRI_UNPACK can make; one side is at most 8 times the other. The rest of the tri_state stays */
    TRI_HAZE,     /* the color of the fog follows, as in tri_corner. n not 0: then 64 bytes, how much of it there is at each step of w, for TRI_TABLE */
    TRI_BYTES,    /* more * 4 bytes, for the place that follows first, a number of 32 bits, in the large memory */
    TRI_COLORS,   /* n and more together * 512: where in the large memory 256 colors of 16 bits are, as tri_texel has them, for TRI_INDEXED */
    TRI_SKETCH,   /* as TRI_PICK, but the two largest sizes are not there yet, so none of them is taken */
    TRI_PACK,     /* more words of bits follow: triangles, see below. n: the place of the first new corner */
    TRI_ONE=128   /* a triangle and what is new of its corners: see TRI_NEW */
};
/* TRI_ONE has bits for the 3 corners: TRI_NEW << i: all of it follows, or TRI_MOVED << i: only its place in the texture does. TRI_THIN: one
 * more number follows at the end with the alpha of the three, 8 bits each; without it, new ones have 255. The places are in the upper 24
 * bits, 8 each. A new corner is 96 bits: x + 1024 and y + 1024, 13 each; 1/w, 18: 5 bits exponent, 13 of its size; s + 8192 and
 * t + 8192, 14 each; blue, green, red. A moved one is 32 bits: s and t in the same way. */
enum { TRI_NEW=1, TRI_MOVED=8, TRI_THIN=64, TRI_AT=8 };
enum { TRI_PLACES=256 };
/* The bits of TRI_PACK begin at the lowest of each word, and so does each number. Two of them say what comes:
 *   0  a triangle: three corners
 *   1  a triangle: corners 0 and 2 of the one before, and one corner
 *   2  something else, by two more bits: 0: TRI_SKETCH if one more bit is 1, else TRI_PICK, and its number, 24 bits; 1: that of TRI_COLORS, 14 bits;
 *      3: the end
 * A corner has two bits as well:
 *   0  one of the triangle before, 2 bits, as it is
 *   1  the one at a place, 8 bits, as it is
 *   2  1 and one of the triangle before, 2 bits, or 0 and a place, 8 bits; and a new s and t
 *   3  a new one, for the next place, after 255 comes 0:
 *      x and y: what to add to those of the new corner before; two bits first: with 6, 8, 10 or 14 bits each
 *      1/w: the same way for a number of 18 bits, with 7, 10, 13 or 19 bits
 *      s, then t
 *      0: the color of the new corner before; or 1 and 0: for red, green, blue 4 bits each to add, or 1 and 1: 6 bits each; then 0, or 1 and
 *      8 bits: alpha
 * s and t, each by two bits: 0: as the last one; 1: as the one before that; 2: 11 bits; 3: 14 bits, less 8192.
 * What to add can be less than 0. A command begins with x, y, 1/w, color, s and t of 0 and alpha of 255, and without a triangle before. */
typedef struct {
    int16_t x,y;          /* 1/16 pixels; the middle of the first pixel is at 8, 8 */
    uint16_t z;
    uint16_t w;           /* 1/w, see tri_w */
    int16_t s,t;          /* 1/16 texels of the largest size */
    uint32_t color;       /* alpha, red, green, blue, alpha on top */
} tri_corner;
typedef struct {
    uint32_t from,to;     /* the texels and the texture, in the large memory */
    uint32_t shape;       /* as in tri_state */
    uint32_t palette;     /* 256 colors of 32 bits: red << 16, green << 8, blue; in the large memory */
    uint32_t key;         /* the color that is not there; more than 24 bits: all are */
} tri_unpack;
typedef struct {
    uint32_t flags;       /* below */
    uint32_t texture;     /* where in the large memory; its rows, then half the size... each texel 16 bits */
    uint32_t shape;       /* log2 of w + log2 of h * 16 + sizes * 256 + TRI_TABLE + what to add to the depth with TRI_W * 65536, signed */
    uint16_t x0,y0,x1,y1; /* limits, x1 and y1 are outside */
} tri_state;
/* In shape, with TRI_FOG or TRI_BLEND: the card finds how much fog a corner has, from its w and the table of TRI_HAZE, and takes that from its
 * color, and with TRI_FOG its alpha becomes what is left. Step i is for w = 2 to the power of (3 + i/4), / (8 - i%4), as in Glide. */
/* TRI_INDEXED: 8 bits a texel, for the colors of TRI_COLORS, which has to come first. */
enum { TRI_TABLE=1<<12, TRI_INDEXED=1<<13 };
enum {
    TRI_TEXTURE=1,        /* the texture, times the color of the corners if TRI_COLOR is there too. One of the two has to be */
    TRI_COLOR=2,
    TRI_LESS=4, TRI_EQUAL=8, TRI_MORE=16, TRI_ANY=28, /* which Z compared to the one there gets drawn */
    TRI_Z=32,             /* and becomes the one there */
    TRI_SOLID=64,         /* a texel without TRI_THERE is not drawn */
    TRI_CLAMP_S=128, TRI_CLAMP_T=256, /* a texture does not repeat */
    TRI_FRONT=512, TRI_BACK=1024, /* not drawn: corners that go clockwise on the screen; or the other way */
    TRI_4444=2048,        /* texels with alpha, red, green, blue, 4 bits each, alpha on top; otherwise tri_texel */
    TRI_BLEND=4096,       /* with what is there: see TRI_FROM */
    TRI_W=8192,           /* depth as in the W-buffer of a 3dfx card: how often 1/w can be doubled until it is 1 or more, 4 bits, then
                           * 12 bits of what it is short of 2; 65535 is the farthest. A corner has the lower bits of 1/w in z, see tri_deep.
                           * 1/w is 1 at most */
    TRI_FOG=16384,        /* without TRI_BLEND: 255-alpha of the color that fog gives is added: TRI_HAZE */
    TRI_SHARED=32768,     /* with TRI_FOG: no color of a corner, and 255-alpha of that of the fog, are more than 255 together. Quicker */
    TRI_FROM=16, TRI_ONTO=20, /* shifts of two numbers: what is drawn times the first and what is there times the second. As
                           * in Glide: 0: 0, 1: alpha, 2: the other color, 4: 1, 5: 1-alpha, 6: 1-the other color */
    TRI_LEAST=24          /* shift: not drawn with less alpha than this, 8 bits */
};
#define TRI_THERE 32u     /* the bit that is not on a wire */
static inline uint16_t tri_texel(unsigned r,unsigned g,unsigned b,int there){return (uint16_t)(r>>3|g>>3<<6|b>>3<<11|(there?TRI_THERE:0));} /* 8 bits each */
/* 1/w, or anything in proportion to it, from 1/65536 to 65536: 5 bits exponent, 11 bits of its size. */
static inline uint16_t tri_w(float w){
    union { float f; uint32_t u; } v;
    v.f=w;
    if(!(w>1/65536.0f))return 0;
    if(w>=65535.0f)return 0xffff;
    v.u+=1u<<11;
    return (uint16_t)((v.u>>12)-(111u<<11));
}
static inline float tri_deep(uint16_t w,uint16_t z){
    union { float f; uint32_t u; } v;
    v.u=(((uint32_t)w+(111u<<11))<<12)+(z>>4);
    return v.f;
}
static inline float tri_from_w(uint16_t w){
    union { float f; uint32_t u; } v;
    v.u=((uint32_t)w+(111u<<11))<<12;
    return v.f;
}
/* A part of a block. With share.two core 0 draws only its rows, and the other core has to get the same part with tri_other(), at any time.
 * That comes back after a triangle: 1: it is through with this part, 0: there is more, -1: the same, but it has to wait for core 0. */
int tri_other(gfx_3d *g,gfx_screen *v,gfx_surface *s,const uint32_t *data,unsigned n);
uint8_t tri_stream(gfx_3d *g,gfx_screen *v,gfx_surface *s,const uint32_t *data,unsigned n);
/* GFX_TRI_COUNT: pictures, triangles, pixels, us of drawing, us of waiting for the monitor, the clock in us; 32 bits each. 1: and from 0 again. */
uint8_t tri_count(gfx_3d *g,gfx_screen *v,const uint8_t *p,unsigned len,uint8_t *reply,uint8_t *replylen);
#endif
