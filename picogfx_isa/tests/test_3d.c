/* SPDX-License-Identifier: GPL-2.0-or-later
 * The 3D part of the daughter with demo/PGROOM.DAT: its pictures against rays that
 * are followed for each pixel, broken scenes, and random cameras.
 *   a.out PGROOM.DAT [prefix]   with a prefix it also writes pictures (PPM) */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "pgfx_3d.h"
#include "scanline.h"
#include "pgfx_tour.h"
static struct { uint32_t pre;_Alignas(8) gfx_surface s;uint32_t post; } k;
static struct { uint32_t pre;_Alignas(8) gfx_screen v;uint32_t post; } q;
static gfx_3d g;static gfx_out shown[PGFX_W*PGFX_H];static uint8_t file[G3D_SCENE_MAX+640];static unsigned size;
static void whole(void){assert(k.pre==1&&k.post==2&&q.pre==3&&q.post==4);}
static _Alignas(8) uint8_t large[2*G3D_PART+64+G3D_RESERVED];static uint32_t base;static int flags=-1; /* where load() puts a scene, and how */
static uint8_t load(const uint8_t *b,unsigned n){
    uint8_t p[9],r[26],m;
    for(unsigned at=0;at<n;at+=640){
        uint32_t w[160];unsigned c=n-at<640?n-at:640;
        for(unsigned i=0;i<640;i++)((uint8_t *)w)[i^3]=b[at+i];
        assert(g3d_write(&g,&q.v,&k.s,base+at,w,c)==GFX_OK);
    }
    gfx_put32(p,n);gfx_put32(p+4,base);p[8]=(uint8_t)flags;return g3d_command(&g,&q.v,&k.s,GFX_3D_SCENE,p,flags<0?4:9,r,&m);
}
static void place(uint8_t *p,const long *pos,unsigned yaw,unsigned pitch){
    for(int i=0;i<3;i++)gfx_put32(p+4*i,(uint32_t)pos[i]);
    gfx_put16(p+12,(uint16_t)yaw);gfx_put16(p+14,(uint16_t)pitch);gfx_put16(p+16,0);
}
static void picture(double t){
    uint8_t p[26]={0},r[26],n=0;long pos[3];unsigned short yaw,pitch;
    tour_ring(t,pos,&yaw,&pitch);p[0]=TOUR_RING;p[1]=TOUR_RING;p[2]=1;place(p+4,pos,yaw,pitch);assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_OBJECT,p,22,r,&n));
    tour_crate(t,pos,&yaw,&pitch);p[0]=p[1]=TOUR_CRATE;place(p+4,pos,yaw,pitch);assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_OBJECT,p,22,r,&n));
    tour_camera(t,pos,&yaw,&pitch);place(p,pos,yaw,pitch);gfx_put16(p+18,170);p[20]=0;
    assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,21,r,&n)&&n==26&&g.wanted);
    g3d_draw(&g,&q.v,&k.s);g3d_show(&g,&q.v,&k.s,shown,0);whole();
}
static void turn(double m[3][3],const g3d_place *o){
    double c=6.283185307179586/65536,sy=sin(o->yaw*c),cy=cos(o->yaw*c),sp=sin(o->pitch*c),cp=cos(o->pitch*c);
    double r[3][3]={{cy,0,-sy},{-sy*sp,cp,-cy*sp},{sy*cp,sp,cy*cp}};memcpy(m,r,sizeof r);
}
typedef struct { double p[3][3];const g3d_face *f; } solid;
/* How many of every 7th pixel differ: another texture or light by more than a little. */
static unsigned compare(unsigned *all){
    static solid tri[2000];unsigned n=0,bad=0;double eye[3][3];
    const g3d_header *h=(const void *)file;turn(eye,&g.camera);
    for(int i=0;i<G3D_OBJECTS;i++)if(g.object[i].shown){
        const g3d_mesh *m=(const g3d_mesh *)(const void *)(file+h->mesh_at)+g.object[i].mesh;double o[3][3];turn(o,&g.object[i]);
        for(unsigned j=0;j<m->tris;j++){
            const g3d_face *f=(const g3d_face *)(const void *)(file+h->tri_at)+m->tri+j;tri[n].f=f;
            for(int c=0;c<3;c++){
                const g3d_point *p=(const g3d_point *)(const void *)(file+h->point_at)+m->point+f->point[c];double a[3]={p->x/256.0,p->y/256.0,p->z/256.0},w[3];
                for(int r=0;r<3;r++)w[r]=o[0][r]*a[0]+o[1][r]*a[1]+o[2][r]*a[2]+(g.object[i].pos[r]-(double)g.camera.pos[r])/65536;
                for(int r=0;r<3;r++)tri[n].p[c][r]=eye[r][0]*w[0]+eye[r][1]*w[1]+eye[r][2]*w[2];
            }
            n++;
        }
    }
    *all=0;
    for(unsigned at=0;at<PGFX_W*PGFX_H;at+=7){
        double d[3]={((at%PGFX_W)+0.5-160)/g.focus,(119.5-(double)(at/PGFX_W))/g.focus,1},best=1e9,bu=0,bv=0,bl=0;int tex=-1;
        for(unsigned i=0;i<n;i++){
            double (*p)[3]=tri[i].p,e[3],f[3],c[3],u,v,z,det;
            for(int r=0;r<3;r++){e[r]=p[1][r]-p[0][r];f[r]=p[2][r]-p[0][r];}
            c[0]=d[1]*f[2]-d[2]*f[1];c[1]=d[2]*f[0]-d[0]*f[2];c[2]=d[0]*f[1]-d[1]*f[0];
            det=e[0]*c[0]+e[1]*c[1]+e[2]*c[2];if(det<=1e-12)continue;
            u=-(p[0][0]*c[0]+p[0][1]*c[1]+p[0][2]*c[2])/det;if(u<0||u>1)continue;
            double s[3]={-p[0][0],-p[0][1],-p[0][2]},x[3]={s[1]*e[2]-s[2]*e[1],s[2]*e[0]-s[0]*e[2],s[0]*e[1]-s[1]*e[0]};
            v=(d[0]*x[0]+d[1]*x[1]+d[2]*x[2])/det;if(v<0||u+v>1)continue;
            z=(f[0]*x[0]+f[1]*x[1]+f[2]*x[2])/det;if(z<0.125||z>=best)continue;
            const g3d_face *t=tri[i].f;double a=1-u-v;best=z;tex=t->texture;
            bu=(t->uv[0][0]*a+t->uv[1][0]*u+t->uv[2][0]*v)/16;bv=(t->uv[0][1]*a+t->uv[1][1]*u+t->uv[2][1]*v)/16;bl=t->light[0]*a+t->light[1]*u+t->light[2]*v;
        }
        ++*all;
        int got=((const uint8_t *)k.s.pix)[at],ok=0;
        if(tex<0){bad+=got!=h->background;continue;}
        const g3d_texture *t=(const g3d_texture *)(const void *)(file+h->texture_at)+tex;
        int mask=(1<<t->bits)-1;
        for(int dy=-1;dy<=1&&!ok;dy++)for(int dx=-1;dx<=1&&!ok;dx++)for(int dl=-1;dl<=1&&!ok;dl++){ /* a quarter texel and a light step of tolerance */
            int level=(int)(bl/8)+dl;if(level<0||level>31)continue;
            int c=file[t->at+(((unsigned)(int)floor(bv+dy*0.25)&mask)<<t->bits)+((unsigned)(int)floor(bu+dx*0.25)&mask)];
            ok=file[h->light_at+level*256+c]==got;
        }
        bad+=!ok;
    }
    return bad;
}
/* Six times the volume inside a mesh of the room, in cubic units: more than 0 if its
 * faces look outwards. The pictures cannot tell, the rays skip the same faces. */
static double inside(unsigned mesh){
    const g3d_header *h=(const void *)file;double sum=0;
    const g3d_mesh *m=(const g3d_mesh *)(const void *)(file+h->mesh_at)+mesh;
    for(unsigned j=0;j<m->tris;j++){
        const g3d_face *f=(const g3d_face *)(const void *)(file+h->tri_at)+m->tri+j;double p[3][3];
        for(int c=0;c<3;c++){
            const g3d_point *q=(const g3d_point *)(const void *)(file+h->point_at)+m->point+f->point[c];
            p[c][0]=(q->x-m->center[0])/256.0;p[c][1]=(q->y-m->center[1])/256.0;p[c][2]=(q->z-m->center[2])/256.0;
        }
        sum+=p[0][0]*(p[1][1]*p[2][2]-p[1][2]*p[2][1])+p[0][1]*(p[1][2]*p[2][0]-p[1][0]*p[2][2])+p[0][2]*(p[1][0]*p[2][1]-p[1][1]*p[2][0]);
    }
    return sum;
}
/* The room with 24 larger textures, which the fast memory cannot hold all at once. */
static unsigned bigger(uint8_t *to){
    memcpy(to,file,size);
    g3d_header *h=(void *)to;g3d_face *f=(void *)(to+h->tri_at);unsigned at=(size+7)&~7u;
    g3d_texture *t=(void *)(to+at);h->texture_at=at;h->textures=24;at+=24*sizeof *t;
    for(unsigned i=0;i<24;i++){
        t[i]=(g3d_texture){at,(uint8_t)(i==5?8:4+i%4),(uint8_t)(2+i%3),0,0};if(t[i].levels>t[i].bits-2)t[i].levels=(uint8_t)(t[i].bits-2);
        for(unsigned l=0;l<t[i].levels;l++)for(unsigned n=1u<<2*(t[i].bits-l);n--;)to[at++]=(uint8_t)(rand()>>5);
    }
    for(unsigned i=0;i<h->tris;i++)f[i].texture=(uint8_t)(i%24);
    return at;
}
/* Every triangle of the room also as a wall: the same picture from the other code, but
 * for rounding. Then lists and walls that make no sense. */
static void room_of_walls(void){
    static _Alignas(8) uint8_t b[120000];static uint8_t before[PGFX_W*PGFX_H];static uint16_t list[G3D_LISTED];
    memcpy(b,file,size);
    g3d_header *h=(void *)b;unsigned at=(size+7)&~7u,n=0,differ=0;uint8_t p[26],r[26],m;
    const g3d_mesh *mesh=(const void *)(b+h->mesh_at);const g3d_texture *t=(const void *)(b+h->texture_at);
    uint32_t *world=(uint32_t *)(void *)(b+at);h->world_at=at;at+=4+4*mesh->tris;*world=mesh->tris;
    uint32_t *models=(uint32_t *)(void *)(b+at);*models=2;at+=20; /* no pictures, no tree */
    for(n=0;n<mesh->tris;n++){ /* the first mesh is the room itself, at 0 */
        const g3d_face *f=(const g3d_face *)(const void *)(b+h->tri_at)+mesh->tri+n;g3d_wall *w=(void *)(b+at);double q[3][3],e[2][3],c[3],len=0;
        world[1+n]=at;at+=sizeof *w+20;w->corners=3;w->texture=f->texture;
        for(int i=0;i<3;i++){const g3d_point *a=(const g3d_point *)(const void *)(b+h->point_at)+mesh->point+f->point[i];const int16_t *v=&a->x;for(int j=0;j<3;j++){w->at[i][j]=v[j];q[i][j]=v[j]/256.0;}}
        for(int j=0;j<3;j++){e[0][j]=q[1][j]-q[0][j];e[1][j]=q[2][j]-q[0][j];}
        c[0]=e[0][1]*e[1][2]-e[0][2]*e[1][1];c[1]=e[0][2]*e[1][0]-e[0][0]*e[1][2];c[2]=e[0][0]*e[1][1]-e[0][1]*e[1][0];
        for(int j=0;j<3;j++)len+=c[j]*c[j];
        double unit=65536/(16.0*(1<<t[f->texture].bits)),z[2][3];
        for(int k=0;k<3;k++){ /* s, t and light, along two edges */
            float *to=k==0?w->s:k==1?w->t:w->light;double g[3];
            for(int i=0;i<3;i++)g[i]=k<2?f->uv[i][k]*unit:f->light[i]*0.99+0.5;
            double u[3];
            for(int j=0;j<3;j++){int x=(j+1)%3,y=(j+2)%3;u[j]=((g[1]-g[0])*(e[1][x]*c[y]-e[1][y]*c[x])+(g[2]-g[0])*(c[x]*e[0][y]-c[y]*e[0][x]))/len;to[j]=(float)u[j];if(k<2)z[k][j]=u[j]/(65536>>t[f->texture].bits);}
            to[3]=(float)(g[0]-u[0]*q[0][0]-u[1]*q[0][1]-u[2]*q[0][2]);
        }
        len=sqrt(len);double fine=0;
        for(int j=0;j<3;j++){int x=(j+1)%3,y=(j+2)%3;w->plane[j]=(float)(c[j]/len);fine+=(z[0][x]*z[1][y]-z[0][y]*z[1][x])*c[j]/len;}
        w->plane[3]=-(float)(w->plane[0]*q[0][0]+w->plane[1]*q[0][1]+w->plane[2]*q[0][2]);w->fine=(float)fabs(fine);
    }
    for(unsigned i=0;i<2;i++){ /* a lump of triangles, and nonsense */
        g3d_model *a=(void *)(b+at);models[1+i]=at;
        *a=(g3d_model){i?512:42,i?300:80,3,1,0,{1/128.0f,1/128.0f,1/128.0f},{-1,-1,-1},1000};
        uint16_t *u=(uint16_t *)(void *)(a+1),*c=u+2*a->points;uint8_t *d=(uint8_t *)(c+4*a->tris);
        for(unsigned j=0;j<2u*a->points;j++)u[j]=(uint16_t)(rand()>>3);
        for(unsigned j=0;j<a->tris;j++)for(unsigned z=0;z<4;z++)c[4*j+z]=(uint16_t)(z<3?(unsigned)rand()%a->points:0);
        if(!i)for(unsigned j=0,y=0;y<5;y++)for(unsigned x=0;x<8;x++,j+=2){ /* a ball, closed */
            unsigned p0=2+y*8+x,p1=2+y*8+(x+1)%8,p2=y<4?p0+8:1,p3=y<4?p1+8:1;
            if(y==4){c[4*j]=(uint16_t)p0;c[4*j+1]=(uint16_t)p1;c[4*j+2]=1;c[4*j+4]=0;c[4*j+5]=(uint16_t)(2+(x+1)%8);c[4*j+6]=(uint16_t)(2+x);}
            else{c[4*j]=(uint16_t)p0;c[4*j+1]=(uint16_t)p1;c[4*j+2]=(uint16_t)p2;c[4*j+4]=(uint16_t)p1;c[4*j+5]=(uint16_t)p3;c[4*j+6]=(uint16_t)p2;}
        }
        for(unsigned f=0;f<3;f++)for(unsigned j=0;j<a->points;j++,d+=4){
            double s=j<2?0:sin(((j-2)/8+1)*M_PI/6),y=j==0?1:j==1?-1:cos(((j-2)/8+1)*M_PI/6),w=j<2?0:(j-2)%8*M_PI/4;
            for(int z=0;z<3;z++)d[z]=(uint8_t)(i?rand()>>4:(int)(128+127*(z==0?s*cos(w):z==1?y:s*sin(w))));
            d[3]=255;
        }
        at+=(unsigned)sizeof *a+4u*a->points+8u*a->tris+12u*a->points;
    }
    assert(at<=sizeof b);base=G3D_LARGE;flags=G3D_KEEP;assert(!load(b,at)&&g.world);
    uint8_t *l=(uint8_t *)list;
    for(unsigned i=0;i<n;i++)list[i]=(uint16_t)i;
#define LIST(count) do{uint32_t w[160];for(unsigned a=0;a<2u*(count);a+=640){unsigned c=2u*(count)-a<640?2u*(count)-a:640;for(unsigned i=0;i<640&&a+i<sizeof list;i++)((uint8_t *)w)[i^3]=l[a+i];assert(!g3d_write(&g,&q.v,&k.s,G3D_LIST+a,w,c));}}while(0)
    LIST(n);
    for(int i=0;i<100;i++){
        long pos[3];unsigned short yaw,pitch;
        tour_camera(i*0.21,pos,&yaw,&pitch);place(p,pos,yaw,pitch);gfx_put16(p+18,170);p[20]=0;gfx_put16(p+21,0);
        for(int j=1;j<G3D_OBJECTS;j++)g.object[j].shown=0;
        g.object[0].shown=1;assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,23,r,&m));g3d_draw(&g,&q.v,&k.s);whole();memcpy(before,k.s.pix,sizeof before);
        g.object[0].shown=0;gfx_put16(p+21,(uint16_t)n);assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,23,r,&m));g3d_draw(&g,&q.v,&k.s);whole();assert(g.tris>5);
        for(unsigned j=0;j<sizeof before;j++)differ+=before[j]!=((const uint8_t *)k.s.pix)[j];
    }
    printf("room of walls: %.2f%% of the pixels differ from the one of triangles\n",differ/(double)sizeof before);assert(differ<3*sizeof before);
    /* The ball, alone: round, closed, and behind nothing */
    {
        const uint16_t one[10]={G3D_THING,0,1,200,0,0,4*256,5000,0,0};unsigned in=0,out=0;
        memcpy(list,one,sizeof one);LIST(10);memset(p,0,sizeof p);gfx_put16(p+18,160);gfx_put16(p+21,10);
        g.object[0].shown=0;assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,23,r,&m));g3d_draw(&g,&q.v,&k.s);whole();assert(g.shown[0].tris>20&&g.shown[0].tris<60);
        const uint8_t back=(uint8_t)h->background,*s=(const uint8_t *)k.s.pix;
        for(unsigned y=0;y<PGFX_H;y++)for(unsigned x=0;x<PGFX_W;x++){double d=hypot(x+0.5-160,y+0.5-120);in+=d<33&&s[y*PGFX_W+x]==back;out+=d>43&&s[y*PGFX_W+x]!=back;}
        printf("a ball: %u holes, %u pixels outside\n",in,out);assert(in<40&&!out);
    }
    /* more than the memory for a picture holds, moved, wrong numbers, wrong walls */
    unsigned refused=0,lost=0,things=0;
    for(int i=0;i<2000;i++){
        if(i%4==0){
            static uint8_t d[sizeof b];memcpy(d,b,at);
            for(int j=0;j<i/4%5*3;j++)d[h->world_at+(unsigned)rand()%(at-h->world_at)]=(uint8_t)rand();
            if(load(d,at)){refused++;assert(!g.world||!g.ready);assert(!load(b,at));}
        }
        for(unsigned j=0;j<G3D_LISTED;j++)list[j]=(uint16_t)(i&1?(unsigned)rand()%n:rand()%5?(unsigned)rand()%(n+3):rand()&1?G3D_MOVE:(unsigned)rand());
        for(unsigned j=(unsigned)rand()%200;i%3==0&&j+10<G3D_LISTED;j+=(unsigned)rand()%60+(i&8?0:10)){
            uint16_t a[10]={G3D_THING,(uint16_t)(rand()%5?rand()%2:rand()),(uint16_t)(rand()%5?rand()%3:rand()),(uint16_t)(rand()>>3)};
            for(int c=4;c<10;c++)a[c]=(uint16_t)(rand()%5?rand()%1024-512:rand());
            memcpy(list+j,a,sizeof a);
        }
        LIST(G3D_LISTED);
        for(int j=0;j<23;j++)p[j]=(uint8_t)(rand()>>7);
        p[20]&=127; /* this level has no tree */
        for(int j=0;j<3;j++)gfx_put32(p+4*j,(uint32_t)(rand()%(8*65536)-4*65536));
        gfx_put16(p+18,(uint16_t)(40+rand()%200));gfx_put16(p+21,(uint16_t)(G3D_LISTED-(unsigned)rand()%5));
        assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,23,r,&m));g3d_draw(&g,&q.v,&k.s);whole();lost+=g.dropped;
        assert(g.flats_end+2*g.tris<=g.flats_size&&g.shown_end<=g.flats_size);things+=g.things;
    }
    printf("%u of 500 damaged levels refused, %u walls and things left out of full pictures, %u things in them\n",refused,lost,things);assert(refused>50&&lost&&things>1000);
    gfx_put16(p+21,G3D_LISTED+1);assert(g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,23,r,&m)==GFX_BAD_COORD);
    assert(!g3d_room(&g,G3D_LIST+2*G3D_LISTED-3,4));
    base=0;flags=-1;assert(!load(file,size)&&!g3d_room(&g,G3D_LIST,2));
    gfx_put16(p+21,1);assert(g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,23,r,&m)==GFX_BAD_COORD);
}
/* A scene in the large memory gives the same pictures as in the fast one, whatever is kept. */
static void large_scenes(void){
    static uint8_t want[400][8],b[400000];static const int how[]={0,G3D_KEEP,G3D_KEEP|G3D_FORGET};
    uint8_t p[9]={0},r[26],n;
    for(int big=0;big<2;big++){
        unsigned bytes=size;const uint8_t *from=file;uint32_t sum[3]={0},most[3]={0};
        if(big){bytes=bigger(b);from=b;assert(bytes>G3D_SCENE_MAX&&bytes<sizeof b);}
        base=0;flags=-1;
        if(!big)assert(!load(from,bytes));
        for(int m=big?0:-1;m<3;m++){
            if(m>=0){base=G3D_LARGE+(m==1?64:0);flags=how[m];assert(!load(from,bytes));assert(!g.kept==!m);}
            for(int i=0;i<400;i++){
                uint64_t c=14695981039346656037ull;picture(i*0.05);
                for(unsigned j=0;j<PGFX_W*PGFX_H;j++)c=(c^shown[j])*1099511628211ull;
                if(m<0||(big&&!m))memcpy(want[i],&c,8);
                else if(memcmp(want[i],&c,8)){printf("scene %d, way %d, picture %d differs\n",big,m,i);exit(1);}
                if(m>=0){sum[m]+=g.copied;if(g.copied>most[m])most[m]=g.copied;}
            }
        }
        printf("%s: %u bytes; textures copied for a picture %.0f on average, %u at most; if none stay %.0f and %u\n",big?"larger textures":"room",bytes,sum[1]/400.0,most[1],sum[2]/400.0,most[2]);
        assert(!sum[0]&&sum[1]&&sum[1]<sum[2]&&most[2]<=64000);if(!big)assert(sum[1]<40000);
    }
    /* its check: every part, both patterns, an error, and what is outside */
    for(unsigned what=0;what<4;what++)for(unsigned i=0;i<2;i++){
        p[0]=(uint8_t)what;gfx_put32(p+1,i*G3D_PART);assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_MEMORY,p,5,r,&n));
        assert(n==12&&gfx_u32(r)==g.large_size&&!gfx_u32(r+8)&&!g.ready);
        if(what==2&&i)large[G3D_PART+77]^=4;
        if(what==3&&!i)large[G3D_PART+77]^=4;
    }
    large[9]^=1;large[99]^=1;p[0]=3;gfx_put32(p+1,0);assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_MEMORY,p,5,r,&n)&&gfx_u32(r+8)==2);
    gfx_put32(p+1,sizeof large-G3D_PART+8);assert(g3d_command(&g,&q.v,&k.s,GFX_3D_MEMORY,p,5,r,&n)==GFX_BAD_COORD);
    gfx_put32(p+1,0x7ffffff8);assert(g3d_command(&g,&q.v,&k.s,GFX_3D_MEMORY,p,5,r,&n)==GFX_BAD_COORD);
    uint32_t w[1]={0};
    assert(g3d_write(&g,&q.v,&k.s,G3D_LARGE+sizeof large-G3D_RESERVED-3,w,4)==GFX_BAD_COORD&&g3d_write(&g,&q.v,&k.s,G3D_LARGE-4,w,4)==GFX_BAD_COORD);
    assert(!g3d_room(&g,G3D_LARGE,0xffffffffu)&&g3d_room(&g,G3D_LARGE,sizeof large-G3D_RESERVED)&&!g3d_room(&g,G3D_LARGE,sizeof large-G3D_RESERVED+1)&&g3d_room(&g,G3D_OVER,G3D_OVER_SIZE)&&!g3d_room(&g,G3D_OVER+G3D_OVER_SIZE,1)&&!g3d_room(&g,0xffffffffu,1));
    base=0;flags=-1;assert(!load(file,size));
    gfx_put32(p,size);gfx_put32(p+4,G3D_LARGE+4);p[8]=0;assert(g3d_command(&g,&q.v,&k.s,GFX_3D_SCENE,p,9,r,&n)==GFX_BAD_IMAGE);
    /* without the large memory */
    g.large_size=0;assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_MEMORY,p,0,r,&n)&&!gfx_u32(r));
    p[0]=0;gfx_put32(p+1,0);assert(g3d_command(&g,&q.v,&k.s,GFX_3D_MEMORY,p,5,r,&n)==GFX_BAD_COORD&&g3d_write(&g,&q.v,&k.s,G3D_LARGE,w,4)==GFX_BAD_COORD);
    gfx_put32(p,size);gfx_put32(p+4,G3D_LARGE);p[8]=1;assert(g3d_command(&g,&q.v,&k.s,GFX_3D_SCENE,p,9,r,&n)==GFX_BAD_IMAGE);
    g.large_size=sizeof large;
}
/* What lies over a picture is there, and nothing else has changed; its colors; the middle row. */
static void over(void){
    static uint8_t plain[PGFX_W*PGFX_H],lay[G3D_OVER_SIZE+4],low[PGFX_W*PGFX_H];
    uint8_t p[24]={0},r[26],n;uint32_t w[160];
    const uint8_t *px=(const uint8_t *)k.s.pix;
    base=0;flags=-1;assert(!load(file,size));srand(5);
    gfx_put16(p+18,170);
    for(int i=0;i<60;i++){
        gfx_put32(p,(uint32_t)(rand()%131072-65536));gfx_put32(p+4,110000);gfx_put32(p+8,(uint32_t)(rand()%131072-65536));gfx_put16(p+12,(uint16_t)rand());
        gfx_put16(p+14,(uint16_t)(rand()%8000-4000));
        p[20]=0;assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,21,r,&n));g3d_draw(&g,&q.v,&k.s);memcpy(plain,px,sizeof plain);
        p[23]=96;assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,24,r,&n));g3d_draw(&g,&q.v,&k.s);memcpy(low,px,sizeof low);
        unsigned other=0;for(unsigned j=0;j<192*PGFX_W;j++)other+=low[j]!=plain[j+24*PGFX_W];
        if(other>192*PGFX_W/50){printf("%u pixels differ with another middle row\n",other);exit(1);}
        for(unsigned t=0;t<G3D_TILES_KEPT;t++){
            const unsigned kind=t%3;
            for(unsigned j=0;j<64;j++)lay[G3D_OVER_TILES+64*t+j]=(uint8_t)(kind==2?rand()%255:kind&&rand()%2?rand()%255:255);
            if(!kind)lay[G3D_OVER_TILES+64*t+5]=7; /* must not be looked at */
        }
        for(unsigned t=0;t<G3D_TILES;t++){
            unsigned n=(unsigned)rand()%(G3D_TILES_KEPT-2);
            if(t>=960)n+=2-n%3; /* three strips are covered */
            gfx_put16(lay+2*t,(uint16_t)(n|n%3<<14));
        }
        for(unsigned j=0;j<512;j++)lay[G3D_OVER_COLORS+j]=(uint8_t)rand();
        for(unsigned at=0;at<G3D_OVER_SIZE;at+=640){
            unsigned m=G3D_OVER_SIZE-at<640?G3D_OVER_SIZE-at:640;
            for(unsigned j=0;j<m;j++)((uint8_t *)w)[j^3]=lay[at+j];
            assert(!g3d_write(&g,&q.v,&k.s,G3D_OVER+at,w,m)&&g.ready);
        }
        p[20]=G3D_OVERLAY|(i&1?G3D_COLORS:0);assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,21,r,&n));g3d_draw(&g,&q.v,&k.s);whole();
        for(unsigned j=0;j<sizeof plain;j++){
            unsigned x=j%PGFX_W,y=j/PGFX_W,t=y/8*40+x/8;
            unsigned n=gfx_u16(lay+2*t);
            uint8_t o=n>>14?lay[G3D_OVER_TILES+64*(n&16383)+y%8*8+x%8]:255;
            if(px[j]!=(o==255?plain[j]:o)){printf("wrong at %u, %u\n",x,y);exit(1);}
        }
        for(unsigned j=0;(i&1)&&j<256;j++)assert(q.v.pal[j]==gfx_u16(lay+G3D_OVER_COLORS+2*j)&&q.v.lut[j]==gfx_vga_color565(q.v.pal[j]));
    }
    p[23]=121;assert(g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,24,r,&n)==GFX_BAD_COORD);
    puts("60 pictures with something over them: right");
}
/* The same drawn by the card: commands in the list of a picture, against a plain way to do them. */
static uint16_t cmd[G3D_SHORTS];static unsigned cmds;
static void put(unsigned v){assert(cmds<G3D_SHORTS);cmd[cmds++]=(uint16_t)v;}
static void write_bytes(uint32_t at,const uint8_t *p,unsigned n){
    uint32_t w[160];
    for(unsigned i=0;i<n;i+=640){
        unsigned m=n-i<640?n-i:640;
        for(unsigned j=0;j<m;j++)((uint8_t *)w)[j^3]=p[i+j];
        assert(!g3d_write(&g,&q.v,&k.s,at+i,w,m)&&g.ready);
    }
}
static void flat(void){
    static uint8_t art[G3D_ART_SIZE],want[PGFX_W*PGFX_H],plain[PGFX_W*PGFX_H],text[4*G3D_SHORTS];
    uint8_t p[24]={0},r[26],n;
    const uint8_t *px=(const uint8_t *)k.s.pix;
    base=0;flags=-1;assert(!load(file,size));srand(6);
    for(unsigned i=0;i<sizeof art;i++)art[i]=(uint8_t)(i<16384&&rand()%2?0:rand()%5?rand():255);
    write_bytes(G3D_OVER+G3D_ART,art,sizeof art);
    memset(want,255,sizeof want);gfx_put16(p+18,170);gfx_put32(p+4,110000);
    for(int i=0;i<400;i++){
        const int damaged=i>=250;
        gfx_put16(p+12,(uint16_t)(i*500));
        p[20]=0;gfx_put16(p+21,0);p[23]=120;assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,24,r,&n));g3d_draw(&g,&q.v,&k.s);memcpy(plain,px,sizeof plain);
        cmds=0;put(G3D_FLAT);put(0);
        if(!i||damaged){const unsigned all[]={G3D_FLAT_FILL,0,0,PGFX_W,PGFX_H,255};for(unsigned j=0;j<6;j++)put(all[j]);memset(want,255,sizeof want);}
        for(int c=rand()%6;c>=0;c--){
            const unsigned op=1+(unsigned)rand()%6,x=(unsigned)rand()%321,y=(unsigned)rand()%241,w=(unsigned)rand()%(321-x),h=(unsigned)rand()%(241-y);
            unsigned at=(unsigned)rand()%((G3D_ART_SIZE-PGFX_W*PGFX_H)/8);const uint8_t *a=art+8*at;
            const int aligned=rand()%2;const unsigned x0=aligned?x&~7u:x,y0=aligned?y&~7u:y,w0=aligned?w&~7u:w,h0=aligned?h&~7u:h;
            put(op);
            if(op==G3D_FLAT_FILL){
                const unsigned color=rand()%2?255:(unsigned)rand()%256;
                put(x0);put(y0);put(w0);put(h0);put(color);
                for(unsigned j=0;j<h0;j++)memset(want+(y0+j)*PGFX_W+x0,(int)color,w0);
            }else if(op==G3D_FLAT_IMAGE){
                const unsigned how=(unsigned)rand()%4;uint8_t table[256];
                put(x);put(y);put(w);put(h);put(at);put(how);
                for(unsigned j=0;j<256;j++)table[j]=(uint8_t)(how&G3D_CHANGED&&((j>=16&&j<32)||(j>=96&&j<112))?rand():(int)j);
                if(how&G3D_CHANGED)for(unsigned j=0;j<32;j+=2)put(table[j<16?16+j:80+j]|(unsigned)table[j<16?17+j:81+j]<<8);
                for(unsigned j=0;j<w*h;j++)if(!(how&G3D_HOLES)||a[j]!=255)want[(y+j/w)*PGFX_W+x+j%w]=table[a[j]];
            }else if(op==G3D_FLAT_REPEAT){
                const unsigned tw=1+(unsigned)rand()%80,th=1+(unsigned)rand()%80;
                put(x);put(y);put(w);put(h);put(at);put(tw);put(th);
                for(unsigned j=y;j<y+h;j++)for(unsigned m=x;m<x+w;m++)want[j*PGFX_W+m]=a[j%th*tw+m%tw];
            }else if(op==G3D_FLAT_TEXT){
                const unsigned m=x/8,left=PGFX_W-8*m;const int top=(int)y-8;
                const unsigned from=(unsigned)rand()%(left+1);
                if(rand()%2)at=0; /* half of it is nothing */
                a=art+8*at;
                for(unsigned j=0;j<m;j++)text[j]=(uint8_t)rand();
                text[m]=0;
                put(from);put((unsigned)top);put(m);put(at);
                for(unsigned j=0;j<m;j+=2)put(text[j]|(unsigned)text[j+1]<<8);
                for(unsigned j=0;j<m;j++)for(int b=0;b<64;b++)if(top+b/8>=0){
                    uint8_t o=a[(text[j]>>4)*1024+(text[j]&15)*8+b/8*128+b%8];
                    if(o)want[(unsigned)(top+b/8)*PGFX_W+from+8*j+(unsigned)b%8]=o;
                }
            }else if(op==G3D_FLAT_FADE){
                for(unsigned j=0;j<sizeof want;j++)if((j%PGFX_W&3)!=(j/PGFX_W&1)*2)want[j]=0;
            }else{
                const unsigned rows=(unsigned)rand()%241,high=1+(unsigned)rand()%240;
                put(rows);put(at);put(high);
                for(unsigned j=0;j<rows;j++)memcpy(want+j*PGFX_W,a+(PGFX_H-rows+j)*high/PGFX_H*PGFX_W,PGFX_W);
            }
        }
        cmd[1]=(uint16_t)(cmds-2);
        if(damaged)for(int c=rand()%4;c>=0;c--)cmd[2+(unsigned)rand()%(cmds-2)]=(uint16_t)(rand()%2?rand():rand()%330);
        write_bytes(G3D_SHORT,(const uint8_t *)cmd,2*cmds);
        p[20]=G3D_OVERLAY|G3D_FIND;gfx_put16(p+21,(uint16_t)cmds);assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,24,r,&n));g3d_draw(&g,&q.v,&k.s);whole();
        if(!damaged)for(unsigned j=0;j<sizeof plain;j++)if(px[j]!=(want[j]==255?plain[j]:want[j])){printf("picture %d is wrong at %u, %u\n",i,j%PGFX_W,j/PGFX_W);exit(1);}
        /* again without commands: it stays, also what is not drawn again */
        memcpy(plain,px,sizeof plain);gfx_put16(p+21,0);
        for(int j=0;j<2;j++){assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,24,r,&n));g3d_draw(&g,&q.v,&k.s);whole();assert(!memcmp(plain,px,sizeof plain));}
    }
    puts("250 pictures with something over them that the card draws: right; 150 with damaged commands");
}
int main(int ac,char **av){
    g.large=large;g.large_size=sizeof large;
    setvbuf(stdout,NULL,_IONBF,0);
    k.pre=1;k.post=2;q.pre=3;q.post=4;
    FILE *f=fopen(ac>1?av[1]:"../demo/PGROOM.DAT","rb");assert(f);size=(unsigned)fread(file,1,G3D_SCENE_MAX,f);fclose(f);
    const g3d_header *h=(const void *)file;
    g3d_texture *t=(g3d_texture *)(void *)(file+h->texture_at);
    assert(load(file,size)==GFX_OK&&g.on&&g.ready&&!q.v.on);
    /* the room is seen from the inside, everything in it from the outside */
    for(unsigned i=0;i<h->meshes;i++){double c=inside(i);printf("mesh %u: %.2f\n",i,c/6);if(i?c<=0:c>=0){printf("mesh %u is inside out\n",i);return 1;}}
    unsigned most=0;
    for(int i=0;i<200;i++){picture(i*0.1);if(g.dropped){printf("%u too many\n",g.dropped);return 1;}if(g.tris>most)most=g.tris;
        if(ac>2&&i%25==0){char name[200];snprintf(name,sizeof name,"%s%03d.ppm",av[2],i);f=fopen(name,"wb");fprintf(f,"P6 320 240 255\n");
            for(unsigned j=0;j<PGFX_W*PGFX_H;j++){uint32_t c=shown[j];fputc((int)(c&31)<<3,f);fputc((int)(c>>6&31)<<3,f);fputc((int)(c>>11&31)<<3,f);}fclose(f);}}
    printf("%u triangles at most in a picture\n",most);
    large_scenes();room_of_walls();over();flat();assert(!load(file,size));
    /* without the smaller textures each pixel can be predicted */
    for(unsigned i=0;i<h->textures;i++)t[i].levels=1;
    assert(!load(file,size));
    unsigned bad=0,all=0;
    for(int i=0;i<20;i++){unsigned a,b;picture(i*1.03);b=compare(&a);bad+=b;all+=a;if(b*50>a)printf("picture %d: %u of %u\n",i,b,a);}
    printf("%u of %u pixels differ from rays (%.2f%%)\n",bad,all,100.0*bad/all);
    assert(bad*50<all);
    { /* a picture comes back as it is */
        uint8_t p[5]={0},r[26],n;static uint8_t back[PGFX_W*PGFX_H+26];
        picture(3);
        for(unsigned i=0;i<PGFX_W*PGFX_H;i+=26){gfx_put32(p+1,i);assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_READ,p,5,r,&n)&&n==26);memcpy(back+i,r,26);}
        assert(!memcmp(back,k.s.pix,PGFX_W*PGFX_H));
        g3d_show(&g,&q.v,&k.s,shown,0);p[0]=1;
        for(unsigned i=0;i<PGFX_W*PGFX_H;i+=13){
            gfx_put32(p+1,i);assert(!g3d_command(&g,&q.v,&k.s,GFX_3D_READ,p,5,r,&n));
            for(unsigned j=0;j<13&&i+j<PGFX_W*PGFX_H;j++)assert(gfx_u16(r+2*j)==(uint16_t)shown[i+j]);
        }
        gfx_put32(p+1,PGFX_W*PGFX_H);assert(g3d_command(&g,&q.v,&k.s,GFX_3D_READ,p,5,r,&n)==GFX_BAD_COORD);
        p[0]=2;gfx_put32(p+1,0);assert(g3d_command(&g,&q.v,&k.s,GFX_3D_READ,p,5,r,&n)==GFX_BAD_COORD);
        assert(g3d_command(&g,&q.v,&k.s,GFX_3D_READ,p,4,r,&n)==GFX_BAD_LENGTH);
    }
    /* any camera and any place of the things: nothing is written outside our memory */
    srand(1);
    for(int i=0;i<3000;i++){
        uint8_t p[26],r[26],n;for(int j=0;j<26;j++)p[j]=(uint8_t)(rand()>>7);
        if(i&1)for(int j=0;j<3;j++)gfx_put32(p+4*j,(uint32_t)(rand()%(14*65536)-7*65536));
        gfx_put16(p+18,(uint16_t)(40+rand()%1960));g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,21,r,&n);
        p[0]=(uint8_t)(rand()%8);p[1]=p[0];p[2]=1;if(i&2)g3d_command(&g,&q.v,&k.s,GFX_3D_OBJECT,p,22,r,&n);
        if(i%500==499)assert(!load(file,size));
        else if(g.wanted){g3d_draw(&g,&q.v,&k.s);whole();}
    }
    /* damaged scenes are refused or drawn, never more than that */
    unsigned refused=0;static uint8_t b[sizeof file];
    for(int i=0;i<3000;i++){
        if(i==1000){base=G3D_LARGE+sizeof large-G3D_RESERVED-((size+7)&~7u);flags=G3D_KEEP;}
        if(i==2000)flags=0;
        memcpy(b,file,size);unsigned head=h->light_at;
        for(int j=0;j<1+i%4;j++)b[(unsigned)rand()%(i&1?48:head)]=(uint8_t)rand();
        if(load(b,size)){refused++;assert(!g.ready);continue;}
        g.wanted=0;picture(i*0.01);
    }
    printf("%u of 3000 damaged scenes refused\n",refused);assert(refused>500);
    uint8_t p[26]={0},r[26],n;uint32_t w[1]={0};
    assert(g3d_command(&g,&q.v,&k.s,GFX_3D_CAMERA,p,20,r,&n)!=GFX_OK);
    assert(g3d_write(&g,&q.v,&k.s,G3D_SCENE_MAX-3,w,4)==GFX_BAD_COORD);
    gfx_put32(p,G3D_SCENE_MAX+4);assert(g3d_command(&g,&q.v,&k.s,GFX_3D_SCENE,p,4,r,&n)==GFX_BAD_IMAGE);
    assert(g3d_leave(&g,&k.s)&&!g.on&&!k.s.pix[0]&&!k.s.pix[76799]&&!g3d_leave(&g,&k.s));whole();
    puts("PASS: 3D pictures match rays, any camera, damaged scenes, scenes in the large memory, walls");
    return 0;
}
