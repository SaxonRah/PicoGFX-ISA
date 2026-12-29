/* SPDX-License-Identifier: GPL-2.0-or-later
 * A level of the user's own Quake (PAK0.PAK) as a scene for the card (pgfx_3d.h),
 * which walls are visible from a place, and the way of the camera in one of
 * Quake's recorded demos. For 32-bit programs: tools/pglevel.c and the tests.
 * One unit of the scene is 32 of Quake's. Its axes: x ahead, y left, z up. */
#ifndef PGFX_QUAKE_H
#define PGFX_QUAKE_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define QK_UNIT 32.0
#define QK_GAMMA 0.7 /* as Quake's own brightness setting; without it the level is very dark */
enum { QK_CORNERS=24, QK_MOVED=256 /* doors and lifts */, QK_SKINS=4, QK_LIST=1024, QK_POINTS=512 /* of a model */, QK_THINGS=40 /* in a picture, the nearest */, QK_HERES=256 /* the card knows, in view or not */, QK_WHO=1088, QK_TEXTURES=192, QK_NORMAL=66 /* of a light that does not change */ };
typedef struct { float n[3],d;int type; } qk_plane;
typedef struct { int plane;short child[2],box[6];unsigned short first,count; } qk_node;
typedef struct { int what,vis;short box[6];unsigned short first,count;unsigned char sound[4]; } qk_leaf;
typedef struct { short plane,side;int edge;short edges,tex;unsigned char style[4];int light; } qk_face;
typedef struct { float v[2][4];int tex,flags; } qk_tex;
typedef struct { float box[6],at[3];int head[4],leaves,first,count; } qk_model;
typedef struct { int number;short at[QK_MOVED][3]; } qk_moves; /* where the doors are: 1/8 units, 0 at their place */
typedef struct { double t;float at[3],yaw,pitch,roll;int moves;int thing,things;unsigned char weapon,weapon_frame;const void *before,*after;float mix; } qk_view;
typedef struct { short number,at[3];unsigned char model,frame;signed char turn[3]; } qk_thing; /* 1/8 units; pitch, yaw, roll in 1/256 turns */
/* What the card has for a name in the demo: models, or for a box a range of walls. */
typedef struct { char name[64];int used,brush,models,picture,wall,walls,box,frames,flags,skins,groups;unsigned char group[32][2];float middle[3],radius; } qk_kind;
/* The same in a game that runs: what it shows now. fixed: only if its place can be seen. */
typedef struct { int kind,frame,skin,fixed;float at[3],turn[3];int id; } qk_here; /* id: the same from picture to picture, less than QK_WHO */
/* g3d_here: what the card is told about each. */
typedef struct { unsigned char what,frame;unsigned short which;short at[3];unsigned short turn[3]; } qk_place;
typedef struct {
    unsigned char *bsp,*scene;unsigned long size;  /* the scene for the card */
    const qk_plane *planes;const qk_node *nodes;const qk_leaf *leaves;const qk_face *faces;const qk_model *models;
    const unsigned short *marks;const unsigned char *vis;int leaf_count,node_count,face_count,model_count;
    unsigned short *first;                         /* face: its first wall; the next one has the end */
    unsigned *seen,*node_seen,*face_seen,stamp;short *parent,*leaf_parent;int leaf;
    qk_view *view;int views;                       /* the demo */
    short (*moves)[QK_MOVED][3];int move_count;
    unsigned long *where,model_at[256];const unsigned char *skin_of[QK_TEXTURES];int textures,walls,walls_room,models_done; /* while the scene is made */
    qk_kind kind[256];qk_thing *thing,*still;int thing_count,still_count,things_lost; /* monsters and items; those that never move */
    unsigned char *(*load)(const char *name,unsigned long *size); /* a file, by malloc and 16 bytes of 0 more; NULL: from the PAK */
    const qk_here *here;int here_count;float weapon_at[3],weapon_turn[3]; /* a game: what qk_view has for a demo; the weapon: right, up, ahead of the eye, and yaw to the right, pitch up and roll as the eye sees it */
    unsigned char hidden[QK_MOVED];                /* a door that is not there */
    unsigned char other[QK_MOVED];                 /* it shows its other textures, as a button that is pressed */
    int finds;                                     /* the card looks for the walls of the level itself (g3d_map); the list has only the rest */
    int game;                                      /* the card may show lights that change and textures that move (g3d_fx) */
    const unsigned char *style;                    /* 64: how bright they are now; NULL: all as always */
    const float (*lights)[4];int light_count;      /* where, radius */
    int box[QK_MOVED];                             /* of a door: its g3d_group + 1 */
    unsigned long *picture_at;int pictures;        /* explosions and bubbles, each frame */
    unsigned char moving[QK_TEXTURES][2][10],frames[QK_TEXTURES][2]; /* the textures that take turns, and the other ones */
    char map[64];const char *why;                  /* what went wrong */
} qk_level;

static unsigned char *qk_file(FILE *pak,const char *name,unsigned long *size){
    unsigned char h[12],e[64];unsigned long at,n,i;
    fseek(pak,0,SEEK_SET);
    if(fread(h,1,12,pak)!=12||memcmp(h,"PACK",4))return NULL;
    at=*(unsigned int *)(void *)(h+4);n=*(unsigned int *)(void *)(h+8)/64;
    for(i=0;i<n;i++){
        unsigned char *p;
        fseek(pak,(long)(at+64*i),SEEK_SET);
        if(fread(e,1,64,pak)!=64)return NULL;
        if(strncmp((char *)e,name,56))continue;
        *size=*(unsigned int *)(void *)(e+60);
        p=(unsigned char *)malloc(*size+16);if(!p)return NULL;
        memset(p+*size,0,16);
        fseek(pak,(long)*(unsigned int *)(void *)(e+56),SEEK_SET);
        if(fread(p,1,*size,pak)!=*size){free(p);return NULL;}
        return p;
    }
    return NULL;
}
static unsigned char *qk_get(qk_level *q,FILE *pak,const char *name,unsigned long *size){return q->load?q->load(name,size):qk_file(pak,name,size);}
/* ---- the demo: only what tells where the camera and the doors are */
typedef struct { const unsigned char *p,*end;int bad; } qk_msg;
static int qk_byte(qk_msg *m){if(m->p>=m->end){m->bad=1;return 0;}return *m->p++;}
static int qk_short(qk_msg *m){int a=qk_byte(m);return (short)(a|qk_byte(m)<<8);}
static int qk_long(qk_msg *m){unsigned a=(unsigned short)qk_short(m);return (int)(a|(unsigned)(unsigned short)qk_short(m)<<16);}
static float qk_float(qk_msg *m){int a=qk_long(m);float f;memcpy(&f,&a,4);return f;}
static const char *qk_string(qk_msg *m){const char *s=(const char *)m->p;while(qk_byte(m)){}return s;}
static void qk_skip(qk_msg *m,int n){while(n--)qk_byte(m);}
typedef struct { qk_thing now,base;int message; } qk_state;
static void qk_baseline(qk_msg *m,qk_thing *e){
    int i;
    e->model=(unsigned char)qk_byte(m);e->frame=(unsigned char)qk_byte(m);qk_skip(m,2);
    for(i=0;i<3;i++){e->at[i]=(short)qk_short(m);e->turn[i]=(signed char)qk_byte(m);}
}
/* One message. 0: it could not be read. */
static int qk_read(qk_level *q,qk_msg *m,qk_state *things,int message,int *me,float *height,double *time,int *weapon){
    int i,c;
    while(m->p<m->end&&!m->bad){
        c=qk_byte(m);
        if(c&128){
            int bits=c&127,e;qk_thing *t;const qk_thing *b;
            if(bits&1)bits|=qk_byte(m)<<8;
            e=bits&(1<<14)?qk_short(m):qk_byte(m);
            if(e<0||e>=600)return 0;
            t=&things[e].now;b=&things[e].base;things[e].message=message;
            t->model=(unsigned char)(bits&(1<<10)?qk_byte(m):b->model);
            t->frame=(unsigned char)(bits&(1<<6)?qk_byte(m):b->frame);
            if(bits&(1<<11))qk_byte(m);
            if(bits&(1<<12))qk_byte(m);
            if(bits&(1<<13))qk_byte(m);
            t->at[0]=(short)(bits&2?qk_short(m):b->at[0]);t->turn[0]=(signed char)(bits&(1<<8)?qk_byte(m):b->turn[0]);
            t->at[1]=(short)(bits&4?qk_short(m):b->at[1]);t->turn[1]=(signed char)(bits&(1<<4)?qk_byte(m):b->turn[1]);
            t->at[2]=(short)(bits&8?qk_short(m):b->at[2]);t->turn[2]=(signed char)(bits&(1<<9)?qk_byte(m):b->turn[2]);
            continue;
        }
        switch(c){
        case 1:case 21:case 27:case 28:case 30:case 33:break;
        case 2:return 1;
        case 3:qk_skip(m,5);break;
        case 4:qk_long(m);break;
        case 5:*me=qk_short(m);break;
        case 6:i=qk_byte(m);if(i&1)qk_byte(m);if(i&2)qk_byte(m);qk_skip(m,3+6);break;
        case 7:*time=qk_float(m);break;
        case 8:case 9:case 26:case 31:case 34:qk_string(m);break;
        case 10:qk_skip(m,3);break;
        case 11:
            if(qk_long(m)!=15)return 0;
            qk_skip(m,2);qk_string(m);
            memset(q->kind,0,sizeof q->kind);q->still_count=0;
            for(i=1;;i++){
                const char *s=qk_string(m);
                if(!*s||m->bad)break;
                if(i==1){strncpy(q->map,s,sizeof q->map-1);q->map[sizeof q->map-1]=0;}
                if(i<256){strncpy(q->kind[i].name,s,63);if(*s=='*')q->kind[i].brush=atoi(s+1);}
            }
            while(*qk_string(m)&&!m->bad){}
            break;
        case 12:qk_byte(m);qk_string(m);break;
        case 13:qk_byte(m);qk_string(m);break;
        case 14:qk_skip(m,3);break;
        case 15:{
            int bits=(unsigned short)qk_short(m);
            *height=bits&1?(float)(signed char)qk_byte(m):22;
            if(bits&2)qk_byte(m);
            for(i=0;i<3;i++){if(bits&(4<<i))qk_byte(m);if(bits&(32<<i))qk_byte(m);}
            qk_long(m);
            weapon[1]=bits&(1<<12)?qk_byte(m):0;
            if(bits&(1<<13))qk_byte(m);
            weapon[0]=bits&(1<<14)?qk_byte(m):0;
            if(qk_short(m)<=0)weapon[0]=0; /* dead */
            qk_skip(m,1+4+1);break;
        }
        case 16:qk_short(m);break;
        case 17:qk_skip(m,2);break;
        case 18:qk_skip(m,6+3+2);break;
        case 19:qk_skip(m,2+6);break;
        case 20:
            if(!(q->still_count&63)){q->still=(qk_thing *)realloc(q->still,(q->still_count+64)*sizeof *q->still);if(!q->still)return 0;}
            qk_baseline(m,&q->still[q->still_count]);q->still[q->still_count].number=-1;q->kind[q->still[q->still_count++].model].used=1;break;
        case 22:i=qk_short(m);if(i<0||i>=600)return 0;qk_baseline(m,&things[i].base);things[i].now=things[i].base;break;
        case 23:i=qk_byte(m);if(i==5||i==6||i==9||i==13)qk_skip(m,2+12);else if(i==12)qk_skip(m,6+2);else qk_skip(m,6);break;
        case 24:case 25:qk_byte(m);break;
        case 29:qk_skip(m,6+3);break;
        case 32:qk_skip(m,2);break;
        default:return 0;
        }
    }
    return !m->bad;
}
static int qk_demo(qk_level *q,FILE *pak,const char *name){
    static qk_state things[600];
    unsigned long size;const unsigned char *d=qk_get(q,pak,name,&size),*p,*end;
    int me=0,i,room=0,moves=0,message=0,weapon[2]={0,0};float height=22;double time=0;
    if(!d){q->why="the demo is not in PAK0.PAK";return 0;}
    memset(things,0,sizeof things);
    for(p=d,end=d+size;p<end&&*p++!='\n';){}
    while(p+16<=end){
        qk_msg m;unsigned int n;float a[3];double before=time;short now[QK_MOVED][3];
        memcpy(&n,p,4);memcpy(a,p+4,12);p+=16;
        if(n>65536u||n>(unsigned long)(end-p))break;
        m.p=p;m.end=p+n;m.bad=0;p+=n;
        if(!qk_read(q,&m,things,++message,&me,&height,&time,weapon)){q->why="the demo cannot be read";return 0;}
        if(time<=before||me<=0||me>=600||(!things[me].now.at[0]&&!things[me].now.at[1]))continue;
        memset(now,0,sizeof now);
        for(i=1;i<600;i++){int b=q->kind[things[i].now.model].brush;if(b>0&&b<QK_MOVED)memcpy(now[b],things[i].now.at,6);}
        if(q->views==room){
            room=room?2*room:256;
            q->view=(qk_view *)realloc(q->view,room*sizeof *q->view);if(!q->view)return 0;
        }
        if(!moves||memcmp(now,q->moves[moves-1],sizeof now)){
            if(!(moves&63)){q->moves=(short (*)[QK_MOVED][3])realloc(q->moves,(moves+64)*sizeof now);if(!q->moves)return 0;}
            memcpy(q->moves[moves++],now,sizeof now);
        }
        {
            qk_view *v=&q->view[q->views++];
            v->t=time;for(i=0;i<3;i++)v->at[i]=things[me].now.at[i]/8.0f;v->at[2]+=height;
            v->pitch=a[0];v->yaw=a[1];v->roll=a[2];v->moves=moves-1;
            v->weapon=(unsigned char)weapon[0];v->weapon_frame=(unsigned char)weapon[1];q->kind[weapon[0]].used=1;
            v->thing=q->thing_count;
            for(i=1;i<600;i++)if(i!=me&&things[i].message==message&&things[i].now.model&&!q->kind[things[i].now.model].brush){
                if(!(q->thing_count&4095)){q->thing=(qk_thing *)realloc(q->thing,(q->thing_count+4096)*sizeof *q->thing);if(!q->thing)return 0;}
                things[i].now.number=(short)i;q->kind[things[i].now.model].used=1;q->thing[q->thing_count++]=things[i].now;
            }
            v->things=q->thing_count-v->thing;
        }
    }
    free((void *)d);
    q->move_count=moves;
    if(q->views<2){q->why="the demo has no pictures";return 0;}
    for(i=q->views;i--;){q->view[i].t-=q->view[0].t;q->view[i].before=q->view[i].after=&q->view[i];q->view[i].mix=0;}
    return 1;
}
static float qk_mix(float a,float b,float k,float turn){
    float d=b-a;
    if(turn>0){while(d>turn/2)d-=turn;while(d<-turn/2)d+=turn;}
    else if(d>100||d<-100)return b; /* a teleporter */
    return a+d*k;
}
/* Where the camera is at this time. */
static void qk_at(const qk_level *q,double t,qk_view *v){
    int a=0,b=q->views-1,i;float k;
    while(b-a>1){int m=(a+b)/2;if(q->view[m].t<=t)a=m;else b=m;}
    k=(float)((t-q->view[a].t)/(q->view[b].t-q->view[a].t));if(k<0)k=0;if(k>1)k=1;
    *v=q->view[a];v->t=t;v->before=&q->view[a];v->after=&q->view[b];v->mix=k;
    for(i=0;i<3;i++)v->at[i]=qk_mix(q->view[a].at[i],q->view[b].at[i],k,0);
    v->yaw=qk_mix(q->view[a].yaw,q->view[b].yaw,k,360);v->pitch=qk_mix(q->view[a].pitch,q->view[b].pitch,k,360);v->roll=qk_mix(q->view[a].roll,q->view[b].roll,k,360);
}
/* ---- the scene */
typedef struct { unsigned char *b;unsigned long n,room; } qk_out;
static void *qk_more(qk_out *o,unsigned long n){
    void *p;
    if(o->n+n>o->room){o->room=2*(o->n+n);o->b=(unsigned char *)realloc(o->b,o->room);if(!o->b)return NULL;}
    p=o->b+o->n;memset(p,0,n);o->n+=n;return p;
}
static void qk_turned(float *to,const float *v){to[0]=-v[1];to[1]=v[2];to[2]=v[0];} /* to the card's axes */
/* The plane through light samples: brightness = c[0]*s+c[1]*t+c[2]. */
static void qk_fit(double *c,const double *m,const double *r){
    double ss=m[0],st=m[1],tt=m[2],s=m[3],t=m[4],n=m[5],a,b,d,e,f;
    c[0]=c[1]=0;c[2]=r[2]/n;
    ss-=s*s/n;tt-=t*t/n;st-=s*t/n;a=r[0]-s*r[2]/n;b=r[1]-t*r[2]/n;
    d=ss*tt-st*st;
    if(d>1e-3*ss*tt&&d>1e-6){e=(a*tt-b*st)/d;f=(b*ss-a*st)/d;c[0]=e;c[1]=f;c[2]=(r[2]-e*s-f*t)/n;}
}
/* Which of a file's textures its walls show. */
static int qk_shown(const unsigned char *bsp,unsigned char *used,int all){
    const int *l=(const int *)(const void *)bsp,*mip=(const int *)(const void *)(bsp+l[1+2*2]);int i,n=l[2+2*7]/(int)sizeof(qk_face);
    const qk_tex *tex=(const qk_tex *)(const void *)(bsp+l[1+2*6]);const qk_face *f=(const qk_face *)(const void *)(bsp+l[1+2*7]);
    memset(used,0,512);
    for(i=0;i<n;i++){
        int x=tex[f[i].tex].tex;const char *name;
        if(x<0||x>=mip[0]||x>=512||mip[1+x]<0)continue;
        name=(const char *)mip+mip[1+x];
        if(strncmp(name,"trigger",7)&&strncmp(name,"clip",4))used[x]=1;
    }
    for(i=0;all&&i<mip[0]&&i<512;i++)if(used[i]&&mip[1+i]>=0&&((const char *)mip)[mip[1+i]]=='+'){ /* and those that they turn into */
        int j;
        for(j=0;j<mip[0]&&j<512;j++)if(mip[1+j]>=0&&((const char *)mip)[mip[1+j]]=='+'&&!strncmp((const char *)mip+mip[1+j]+2,(const char *)mip+mip[1+i]+2,14))used[j]=1;
    }
    return mip[0]<512?mip[0]:512;
}
/* Has the card this one already? Boxes of different kinds share theirs. -1: no. */
static int qk_same(const qk_level *q,const unsigned char *t){
    const int *s=(const int *)(const void *)(t+16);int i;
    for(i=0;i<q->textures;i++){
        const unsigned char *a=q->skin_of[i];
        if(a&&!memcmp(a+16,t+16,8)&&!memcmp(a+((const int *)(const void *)(a+24))[0],t+s[2],(unsigned long)s[0]*s[1]))return i;
    }
    return -1;
}
/* Textures: square, each size from Quake's own smaller copies. to_card: which of the card's they
 * are, or -1. 0: there is no memory, or for a box (must: 0) not enough of the card's 128. */
static int qk_textures(qk_level *q,qk_out *o,const unsigned char *bsp,int table,short *to_card,int must){
    static unsigned char used[512];const unsigned char *mip=bsp+((const int *)(const void *)bsp)[1+2*2];int tex_count=qk_shown(bsp,used,q->game),i,more=0;
    for(i=0;i<tex_count;i++){to_card[i]=-1;if(used[i]&&qk_same(q,mip+((const int *)(const void *)mip)[1+i])<0)more++;}
    if(q->textures+more>QK_TEXTURES&&!must)return 0;
    for(i=0;i<tex_count;i++){
        const unsigned char *t=mip+((const int *)(const void *)mip)[1+i];const int *off=(const int *)(const void *)(t+24);
        int w=off[-2],h=off[-1],bits,levels,level,x,y,to;
        if(!used[i])continue;
        to=qk_same(q,t);if(to>=0){to_card[i]=(short)to;continue;}
        if(q->textures==QK_TEXTURES){q->things_lost++;continue;}
        to_card[i]=(short)(to=q->textures++);q->skin_of[to]=t;
        if(!strncmp((const char *)t,"sky",3)&&w==256&&h==128&&q->textures<QK_TEXTURES){ /* the back is its right half, the front the left one */
            int half;
            for(half=1;half>=0;half--){
                unsigned char *b;unsigned int *e;
                if(!half){((unsigned char *)(o->b+table+8*to))[7]=(unsigned char)q->textures;to=q->textures++;q->skin_of[to]=NULL;}
                e=(unsigned int *)(void *)(o->b+table+8*to);e[0]=(unsigned)o->n;((unsigned char *)(e+1))[0]=7;((unsigned char *)(e+1))[1]=1;((unsigned char *)(e+1))[2]=(unsigned char)(half?2:0);
                b=(unsigned char *)qk_more(o,128*128);if(!b){q->why="not enough memory";return 0;}
                for(y=0;y<128;y++)memcpy(b+128*y,t+off[0]+256*y+128*half,128);
            }
            continue;
        }
        for(bits=4;bits<8&&(1<<bits)<(w>h?w:h);bits++){}
        levels=t[0]=='*'?1:bits-2>4?4:bits-2; /* a liquid is never drawn with a smaller one, as in Quake */
        {unsigned int *e=(unsigned int *)(void *)(o->b+table+8*to);e[0]=(unsigned)o->n;((unsigned char *)(e+1))[0]=(unsigned char)bits;((unsigned char *)(e+1))[1]=(unsigned char)levels;((unsigned char *)(e+1))[2]=(unsigned char)(t[0]=='*');}
        for(level=0;level<levels;level++){
            int s=1<<(bits-level),lw=w>>level,lh=h>>level;unsigned char *b=(unsigned char *)qk_more(o,s*s);
            if(!b){q->why="not enough memory";return 0;}
            for(y=0;y<s;y++)for(x=0;x<s;x++)b[y*s+x]=t[off[level]+(y*lh/s)*lw+x*lw/s];
        }
    }
    return 1;
}
/* How far the light samples are from the plane through them: is that worth a light for each? */
static int qk_uneven(const unsigned char *lit,int sn,int tn,int styles,const unsigned char *style,const double *c,const double *least,int s0,int t0){
    int s,u,k,some=0;double sum=0,most=0;
    for(u=0;u<tn;u++)for(s=0;s<sn;s++){
        double b=0,d;
        for(k=0;k<styles;k++)if(style[k]<64)b+=lit[(k*tn+u)*sn+s];
        if(b>255)b=255;
        d=c[0]*((s0+s)*16.0-least[0])+c[1]*((t0+u)*16.0-least[1])+c[2];d=fabs(b-(d<4?4:d>248?248:d));sum+=d;if(d>most)most=d;
    }
    for(k=0;k<styles;k++)if(style[k]&&style[k]<64)some=1;
    return sum/(sn*tn)>(some?2:3)||most>16;
}
/* How much the slope of the light changes from a sample to the next, at most: where a shadow ends. */
static int qk_rough(const unsigned char *lit,int sn,int tn,int styles){
    int s,u,k,most=0,n=sn*tn;
    for(u=0;u<tn;u++)for(s=0;s<sn;s++){
        int a=0,b=0;const unsigned char *p=lit+u*sn+s;
        for(k=0;k<styles;k++,p+=n){
            if(s&&s<sn-1)a+=2*p[0]-p[-1]-p[1];
            if(u&&u<tn-1)b+=2*p[0]-p[-sn]-p[sn];
        }
        if(a<0)a=-a;
        if(b<0)b=-b;
        if(a>most)most=a;
        if(b>most)most=b;
    }
    return most>255?255:most;
}
/* The faces of a level or of a box, as walls. to_first: for each the number of its first wall, or NULL. */
static int qk_walls(qk_level *q,qk_out *o,const unsigned char *bsp,const short *to_card,unsigned short *to_first){
    const int *l=(const int *)(const void *)bsp;int i,j,k,count=l[2+2*7]/(int)sizeof(qk_face),tex_count;
    const qk_plane *planes=(const qk_plane *)(const void *)(bsp+l[1+2*1]);const unsigned char *mip=bsp+l[1+2*2],*lit=bsp+l[1+2*8];
    const float *vert=(const float *)(const void *)(bsp+l[1+2*3]);const qk_tex *tex=(const qk_tex *)(const void *)(bsp+l[1+2*6]);
    const qk_face *faces=(const qk_face *)(const void *)(bsp+l[1+2*7]);const unsigned short *edge=(const unsigned short *)(const void *)(bsp+l[1+2*12]);
    const int *side=(const int *)(const void *)(bsp+l[1+2*13]);
    tex_count=*(const int *)(const void *)mip;
    for(i=0;i<count;i++){
        const qk_face *f=&faces[i];const qk_tex *x=&tex[f->tex];const qk_plane *p=&planes[f->plane];
        const char *name;const unsigned char *t;int at=((const int *)(const void *)mip)[1+x->tex],m,parts,sky,water,turns;
        float w=16,h=16,plane[3],sv[3],tv[3],cross[3],v[64][3];double least[2]={1e9,1e9},most[2]={-1e9,-1e9},c[3]={0,0,0},len;double lo=1e9,hi=-1e9,changes[4]={0,0,0,0};int style=0,share=0,maps=0,sn=0,tn=0,s0=0,t0=0;
        if(to_first)to_first[i]=(unsigned short)q->walls;
        if(x->tex>=tex_count||x->tex>=512||to_card[x->tex]<0||at<0||f->edges<3||f->edges>64)continue;
        t=mip+at;name=(const char *)t;w=(float)((const int *)(void *)(t+16))[0];h=(float)((const int *)(void *)(t+16))[1];
        sky=!strncmp(name,"sky",3);water=name[0]=='*';turns=water?2:1; /* its waves repeat only after two */
        if(!strncmp(name,"trigger",7)||!strncmp(name,"clip",4))continue;
        for(j=0;j<f->edges;j++){
            int e=side[f->edge+j];const float *a=vert+3*(e>=0?edge[2*e]:edge[2*-e+1]);
            memcpy(v[j],a,12);
            for(k=0;k<2;k++){double z=a[0]*(double)x->v[k][0]+a[1]*(double)x->v[k][1]+a[2]*(double)x->v[k][2]+x->v[k][3];if(z<least[k])least[k]=z;if(z>most[k])most[k]=z;}
        }
        if(sky||water)c[2]=135; /* as bright as they were painted */
        else if(!l[2+2*8])c[2]=200; /* never lit */
        else if(f->light>=0){
            int s,u;
            double mm[6]={0,0,0,0,0,0},r[3]={0,0,0};
            s0=(int)floor(least[0]/16);t0=(int)floor(least[1]/16);sn=(int)ceil(most[0]/16)-s0+1;tn=(int)ceil(most[1]/16)-t0+1;
            for(u=0;u<tn;u++)for(s=0;s<sn;s++){
                double b=0,S=(s0+s)*16.0,T=(t0+u)*16.0;
                for(k=0;k<4&&f->style[k]!=255;k++)if(f->style[k]<(q->game?64:32)){int one=lit[f->light+(k*tn+u)*sn+s];b+=one;if(f->style[k])changes[k]+=one;}
                if(b>255)b=255;
                S-=least[0];T-=least[1]; /* small numbers */
                mm[0]+=S*S;mm[1]+=S*T;mm[2]+=T*T;mm[3]+=S;mm[4]+=T;mm[5]+=1;r[0]+=S*b;r[1]+=T*b;r[2]+=b;
            }
            for(k=0;k<4&&f->style[k]!=255;k++)if(q->game&&changes[k]>0&&(!style||changes[k]>share)){style=f->style[k];share=(int)changes[k];}
            if(style){double part=r[2]>0?share/r[2]:0;share=(int)(255*(part>1?1:part)+0.5);} /* the one that changes most */
            qk_fit(c,mm,r);
            for(k=0;k<4&&f->style[k]!=255;k++){}
            if(q->game&&k&&sn<256&&tn<256&&qk_uneven(lit+f->light,sn,tn,k,f->style,c,least,s0,t0))maps=k;
            c[2]-=c[0]*least[0]+c[1]*least[1];
        }
        for(j=0;j<f->edges;j++){double b=c[2];for(k=0;k<2;k++)b+=c[k]*(v[j][0]*(double)x->v[k][0]+v[j][1]*(double)x->v[k][1]+v[j][2]*(double)x->v[k][2]+x->v[k][3]);if(b<lo)lo=b;if(b>hi)hi=b;}
        if(lo<4||hi>248){ /* flatten it until it fits */
            double a=lo<4?4:lo>248?248:lo,b=hi>248?248:hi<4?4:hi,g=hi-lo>1e-6?(b-a)/(hi-lo):0;
            c[2]=(c[2]-lo)*g+a;c[0]*=g;c[1]*=g;
        }
        for(k=4;k<7&&(1<<k)<(w>h?w:h);k++){} /* as in qk_textures */
        len=(double)(1<<k);
        qk_turned(plane,p->n);qk_turned(sv,x->v[0]);qk_turned(tv,x->v[1]);
        cross[0]=sv[1]*tv[2]-sv[2]*tv[1];cross[1]=sv[2]*tv[0]-sv[0]*tv[2];cross[2]=sv[0]*tv[1]-sv[1]*tv[0];
        /* more corners than one wall can have: parts with one edge in common */
        parts=0;
        for(m=1;m<f->edges-1;parts++){
            int to=m+QK_CORNERS-2<f->edges-1?m+QK_CORNERS-2:f->edges-1,cn=to-m+2;unsigned long pos;
            float *g;short *cc;double turn=f->side?-1:1,fs=65536.0/w,ft=65536.0/h;
            while(o->n&3)qk_more(o,1);
            pos=o->n;g=(float *)qk_more(o,72+((6*cn+3)&~3)+(maps?24+(unsigned long)maps*sn*tn:0));if(!g){q->why="not enough memory";return 0;}
            q->where[q->walls++]=pos;
            for(k=0;k<3;k++){
                g[k]=(float)(turn*plane[k]);g[4+k]=(float)(sv[k]*fs*QK_UNIT);g[8+k]=(float)(tv[k]*ft*QK_UNIT);
                g[12+k]=(float)((c[0]*sv[k]+c[1]*tv[k])*QK_UNIT);
            }
            g[3]=(float)(-turn*p->d/QK_UNIT);
            g[7]=(float)((x->v[0][3]*fs)-65536*turns*floor(least[0]/w/turns));g[11]=(float)((x->v[1][3]*ft)-65536*turns*floor(least[1]/h/turns));
            g[15]=(float)(c[0]*x->v[0][3]+c[1]*x->v[1][3]+c[2]);
            g[16]=(float)(fabs(cross[0]*plane[0]+cross[1]*plane[1]+cross[2]*plane[2])*QK_UNIT*QK_UNIT*(len/w)*(len/h));
            ((unsigned char *)(g+17))[0]=(unsigned char)cn;((unsigned char *)(g+17))[1]=(unsigned char)to_card[x->tex];((unsigned char *)(g+17))[2]=(unsigned char)(to_first?style:254);((unsigned char *)(g+17))[3]=(unsigned char)(to_first?share:0); /* a box: explosions do not light it */
            cc=(short *)(void *)(g+18);
            for(j=0;j<cn;j++){float a[3];qk_turned(a,v[j?m+j-1:0]);for(k=0;k<3;k++)cc[3*j+k]=(short)floor(a[k]*(256/QK_UNIT)+0.5);}
            if(maps){ /* g3d_spots */
                float *d=(float *)(void *)((unsigned char *)(g+18)+((6*cn+3)&~3));unsigned char *b=(unsigned char *)(d+4);
                ((unsigned char *)(g+17))[2]=255;((unsigned char *)(g+17))[3]=(unsigned char)!to_first;
                d[0]=(float)(w/65536/16);d[1]=(float)(h/65536/16);
                d[2]=(float)(w*floor(least[0]/w)/16-s0);d[3]=(float)(h*floor(least[1]/h)/16-t0);
                b[0]=(unsigned char)sn;b[1]=(unsigned char)tn;b[2]=(unsigned char)maps;
                for(k=0;k<maps;k++)b[3+k]=(unsigned char)(f->style[k]&63);
                b[7]=(unsigned char)qk_rough(lit+f->light,sn,tn,maps);
                memcpy(b+8,lit+f->light,(unsigned long)maps*sn*tn);
            }
            m=to;
        }
        if(q->walls>=q->walls_room){q->why="the level has too many walls";return 0;}
    }
    while(o->n&3)qk_more(o,1);
    return 1;
}
/* What is around the parts of a skin gets the colors next to it, or it shows at the seams. */
static void qk_around(unsigned char *t,int w,int h){
    unsigned char *mark=(unsigned char *)calloc(w*h,1);int *todo=(int *)malloc(w*h*sizeof(int)),n=0,i,pass,back=t[0];
    if(mark&&todo){
        mark[0]=1;todo[n++]=0;
        while(n){
            int at=todo[--n],x=at%w,y=at/w,next[4];
            next[0]=x>0?at-1:at;next[1]=x<w-1?at+1:at;next[2]=y>0?at-w:at;next[3]=y<h-1?at+w:at;
            for(i=0;i<4;i++)if(!mark[next[i]]&&t[next[i]]==back){mark[next[i]]=1;todo[n++]=next[i];}
        }
        for(pass=0;pass<12;pass++){ /* one ring each; 2: only just */
            for(i=0;i<w*h;i++)if(mark[i]==1){
                int x=i%w,from=x>0&&!mark[i-1]?i-1:x<w-1&&!mark[i+1]?i+1:i>=w&&!mark[i-w]?i-w:i<w*h-w&&!mark[i+w]?i+w:-1;
                if(from>=0){t[i]=t[from];mark[i]=2;}
            }
            for(i=0;i<w*h;i++)if(mark[i]==2)mark[i]=0;
        }
    }
    free(mark);free(todo);
}
/* A picture stretched to a square texture; 1: its number in *number. */
static int qk_skin(qk_level *q,qk_out *o,const unsigned char *t,int w,int h,int number,int table){
    int bits=w*h>20000?8:w*h>5000?7:6,levels=bits-2>6?6:bits-2,level,x,y;
    unsigned int *e=(unsigned int *)(void *)(o->b+table+8*number);
    e[0]=(unsigned)o->n;((unsigned char *)(e+1))[0]=(unsigned char)bits;((unsigned char *)(e+1))[1]=(unsigned char)levels;
    for(level=0;level<levels;level++){
        int s=1<<(bits-level);unsigned char *to=(unsigned char *)qk_more(o,s*s);
        if(!to){q->why="not enough memory";return 0;}
        for(y=0;y<s;y++)for(x=0;x<s;x++)to[y*s+x]=t[(2*y+1)*h/(2*s)*w+(2*x+1)*w/(2*s)];
    }
    return bits;
}
/* A monster, an item or a weapon (progs/ *.mdl), with all its frames. */
static int qk_monster(qk_level *q,qk_out *o,unsigned char *m,unsigned long size,qk_kind *kind,int number,int table,int use){
    const float *scale=(const float *)(const void *)(m+8),*from=scale+3;const int *h=(const int *)(const void *)(m+48);
    int skins=h[0],w=h[1],tall=h[2],verts=h[3],tris=h[4],frames=h[5],i,j,k,n=0,bits;
    static short point[QK_POINTS*2][2];static unsigned short of[QK_POINTS][2];
    unsigned char *p=m+84,*skin=NULL;const int *st,*tri;unsigned long at;
    const unsigned char *frame[256];float *g;unsigned short *s;double flat=0,solid=0;
    kind->flags=h[7];kind->radius=0;kind->groups=0;
    if(verts>QK_POINTS||frames<1)return 0;
    for(i=0;i<skins;i++){
        if(*(const int *)(const void *)p){int many=*(const int *)(const void *)(p+4);p+=8+4*many;if(i<=use)skin=p;p+=many*(long)w*tall;}
        else{p+=4;if(i<=use)skin=p;p+=(long)w*tall;}
    }
    st=(const int *)(const void *)p;p+=12*verts;tri=(const int *)(const void *)p;p+=16*tris;
    for(i=0;i<frames&&n<256;i++){ /* a group of frames is as many frames */
        if(i<32){kind->group[i][0]=(unsigned char)n;kind->group[i][1]=1;}
        if(*(const int *)(const void *)p){
            int many=*(const int *)(const void *)(p+4);p+=16+4*many;
            for(j=0;j<many;j++){if(n<256)frame[n++]=p+24;p+=24+4*verts;}
            if(i<32){kind->group[i][1]=(unsigned char)(n-kind->group[i][0]);kind->groups=i+1;}
        }else{frame[n++]=p+4+24;p+=4+24+4*verts;}
    }
    if(p>m+size||!skin)return 0;
    frames=n;kind->frames=frames;
    /* a point on the seam is one more for the triangles on the back */
    memset(of,0xff,sizeof of);n=0;
    for(i=0;i<tris;i++)for(j=0;j<3;j++){
        int v=tri[4*i+1+j],back=!tri[4*i]&&st[3*v];
        if(v<0||v>=verts)return 0;
        if(of[v][back]==0xffff){if(n==QK_POINTS)return 0;of[v][back]=(unsigned short)n;point[n][0]=(short)v;point[n++][1]=(short)back;}
    }
    qk_around(skin,w,tall);
    bits=qk_skin(q,o,skin,w,tall,number,table);if(!bits)return 0;
    while(o->n&3)qk_more(o,1);
    at=o->n;if(!qk_more(o,36+4*n+8*tris+4ul*n*frames)){q->why="not enough memory";return 0;}
    g=(float *)(void *)(o->b+at);s=(unsigned short *)(void *)g;
    s[0]=(unsigned short)n;s[1]=(unsigned short)tris;s[2]=(unsigned short)frames;((unsigned char *)g)[6]=(unsigned char)number;
    g[2]=(float)(-scale[1]/QK_UNIT);g[3]=(float)(scale[2]/QK_UNIT);g[4]=(float)(scale[0]/QK_UNIT);
    g[5]=(float)(-from[1]/QK_UNIT);g[6]=(float)(from[2]/QK_UNIT);g[7]=(float)(from[0]/QK_UNIT);
    s=(unsigned short *)(void *)(g+9);
    for(i=0;i<n;i++){
        int v=point[i][0];double a=(st[3*v+1]+(point[i][1]?w/2:0)+0.5)*65536/w,b=(st[3*v+2]+0.5)*65536/tall;
        *s++=(unsigned short)(a>65535?65535:a);*s++=(unsigned short)(b>65535?65535:b);
    }
    for(i=0;i<tris;i++){for(j=0;j<3;j++){int v=tri[4*i+1+j];*s++=of[v][!tri[4*i]&&st[3*v]];}*s++=0;}
    {
        unsigned char *to=(unsigned char *)s;
        for(k=0;k<frames;k++){
            const unsigned char *f=frame[k];
            if(!k)for(i=0;i<tris;i++){
                const int *t=tri+4*i+1,*A,*B,*C;float a[3],b[3],c[3];
                for(j=0;j<3;j++){a[j]=(f[4*t[1]+j]-f[4*t[0]+j])*scale[j];b[j]=(f[4*t[2]+j]-f[4*t[0]+j])*scale[j];}
                c[0]=a[2]*b[1]-a[1]*b[2];c[1]=a[0]*b[2]-a[2]*b[0];c[2]=a[1]*b[0]-a[0]*b[1]; /* outwards */
                A=st+3*t[0];B=st+3*t[1];C=st+3*t[2];
                solid+=sqrt(c[0]*c[0]+c[1]*c[1]+c[2]*c[2]);flat+=fabs((double)(B[1]-A[1])*(C[2]-A[2])-(double)(C[1]-A[1])*(B[2]-A[2]));
            }
            for(i=0;i<n;i++){
                int v=point[i][0];
                *to++=f[4*v+1];*to++=f[4*v+2];*to++=f[4*v];*to++=f[4*v+3];
                if(!k||frames<8||k==frames/2)for(j=0;j<3;j++){double d=fabs(f[4*v+j]*scale[j]+from[j]);if(d>kind->radius)kind->radius=(float)d;}
            }
        }
        kind->radius*=1.5f;
    }
    g=(float *)(void *)(o->b+at);
    g[8]=(float)(solid>0?flat/solid*QK_UNIT*QK_UNIT*(double)(1<<bits)*(1<<bits)/((double)w*tall):1);
    if(q->models_done>=255){q->why="too many models";return 0;}
    if(!use){kind->models=1+q->models_done;kind->skins=0;}
    kind->skins++;q->model_at[q->models_done++]=at;
    return 1;
}
/* An explosion or a bubble (.spr): each frame is a picture. */
static int qk_sprite(qk_level *q,qk_out *o,const unsigned char *m,unsigned long size,qk_kind *kind){
    const int *h=(const int *)(const void *)m;const unsigned char *p=m+36;int i,j,n=h[6];
    kind->picture=1+q->pictures;kind->frames=0;kind->radius=(float)(h[4]>h[5]?h[4]:h[5]);
    for(i=0;i<n;i++){
        int many=1;
        if(p+24>m+size)return 0;
        if(*(const int *)(const void *)p){many=*(const int *)(const void *)(p+4);p+=8+4*many;}else p+=4;
        for(j=0;j<many;j++){
            const int *f=(const int *)(const void *)p;int w=f[2],tall=f[3];unsigned short *to;
            if(p+16>m+size||w<1||tall<1||w>1024||tall>1024||p+16+w*tall>m+size)return 0;
            if(!j){ /* of a group only the first */
                while(o->n&3)qk_more(o,1);
                q->picture_at=(unsigned long *)realloc(q->picture_at,(q->pictures+1)*sizeof *q->picture_at);if(!q->picture_at)return 0;
                q->picture_at[q->pictures++]=o->n;kind->frames++;
                to=(unsigned short *)qk_more(o,8+(unsigned long)w*tall);if(!to)return 0;
                to[0]=(unsigned short)w;to[1]=(unsigned short)tall;to[2]=(unsigned short)(short)f[0];to[3]=(unsigned short)(short)f[1];
                memcpy(to+4,p+16,(unsigned long)w*tall);
            }
            p+=16+w*tall;
        }
    }
    return 1;
}
/* Which textures take turns: +0 to +9, and +a to +j for a button that is pressed. */
static void qk_turns(qk_level *q){
    int i,j,k;
    memset(q->frames,0,sizeof q->frames);
    for(i=0;i<q->textures;i++){
        const char *a=(const char *)q->skin_of[i];
        if(!a||a[0]!='+')continue;
        for(k=0;k<10;k++)for(j=0;j<q->textures;j++){
            const char *b=(const char *)q->skin_of[j];int c;
            if(!b||b[0]!='+'||strncmp(a+2,b+2,14))continue;
            c=b[1]>='A'&&b[1]<='J'?b[1]+32:b[1];
            if(c=='0'+k){q->moving[i][0][k]=(unsigned char)j;q->frames[i][0]=(unsigned char)(k+1);}
            if(c=='a'+k){q->moving[i][1][k]=(unsigned char)j;q->frames[i][1]=(unsigned char)(k+1);}
        }
        for(k=0;k<2;k++)if(!q->frames[i][k]){memcpy(q->moving[i][k],q->moving[i][!k],10);q->frames[i][k]=q->frames[i][!k];}
    }
}
/* The texture that is there in place of each at this time. */
static void qk_textures_now(const qk_level *q,double t,unsigned char now[2][256]){
    int i,k;
    for(k=0;k<2;k++)for(i=0;i<256;i++)now[k][i]=(unsigned char)(i<q->textures&&q->frames[i][k]?q->moving[i][k][(long)(t*5)%q->frames[i][k]]:i);
}
/* The level's tree for the card (g3d_map): its nodes in the order in which one comes to them. 0: no memory. */
static int qk_map(qk_level *q,qk_out *o,unsigned long *where){
    int *old=(int *)malloc((q->node_count+1)*sizeof(int)),*todo=(int *)malloc((2*q->node_count+2)*sizeof(int)),*parent=(int *)calloc(q->node_count+1,sizeof(int)),*leaf_of=(int *)calloc(q->leaf_count+1,sizeof(int));
    int n=0,waiting=0,i,j,k,s,leaves=q->models[0].leaves+1,orders=0,marks=0;unsigned long at,node_at,leaf_at,order_at,mark_at,seen_at;unsigned *h;
    const int *l=(const int *)(void *)q->bsp;unsigned short *to;
    if(!old||!todo||!parent||!leaf_of){free(old);free(todo);free(parent);free(leaf_of);return 0;}
    if(leaves>q->leaf_count)leaves=q->leaf_count;
    while(o->n&3)qk_more(o,1);
    at=o->n;if(!qk_more(o,40))return 0;
    node_at=o->n;if(!qk_more(o,44ul*q->node_count))return 0;
#define QK_NODE(i) ((float *)(void *)(o->b+node_at+44ul*(i)))
    todo[waiting++]=q->models[0].head[0];todo[waiting++]=-1;
    while(waiting){ /* where it hangs: node * 2 + side */
        int from=todo[--waiting],a=todo[--waiting];const qk_node *d;float *f;short *b;
        if(from>=0)((short *)(void *)(QK_NODE(from>>1)+7))[from&1]=(short)(a<0?(-1-a<leaves?a:-1):n);
        if(a<0){if(-1-a<leaves)leaf_of[-1-a]=from>>1;continue;}
        if(n>=q->node_count)break;
        d=&q->nodes[a];f=QK_NODE(n);b=(short *)(void *)(f+4);
        qk_turned(f,q->planes[d->plane].n);f[3]=q->planes[d->plane].d;
        b[0]=(short)-d->box[4];b[1]=d->box[2];b[2]=d->box[0];b[3]=(short)-d->box[1];b[4]=d->box[5];b[5]=d->box[3];
        ((unsigned short *)b)[8]=(unsigned short)(from<0?0:from>>1);
        old[n]=a;
        for(j=1;j>=0;j--){todo[waiting++]=d->child[j];todo[waiting++]=2*n+j;}
        n++;
    }
    order_at=o->n;
    for(i=0;i<n;i++){
        const qk_node *d=&q->nodes[old[i]];*(unsigned *)(void *)(QK_NODE(i)+10)=(unsigned)orders;
        for(s=0;s<2;s++)for(j=d->first;j<d->first+d->count;j++)if((q->faces[j].side!=0)==s)for(k=q->first[j];k<q->first[j+1];k++){
            to=(unsigned short *)qk_more(o,2);if(!to)return 0;
            *to=(unsigned short)k;orders++;((unsigned short *)(void *)(QK_NODE(i)+4))[9+s]++;
        }
    }
    while(o->n&3)qk_more(o,1);
    leaf_at=o->n;if(!qk_more(o,12ul*leaves))return 0;
    mark_at=o->n;
    for(i=0;i<leaves;i++){
        const qk_leaf *d=&q->leaves[i];unsigned *f=(unsigned *)(void *)(o->b+leaf_at+12ul*i);int start=marks;
        f[0]=(unsigned)marks;f[1]=d->vis<0?0xffffffffu:(unsigned)d->vis;((unsigned short *)(f+2))[1]=(unsigned short)leaf_of[i];
        for(j=d->first;i&&j<d->first+d->count;j++)for(k=q->first[q->marks[j]];k<q->first[q->marks[j]+1];k++){to=(unsigned short *)qk_more(o,2);if(!to)return 0;*to=(unsigned short)k;marks++;}
        ((unsigned short *)(void *)(o->b+leaf_at+12ul*i+8))[0]=(unsigned short)(marks-start);
    }
    while(o->n&3)qk_more(o,1);
    seen_at=o->n;{void *v=qk_more(o,(unsigned long)l[2+2*4]);if(!v)return 0;memcpy(v,q->vis,(unsigned long)l[2+2*4]);}
    h=(unsigned *)(void *)(o->b+at);
    h[0]=(unsigned)n;h[1]=(unsigned)leaves;h[2]=(unsigned)orders;h[3]=(unsigned)marks;h[4]=(unsigned)l[2+2*4];
    h[5]=(unsigned)node_at;h[6]=(unsigned)leaf_at;h[7]=(unsigned)order_at;h[8]=(unsigned)mark_at;h[9]=(unsigned)seen_at;
    free(old);free(todo);free(parent);free(leaf_of);
    *where=at;
    return 1;
}
/* Walls that move together, with the box around them. Its number + 1; 0: none. */
static int qk_group(const qk_level *q,qk_out *o,int wall,int walls,unsigned *many){
    int i,j,k,least[3]={32767,32767,32767},most[3]={-32768,-32768,-32768};short *b;
    if(walls<1||!qk_more(o,16))return 0;
    for(i=wall;i<wall+walls;i++){
        const unsigned char *w=o->b+q->where[i];const short *p=(const short *)(const void *)(w+72);
        for(j=0;j<w[68];j++)for(k=0;k<3;k++){int a=p[3*j+k];if(a<least[k])least[k]=a;if(a>most[k])most[k]=a;}
    }
    b=(short *)(void *)(o->b+o->n-16);
    b[0]=(short)wall;b[1]=(short)walls;
    for(k=0;k<3;k++){b[2+k]=(short)floor(least[k]/8.0);b[5+k]=(short)ceil(most[k]/8.0);}
    return (int)++*many;
}
static int qk_scene(qk_level *q,FILE *pak){
    unsigned long n,pal_n,map_n,map_at=0;
    unsigned char *pal=qk_get(q,pak,"gfx/palette.lmp",&pal_n),*map=qk_get(q,pak,"gfx/colormap.lmp",&map_n);
    const int *l;
    int i,j,k;static short to_card[512];qk_out o={0,0,0};
    unsigned int *head,*list;static unsigned char *part[256];static unsigned long part_size[256];
    q->bsp=qk_get(q,pak,q->map,&n);
    if(!pal||!map||!q->bsp){q->why="the level is not in PAK0.PAK";return 0;}
    l=(const int *)(void *)q->bsp;
    if(l[0]!=29){q->why="the level has another format";return 0;}
#define QK_LUMP(i) (q->bsp+l[1+2*(i)])
#define QK_COUNT(i,type) (l[2+2*(i)]/(int)sizeof(type))
    q->planes=(const qk_plane *)(void *)QK_LUMP(1);q->vis=QK_LUMP(4);
    q->nodes=(const qk_node *)(void *)QK_LUMP(5);q->faces=(const qk_face *)(void *)QK_LUMP(7);
    q->leaves=(const qk_leaf *)(void *)QK_LUMP(10);q->marks=(const unsigned short *)(void *)QK_LUMP(11);
    q->models=(const qk_model *)(void *)QK_LUMP(14);
    q->node_count=QK_COUNT(5,qk_node);q->face_count=QK_COUNT(7,qk_face);q->leaf_count=QK_COUNT(10,qk_leaf);q->model_count=QK_COUNT(14,qk_model);
    if(q->model_count>QK_MOVED)q->model_count=QK_MOVED;
    q->first=(unsigned short *)calloc(q->face_count+1,2);q->face_seen=(unsigned *)calloc(q->face_count,sizeof(unsigned));
    q->node_seen=(unsigned *)calloc(q->node_count,sizeof(unsigned));q->seen=(unsigned *)calloc(q->leaf_count,sizeof(unsigned));
    q->parent=(short *)calloc(q->node_count,2);q->leaf_parent=(short *)calloc(q->leaf_count,2);
    q->walls=0;q->walls_room=q->face_count*2+1000;if(q->walls_room>65000)q->walls_room=65000;q->where=(unsigned long *)malloc(q->walls_room*sizeof *q->where);
    if(!q->first||!q->face_seen||!q->node_seen||!q->seen||!q->parent||!q->leaf_parent||!q->where){q->why="not enough memory";return 0;}
    for(i=0;i<q->node_count;i++)for(j=0;j<2;j++){k=q->nodes[i].child[j];if(k>=0)q->parent[k]=(short)i;else q->leaf_parent[-1-k]=(short)i;}
    q->parent[q->models[0].head[0]]=-1;
    /* the header, light table, palette */
    qk_more(&o,48);
#define QK_HEAD ((unsigned int *)(void *)o.b)
    k=(int)o.n;{unsigned char *t=(unsigned char *)qk_more(&o,8192);for(i=0;i<32;i++)memcpy(t+256*i,map+256*(63-2*i),256);}QK_HEAD[9]=(unsigned)k;
    k=(int)o.n;{unsigned short *t=(unsigned short *)qk_more(&o,512);for(i=0;i<768;i++)pal[i]=(unsigned char)(255*pow(pal[i]/255.0,QK_GAMMA)+0.5);for(i=0;i<256;i++)t[i]=(unsigned short)((pal[3*i]>>3)<<11|(pal[3*i+1]>>2)<<5|pal[3*i+2]>>3);}QK_HEAD[10]=(unsigned)k;
    /* what else the demo shows */
    for(i=2;i<256;i++){
        qk_kind *c=&q->kind[i];const char *end=strrchr(c->name,'.');int box;
        part[i]=NULL;
        if(!c->used||c->brush||!end||(strcmp(end,".mdl")&&strcmp(end,".bsp")&&(!q->game||strcmp(end,".spr"))))continue;
        part[i]=qk_get(q,pak,c->name,&part_size[i]);
        if(!part[i])continue;
        box=end[1]=='b';l=(const int *)(void *)part[i];
        if(end[1]=='s'){if(part_size[i]<36||l[0]!=0x50534449||l[1]!=1){free(part[i]);part[i]=NULL;}continue;}
        if(box?l[0]!=29:l[0]!=0x4f504449||l[1]!=6){free(part[i]);part[i]=NULL;continue;}
        c->skins=!box&&l[12]>1&&l[17]<=8?l[12]:1; /* skins, if that is not all of a monster again */
        if(c->skins>QK_SKINS)c->skins=QK_SKINS;
    }
    k=(int)o.n;qk_more(&o,8*QK_TEXTURES);QK_HEAD[8]=(unsigned)k;
    q->textures=0;
    if(!qk_textures(q,&o,q->bsp,k,to_card,1)||!qk_walls(q,&o,q->bsp,to_card,q->first))return 0;
    q->first[q->face_count]=(unsigned short)q->walls;
    q->models_done=0;
    for(i=2;i<256;i++)if(part[i]){
        qk_kind *c=&q->kind[i];l=(const int *)(void *)part[i];
        if(l[0]==0x50534449){if(!qk_sprite(q,&o,part[i],part_size[i],c)){c->picture=0;q->things_lost++;}}
        else if(l[0]==29){
            const qk_model *b=(const qk_model *)(void *)(part[i]+l[1+2*14]);
            c->wall=q->walls;
            if(!qk_textures(q,&o,part[i],k,to_card,0)){if(q->why)return 0;q->things_lost++;continue;}
            if(!qk_walls(q,&o,part[i],to_card,NULL))return 0;
            c->walls=q->walls-c->wall;
            for(j=0;j<3;j++){c->middle[j]=(b->box[j]+b->box[3+j])/2;c->radius+=(b->box[3+j]-b->box[j])/2;}
        }else{
            int s,skins=c->skins;
            for(s=0;s<skins;s++){
                if(q->textures==QK_TEXTURES||!qk_monster(q,&o,part[i],part_size[i],c,q->textures,k,s)){if(q->why)return 0;q->things_lost++;break;}
                q->skin_of[q->textures++]=NULL;
            }
        }
    }
    qk_turns(q);
    for(i=2;i<256;i++)free(part[i]);
    if(q->game&&!qk_map(q,&o,&map_at)){q->why="not enough memory";return 0;}
    while(o.n&3)qk_more(&o,1);
    k=(int)o.n;list=(unsigned int *)qk_more(&o,4*(q->walls+1+q->models_done+1+q->pictures+1+(map_at?3:0)));list[0]=(unsigned)q->walls;for(i=0;i<q->walls;i++)list[i+1]=(unsigned)q->where[i];
    list+=q->walls+1;list[0]=(unsigned)q->models_done;for(i=0;i<q->models_done;i++)list[i+1]=(unsigned)q->model_at[i];
    list+=q->models_done+1;list[0]=(unsigned)q->pictures;for(i=0;i<q->pictures;i++)list[i+1]=(unsigned)q->picture_at[i];
    if(map_at){ /* and what moves together: g3d_group */
        unsigned at=(unsigned)(list+q->pictures+1-(unsigned int *)(void *)o.b),many=0;
        list+=q->pictures+1;list[0]=1;list[1]=(unsigned)map_at;list[2]=0;
        for(i=1;i<q->model_count;i++){
            const qk_model *m=&q->models[i];
            q->box[i]=qk_group(q,&o,q->first[m->first],q->first[m->first+m->count]-q->first[m->first],&many);
        }
        for(i=2;i<256;i++)q->kind[i].box=q->kind[i].walls?qk_group(q,&o,q->kind[i].wall,q->kind[i].walls,&many):0;
        ((unsigned int *)(void *)o.b)[at+2]=many;
    }
    q->finds=map_at!=0;
    head=QK_HEAD;head[11]=(unsigned)k;
    head[0]=0x44334750u;((unsigned short *)(void *)head)[6]=(unsigned short)q->textures;
    head[4]=head[5]=head[6]=head[7]=48;
    q->scene=o.b;q->size=o.n;q->leaf=-1;
    free(q->where);free(pal);free(map);
    return 1;
}
/* ---- what can be seen: numbers for the card's list */
static int qk_leaf_at(const qk_level *q,const float *at){
    int n=q->models[0].head[0];
    while(n>=0){const qk_node *o=&q->nodes[n];const qk_plane *p=&q->planes[o->plane];n=o->child[at[0]*p->n[0]+at[1]*p->n[1]+at[2]*p->n[2]-p->d<=0];}
    return -1-n;
}
typedef struct { const float *at;float limit[4][3];unsigned short *list;int n,lost; } qk_look;
static int qk_outside(const qk_look *k,const short *b,const float *move){
    int i,j;
    for(i=0;i<4;i++){float d=0;for(j=0;j<3;j++)d+=k->limit[i][j]*((k->limit[i][j]>0?b[3+j]:b[j])+move[j]-k->at[j]);if(d<0)return 1;}
    return 0;
}
static void qk_add(const qk_level *q,qk_look *k,int face,const float *move){
    const unsigned int *where=(const unsigned int *)(const void *)(q->scene+((const unsigned int *)(const void *)q->scene)[11])+1;
    int i,j,c;
    for(i=q->first[face];i<q->first[face+1];i++){
        const float *w=(const float *)(const void *)(q->scene+where[i]);const short *p=(const short *)(const void *)(w+18);
        int n=((const unsigned char *)(w+17))[0];
        for(j=0;j<4;j++){ /* outside one side of the view: saves the way over the bus */
            const float *l=k->limit[j];float d=l[0]*(move[0]-k->at[0])+l[1]*(move[1]-k->at[1])+l[2]*(move[2]-k->at[2]),u=(float)(QK_UNIT/256);
            for(c=0;c<n&&d+u*(l[0]*p[3*c+2]-l[1]*p[3*c]+l[2]*p[3*c+1])<=0;c++){}
            if(c==n)break;
        }
        if(j<4)continue;
        if(k->n<QK_LIST)k->list[k->n++]=(unsigned short)i;else k->lost++;}
}
static void qk_walk(const qk_level *q,qk_look *k,int n){
    static const float still[3]={0,0,0};
    while(n>=0){
        const qk_node *o=&q->nodes[n];const qk_plane *p=&q->planes[o->plane];float d;int back,i;
        if(q->node_seen[n]!=q->stamp||qk_outside(k,o->box,still))return;
        d=p->type<3?k->at[p->type]-p->d:k->at[0]*p->n[0]+k->at[1]*p->n[1]+k->at[2]*p->n[2]-p->d;
        back=d<=0;
        qk_walk(q,k,o->child[back]);
        for(i=o->first;i<o->first+o->count;i++)if(q->face_seen[i]==q->stamp&&q->faces[i].side==back)qk_add(q,k,i,still);
        n=o->child[!back];
    }
}
/* The light on a thing: of the floor below it. */
static int qk_light(const qk_level *q,int n,const float *a,float low){
    const int *l=(const int *)(const void *)q->bsp;
    const qk_tex *tex=(const qk_tex *)(const void *)(q->bsp+l[1+2*6]);const unsigned char *lit=q->bsp+l[1+2*8];const float *vert=(const float *)(const void *)(q->bsp+l[1+2*3]);
    const unsigned short *edge=(const unsigned short *)(const void *)(q->bsp+l[1+2*12]);const int *side=(const int *)(const void *)(q->bsp+l[1+2*13]);
    while(n>=0){
        const qk_node *o=&q->nodes[n];const qk_plane *p=&q->planes[o->plane];
        float d=a[0]*p->n[0]+a[1]*p->n[1]-p->d,top=d+a[2]*p->n[2],end=d+low*p->n[2],mid[3];int i,j,k,c;
        if((top<0)==(end<0)){n=o->child[top<0];continue;}
        mid[0]=a[0];mid[1]=a[1];mid[2]=a[2]+(low-a[2])*top/(top-end);
        c=qk_light(q,o->child[top<0],a,mid[2]);
        if(c>=0)return c;
        for(i=o->first;i<o->first+o->count;i++){
            const qk_face *f=&q->faces[i];const qk_tex *x=&tex[f->tex];double at[2],least[2]={1e9,1e9},most[2]={-1e9,-1e9};int s,u,sn,b=0;
            if(x->flags&1)continue; /* sky, water */
            for(k=0;k<2;k++)at[k]=mid[0]*x->v[k][0]+mid[1]*x->v[k][1]+mid[2]*x->v[k][2]+x->v[k][3];
            for(j=0;j<f->edges;j++){
                int e=side[f->edge+j];const float *v=vert+3*(e>=0?edge[2*e]:edge[2*-e+1]);
                for(k=0;k<2;k++){double z=v[0]*x->v[k][0]+v[1]*x->v[k][1]+v[2]*x->v[k][2]+x->v[k][3];if(z<least[k])least[k]=z;if(z>most[k])most[k]=z;}
            }
            if(at[0]<least[0]||at[1]<least[1]||at[0]>most[0]||at[1]>most[1])continue;
            if(f->light<0)return 0;
            sn=(int)ceil(most[0]/16)-(int)floor(least[0]/16)+1;s=(int)(at[0]/16-floor(least[0]/16));u=(int)(at[1]/16-floor(least[1]/16));
            j=((int)ceil(most[1]/16)-(int)floor(least[1]/16)+1)*sn;
            for(k=0;k<4&&f->style[k]!=255;k++){if(q->style&&f->style[k]<64)b+=lit[f->light+k*j+u*sn+s]*q->style[f->style[k]]/QK_NORMAL;else if(f->style[k]<32)b+=lit[f->light+k*j+u*sn+s];}
            return b;
        }
        return qk_light(q,o->child[top>=0],mid,low);
    }
    return -1;
}
/* The same with the lights that are near. */
static int qk_all_light(const qk_level *q,const float *at,int least){
    int light=qk_light(q,q->models[0].head[0],at,at[2]-2048),i;float more=0;
    if(light<least)light=least;
    if(light>128)light=128;
    for(i=0;i<q->light_count;i++){
        const float *l=q->lights[i];float a=l[0]-at[0],b=l[1]-at[1],c=l[2]-at[2],r=l[3]-(float)sqrt(a*a+b*b+c*c);
        if(r>0)more+=r;
    }
    light+=(int)more;
    return light>220?220:light;
}
static void qk_put(qk_level *q,qk_look *k,const qk_view *v,const qk_kind *c,int frame,int skin,const float *at,const float *turn){
    unsigned short *l=k->list+k->n;int i,light;
    if(c->picture){
        if(k->n+5>QK_LIST){k->lost++;return;}
        *l++=0xfffc;*l++=(unsigned short)(c->picture-1+(frame<c->frames?frame:0));
        *l++=(unsigned short)(short)floor(-at[1]*8+0.5);*l++=(unsigned short)(short)floor(at[2]*8+0.5);*l++=(unsigned short)(short)floor(at[0]*8+0.5);
        k->n+=5;return;
    }
    if(c->walls&&q->finds){
        if(k->n+6>QK_LIST){k->lost++;return;}
        *l++=0xfffb;*l++=(unsigned short)(short)floor(-at[1]*8+0.5);*l++=(unsigned short)(short)floor(at[2]*8+0.5);*l++=(unsigned short)(short)floor(at[0]*8+0.5);
        *l++=(unsigned short)c->wall;*l++=(unsigned short)c->walls;
        k->n+=6;return;
    }
    if(c->walls){ /* a box */
        if(k->n+4+c->walls>QK_LIST){k->lost++;return;}
        *l++=0xffff;*l++=(unsigned short)(short)floor(-at[1]*8+0.5);*l++=(unsigned short)(short)floor(at[2]*8+0.5);*l++=(unsigned short)(short)floor(at[0]*8+0.5);
        for(i=0;i<c->walls;i++)*l++=(unsigned short)(c->wall+i);
        k->n+=4+c->walls;return;
    }
    if(k->n+10>QK_LIST){k->lost++;return;}
    if(c->frames<=0)return;
    if(frame<c->groups)frame=c->group[frame][0]+(int)(v->t*10)%c->group[frame][1]; /* flames: they go on by themselves */
    light=qk_all_light(q,at,0);
    *l++=0xfffe;*l++=(unsigned short)(c->models-1+(skin<c->skins?skin:0));*l++=(unsigned short)(frame%c->frames);*l++=(unsigned short)light;
    *l++=(unsigned short)(short)floor(-at[1]*8+0.5);*l++=(unsigned short)(short)floor(at[2]*8+0.5);*l++=(unsigned short)(short)floor(at[0]*8+0.5);
    *l++=(unsigned short)(long)floor(-(c->flags&8?100*v->t:turn[1])*65536/360+0.5);*l++=(unsigned short)(long)floor(turn[0]*65536/360+0.5);*l++=(unsigned short)(long)floor(-turn[2]*65536/360+0.5);
    k->n+=10;
}
/* Monsters and items, the near ones, and the weapon. */
typedef struct { const qk_kind *kind;int frame,skin;float at[3],turn[3],away; } qk_near;
static void qk_one(qk_level *q,qk_look *k,const qk_view *v,qk_near *n,int *count,qk_near *x,int fixed){
    const qk_kind *c=x->kind;float middle[3];int j,m;
    x->away=0;
    for(j=0;j<3;j++){middle[j]=x->at[j]+c->middle[j];x->away+=(middle[j]-v->at[j])*(middle[j]-v->at[j]);}
    for(j=0;j<4;j++){
        const float *l=k->limit[j];
        if(l[0]*(middle[0]-v->at[0])+l[1]*(middle[1]-v->at[1])+l[2]*(middle[2]-v->at[2])<-c->radius*sqrt(l[0]*l[0]+l[1]*l[1]+l[2]*l[2]))return;
    }
    if(fixed&&q->seen[qk_leaf_at(q,x->at)]!=q->stamp)return;
    for(m=*count;m>0&&n[m-1].away>x->away;m--)n[m]=n[m-1];
    n[m]=*x;
    if(*count<QK_THINGS)++*count;else k->lost++;
}
static void qk_things(qk_level *q,qk_look *k,const qk_view *v){
    static qk_near n[QK_THINGS+1];int count=0,i,j;const qk_view *a=(const qk_view *)v->before,*b=(const qk_view *)v->after;
    int moving=a&&!q->here?a->things:0;
    if(v->weapon&&q->kind[v->weapon].models&&k->n+10<=QK_LIST){ /* always there */
        unsigned short *l=k->list+k->n;int light=qk_all_light(q,v->at,24);
        *l++=0xfffe;*l++=(unsigned short)(q->kind[v->weapon].models-1);*l++=(unsigned short)(v->weapon_frame%q->kind[v->weapon].frames);
        *l++=(unsigned short)(256+light);
        for(j=0;j<3;j++)*l++=(unsigned short)(short)floor((q->here?q->weapon_at[j]:j==1?2.0f:0)*64+0.5); /* 2 of Quake's units up, as Quake */
        for(j=0;j<3;j++)*l++=(unsigned short)(q->here?(long)floor(q->weapon_turn[j]*65536/360+0.5):0);
        k->n+=10;
    }
    for(i=0;q->here&&i<q->here_count;i++){
        const qk_here *h=&q->here[i];qk_near x;
        x.kind=&q->kind[h->kind];x.frame=h->frame;x.skin=h->skin;
        if(!x.kind->models&&!x.kind->walls&&!x.kind->picture)continue;
        for(j=0;j<3;j++){x.at[j]=h->at[j];x.turn[j]=h->turn[j];}
        qk_one(q,k,v,n,&count,&x,h->fixed);
    }
    for(i=0;!q->here&&i<moving+q->still_count;i++){
        const qk_thing *t=i<moving?&q->thing[a->thing+i]:&q->still[i-moving],*to=t;qk_near x;
        x.kind=&q->kind[t->model];x.frame=t->frame;x.skin=0;
        if(!x.kind->models&&!x.kind->walls)continue;
        if(i<moving)for(j=b->thing;j<b->thing+b->things;j++)if(q->thing[j].number==t->number){to=&q->thing[j];break;}
        for(j=0;j<3;j++){x.at[j]=qk_mix(t->at[j]/8.0f,to->at[j]/8.0f,v->mix,0);x.turn[j]=qk_mix(t->turn[j]*(360/256.0f),to->turn[j]*(360/256.0f),v->mix,360);}
        qk_one(q,k,v,n,&count,&x,i>=moving);
    }
    for(i=0;i<count;i++)qk_put(q,k,v,n[i].kind,n[i].frame,n[i].skin,n[i].at,n[i].turn);
}
/* ---- for a card that chooses by itself: where all of them are, in view or not. Each keeps its place in the table, so that
 * little is new from picture to picture. */
typedef struct { short place[QK_WHO],who[QK_HERES];unsigned char used[QK_HERES];int count,lost; } qk_table; /* place: + 1 */
static qk_place *qk_row(qk_table *t,qk_place *to,int who,const float *at){
    int i=who>=0&&who<QK_WHO?t->place[who]-1:-1;qk_place *p;
    if(who<0||who>=QK_WHO)return NULL;
    if(i<0){
        for(i=0;i<QK_HERES&&t->who[i];i++){}
        if(i==QK_HERES){t->lost++;return NULL;}
        t->who[i]=(short)(who+1);t->place[who]=(short)(i+1);
    }
    if(i>=t->count)t->count=i+1;
    t->used[i]=1;p=&to[i];
    memset(p,0,sizeof *p);
    p->at[0]=(short)floor(-at[1]*8+0.5);p->at[1]=(short)floor(at[2]*8+0.5);p->at[2]=(short)floor(at[0]*8+0.5);
    return p;
}
static void qk_row_of(qk_level *q,qk_table *t,qk_place *to,double time,const qk_here *h){
    const qk_kind *c=&q->kind[h->kind];int frame=h->frame;qk_place *p;
    if((!c->models||c->frames<=0)&&!c->box&&!c->picture)return;
    p=qk_row(t,to,h->id,h->at);if(!p)return;
    if(c->picture){p->what=3;p->which=(unsigned short)(c->picture-1+(frame<c->frames?frame:0));return;}
    if(c->box){p->what=2;p->which=(unsigned short)(c->box-1);return;}
    if(frame<c->groups)frame=c->group[frame][0]+(int)(time*10)%c->group[frame][1]; /* flames: they go on by themselves */
    p->what=(unsigned char)(1|(h->fixed?8:0)|(c->flags&8?32:0));
    p->which=(unsigned short)(c->models-1+(h->skin<c->skins?h->skin:0));p->frame=(unsigned char)(frame%c->frames);
    if(!(c->flags&8))p->turn[0]=(unsigned short)(long)floor(-h->turn[1]*65536/360+0.5);
    p->turn[1]=(unsigned short)(long)floor(h->turn[0]*65536/360+0.5);p->turn[2]=(unsigned short)(long)floor(-h->turn[2]*65536/360+0.5);
}
static void qk_tell(qk_level *q,const qk_view *v,qk_table *t,qk_place *to){
    enum { DOORS=QK_WHO-QK_MOVED-1, WEAPON=QK_WHO-1 }; /* those of qk_here come before */
    const qk_view *a=(const qk_view *)v->before,*b=(const qk_view *)v->after;int i,j,moving=a&&!q->here?a->things:0;
    memset(t->used,0,sizeof t->used);t->lost=0;t->count=0;
    for(i=1;i<q->model_count;i++)if(!q->hidden[i]&&q->box[i]){
        const short *m=q->moves[v->moves][i];float at[3];qk_place *p;
        for(j=0;j<3;j++)at[j]=m[j]/8.0f;
        p=qk_row(t,to,DOORS+i,at);
        if(p){p->what=(unsigned char)(2|(q->other[i]?16:0));p->which=(unsigned short)(q->box[i]-1);}
    }
    if(v->weapon&&q->kind[v->weapon].models){
        const qk_kind *c=&q->kind[v->weapon];float at[3];qk_place *p;
        for(j=0;j<3;j++)at[j]=q->here?q->weapon_at[j]:j==1?2.0f:0; /* 2 of Quake's units up, as Quake */
        p=qk_row(t,to,WEAPON,at);
        if(p){for(j=0;j<3;j++){p->at[j]=(short)floor(at[j]*64+0.5);p->turn[j]=(unsigned short)(q->here?(long)floor(q->weapon_turn[j]*65536/360+0.5):0);}p->what=1|4;p->which=(unsigned short)(c->models-1);p->frame=(unsigned char)(v->weapon_frame%c->frames);}
    }
    for(i=0;q->here&&i<q->here_count;i++)qk_row_of(q,t,to,v->t,&q->here[i]);
    for(i=0;!q->here&&i<moving+q->still_count;i++){
        const qk_thing *s=i<moving?&q->thing[a->thing+i]:&q->still[i-moving],*next=s;qk_here h;
        if(i<moving)for(j=b->thing;j<b->thing+b->things;j++)if(q->thing[j].number==s->number){next=&q->thing[j];break;}
        h.kind=s->model;h.frame=s->frame;h.skin=0;h.fixed=i>=moving;h.id=i<moving?s->number:600+i-moving;
        for(j=0;j<3;j++){h.at[j]=qk_mix(s->at[j]/8.0f,next->at[j]/8.0f,v->mix,0);h.turn[j]=qk_mix(s->turn[j]*(360/256.0f),next->turn[j]*(360/256.0f),v->mix,360);}
        qk_row_of(q,t,to,v->t,&h);
    }
    for(i=0;i<QK_HERES;i++)if(!t->used[i]){
        if(t->who[i]){t->place[t->who[i]-1]=0;t->who[i]=0;}
        to[i].what=0; /* the rest may stay as it was */
    }
}
/* The list for this camera, near ones first. focus: pixels of 320x240. */
static int qk_visible(qk_level *q,const qk_view *v,double focus,unsigned short *list,int *lost){
    qk_look k;double r=3.14159265358979/180,sy=sin(v->yaw*r),cy=cos(v->yaw*r),sp=sin(v->pitch*r),cp=cos(v->pitch*r),sr=sin(v->roll*r),cr=cos(v->roll*r);
    double ahead[3],right[3],up[3];int i,j,leaf;
    ahead[0]=cp*cy;ahead[1]=cp*sy;ahead[2]=-sp;
    right[0]=-sr*sp*cy+cr*sy;right[1]=-sr*sp*sy-cr*cy;right[2]=-sr*cp;
    up[0]=cr*sp*cy+sr*sy;up[1]=cr*sp*sy-sr*cy;up[2]=cr*cp;
    for(j=0;j<3;j++){
        k.limit[0][j]=(float)(ahead[j]*160+right[j]*focus);k.limit[1][j]=(float)(ahead[j]*160-right[j]*focus);
        k.limit[2][j]=(float)(ahead[j]*120+up[j]*focus);k.limit[3][j]=(float)(ahead[j]*120-up[j]*focus);
    }
    k.at=v->at;k.list=list;k.n=k.lost=0;
    leaf=qk_leaf_at(q,v->at);
    if(leaf!=q->leaf){
        const unsigned char *p=leaf&&q->leaves[leaf].vis>=0?q->vis+q->leaves[leaf].vis:NULL;
        q->leaf=leaf;q->stamp++;
        for(i=1;i<=q->models[0].leaves;){
            int bits=255;
            if(p){bits=*p++;if(!bits){i+=8**p++;continue;}}
            for(j=0;j<8&&i<=q->models[0].leaves;j++,i++)if(bits>>j&1){
                const qk_leaf *l=&q->leaves[i];int n;
                q->seen[i]=q->stamp;
                for(n=l->first;n<l->first+l->count;n++)q->face_seen[q->marks[n]]=q->stamp;
                for(n=q->leaf_parent[i];n>=0&&q->node_seen[n]!=q->stamp;n=q->parent[n])q->node_seen[n]=q->stamp;
            }
        }
    }
    if(!q->finds)qk_walk(q,&k,q->models[0].head[0]);
    for(i=1;i<q->model_count;i++){ /* doors and lifts */
        const qk_model *m=&q->models[i];const short *at=q->moves[v->moves][i];short box[6];float move[3];int start=k.n;
        if(q->hidden[i])continue;
        for(j=0;j<3;j++){box[j]=(short)m->box[j];box[3+j]=(short)m->box[3+j];move[j]=at[j]/8.0f;}
        if(qk_outside(&k,box,move)||k.n+6>QK_LIST)continue;
        if(q->finds){
            int a=q->first[m->first],n=q->first[m->first+m->count]-a;
            if(n>0){list[k.n++]=0xfffb;list[k.n++]=(unsigned short)-at[1];list[k.n++]=(unsigned short)at[2];list[k.n++]=(unsigned short)at[0];list[k.n++]=(unsigned short)a;list[k.n++]=(unsigned short)(n|(q->other[i]?32768:0));}
            continue;
        }
        list[k.n++]=0xffff;list[k.n++]=(unsigned short)-at[1];list[k.n++]=(unsigned short)at[2];list[k.n++]=(unsigned short)at[0];
        if(q->other[i]&&k.n<QK_LIST){list[k.n++]=0xfffd;start++;}
        for(j=m->first;j<m->first+m->count;j++){
            const qk_plane *p=&q->planes[q->faces[j].plane];float d=-p->d;int a;
            for(a=0;a<3;a++)d+=p->n[a]*(v->at[a]-move[a]);
            if((d<=0)==(q->faces[j].side!=0))qk_add(q,&k,j,move);
        }
        if(k.n==start+4)k.n=start;
    }
    if(v->before||q->here)qk_things(q,&k,v);
    *lost=k.lost;
    return k.n;
}
/* All memory of a level back; then it is as new, but for `load`. */
static void qk_free(qk_level *q){
    unsigned char *(*load)(const char *,unsigned long *)=q->load;
    free(q->bsp);free(q->scene);free(q->first);free(q->seen);free(q->node_seen);free(q->face_seen);free(q->parent);free(q->leaf_parent);
    free(q->view);free(q->moves);free(q->thing);free(q->still);free(q->picture_at);
    memset(q,0,sizeof *q);q->load=load;
}
/* The camera for the card: position in 1/65536 units, angles. */
static void qk_camera(const qk_view *v,long *pos,unsigned short *yaw,unsigned short *pitch,unsigned short *roll){
    double k=65536/QK_UNIT;
    pos[0]=(long)floor(-v->at[1]*k+0.5);pos[1]=(long)floor(v->at[2]*k+0.5);pos[2]=(long)floor(v->at[0]*k+0.5);
    *yaw=(unsigned short)(long)floor(-v->yaw*65536/360+0.5);*pitch=(unsigned short)(long)floor(-v->pitch*65536/360+0.5);*roll=(unsigned short)(long)floor(-v->roll*65536/360+0.5);
}
#endif
