/* SPDX-License-Identifier: GPL-2.0-or-later
 * PGTRI: how fast the PicoGFX draws triangles that the PC sends for each picture, as a 3dfx card gets them.
 * wcl386 -bt=dos -l=causeway -ox -fp5 -fpi87 pgtri.c */
#include <math.h>
#include "pgfx_stream.h"
#define PI 3.14159265f
enum { ROUND=32, THICK=16, DEEP=10, SIDES=8, WALL=0, SKIN=65536ul*2, GLOW=65536ul*4 };
static unsigned long triangles; /* sent */
/* Three textures, 128x128 and smaller ones down to 8x8 */
static u16 texels[128*128*2];
static void textures(void){
    int k,x,y,n;u16 *p;
    for(k=0;k<3;k++){
        p=texels;
        for(n=128;n>=8;n/=2)for(y=0;y<n;y++)for(x=0;x<n;x++){
            int X=x*128/n,Y=y*128/n,c;
            if(k==0){c=(Y%32<2||(X+(Y/32&1)*32)%64<2)?70:150+(X*7^Y*13)%40;*p++=ps_texel(c,c*3/4,c/2);}
            else if(k==1){c=((X/16^Y/16)&1)?230:120;*p++=ps_texel(c,c,255-c/2);}
            else{float d=(float)hypot(X-63.5,Y-63.5)/64;c=d<1?(int)(15*(1-d)):0;*p++=(u16)(c<<12|0xfd8);} /* 4444, clear outside */
        }
        ps_store(k==0?WALL:k==1?SKIN:GLOW,texels,(u32)(p-texels)*2);
    }
}
static void put(ps_corner *c,float x,float y,float z,float s,float t,u32 color){
    const float k=200/z;
    c->x=(short)floor((160+x*k)*16);c->y=(short)floor((120-y*k)*16);
    c->z=(u16)(65535*(1-0.5f/z));c->w=ps_w(1/z);c->s=(short)(s*16);c->t=(short)(t*16);c->color=color;
}
static u32 lit(float l,int r,int g,int b){ /* a color, 0-255 each, times l */
    l=l<0?0:l>1?1:l;
    return 0xff000000ul|(u32)(l*r)<<16|(u32)(l*g)<<8|(u32)(l*b);
}
/* A ring. Rows of corners that two rows of triangles have in common; or each triangle with three of its own. */
static ps_corner ring_at[ROUND+1][THICK+1];
static void ring(float turn,int own,float away){
    int i,j,k;static u8 place[THICK*6];
    float ca=(float)cos(turn),sa=(float)sin(turn),cb=(float)cos(turn*0.7),sb=(float)sin(turn*0.7);
    for(i=0;i<=ROUND;i++){
        float a=2*PI*i/ROUND,cx=(float)cos(a),cy=(float)sin(a);
        for(j=0;j<=THICK;j++){
            float b=2*PI*j/THICK,cz=(float)cos(b),n[3],p[3],q[3],m[3],r=1.6f+0.65f*cz;
            n[0]=cx*cz;n[1]=cy*cz;n[2]=(float)sin(b);p[0]=cx*r;p[1]=cy*r;p[2]=0.65f*n[2];
#define TURN(o,v) (o[0]=v[0]*ca+v[2]*sa,o[2]=v[2]*ca-v[0]*sa,o[1]=v[1]*cb-o[2]*sb,o[2]=v[1]*sb+o[2]*cb)
            TURN(q,p);TURN(m,n);
            put(&ring_at[i][j],q[0],q[1],q[2]+away,i*32.0f,j*16.0f,lit(0.35f-0.6f*m[2]+0.2f*m[1],255,220,190));
        }
    }
    ps_state(PS_TEXTURE|PS_COLOR|PS_LESS|PS_Z|PS_FRONT,SKIN,7,7,5);
    if(own){
        for(i=0;i<ROUND;i++)for(j=0;j<THICK;j++){
            ps_corner c[3];
            c[0]=ring_at[i][j];c[1]=ring_at[i][j+1];c[2]=ring_at[i+1][j+1];ps_fan(c,3);
            c[1]=c[2];c[2]=ring_at[i+1][j];ps_fan(c,3);
        }
    }else for(i=0;i<=ROUND;i++){
        const u8 here=(u8)((i&1)*32),before=(u8)(32-here);
        ps_corners(ring_at[i],THICK+1,here);
        if(!i)continue;
        for(j=k=0;j<THICK;j++){
            place[k++]=(u8)(before+j);place[k++]=(u8)(before+j+1);place[k++]=(u8)(here+j+1);
            place[k++]=(u8)(before+j);place[k++]=(u8)(here+j+1);place[k++]=(u8)(here+j);
        }
        ps_list(place,THICK*2);
    }
    triangles+=ROUND*THICK*2;
}
/* A tunnel around the eye: fills the picture. */
static void tunnel(float ahead){
    int i,j;
    const float step=1.6f,at=ahead-step*(float)floor(ahead/step);
    ps_state(PS_TEXTURE|PS_COLOR|PS_LESS|PS_Z,WALL,7,7,5);
    for(i=0;i<DEEP;i++)for(j=0;j<SIDES;j++){
        ps_corner c[4];int k;
        for(k=0;k<4;k++){
            const int away=k==1||k==2;const float a=2*PI*(j+(k>1)+0.5f)/SIDES;
            float z=(i+away)*step-at+0.6f;
            if(i>4)z=(5+(i-5+away)*3)*step-at+0.6f;
            if(z<0.55f)z=0.55f;
            put(&c[k],3*(float)cos(a),3*(float)sin(a),z,(j+(k>1))*64.0f,(z+at)*40,lit(1.05f-z*0.055f,255,230,200));
        }
        ps_fan(c,4);triangles+=2;
    }
}
static void glows(float turn){
    int i;
    ps_state(PS_TEXTURE|PS_COLOR|PS_LESS|PS_4444|PS_BLEND|1ul<<PS_FROM|4ul<<PS_ONTO|PS_CLAMP_S|PS_CLAMP_T,GLOW,7,7,5);
    for(i=0;i<40;i++){
        const float a=turn+i*0.157f,x=2.2f*(float)cos(a),y=1.6f*(float)sin(a*1.3f),z=4+(float)sin(a*3);ps_corner c[4];
        put(&c[0],x-0.6f,y+0.6f,z,0,0,0xffff9040ul);put(&c[1],x+0.6f,y+0.6f,z,127,0,0xffff9040ul);
        put(&c[2],x+0.6f,y-0.6f,z,127,127,0xff4080fful);put(&c[3],x-0.6f,y-0.6f,z,0,127,0xff4080fful);
        ps_fan(c,4);triangles+=2;
    }
}
static const char *const name[]={"ring, corners shared","ring, 3 corners for each","tunnel","tunnel and ring","tunnel, ring and glows"};
static void picture(int test,float t){
    ps_clear(65535u,0xff101830ul);
    if(test>1&&test<5)tunnel(t*3);
    if(test==0||test==3||test==4)ring(t,0,test?5.5f:4.2f);
    if(test==1)ring(t,1,4.2f);
    if(test==4)glows(t*2);
}
static int one(int test){
    static const char *const how[]={"in step with the monitor","as fast as it can"};
    int fast,i;u32 c[6],start;
    for(fast=0;fast<2;fast++){
        const int n=fast?90:120;float ms,draw,wait;
        ps_count(c);start=c[5];ps_bytes=0;triangles=0;
        for(i=0;i<n&&!ps_wrong;i++){
            picture(test,(float)(fast?i*2:i)/60);
            ps_swap(fast&&i%10!=9);ps_send();
            if(kbhit()&&getch()==27)return 0;
        }
        ps_count(c);
        if(ps_wrong)return 0;
        ms=(float)(c[5]-start)/1000/n;draw=(float)c[3]/1000/n;wait=(float)c[4]/1000/n;
        if(!fast)say("%s: %lu triangles sent, %lu drawn, %lu pixels, %lu bytes a picture\n",name[test],triangles/n,c[1]/n,c[2]/n,ps_bytes/n);
        say("  %s: %.1f pictures a second, %.0f triangles a second; a picture %.1f ms, the card draws for %.1f ms, waits for the monitor for %.1f\n",
            how[fast],1000/ms,triangles/(double)n*1000/ms,ms,draw,wait);
    }
    return 1;
}
int main(void){
    int i,r;
    pg_log=fopen("PGTRI.TXT","w");
    if(!pg_open()){say("RESULT: FAIL, no PicoGFX at port %Xh\n",GFX_PORT);return 1;}
    r=pg_command(1,0,0,1,3);
    if(r||pg_reply[0]<18){say("RESULT: FAIL, the Pico Plus 2 needs firmware v0.26: .\\pgfx.ps1 flash-pico (%d)\n",r);return 1;}
    say("PicoGFX: triangles that the PC sends, 320x240, 16-bit color, Z-buffer. Esc stops.\n");
    textures();ps_clear(65535u,0);
    for(i=0;i<5&&!ps_wrong;i++)if(!one(i))break;
    if(ps_wrong)say("RESULT: FAIL, the card said %d\n",ps_wrong);
    else say(i<5?"RESULT: stopped\n":"RESULT: PASS\n");
    if(pg_log)fclose(pg_log);
    return ps_wrong!=0;
}
