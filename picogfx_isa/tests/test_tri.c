/* SPDX-License-Identifier: GPL-2.0-or-later
 * common/pgfx_tri.c: triangles against the plain mathematics of each pixel, and damaged commands. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "pgfx_tri.h"
#define W PGFX_W
#define H PGFX_H
static struct { uint64_t a;gfx_surface s;uint64_t b;gfx_screen v;uint64_t c;gfx_out o[2][W*H];uint64_t d; } k;
static gfx_3d g;static unsigned shown=1,swaps;static _Alignas(8) uint8_t large[4<<20];
static uint32_t frame[GFX_CHUNK_BYTES/4];static unsigned used=1;static uint32_t number;
static gfx_out *swap(int show){swaps+=show!=0;if(show)shown^=1;return k.o[shown^1];}
static gfx_out *picture(void){return k.o[shown^1];}
static uint8_t raw(const uint32_t *d,unsigned words){
    uint32_t w[GFX_CHUNK_BYTES/4];
    for(unsigned i=0;i<words;i++)w[i]=__builtin_bswap32(d[i]);
    uint8_t r=g3d_write(&g,&k.v,&k.s,G3D_STREAM,w,words*4);
    assert(k.a==1&&k.b==2&&k.c==3&&k.d==4);
    return r;
}
static void send(void){frame[0]=++number;if(used<GFX_CHUNK_BYTES/4)frame[used++]=TRI_END;assert(!raw(frame,used));used=1;}
static void put(const void *p,unsigned words){memcpy(frame+used,p,4*words);used+=words;}
static void state(uint32_t flags,uint32_t shape){
    uint32_t c=TRI_STATE;tri_state t={flags,0,shape,0,0,W,H};
    put(&c,1);put(&t,5);
}
static void clear(unsigned z){uint32_t c[2]={TRI_CLEAR|3<<8|(uint32_t)z<<16,0};put(c,2);}
static void corners(const tri_corner *c,unsigned n){uint32_t w=TRI_CORNERS|n<<8;put(&w,1);put(c,4*n);w=TRI_FAN|n<<8;put(&w,1);}
static int off(gfx_out a,gfx_out b){
    int x=abs((a&31)-(b&31)),y=abs((a>>6&31)-(b>>6&31)),z=abs((a>>11)-(b>>11));
    return x>y?x>z?x:z:y>z?y:z;
}
/* The way of the driver to write them: tools/pgfx_tripack.h */
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef tri_corner ps_corner;enum { PS_PACK=TRI_PACK };
#include "../tools/pgfx_tripack.h"
static unsigned long packs,pack_words;
static double rnd(double a,double b){return a+(b-a)*rand()/RAND_MAX;}
/* A net of triangles, its inner corners anywhere: each pixel is drawn once. */
static void nets(void){
    for(int t=0;t<60;t++){
        enum { N=9 };
        tri_corner p[N][N];
        memset(p,0,sizeof p);
        for(int y=0;y<N;y++)for(int x=0;x<N;x++){
            int in=x&&y&&x<N-1&&y<N-1;
            p[y][x].x=(int16_t)(x*W*16/(N-1)+(in?rand()%300-150:0));p[y][x].y=(int16_t)(y*H*16/(N-1)+(in?rand()%220-110:0));
            p[y][x].color=0xff080808;
        }
        state(TRI_COLOR|TRI_ANY|TRI_BLEND|4<<TRI_FROM|4u<<TRI_ONTO,0);clear(0);
        for(int y=0;y+1<N;y++)for(int x=0;x+1<N;x++){
            int way=rand()&1;
            tri_corner q[4]={p[y][x],p[y][x+1],p[y+1][x+1],p[y+1][x]},r[4]={q[1],q[2],q[3],q[0]};
            if(used>120)send();
            corners(way?q:r,4);
        }
        send();
        const gfx_out one=tri_texel(8,8,8,0);
        for(unsigned i=0;i<W*H;i++)if(picture()[i]!=one){printf("net %d pixel %u,%u: %04x\n",t,i%W,i/W,picture()[i]);assert(0);}
    }
}
static void exact(void){ /* corners in space, their pixels against division at each one */
    double worst=0,sum=0;unsigned long n=0,far_off=0,z_off=0,edge=0;
    uint16_t *tex=(uint16_t *)(void *)large;
    for(unsigned i=0;i<65536;i++)tex[i]=tri_texel((i&31)*8,(i>>8&31)*8,((i>>5&7)|(i>>13&7)<<3)*4>>2<<3&255,1); /* where it is from */
    for(int t=0;t<3000;t++){
        tri_corner c[3];double x[3],y[3],iw[3],s[3],u[3],z[3],l[3];
        for(int i=0;i<3;i++){
            x[i]=rint(rnd(-200,W+200)*16);y[i]=rint(rnd(-150,H+150)*16);
            c[i].x=(int16_t)x[i];c[i].y=(int16_t)y[i];x[i]/=16;y[i]/=16;
            const double far=rnd(1,20);
            c[i].w=tri_w((float)(1/far));iw[i]=tri_from_w(c[i].w);assert(fabs(iw[i]*far-1)<1/3000.0);
            c[i].s=(int16_t)rnd(-4000,8000);c[i].t=(int16_t)rnd(-4000,8000);s[i]=c[i].s/16.0;u[i]=c[i].t/16.0;
            c[i].z=(uint16_t)(65535/far);z[i]=c[i].z;
            const int light=rand()%256;l[i]=light;c[i].color=0xff000000u|(uint32_t)light*0x10101u;
        }
        const double area=(x[1]-x[0])*(y[2]-y[0])-(x[2]-x[0])*(y[1]-y[0]);
        if(fabs(area)<300)continue;
        const uint32_t how=TRI_TEXTURE|TRI_COLOR|TRI_MORE|TRI_EQUAL|TRI_Z;
        static gfx_out quick[W*H];static uint16_t zq[W*H];
        state(how,0x188);clear(0);corners(c,3);send();memcpy(quick,picture(),sizeof quick);memcpy(zq,k.s.pix,sizeof zq);
        state(how|TRI_SOLID,0x188);clear(0);corners(c,3);send();
        for(int j=0;j<(int)H;j++)for(int i=0;i<(int)W;i++){
            const double px=i+0.5,py=j+0.5;
            const double b=((px-x[0])*(y[2]-y[0])-(x[2]-x[0])*(py-y[0]))/area,d=((x[1]-x[0])*(py-y[0])-(px-x[0])*(y[1]-y[0]))/area,a=1-b-d;
            const gfx_out o=quick[j*W+i];
            const double least=fmin(a,fmin(b,d));
            if(fabs(least)<1e-5){edge++;continue;}
            if(least<0){assert(!o&&!zq[j*W+i]&&!picture()[j*W+i]);continue;}
            assert(zq[j*W+i]==((uint16_t *)k.s.pix)[j*W+i]&&off(o,picture()[j*W+i])<=1);
            if(fabs(a*z[0]+b*z[1]+d*z[2]-zq[j*W+i])>3)z_off++;
            const double q=a*iw[0]+b*iw[1]+d*iw[2],ss=(a*iw[0]*s[0]+b*iw[1]*s[1]+d*iw[2]*s[2])/q,tt=(a*iw[0]*u[0]+b*iw[1]*u[1]+d*iw[2]*u[2])/q,ll=(a*l[0]+b*l[1]+d*l[2])/255;
            /* the texel where it is lit fully enough to be read back */
            n++;
            double best=99; /* the nearest texel with this color */
            for(int e=-3;e<=3&&best>0;e++)for(int f=-3;f<=3;f++){
                const uint16_t w=tex[((int)floor(tt+f)&255)<<8|((int)floor(ss+e)&255)];
                const int r0=(int)(ll*(w&31)+0.5),g0=(int)(ll*(w>>6&31)+0.5),b0=(int)(ll*(w>>11)+0.5);
                if(abs(r0-(o&31))<=1&&abs(g0-(o>>6&31))<=1&&abs(b0-(o>>11))<=1&&hypot(e,f)<best)best=hypot(e,f);
            }
            sum+=best<99?best:4;if(best>worst&&best<99)worst=best;
            if(best>1.5)far_off++;
        }
    }
    printf("%lu pixels of triangles in space: %.3f texels off on average, %.4f%% more than 1.5; Z off by more than 3 of 65535: %.4f%%\n",n,sum/(double)n,100.0*far_off/(double)n,100.0*z_off/(double)n);
    assert(n>3000000&&sum/(double)n<0.1&&far_off*50<n&&z_off*1000<n);
}
static unsigned far_as(double iw){ /* see TRI_W */
    int e=0;
    while(iw<1&&e<16){iw*=2;e++;}
    return e>15?65535:iw>=2?0:(unsigned)e<<12|(4095-(unsigned)((iw-1)*4096));
}
static void w_buffer(void){
    unsigned long n=0,wrong=0;
    for(int t=0;t<1500;t++){
        tri_corner c[3];double x[3],y[3],iw[3];
        memset(c,0,sizeof c);
        for(int i=0;i<3;i++){
            x[i]=rint(rnd(-100,W+100)*16);y[i]=rint(rnd(-100,H+100)*16);c[i].x=(int16_t)x[i];c[i].y=(int16_t)y[i];x[i]/=16;y[i]/=16;
            const double far=exp(rnd(0,t&1?3:9));
            union { float f; uint32_t u; } v={.f=(float)(1/far)};
            c[i].w=(uint16_t)((v.u>>12)-(111u<<11));c[i].z=(uint16_t)(v.u<<4);c[i].color=0xffffffff;iw[i]=tri_deep(c[i].w,c[i].z);
            assert(fabs(iw[i]*far-1)<1e-5);
        }
        const double area=(x[1]-x[0])*(y[2]-y[0])-(x[2]-x[0])*(y[1]-y[0]);
        if(fabs(area)<300)continue;
        state(TRI_COLOR|TRI_LESS|TRI_Z|TRI_W,0);clear(65535);corners(c,3);send();
        for(int j=0;j<(int)H;j++)for(int i=0;i<(int)W;i++){
            const double px=i+0.5,py=j+0.5,b=((px-x[0])*(y[2]-y[0])-(x[2]-x[0])*(py-y[0]))/area,d=((x[1]-x[0])*(py-y[0])-(px-x[0])*(y[1]-y[0]))/area;
            if(fmin(1-b-d,fmin(b,d))<1e-5)continue;
            const int is=((uint16_t *)k.s.pix)[j*W+i],at=(int)far_as((1-b-d)*iw[0]+b*iw[1]+d*iw[2]);
            n++;if(abs(is-at)>2)wrong++;
        }
    }
    printf("W-buffer: %lu of %lu pixels off by more than 2 of 65535\n",wrong,n);
    assert(n>1000000&&wrong*200<n);
}
/* TRI_TABLE: one pixel with a color and w against the rule. */
static void table(void){
    for(int t=0;t<30000;t++){
        uint8_t h[64];uint32_t p[18]={TRI_HAZE|1<<8,(uint32_t)rand()&0xffffff};
        for(int i=0;i<64;i++)h[i]=(uint8_t)(rand()%3?i*4:rand());
        memcpy(p+2,h,64);put(p,18);
        tri_corner c[3]={{0,0,0,0,0,0,0},{64,0,0,0,0,0,0},{0,64,0,0,0,0,0}};
        const uint32_t color=(uint32_t)rand()<<8^(uint32_t)rand();const int blend=rand()&1;
        const double w=exp(rnd(0,11));uint16_t *tex=(uint16_t *)(void *)large;tex[0]=0xffff;
        for(int i=0;i<3;i++){c[i].color=color;c[i].w=tri_w((float)(1/w));}
        const double is_w=1/(double)tri_from_w(c[0].w);
        double k=h[63];
        for(int i=0;i<64;i++){
            const double a=pow(2,3+(i>>2))/(8-(i&3)),b=pow(2,3+((i+1)>>2))/(8-((i+1)&3));
            if(is_w<=1){k=h[0];break;}
            if(i<63&&is_w>=a&&is_w<b){k=h[i]+(h[i+1]-h[i])*(is_w-a)/(b-a);break;}
        }
        k/=255;
        state(TRI_TEXTURE|TRI_COLOR|TRI_ANY|(blend?TRI_BLEND|1<<TRI_FROM|5u<<TRI_ONTO:TRI_FOG|(rand()&1?TRI_SHARED:0)),0x100|TRI_TABLE);
        clear(0);corners(c,3);send();
        for(int i=0;i<3;i++){
            const double q=(color>>(16-8*i)&255)/255.0*(1-k),want=blend?q*(color>>24)/255:fmin(1,q+k*(p[1]>>(16-8*i)&255)/255);
            const double is=picture()[0]>>(i==0?0:i==1?6:11)&31;
            if(fabs(is-31*want)>1.6){printf("table: w %g fog %g color %08x: %g, not %g\n",is_w,k,(unsigned)color,is,31*want);assert(0);}
        }
    }
}
/* A texture that does not repeat has its last texels as far as one goes: its first row and column are of another color than all else, and only
 * those pixels that are there may have it. */
static void ends(void){
    uint16_t *tex=(uint16_t *)(void *)large;unsigned long n=0;
    for(int t=0;t<2000;t++){
        const int across=1+rand()%8,down=across>3?across-rand()%3:1+rand()%(across+3),w=1<<across,h=1<<down,last=rand()&1;
        for(int y=0;y<h;y++)for(int x=0;x<w;x++)tex[(y<<across)+x]=(uint16_t)((last?x==w-1||y==h-1:!x||!y)?0xf800|32:0x001f|32);
        tri_corner c[3];
        const double x0=rnd(0,300),y0=rnd(0,200),a=rnd(-2,2),b=rnd(-2,2),e=rnd(-2,2),f=rnd(-2,2),s0=rnd(0,w),t0=rnd(0,h);
        for(int i=0;i<3;i++){
            const int x=(int)(16*(x0+rnd(-80,80))),y=(int)(16*(y0+rnd(-80,80)));double s=(s0+a*(x/16.0-x0)+b*(y/16.0-y0))*16,q=(t0+e*(x/16.0-x0)+f*(y/16.0-y0))*16;
            if(s<-8192||s>8191||q<-8192||q>8191)s=q=0;
            c[i]=(tri_corner){(int16_t)x,(int16_t)y,0,tri_w(1),(int16_t)s,(int16_t)q,0xffffffffu};
        }
        const double area=(double)(c[1].x-c[0].x)*(c[2].y-c[0].y)-(double)(c[2].x-c[0].x)*(c[1].y-c[0].y);
        if(fabs(area)<256*40)continue;
        state(TRI_TEXTURE|TRI_COLOR|TRI_ANY|TRI_CLAMP_S|TRI_CLAMP_T,(unsigned)(across|down<<4)|0x100);clear(0);corners(c,3);send();
        const gfx_out *p=picture();
        for(int y=0;y<(int)H;y++)for(int x=0;x<(int)W;x++){
            const gfx_out v=p[y*W+x];
            if(!v)continue;
            const double px=x*16+8-c[0].x,py=y*16+8-c[0].y,k1=(px*(c[2].y-c[0].y)-py*(c[2].x-c[0].x))/area,k2=(py*(c[1].x-c[0].x)-px*(c[1].y-c[0].y))/area;
            const double s=(c[0].s+k1*(c[1].s-c[0].s)+k2*(c[2].s-c[0].s))/16,q=(c[0].t+k1*(c[1].t-c[0].t)+k2*(c[2].t-c[0].t))/16;
            const double in=last?fmax(s-(w-1),q-(h-1)):-fmin(s-1,q-1); /* how far inside of the ends, texels */
            if(fabs(in)<1.3)continue;
            if((v>>11>15)!=(in>0)){printf("ends: %d,%d of %dx%d: s %g t %g, %04x\n",x,y,w,h,s,q,v);assert(0);}
            n++;
        }
    }
    assert(n>1000000);
}
/* The same picture with TRI_ONE, TRI_PICK and TRI_BYTES as with the plain commands, and TRI_UNPACK against the plain rule. */
static void packed(void){
    static gfx_out one[W*H];static uint16_t oz[W*H];static uint8_t from[65536];static uint16_t want[131072];
    for(int t=0;t<400;t++){
        const unsigned across=(unsigned)rand()%9,least=across<3?0:across-3,down=least+(unsigned)rand()%((across>5?8:across+3)-least+1),levels=(across<down?across:down)+1,at=0x100000+32*((unsigned)rand()%50000);
        const uint32_t key=rand()&1?0xffffffffu:0x00305070u;uint32_t color[256];
        for(unsigned i=0;i<256;i++)color[i]=rand()%4?(uint32_t)rand()&0xffffff:0x305070;
        for(unsigned i=0;i<1u<<(across+down);i++)from[i]=(uint8_t)(rand()>>5);
        for(unsigned i=0;i<1u<<(across+down);i+=4)for(unsigned j=0;j<4;j++)large[0x80000+i+j]=0;
        for(unsigned i=0;i<1u<<(across+down);){ /* in pieces */
            unsigned m=((1u<<(across+down))-i+3)/4;uint32_t w[2];
            if(m>150)m=150;
            if(used>3)send();
            w[0]=TRI_BYTES|m<<16;w[1]=0x80000+i;put(w,2);put(from+i,m);i+=4*m;
        }
        send();assert(!memcmp(large+0x80000,from,1u<<(across+down)));
        memcpy(large+0x90000,color,1024);
        const uint32_t u[6]={TRI_UNPACK,0x80000,at,across|down<<4|levels<<8,0x90000,key};
        put(u,6);send();
        uint16_t *w=want,*in;unsigned a=across,d=down;
        for(unsigned i=0;i<1u<<(across+down);i++){const uint32_t c=color[from[i]];*w++=tri_texel(c>>16,c>>8&255,c&255,c!=key);}
        for(in=want;a&&d;a--,d--){
            for(unsigned y=0;y<1u<<d;y+=2)for(unsigned x=0;x<1u<<a;x+=2){
                unsigned sum[3]={0,0,0},n=0;
                for(unsigned i=0;i<4;i++){const uint16_t q=in[((y+i/2)<<a)+x+i%2];if(q&32){n++;sum[0]+=q&31;sum[1]+=q>>6&31;sum[2]+=q>>11;}}
                if(!n)*w++=in[(y<<a)+x];
                else{for(unsigned i=0;i<3;i++)sum[i]=(sum[i]+(n==4?2:0))/n;*w++=(uint16_t)(sum[0]|sum[1]<<6|sum[2]<<11|(n>1?32:0));}
            }
            in+=1u<<(a+d);
        }
        assert(!memcmp(large+at,want,(size_t)((uint8_t *)w-(uint8_t *)want)));
        const int indexed=t&1,sketch=t&2;
        if(indexed){ /* the same with 8 bits a texel: its smaller sizes are made of its own texels, and stand for the same colors */
            const unsigned base=0x80000,pal=0xb0000;const uint8_t *p=large+base;unsigned n=0;uint16_t *q=(uint16_t *)(void *)(large+at);
            for(unsigned i=0;i<256;i++)((uint16_t *)(void *)(large+pal))[i]=tri_texel(color[i]>>16,color[i]>>8&255,color[i]&255,color[i]!=key);
            const uint32_t m[6]={TRI_UNPACK|1<<8,base,0,across|down<<4|levels<<8,pal,0},c=TRI_COLORS|pal/512<<8;
            put(m,6);put(&c,1);send();
            for(unsigned l=0;l<levels;l++){
                const unsigned w=1u<<(across-l),h=1u<<(down-l);
                if(l)for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){const uint8_t *o=p-4*w*h+4*w*y+2*x,v=p[y*w+x];assert(v==o[0]||v==o[1]||v==o[2*w]||v==o[2*w+1]);}
                n+=w*h;p+=w*h;
            }
            for(unsigned i=0;i<n;i++)q[i]=((uint16_t *)(void *)(large+pal))[large[base+i]];
        }
        /* some triangles, both ways */
        const uint32_t flags=TRI_TEXTURE|TRI_COLOR|TRI_LESS|TRI_Z|TRI_W|((uint32_t)rand()&(TRI_SOLID|TRI_CLAMP_S|TRI_CLAMP_T))|(rand()&1?TRI_FOG|((uint32_t)rand()&TRI_SHARED):TRI_BLEND|1<<TRI_FROM|(rand()&1?4u:5u)<<TRI_ONTO);
        tri_corner c[40][3],have[256];int is[256]={0},place[40][3];
        for(int i=0;i<40;i++)for(int j=0;j<3;j++){
            tri_corner *q=&c[i][j];
            if(i&&j<2&&rand()%2){ /* two of the last triangle, perhaps elsewhere in the texture */
                const int o=(j+i)%3;*q=c[i-1][o];place[i][j]=place[i-1][o];
                if(rand()%2){q->s=(int16_t)(rand()%16384-8192);q->t=(int16_t)(rand()%16384-8192);}
                continue;
            }
            q->x=(int16_t)(rand()%8192-1024);q->y=(int16_t)(rand()%8192-1024);q->s=(int16_t)(rand()%16384-8192);q->t=(int16_t)(rand()%16384-8192);
            q->w=tri_w((float)exp(-rnd(0,8)));q->z=(uint16_t)((unsigned)rand()<<14);q->color=(uint32_t)rand()<<9^(uint32_t)rand();if(rand()%3)q->color|=0xff000000u;
            place[i][j]=(3*i+j)*2;
        }
        const uint32_t haze[2]={TRI_HAZE,(uint32_t)rand()&0xffffff};
        put(haze,2);
        for(int i=0;i<40;i++)for(int j=0;j<3;j++)c[i][j].color=(c[i][j].color&0xfffcfcfcu)|(c[i][j].color>>6&0x030303);
        if(t%3==0)for(int i=0;i<40;i++)for(int j=0;j<3;j++){ /* as games have them: near each other */
            tri_corner *q=&c[i][j];const tri_corner *o=&c[i?i-1:0][rand()%3];
            place[i][j]=(3*i+j)*2;
            if(i&&rand()%2){*q=*o;if(rand()%2){q->s=(int16_t)(rand()%2*512);q->t=(int16_t)(rand()%2*1024);}continue;}
            q->x=(int16_t)(o->x+rand()%200-100);q->y=(int16_t)(o->y+rand()%200-100);
            if(q->x<-1024)q->x=-1024;
            if(q->y<-1024)q->y=-1024;
            if(q->x>7100)q->x=7100;
            if(q->y>7100)q->y=7100;
            q->w=(uint16_t)(o->w+rand()%30-15);if(rand()%2)q->color=o->color;
        }
        for(int way=0;way<3;way++){
            tri_state st={flags,at,across|down<<4|levels<<8,0,0,W,H};uint32_t h=TRI_STATE;
            if(way==2)memcpy(one,picture(),sizeof one),memcpy(oz,k.s.pix,sizeof oz);
            if(way!=1){st.texture=0;st.shape=0x100|(indexed?TRI_INDEXED:0);}
            put(&h,1);put(&st,5);clear(65535);
            if(way==1&&sketch){st.shape=0;h=TRI_SKETCH|(at/32|(across*7+down-across+3)<<18)<<8;put(&h,1);}
            if(way==2){ /* TRI_PACK */
                pk_forget(); /* the other ways wrote over its corners */
                if(used>100)send();
                pk_open(frame+used);
                if(indexed)pk_colors(0xb0000/512);
                pk_pick((indexed?0x80000:at)/32|(across*7+down-across+3)<<18,sketch);
                for(int i=0;i<40;i++){
                    tri_corner q[3];
                    memcpy(q,c[i],sizeof q);
                    if(used+(unsigned)(pk.to-pk.head)+PK_ROOM>GFX_CHUNK_BYTES/4-1){const unsigned n=pk_close();packs++;pack_words+=n;used+=n;send();pk_open(frame+used);}
                    pk_triangle(q);
                }
                {const unsigned n=pk_close();packs++;pack_words+=n;used+=n;}
                send();
                continue;
            }
            if(!way){h=(sketch?TRI_SKETCH:TRI_PICK)|((indexed?0x80000:at)/32|(across*7+down-across+3)<<18)<<8;put(&h,1);}
            for(int i=0;i<40;i++){
                if(used>130)send();
                if(way){corners(c[i],3);continue;}
                uint32_t o[11],n=1,thin=0;
                o[0]=TRI_ONE;
                for(int j=0;j<3;j++){
                    const tri_corner *q=&c[i][j];const int p=place[i][j];
                    o[0]|=(uint32_t)p<<(TRI_AT+8*j);
                    if(is[p]&&!memcmp(&have[p],q,sizeof *q))continue;
                    const uint32_t s=(uint32_t)(q->s+8192),tt=(uint32_t)(q->t+8192);
                    if(is[p]&&!memcmp(&have[p],q,8)&&have[p].color==q->color){have[p]=*q;o[0]|=(uint32_t)TRI_MOVED<<j;o[n++]=s|tt<<14;continue;}
                    is[p]=1;have[p]=*q;o[0]|=(uint32_t)TRI_NEW<<j;thin|=q->color>>24!=255;
                    const uint32_t v=(uint32_t)q->w<<2|q->z>>14;
                    o[n++]=(uint32_t)(q->x+1024)|(uint32_t)(q->y+1024)<<13|v<<26;o[n++]=v>>6|s<<12|tt<<26;o[n++]=tt>>6|q->color<<8;
                }
                if(thin){o[0]|=TRI_THIN;o[n++]=c[i][0].color>>24|c[i][1].color>>24<<8|c[i][2].color>>24<<16;}
                put(o,n);
            }
            send();
            if(!way){memcpy(one,picture(),sizeof one);memcpy(oz,k.s.pix,sizeof oz);}
            else assert(!memcmp(one,picture(),sizeof one)&&!memcmp(oz,k.s.pix,sizeof oz));
        }
        assert(!memcmp(one,picture(),sizeof one)&&!memcmp(oz,k.s.pix,sizeof oz));
    }
    printf("%lu words in %lu packs for 16000 triangles\n",pack_words,packs);
}
/* One pixel at a time against the rules in pgfx_tri.h */
static void rules(void){
    uint16_t *tex=(uint16_t *)(void *)large;
    for(int t=0;t<20000;t++){
        static const unsigned how[]={0,1,2,4,5,6};
        const unsigned from=how[rand()%6],onto=how[rand()%6],least=rand()%3?0:(unsigned)rand()%256,test=(unsigned)(rand()%8)*4;
        uint32_t f=(uint32_t)rand()&(TRI_TEXTURE|TRI_COLOR|TRI_Z|TRI_SOLID|TRI_4444|TRI_BLEND|TRI_FOG);const uint32_t haze[2]={TRI_HAZE,(uint32_t)rand()&0xffffff};
        if(!(f&3))f|=TRI_COLOR;
        f|=test|from<<TRI_FROM|onto<<TRI_ONTO|least<<TRI_LEAST;
        tri_corner c[3]={{0,0,0,0,0,0,0},{64,0,0,0,0,0,0},{0,64,0,0,0,0,0}};
        const uint32_t color=(uint32_t)rand()*2u^(uint32_t)rand();const unsigned z=(unsigned)rand()%4,there=(unsigned)rand()%4;
        for(int i=0;i<3;i++){c[i].color=color;c[i].z=(uint16_t)z;c[i].w=tri_w(1);}
        tex[0]=(uint16_t)(rand()>>3);
        const gfx_out before=(gfx_out)(rand()&0xffdf);
        put(haze,2);state(f,0x100);clear(there);used++;frame[used-1]=TRI_END;used--;send();
        picture()[0]=before;
        corners(c,3);send();
        double p[4]={1,1,1,1};int draw=f&(z<there?TRI_LESS:z==there?TRI_EQUAL:TRI_MORE)?1:0;
        if(f&TRI_COLOR)for(int i=0;i<4;i++)p[i]=(color>>(i==3?24:16-8*i)&255)/255.0;
        if(f&TRI_TEXTURE){
            const unsigned x=tex[0];
            if(f&TRI_4444){p[0]*=(x>>8&15)/15.0;p[1]*=(x>>4&15)/15.0;p[2]*=(x&15)/15.0;p[3]*=(x>>12)/15.0;}
            else{if(f&TRI_SOLID&&!(x&32))draw=0;p[0]*=(x&31)/31.0;p[1]*=(x>>6&31)/31.0;p[2]*=(x>>11)/31.0;}
        }
        if(fabs(p[3]*255-least)<2&&least)continue;
        if(p[3]*255<least)draw=0;
        assert(((uint16_t *)k.s.pix)[0]==(draw&&f&TRI_Z?z:there));
        if(!draw){assert(picture()[0]==before);continue;}
        for(int i=0;i<3;i++){
            const double o=(before>>(i==0?0:i==1?6:11)&31)/31.0;
            if(f&TRI_BLEND){
                const double a=p[3],q=p[i],x=from==1?a:from==2?o:from==4?1:from==5?1-a:from==6?1-o:0,y=onto==1?a:onto==2?q:onto==4?1:onto==5?1-a:onto==6?1-q:0;
                p[i]=fmin(1,q*x+o*y);
            }else if(f&TRI_FOG)p[i]=fmin(1,p[i]+(1-p[3])*(haze[1]>>(16-8*i)&255)/255.0);
            const double is=(picture()[0]>>(i==0?0:i==1?6:11)&31);
            if(fabs(is-p[i]*31)>1.4){printf("%d: flags %08x color %08x texel %04x before %04x: %g, not %g\n",i,(unsigned)f,(unsigned)color,tex[0],before,is,p[i]*31);assert(0);}
        }
    }
}
static void damaged(void){
    unsigned bad=0;
    for(int t=0;t<40000;t++){
        uint32_t d[GFX_CHUNK_BYTES/4];unsigned n=2+(unsigned)rand()%(GFX_CHUNK_BYTES/4-1),i=1;
        for(unsigned j=0;j<n;j++)d[j]=(uint32_t)rand()<<17^(uint32_t)rand()<<3^(uint32_t)rand()>>9;
        d[0]=++number;
        while(i<n){ /* commands that are nearly right */
            const unsigned op=rand()%4?(unsigned)rand()%14:TRI_ONE,c=(unsigned)rand()%(rand()%20?12:256),m=(unsigned)rand()%(rand()%20?50:65536);
            d[i++]=op|c<<8|m<<16;
            if(op==TRI_STATE&&i+5<=n){
                if(rand()%8){d[i]=(d[i]&0x00ffffffu)|1;d[i+1]=(uint32_t)rand()%(rand()%9?100000:5000000)&~1u;d[i+2]=(uint32_t)(rand()%9|rand()%9<<4|(1+rand()%9)<<8|(rand()&1?TRI_TABLE:0)|(rand()&1?TRI_INDEXED:0));
                    d[i+3]=(uint32_t)(rand()%160|rand()%120<<16);d[i+4]=(uint32_t)(160+rand()%161)|(uint32_t)(120+rand()%121)<<16;}
                i+=5;
            }else if(op==TRI_CORNERS)i+=4*c;else if(op==TRI_LIST)i+=(3*c+3)/4;else if(op==TRI_CLEAR)i++;else if(op==TRI_HAZE)i+=c?17:1;
            else if(op==TRI_ONE){const unsigned h=(unsigned)rand()&127;d[i-1]=op|h|(uint32_t)rand()<<8;for(unsigned j=0;j<3;j++)i+=h>>j&1?3:h>>j>>3&1;i+=h>>6;}
            else if(op==TRI_PACK){if(rand()%4&&i<n)d[i-1]=op|c<<8|((unsigned)rand()%(n-i+1))<<16;i+=d[i-1]>>16;}
            else if(op==TRI_COLORS){if(rand()%4)d[i-1]=op|(uint32_t)rand()%8192<<8;}
            else if(op==TRI_PICK||op==TRI_SKETCH){if(rand()%4)d[i-1]=op|(uint32_t)rand()%131072<<8|(uint32_t)(rand()%60)<<26;}
            else if(op==TRI_BYTES&&i<n){if(rand()%8){d[i-1]=op|(uint32_t)(rand()%9)<<16;d[i]=(uint32_t)rand()%(4u<<20);}i+=1+(d[i-1]>>16);}
            else if(op==TRI_UNPACK&&i+5<=n){
                if(rand()%8){d[i]=(uint32_t)rand()%(4u<<20);d[i+1]=(uint32_t)rand()%(4u<<20)&~1u;const unsigned x=(unsigned)rand()%6,y=(unsigned)rand()%6;
                    d[i+2]=x|y<<4|((x<y?x:y)+(unsigned)(rand()%9<8))<<8;d[i+3]=(uint32_t)rand()%(4u<<20)&~3u;}
                i+=5;
            }
        }
        bad+=raw(d,n)!=0;
    }
    assert(bad>1000&&bad<39000);
    printf("%u of 40000 damaged frames refused, the others drew something\n",bad);
}
int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);k.a=1;k.b=2;k.c=3;k.d=4;srand(7);
    g3d_start(&g);g.large=large;g.large_size=sizeof large;
    clear(0);frame[0]=1;assert(raw(frame,used)==GFX_BAD_IMAGE); /* nobody shows it */
    used=1;number=1;g.swap=swap;
    const int only=argc>1?atoi(argv[1]):0;
    if(!only||only==1)nets();
    if(!only||only==2)exact();
    if(!only||only==3)rules();
    if(!only||only==5)w_buffer();
    if(!only||only==6)packed();
    if(!only||only==7)table();
    if(!only||only==8)ends();
    /* a frame that comes twice draws once */
    uint32_t one[3]={++number,TRI_SWAP,TRI_END};swaps=0;
    assert(!raw(one,3)&&!raw(one,3)&&swaps==1);
    one[0]=++number;assert(!raw(one,3)&&swaps==2);
    uint8_t p=1,r[26],n=0;
    assert(!g3d_command(&g,&k.v,&k.s,GFX_TRI_COUNT,&p,1,r,&n)&&n==24&&gfx_u32(r)==2);
    assert(!g3d_command(&g,&k.v,&k.s,GFX_TRI_COUNT,&p,1,r,&n)&&gfx_u32(r)==0);
    if(!only||only==4)damaged();
    g3d_leave(&g,&k.s);assert(g3d_command(&g,&k.v,&k.s,GFX_TRI_COUNT,&p,1,r,&n)==GFX_BAD_IMAGE);
    puts("PASS: triangles of the PC: each pixel of a net once, textures and Z in space, all ways to mix, damaged commands");
    return 0;
}
