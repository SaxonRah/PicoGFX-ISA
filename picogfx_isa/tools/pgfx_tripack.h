/* SPDX-License-Identifier: GPL-2.0-or-later
 * Triangles in as few bits as is easy: the other side of TRI_PACK in common/pgfx_tri.h, which says what the bits are. Needs u8, u16, u32
 * and ps_corner. The one who uses it gives it room for a command and takes care that nothing else is written there before pk_close(). */
#ifndef PGFX_TRIPACK_H
#define PGFX_TRIPACK_H
enum { PK_ROOM=15 /* words that a triangle with all that comes before it can need */ };
static struct {
    u32 *head,*to;u32 bits;unsigned have;   /* the command; bits that are not in a word yet */
    int next,prev[3];
    int x,y;u32 w,color,alpha;int s[2],t[2];
} pk;
static ps_corner pk_place[256];static u8 pk_filled[256],pk_found[1024];
static void pk_forget(void){int i;for(i=0;i<256;i++)pk_filled[i]=0;}
static void pk_put(u32 v,unsigned n){
    pk.bits|=v<<pk.have;pk.have+=n;
    if(pk.have>=32){*pk.to++=pk.bits;pk.have-=32;pk.bits=pk.have?v>>(n-pk.have):0;}
}
static void pk_open(u32 *p){
    pk.head=p;pk.to=p+1;pk.bits=0;pk.have=0;
    pk.prev[0]=pk.prev[1]=pk.prev[2]=-1;pk.x=pk.y=0;pk.w=0;pk.color=0;pk.alpha=255;pk.s[0]=pk.s[1]=pk.t[0]=pk.t[1]=0;
    *p=PS_PACK|(u32)pk.next<<8;
}
static unsigned pk_close(void){ /* the words of all of it */
    unsigned n;
    pk_put(2|3<<2,4);if(pk.have)*pk.to++=pk.bits;
    n=(unsigned)(pk.to-pk.head);*pk.head|=(u32)(n-1)<<16;pk.head=0;
    return n;
}
static void pk_pick(u32 v,int sketch){pk_put(2|(u32)(sketch!=0)<<4,5);pk_put(v,24);}
static void pk_colors(u32 v){pk_put(2|1<<2|v<<4,18);}
static void pk_along(int v,int *had){
    if(v==had[0])pk_put(0,2);
    else if(v==had[1]){pk_put(1,2);had[1]=had[0];had[0]=v;}
    else{if(v>=0&&v<2048)pk_put(2|(u32)v<<2,13);else pk_put(3|(u32)(v+8192)<<2,16);had[1]=had[0];had[0]=v;}
}
static int pk_fits(int v,int bits){return v>=-(1<<(bits-1))&&v<1<<(bits-1);}
static void pk_new(const ps_corner *c){
    int dx=c->x-pk.x,dy=c->y-pk.y,n;long dw;u32 w=(u32)c->w<<2|c->z>>14,k;
    n=pk_fits(dx,6)&&pk_fits(dy,6)?0:pk_fits(dx,8)&&pk_fits(dy,8)?1:pk_fits(dx,10)&&pk_fits(dy,10)?2:3;
    k=n==3?14:6+2*n;pk_put(n|((u32)dx&((1u<<k)-1))<<2,2+k);pk_put((u32)dy&((1u<<k)-1),k);
    dw=(long)w-(long)pk.w;
    n=dw>=-64&&dw<64?0:dw>=-512&&dw<512?1:dw>=-4096&&dw<4096?2:3;
    k=7+3*n+2*(n==3)+(n==3);pk_put(n|((u32)dw&((1u<<k)-1))<<2,2+k);
    pk_along(c->s,pk.s);pk_along(c->t,pk.t);
    k=c->color&0xfcfcfc;
    if(k==pk.color&&c->color>>24==pk.alpha)pk_put(0,1);
    else{
        const int r=(int)(k>>18&63)-(int)(pk.color>>18&63),g=(int)(k>>10&63)-(int)(pk.color>>10&63),b=(int)(k>>2&63)-(int)(pk.color>>2&63);
        if(pk_fits(r,4)&&pk_fits(g,4)&&pk_fits(b,4))pk_put(1|((u32)r&15)<<2|((u32)g&15)<<6|((u32)b&15)<<10,14);
        else pk_put(3|(k>>18&63)<<2|(k>>10&63)<<8|(k>>2&63)<<14,20);
        if(c->color>>24==pk.alpha)pk_put(0,1);else pk_put(1|c->color>>24<<1,9);
    }
    pk.x=c->x;pk.y=c->y;pk.w=w;pk.color=k;pk.alpha=c->color>>24;
}
/* Colors have 6 bits of each part. The numbers have to be in the limits of TRI_ONE. */
static void pk_triangle(ps_corner *c){
    int i,j,at[3],moved[3],fan;u32 h[3];
    for(i=0;i<3;i++){
        const u32 *v=(const u32 *)&c[i],*o;int p;
        c[i].color=(c[i].color&0xfffcfcfcu)|(c[i].color>>6&0x030303);
        h[i]=(v[0]*0x9e3779b1u^v[1]*0x85ebca6bu^v[3])*0x01000193u>>22;
        p=pk_found[h[i]];o=(const u32 *)&pk_place[p];
        at[i]=-1;moved[i]=0;
        /* not one that a new corner of this triangle can take the place of */
        if(pk_filled[p]&&((p-pk.next)&255)>2&&o[0]==v[0]&&o[1]==v[1]&&o[3]==v[3]){at[i]=p;moved[i]=o[2]!=v[2];}
    }
    fan=at[0]>=0&&at[0]==pk.prev[0]&&!moved[0]&&at[1]>=0&&at[1]==pk.prev[2]&&!moved[1];
    pk_put((u32)fan,2);
    for(i=fan?2:0;i<3;i++){
        int same=-1;
        if(at[i]<0)for(j=0;j<i;j++)if(h[j]==h[i]&&!memcmp(c+i,c+j,sizeof *c)){at[i]=at[j];break;} /* twice in one triangle */
        if(at[i]>=0)for(j=0;j<3;j++)if(pk.prev[j]==at[i])same=j;
        if(at[i]>=0)moved[i]=((const u32 *)&pk_place[at[i]])[2]!=((const u32 *)&c[i])[2]; /* two corners can be at one place */
        if(at[i]<0){
            const int p=pk.next;
            pk.next=(p+1)&255;at[i]=p;pk_put(3,2);pk_new(c+i);pk_filled[p]=1;pk_found[h[i]]=(u8)p;
        }else if(!moved[i]){
            if(same>=0)pk_put((u32)same<<2,4);else pk_put(1|(u32)at[i]<<2,10);
        }else{
            if(same>=0)pk_put(2|1<<2|(u32)same<<3,5);else pk_put(2|(u32)at[i]<<3,11);
            pk_along(c[i].s,pk.s);pk_along(c[i].t,pk.t);
        }
        pk_place[at[i]]=c[i];
    }
    pk.prev[0]=at[0];pk.prev[1]=at[1];pk.prev[2]=at[2];
}
#endif
