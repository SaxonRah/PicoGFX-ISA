/* SPDX-License-Identifier: GPL-2.0-or-later
 * A Quake demo through the 3D part of the daughter. Needs the user's own PAK0.PAK.
 *   a.out PAK0.PAK [demo1.dem] [prefix for pictures (PPM), or -] [fx: with lights, liquids, sparks] */
#include <assert.h>
#include <pthread.h>
#include "pgfx_3d.h"
#include "pgfx_quake.h"
enum { FOCUS=160, STEP=10 };
static _Alignas(8) gfx_surface s;static _Alignas(8) gfx_screen v;static gfx_3d g;static gfx_out shown[PGFX_W*PGFX_H];
static _Alignas(8) uint8_t large[8<<20];
static void send(uint32_t at,const uint8_t *b,unsigned long n){
    for(unsigned long i=0;i<n;i+=640){
        uint32_t w[160];unsigned c=n-i<640?(unsigned)(n-i):640;
        for(unsigned j=0;j<c;j++)((uint8_t *)w)[j^3]=b[i+j];
        assert(g3d_write(&g,&v,&s,at+(uint32_t)i,w,c)==GFX_OK);
    }
}
/* The other core: from the camera command until the picture is done, as in turns.c. */
static int how;static uint32_t go,gone;static int stop;
static void *other(void *p){
    for(uint32_t seen=0;!__atomic_load_n(&stop,__ATOMIC_ACQUIRE);){
        if(__atomic_load_n(&go,__ATOMIC_ACQUIRE)==seen)continue;
        seen++;
        while(__atomic_load_n(&g.drawing,__ATOMIC_ACQUIRE))g3d_help(&g,&v,&s);
        __atomic_store_n(&gone,seen,__ATOMIC_RELEASE);
    }
    return p;
}
/* Something of everything that g3d_fx has, near the camera. */
static uint8_t moving;static int damaged;static double later;static int sway;
static qk_table table;
static void send_fx(qk_level *q,const qk_view *a,double t){
    static g3d_fx f;static float light[4][4];double c=cos(a->yaw*0.0174533),d=sin(a->yaw*0.0174533);
    unsigned pic=(unsigned)(t*STEP+0.5);
    f.now=(uint32_t)((t+later)*1000);f.lights=(uint16_t)(pic%5);f.bursts=G3D_BURSTS;f.first=(uint16_t)(pic%G3D_BURSTS);
    for(unsigned i=0;i<G3D_STYLES;i++)f.style[i]=(uint8_t)(i*pic*7%138);
    f.style[0]=66;q->style=f.style;q->lights=light;q->light_count=f.lights>4?4:f.lights;
    qk_textures_now(q,t,f.texture);
    for(unsigned i=0;i<4;i++){
        double far=60+90*i,side=i%2?60:-60,x=a->at[0]+c*far-d*side,y=a->at[1]+d*far+c*side,z=a->at[2];
        f.light[i].at[0]=(float)(-y/32);f.light[i].at[1]=(float)(z/32);f.light[i].at[2]=(float)(x/32);f.light[i].radius=(float)(100+100*i)/32;
        light[i][0]=(float)x;light[i][1]=(float)y;light[i][2]=(float)z;light[i][3]=(float)(100+100*i);
        g3d_burst *b=&f.burst[(pic*4+i)%G3D_BURSTS];
        b->born=f.now;b->seed=(uint16_t)(pic+i);b->kind=(uint8_t)((pic+i*5)%14);b->count=(uint16_t)(b->kind<8?512:30);b->color=(uint8_t)(pic*8);
        for(unsigned j=0;j<3;j++){b->at[j]=(int16_t)(f.light[i].at[j]*256);b->to[j]=(int16_t)(b->at[j]*(b->kind>=8)+(j==1?300:100));}
    }
    qk_tell(q,a,&table,(qk_place *)(void *)f.here);f.heres=(uint16_t)(q->finds?table.count:0);
    if(damaged)for(unsigned i=0;i<sizeof f;i++)if(damaged==2||!(rand()%9))((uint8_t *)&f)[i]=(uint8_t)rand();
    send(G3D_FX,(const uint8_t *)&f,sizeof f);moving=G3D_MOVING;
}
static int place(qk_level *q,double t,unsigned short *list,int *lost){
    qk_view a;long pos[3];unsigned short yaw,pitch,roll;uint8_t p[23],r[26],n;
    qk_at(q,t,&a);qk_camera(&a,pos,&yaw,&pitch,&roll);
    if(q->game)send_fx(q,&a,t);
    int listed=qk_visible(q,&a,FOCUS,list,lost);
    if(q->finds&&!damaged){listed=0;*lost=table.lost;} /* the card does that by itself */
    if(damaged)for(int i=0;i<listed;i++)if(!(rand()%6))list[i]=(uint16_t)(rand()%2?0xfffa+rand()%6:rand());
    if(listed)send(q->finds?G3D_SHORT:G3D_LIST,(uint8_t *)list,2ul*(unsigned)listed);
    for(int i=0;i<3;i++)gfx_put32(p+4*i,(uint32_t)pos[i]);
    gfx_put16(p+12,yaw);gfx_put16(p+14,pitch);gfx_put16(p+16,roll);gfx_put16(p+18,FOCUS);
    p[20]=(uint8_t)(how|moving|(q->finds?G3D_FIND:0)|(sway?G3D_SWAY:0));gfx_put16(p+21,(uint16_t)listed);
    assert(!g3d_command(&g,&v,&s,GFX_3D_CAMERA,p,23,r,&n));
    return listed;
}
int main(int ac,char **av){
    static qk_level q;static unsigned short list[QK_LIST];char demo[100]="demo1.dem";
    if(ac>2)snprintf(demo,sizeof demo,"%s",av[2]);
    FILE *f=fopen(ac>1?av[1]:"PAK0.PAK","rb");assert(f);
    q.game=ac>4;
    if(!qk_demo(&q,f,demo)||!qk_scene(&q,f)){printf("%s\n",q.why);return 1;}
    printf("%s: %s, %d views in %.1f s; %d faces, %u walls, scene of %lu bytes\n",demo,q.map,q.views,q.view[q.views-1].t,q.face_count,q.first[q.face_count],q.size);
    assert(sizeof large>=q.size);
    g.large=large;g.large_size=sizeof large;g3d_start(&g);
    send(G3D_LARGE,q.scene,q.size);
    uint8_t p[9],r[26],n;gfx_put32(p,(uint32_t)q.size);gfx_put32(p+4,G3D_LARGE);p[8]=G3D_KEEP;
    assert(!g3d_command(&g,&v,&s,GFX_3D_SCENE,p,9,r,&n));
    static uint8_t alone[PGFX_W*PGFX_H];pthread_t th;pthread_create(&th,NULL,other,NULL);
    double all=0,lists=0,copied=0;unsigned most_found=0,same=0,worst=0;double found=0,other_pixels=0,bytes_sent=0;unsigned most=0,dropped=0,most_dots=0,long_list=0,pics=0,holes=0,bytes=0;int lost;
    v.lut[255]=0xffffffff;
    for(double t=0;t<q.view[q.views-1].t;t+=1.0/STEP,pics++){
        unsigned c=(unsigned)place(&q,t,list,&lost);
        how=0;g3d_draw(&g,&v,&s);memcpy(alone,s.pix,sizeof alone); /* one core, then both: the same */
        unsigned before=g.tris,full=g.dropped;how=G3D_LIVE;place(&q,t,list,&lost);
        __atomic_fetch_add(&go,1,__ATOMIC_ACQ_REL);g3d_draw(&g,&v,&s);while(__atomic_load_n(&gone,__ATOMIC_ACQUIRE)!=go){}
        if(q.game){ /* the PC finds the walls: the same again */
            const unsigned lists_now=g.walls;most_found=lists_now>most_found?lists_now:most_found;found+=lists_now;bytes_sent+=2.0*c;
            q.finds=0;how=G3D_LIVE;place(&q,t,list,&lost);q.finds=1;
            __atomic_fetch_add(&go,1,__ATOMIC_ACQ_REL);const unsigned dropped_before=g.dropped;g3d_draw(&g,&v,&s);while(__atomic_load_n(&gone,__ATOMIC_ACQUIRE)!=go){}
            if(!full&&!dropped_before&&!g.dropped&&!lost){
                same++;unsigned bad=0;for(unsigned i=0;i<PGFX_W*PGFX_H;i++)bad+=alone[i]!=((const uint8_t *)s.pix)[i];
                if(bad){other_pixels+=bad;if(bad>worst)worst=bad;}
            }
        }else
        if(!full&&!g.dropped&&(before!=g.tris||memcmp(alone,s.pix,sizeof alone))){ /* full: what is left out depends on who comes first */
            printf("picture %u is different with two cores\n",pics);return 1;}
        how=0;g3d_show(&g,&v,&s,shown,0);
        all+=g.tris;if(g.dots>most_dots)most_dots=g.dots;lists+=c;copied+=g.copied;dropped+=g.dropped+(unsigned)lost;if(g.tris>most)most=g.tris;if(c>long_list)long_list=c;if(g.flats_end>bytes)bytes=g.flats_end;
        const uint16_t *z=(const uint16_t *)(const void *)((uint8_t *)&v+offsetof(gfx_screen,symbol)); /* of the last strip */
        for(unsigned i=0;i<PGFX_W*G3D_STRIP;i++)holes+=!z[i];
        if(ac>3&&*av[3]!='-'&&pics%50==20){char name[200];snprintf(name,sizeof name,"%s%04u.ppm",av[3],pics);FILE *o=fopen(name,"wb");fprintf(o,"P6 320 240 255\n");
            for(unsigned j=0;j<PGFX_W*PGFX_H;j++){uint32_t x=shown[j];fputc((int)(x&31)<<3,o);fputc((int)(x>>6&31)<<3,o);fputc((int)(x>>11&31)<<3,o);}fclose(o);}
    }
    printf("%u pictures: %.0f walls drawn on average, %u at most (%u bytes), %u left out; list %.0f, %u at most; %.1f KB of textures copied\n",
        pics,all/pics,most,bytes,dropped,lists/pics,long_list,copied/pics/1024);
    if(q.game)printf("the card finds %.0f walls and things, %u at most; %.0f bytes from the PC; %u pictures compared, %.1f pixels different on average, %u at most\n",found/pics,most_found,bytes_sent/pics,same,other_pixels/(same?same:1),worst);
    if(q.game)printf("up to %u dots\n",most_dots);
    printf("%.3f%% of the lowest rows empty\n",100.0*holes/pics/(PGFX_W*G3D_STRIP));
    if(q.game){ /* the same place a little later: liquids and sky have moved */
        unsigned moved=0,places=0,taken=0;
        for(double t=0;t<q.view[q.views-1].t;t+=2,places++){
            how=G3D_LIVE;later=0;place(&q,t,list,&lost);g3d_draw(&g,&v,&s);memcpy(alone,s.pix,sizeof alone);
            later=0.7;place(&q,t,list,&lost);g3d_draw(&g,&v,&s);
            for(unsigned i=0;i<PGFX_W*PGFX_H;i++)moved+=alone[i]!=((const uint8_t *)s.pix)[i];
        }
        assert(moved);
        printf("%.1f%% of the picture moves\n",100.0*moved/places/(PGFX_W*PGFX_H));
        /* Damaged effects, then a damaged scene too: any picture, but nothing outside the memory (sanitizers). */
        later=0;
        for(unsigned i=0;i<900;i++){
            damaged=1+(int)(i&1);sway=(int)(i>>2&1);
            if(i>=100){
                unsigned long at=(unsigned long)rand()%q.size;if(i&2)at%=65536;else if(i&4)at=q.size-1-at%200000; /* the tree is at the end */
                const uint8_t good=q.scene[at];q.scene[at]^=(uint8_t)(1+rand()%255);send(G3D_LARGE+(uint32_t)(at&~3ul),q.scene+(at&~3ul),4);
                if(g3d_command(&g,&v,&s,GFX_3D_SCENE,p,9,r,&n)){q.scene[at]=good;send(G3D_LARGE+(uint32_t)(at&~3ul),q.scene+(at&~3ul),4);if(g3d_command(&g,&v,&s,GFX_3D_SCENE,p,9,r,&n))break;continue;}
            }
            how=0;place(&q,(i*7)%60,list,&lost);g3d_draw(&g,&v,&s);g3d_show(&g,&v,&s,shown,0);taken++;
        }
        printf("%u damaged pictures\n",taken);
    }
    __atomic_store_n(&stop,1,__ATOMIC_RELEASE);pthread_join(th,NULL);
    qk_free(&q);
    puts("PASS: level, the same with one and with two cores");
    return 0;
}
