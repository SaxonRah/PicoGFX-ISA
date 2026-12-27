/* SPDX-License-Identifier: GPL-2.0-or-later
 * Makes demo/PGWALK.DAT for PGSPEED: a walk through a maze as a 3D game of the
 * 1990s would draw it, 320x200 in 256 colors, every picture different. Each is
 * a length LE32 and a packed block. All of it is computed here, no game data.
 *   cc -O2 -I../common make_walk.c ../common/pgfx_screen.c -lm && ./a.out ../demo/PGWALK.DAT */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "pgfx_pack.h"
#include "pgfx_screen.h"
enum { W=320, H=200, VIEW=168, FRAMES=60 };
static const char *map[]={"############","#..#.......#","#..#.##.#..#","#.......#..#","###.#...##.#","#...#......#","#.#...##...#","#.#.#..#.#.#","#...#....#.#","############"};
static uint8_t px[W*H],tex[2][64][64],buf[PGFX_PACK_MAX];
static uint16_t pal[256];
static gfx_packer k;static gfx_surface s;static gfx_screen v;static uint32_t out[PGFX_W*PGFX_H];
static int noise(int x,int y,int n){unsigned h=(unsigned)(x*374761393+y*668265263+n*1274126177);h=(h^(h>>13))*1274126177u;return (int)((h^(h>>16))&255);}
/* colors: 8 ramps of 32 shades */
static uint8_t shade(unsigned ramp,double light){int l=(int)(light*31);return (uint8_t)(ramp*32+(unsigned)(l<0?0:l>31?31:l));}
int main(int ac,char **av){
    static const uint8_t ramp[8][3]={{255,255,255},{200,120,80},{150,160,170},{110,150,80},{230,200,120},{90,110,220},{220,50,40},{160,110,60}};
    FILE *f=fopen(ac>1?av[1]:"PGWALK.DAT","wb");
    double x=1.5,y=1.5,dir=1.2;uint32_t total=0,most=0;
    assert(f);
    for(unsigned i=0;i<256;i++){double l=(i&31)/31.0;const uint8_t *c=ramp[i>>5];pal[i]=(uint16_t)((int)(c[0]*l/8)<<11|(int)(c[1]*l/4)<<5|(int)(c[2]*l/8));}
    for(int b=0;b<64;b++)for(int a=0;a<64;a++){
        int row=b/16,brick=(a+(row&1)*16)%32;
        tex[0][b][a]=(uint8_t)((b%16<2||brick<2)?9:16+noise(brick/4,b/3,(a+(row&1)*16)/32+row*7)/40+noise(a,b,1)/32);
        tex[1][b][a]=(uint8_t)((a%32<2||b%32<2)?26:12+noise(a/3,b/3,5)/50+noise(a,b,2)/36);
    }
    for(int n=0;n<FRAMES;n++){
        double depth[W];
        for(int c=0;c<W;c++){
            double a=dir+atan((c-W/2)/200.0),dx=cos(a),dy=sin(a),t=0;
            int mx=(int)x,my=(int)y,side=0,sx=dx<0?-1:1,sy=dy<0?-1:1;
            double tx=((sx>0?mx+1:mx)-x)/dx,ty=((sy>0?my+1:my)-y)/dy;
            while(map[my][mx]!='#'){if(tx<ty){t=tx;tx+=fabs(1/dx);mx+=sx;side=0;}else{t=ty;ty+=fabs(1/dy);my+=sy;side=1;}}
            double z=t*cos(a-dir),hit=side?x+t*dx:y+t*dy,h=200/(z<0.05?0.05:z);
            depth[c]=z;
            int u=(int)((hit-floor(hit))*64)&63,kind=(mx*7+my*3)%3==0;
            for(int r=0;r<VIEW;r++){
                double e=(r-VIEW/2)/h+0.5;
                if(e>=0&&e<1)px[r*W+c]=shade(kind?2:1,tex[kind][(int)(e*64)][u]/31.0*(side?0.75:1)/(1+z*0.18));
                else{ /* floor and ceiling */
                    double q=100.0/(abs(r-VIEW/2)+0.5)/cos(a-dir),wx=x+q*dx,wy=y+q*dy;
                    int fu=(int)floor(wx*32)&63,fv=(int)floor(wy*32)&63;
                    px[r*W+c]=shade(r>VIEW/2?7:3,(10+noise(fu/4,fv/4,9)/40+noise(fu,fv,8)/32)/31.0/(1+q*0.22));
                }
            }
        }
        /* the hand and the status bar */
        int sway=(int)(8*sin(n*0.35)),bob=(int)(4*fabs(cos(n*0.35)));
        for(int r=0;r<60;r++)for(int c=-20;c<20;c++){int w=8+r/4;if(abs(c)<w)px[(VIEW-1-(59-r)+(bob&&r<60-bob?bob:0))*W+W/2+sway+c]=shade(r<30?2:4,0.9-abs(c)/(double)w*0.6-noise(c,r,3)/2000.0);}
        for(int r=VIEW;r<H;r++)for(int c=0;c<W;c++)px[r*W+c]=shade(2,r<VIEW+2?0.9:0.35+noise(c/2,r/2,4)/2000.0);
        for(int r=0;r<16;r++)for(int c=0;c<48;c++)px[(VIEW+8+r)*W+20+c]=shade(6,((n/8*7+c/16*3)>>(r/4+c%16/4)&1)?0.9:0.2);
        (void)depth;
        uint32_t len=gfx_pack(&k,buf,px,pal,H,1);
        for(uint32_t at=0;at<len;at+=GFX_CHUNK_BYTES){
            uint32_t w[GFX_CHUNK_BYTES/4]={0};unsigned m=len-at<GFX_CHUNK_BYTES?len-at:GFX_CHUNK_BYTES;
            for(unsigned i=0;i<m;i++)((uint8_t *)w)[i^3]=buf[at+i];
            assert(!gfx_screen_run(&v,&s,out,w,m));
        }
        assert(!memcmp(s.pix,px,sizeof px));
        uint8_t h[4];gfx_put32(h,len);fwrite(h,1,4,f);fwrite(buf,1,len,f);
        total+=len;if(len>most)most=len;
        if(ac>2){char name[99];snprintf(name,sizeof name,"%s%02d.ppm",av[2],n);if(n%20==0){FILE *g=fopen(name,"wb");fprintf(g,"P6 320 200 255\n");for(int i=0;i<W*H;i++){uint16_t c=pal[px[i]];fputc(c>>11<<3,g);fputc((c>>5&63)<<2,g);fputc((c&31)<<3,g);}fclose(g);}}
        double nx=x+cos(dir)*0.07,ny=y+sin(dir)*0.07; /* walk on, turn at a wall */
        if(map[(int)(ny+sin(dir)*0.8)][(int)(nx+cos(dir)*0.8)]!='#'){x=nx;y=ny;}else dir+=0.09;
        dir+=0.012*sin(n*0.2);
    }
    fclose(f);
    printf("%d pictures, %lu bytes each on average (%lu%% of 64000), %lu at most\n",FRAMES,(unsigned long)(total/FRAMES),(unsigned long)(total/FRAMES/640),(unsigned long)most);
    return 0;
}
