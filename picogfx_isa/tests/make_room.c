/* SPDX-License-Identifier: GPL-2.0-or-later
 * Makes demo/PGROOM.DAT for PGROOM: a room with pillars, crates and two things
 * that move, as a scene for the card (common/pgfx_3d.h). All of it is computed.
 *   cc -O2 -I../common make_room.c -lm && ./a.out ../demo/PGROOM.DAT */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "pgfx_3d.h"
enum { T=64, LEVELS=4 };
enum { BRICK, FLOOR, WOOD, GOLD, STONE, TEXTURES };
static g3d_point pt[2000];static g3d_face fc[2000];static g3d_mesh ms[8];static g3d_place ob[8];
static unsigned np,nf,nm;
static uint8_t out[G3D_SCENE_MAX+100000];
static int noise(int x,int y,int n){unsigned h=(unsigned)x*374761393u+(unsigned)y*668265263u+(unsigned)n*1274126177u;h=(h^(h>>13))*1274126177u;return (int)((h^(h>>16))&255);}
/* Wraps every T texels. */
static double cloud(int x,int y,int size,int n){
    double fx=(x%size)/(double)size,fy=(y%size)/(double)size;int c=T/size,a=x/size%c,b=y/size%c;
    double p=noise(a,b,n),q=noise((a+1)%c,b,n),r=noise(a,(b+1)%c,n),s=noise((a+1)%c,(b+1)%c,n);
    return ((p*(1-fx)+q*fx)*(1-fy)+(r*(1-fx)+s*fx)*fy)/255;
}
static uint8_t shade(unsigned ramp,double l){int i=(int)(l*31+0.5);return (uint8_t)(ramp*32+(unsigned)(i<1?1:i>31?31:i));}
static uint8_t texel(int k,int x,int y){
    double n=noise(x,y,k)/255.0*0.08;
    if(k==BRICK){
        int row=y/16,a=(x+(row&1)*16)%T,edge=y%16<2||a%32<2,lit=y%16==2||a%32==2,dark=y%16==15||a%32==31;
        if(edge)return shade(2,0.30+n);
        return shade(1,0.50+noise(a/32,row,7)/255.0*0.16+cloud(x,y,8,3)*0.14+n+(lit?0.16:dark?-0.14:0));
    }
    if(k==FLOOR){
        int a=x%32,b=y%32,g=a<1||b<1,odd=(x/32+y/32)&1;
        if(g)return shade(0,0.12);
        return shade(odd?0:5,(odd?0.62:0.52)+cloud(x,y,8,5)*0.18+n+(a==1||b==1?0.12:0));
    }
    if(k==WOOD){
        int frame=x<7||y<7||x>56||y>56,diag=abs(x-y)<5,line=frame?(x==6||y==6||x==57||y==57):diag?abs(x-y)==4:x%10==0;
        double grain=cloud(frame&&(y<7||y>56)?y*4%T:x*4%T,frame&&(y<7||y>56)?x/2:y/2,8,9)*0.25;
        return shade(7,line?0.22:(frame||diag?0.62:0.45)+grain+n);
    }
    if(k==GOLD)return shade(4,(x/8+y/8)&1?0.95-n:0.55+n);
    return shade(6,0.42+cloud(x,y,16,2)*0.25+cloud(x,y,8,4)*0.2+n-((x%32==0||y%32==0)?0.2:0));
}
typedef struct { double x,y,z; } v3;
static v3 sub(v3 a,v3 b){v3 r={a.x-b.x,a.y-b.y,a.z-b.z};return r;}
static double dot(v3 a,v3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static v3 cross(v3 a,v3 b){v3 r={a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};return r;}
static v3 unit(v3 a){double l=sqrt(dot(a,a));v3 r={a.x/l,a.y/l,a.z/l};return r;}
static uint8_t lit(v3 p,v3 n){
    static const struct {v3 at;double power;} lamp[]={{{0,3.2,0},4.2},{{-4.8,2.4,-4.8},3.2},{{4.8,2.4,4.8},3.2}};
    double l=0.26;
    for(unsigned i=0;i<3;i++){v3 d=sub(lamp[i].at,p);double q=dot(d,d),c=dot(n,unit(d));if(c>0)l+=lamp[i].power*c/(q+1.5);}
    return (uint8_t)(l>1?255:l*255);
}
static unsigned point(v3 p){
    unsigned first=ms[nm].point;
    g3d_point q={(int16_t)lround(p.x*256),(int16_t)lround(p.y*256),(int16_t)lround(p.z*256),0};
    for(unsigned i=first;i<np;i++)if(!memcmp(&pt[i],&q,sizeof q))return i-first;
    pt[np]=q;return np++-first;
}
static void face(const v3 *p,const v3 *n,const double (*uv)[2],int tex){
    g3d_face *f=&fc[nf++];
    f->texture=(uint8_t)tex;
    for(unsigned i=0;i<3;i++){
        f->point[i]=(uint16_t)point(p[i]);f->light[i]=lit(p[i],n[i]);
        f->uv[i][0]=(int16_t)lround(uv[i][0]*16);f->uv[i][1]=(int16_t)lround(uv[i][1]*16);
    }
}
/* A wall from its lower left corner as seen from the front, in a x b parts. */
static void wall(v3 o,v3 right,v3 up,int a,int b,double tu,double tv,int tex){
    v3 n=unit(cross(up,right)); /* left-handed: towards who sees it */
    for(int j=0;j<b;j++)for(int i=0;i<a;i++){
        v3 q[4];double t[4][2];
        for(int k=0;k<4;k++){
            double s=(double)(i+(k==2||k==3))/a,r=(double)(j+(k==1||k==2))/b;
            q[k]=(v3){o.x+right.x*s+up.x*r,o.y+right.y*s+up.y*r,o.z+right.z*s+up.z*r};
            t[k][0]=s*tu;t[k][1]=(1-r)*tv;
        }
        v3 nn[3]={n,n,n};
        v3 p1[3]={q[0],q[1],q[2]},p2[3]={q[0],q[2],q[3]};
        double u1[3][2]={{t[0][0],t[0][1]},{t[1][0],t[1][1]},{t[2][0],t[2][1]}},u2[3][2]={{t[0][0],t[0][1]},{t[2][0],t[2][1]},{t[3][0],t[3][1]}};
        face(p1,nn,(const double(*)[2])u1,tex);face(p2,nn,(const double(*)[2])u2,tex);
    }
}
static void box(double x,double y,double z,double w,double h,double d,int parts,double tu,double tv,int tex,int caps){
    double a=x-w/2,b=x+w/2,c=z-d/2,e=z+d/2;
    wall((v3){a,y,c},(v3){w,0,0},(v3){0,h,0},1,parts,tu,tv,tex);
    wall((v3){b,y,c},(v3){0,0,d},(v3){0,h,0},1,parts,tu,tv,tex);
    wall((v3){b,y,e},(v3){-w,0,0},(v3){0,h,0},1,parts,tu,tv,tex);
    wall((v3){a,y,e},(v3){0,0,-d},(v3){0,h,0},1,parts,tu,tv,tex);
    if(caps>0)wall((v3){a,y+h,c},(v3){w,0,0},(v3){0,0,d},1,1,tu,tu,tex);
    if(caps>1)wall((v3){a,y,e},(v3){w,0,0},(v3){0,0,-d},1,1,tu,tu,tex);
}
static void begin(void){ms[nm].point=(uint16_t)np;ms[nm].tri=(uint16_t)nf;}
static void end(double x,double y,double z,int yaw){
    g3d_mesh *m=&ms[nm];int lo[3]={32767,32767,32767},hi[3]={-32768,-32768,-32768};
    m->points=(uint16_t)(np-m->point);m->tris=(uint16_t)(nf-m->tri);
    for(unsigned i=m->point;i<np;i++){int c[3]={pt[i].x,pt[i].y,pt[i].z};for(int k=0;k<3;k++){if(c[k]<lo[k])lo[k]=c[k];if(c[k]>hi[k])hi[k]=c[k];}}
    double r=0;for(int k=0;k<3;k++){m->center[k]=(int16_t)((lo[k]+hi[k])/2);r+=(hi[k]-lo[k])*(hi[k]-lo[k])/4.0;}
    m->radius=(uint16_t)(sqrt(r)+2);
    assert(m->points<=G3D_POINTS);
    ob[nm]=(g3d_place){{(int32_t)lround(x*65536),(int32_t)lround(y*65536),(int32_t)lround(z*65536)},(uint16_t)yaw,0,0,(uint8_t)nm,1};
    nm++;
}
static uint32_t put(uint32_t *at,const void *p,size_t n){uint32_t a=*at;memcpy(out+a,p,n);*at=(uint32_t)((a+n+3)&~3u);return a;}
int main(int ac,char **av){
    static const uint8_t ramp[8][3]={{240,240,245},{205,110,75},{150,140,130},{110,150,80},{250,205,80},{95,120,175},{165,160,150},{190,125,65}};
    g3d_header h={G3D_MAGIC,0,0,0,0,TEXTURES,0,0,0,0,0,0,0,0,0};
    /* the room: 12 x 12, 4 high */
    begin();
    wall((v3){-6,0,6},(v3){12,0,0},(v3){0,4,0},6,2,384,128,BRICK);
    wall((v3){6,0,6},(v3){0,0,-12},(v3){0,4,0},6,2,384,128,BRICK);
    wall((v3){6,0,-6},(v3){-12,0,0},(v3){0,4,0},6,2,384,128,BRICK);
    wall((v3){-6,0,-6},(v3){0,0,12},(v3){0,4,0},6,2,384,128,BRICK);
    wall((v3){-6,0,-6},(v3){12,0,0},(v3){0,0,12},6,6,384,384,FLOOR);
    wall((v3){-6,4,6},(v3){12,0,0},(v3){0,0,-12},3,3,384,384,STONE);
    end(0,0,0,0);
    for(int i=0;i<4;i++){begin();box((i&1)?2.5:-2.5,0,(i&2)?2.5:-2.5,0.8,4,0.8,2,32,128,STONE,0);end(0,0,0,0);}
    begin();box(-4.9,0,1.2,1.2,1.2,1.2,1,64,64,WOOD,1);box(-4.8,1.2,1.3,0.8,0.8,0.8,1,64,64,WOOD,1);box(1.0,0,-5.1,1.2,1.2,1.2,1,64,64,WOOD,1);end(0,0,0,0);
    /* a ring that turns in the middle, and a crate that flies through it */
    begin();
    enum { A=12, B=6 };
    for(int i=0;i<A;i++)for(int j=0;j<B;j++){
        v3 p[4],n[4];double t[4][2];
        for(int k=0;k<4;k++){
            int a=i+(k==2||k==3),b=j+(k==1||k==2);double x=a%A*2*M_PI/A,y=b%B*2*M_PI/B;
            n[k]=(v3){cos(x)*cos(y),sin(x)*cos(y),sin(y)};p[k]=(v3){cos(x)*(1.05+0.32*cos(y)),sin(x)*(1.05+0.32*cos(y)),0.32*sin(y)};
            t[k][0]=a*256.0/A;t[k][1]=b*64.0/B;
        }
        static const int one[3]={0,2,1},two[3]={0,3,2};
        for(int q=0;q<2;q++){
            const int *w=q?two:one;v3 pp[3],nn[3];double u[3][2];
            for(int k=0;k<3;k++){pp[k]=p[w[k]];nn[k]=n[w[k]];u[k][0]=t[w[k]][0];u[k][1]=t[w[k]][1];}
            if(dot(cross(sub(pp[2],pp[0]),sub(pp[1],pp[0])),nn[0])>0){v3 s=pp[1];pp[1]=pp[2];pp[2]=s;s=nn[1];nn[1]=nn[2];nn[2]=s;for(int c=0;c<2;c++){double d=u[1][c];u[1][c]=u[2][c];u[2][c]=d;}}
            face(pp,nn,(const double(*)[2])u,GOLD);
            for(int k=0;k<3;k++)fc[nf-1].light[k]=(uint8_t)(255*(0.45+0.5*fabs(nn[k].z)*0.6+0.25*(nn[k].y+1)*0.5));
        }
    }
    end(0,1.7,0,0);
    begin();box(0,-0.35,0,0.7,0.7,0.7,1,64,64,WOOD,2);
    for(unsigned i=ms[nm].tri;i<nf;i++)for(int k=0;k<3;k++)fc[i].light[k]=(uint8_t)(140+(i-ms[nm].tri)/2*20);
    end(0,1.7,0,0);
    static uint8_t light[G3D_LEVELS][256];static uint16_t pal[256];
    for(int l=0;l<G3D_LEVELS;l++)for(int c=0;c<256;c++)light[l][c]=(uint8_t)((c&~31)|(int)((c&31)*(l+1)/32.0+0.5));
    for(int c=0;c<256;c++){double q=pow((c&31)/31.0,0.8);const uint8_t *r=ramp[c>>5];pal[c]=(uint16_t)((int)(r[0]*q/255*31+0.5)<<11|(int)(r[1]*q/255*63+0.5)<<5|(int)(r[2]*q/255*31+0.5));}
    uint32_t at=sizeof h;g3d_texture tx[TEXTURES]={{0,0,0,{0,0}}};
    h.points=(uint16_t)np;h.tris=(uint16_t)nf;h.meshes=(uint16_t)nm;h.objects=(uint16_t)nm;
    h.point_at=put(&at,pt,np*sizeof *pt);h.tri_at=put(&at,fc,nf*sizeof *fc);h.mesh_at=put(&at,ms,nm*sizeof *ms);
    h.object_at=put(&at,ob,nm*sizeof *ob);h.texture_at=put(&at,tx,sizeof tx);h.light_at=put(&at,light,sizeof light);h.palette_at=put(&at,pal,sizeof pal);
    for(int k=0;k<TEXTURES;k++){
        uint8_t t[T*T];
        for(int y=0;y<T;y++)for(int x=0;x<T;x++)t[y*T+x]=texel(k,x,y);
        for(int l=0,s=T;l<LEVELS;l++,s/=2){
            uint32_t a=put(&at,t,(size_t)(s*s));
            if(!l)tx[k]=(g3d_texture){a,6,LEVELS,{0,0}};
            for(int y=0;y<s/2;y++)for(int x=0;x<s/2;x++){ /* the shades averaged, the most frequent color */
                uint8_t q[4]={t[2*y*s+2*x],t[2*y*s+2*x+1],t[(2*y+1)*s+2*x],t[(2*y+1)*s+2*x+1]};int sum=0,best=0,most=0;
                for(int i=0;i<4;i++){int n=0;sum+=q[i]&31;for(int j=0;j<4;j++)n+=q[i]>>5==q[j]>>5;if(n>most){most=n;best=q[i]>>5;}}
                t[y*(s/2)+x]=(uint8_t)(best*32+(sum+2)/4);
            }
        }
    }
    memcpy(out+h.texture_at,tx,sizeof tx);memcpy(out,&h,sizeof h);
    if(at>G3D_SCENE_MAX){printf("%lu bytes are too many\n",(unsigned long)at);return 1;}
    FILE *f=fopen(ac>1?av[1]:"PGROOM.DAT","wb");assert(f);assert(fwrite(out,1,at,f)==at);fclose(f);
    printf("%u points, %u triangles, %u objects, %lu bytes\n",np,nf,nm,(unsigned long)at);
    return 0;
}
