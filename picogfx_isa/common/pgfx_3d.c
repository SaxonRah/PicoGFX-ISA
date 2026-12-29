/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <math.h>
#include "pgfx_3d.h"
#include "pgfx_tri.h"
#include "scanline.h"
#include "pgfx_normals.h"
enum { W=PGFX_W, H=PGFX_H, SPAN=16 };
#define NEAR 0.125f
#define LIGHT_SCALE 16777216.0f    /* light to 8.24 */
#define Z_SCALE (NEAR*65000.0f*65536.0f) /* 1/z to 16.16 */
typedef struct { float x,y,z; } vec;
typedef struct { float x,y,z,u,v,l; } corner;
enum { CUT=G3D_CORNERS+5 }; /* a wall has at most this many after it was cut at the 5 limits of the view */

/* In the surface: the picture, the flats of the picture, the scene. In the code
 * tables: the Z of one strip for each core. The points as the camera sees them are
 * where the second core's Z is later. */
enum { FLATS_AT=W*H, SCENE_AT=sizeof(gfx_surface)-G3D_SCENE_MAX, Z_SIZE=W*G3D_STRIP*2, STRIPS=H/G3D_STRIP };
_Static_assert(offsetof(gfx_screen,back)==offsetof(gfx_screen,symbol)+sizeof(((gfx_screen *)0)->symbol)&&
    2*Z_SIZE<=sizeof(((gfx_screen *)0)->symbol)+sizeof(((gfx_screen *)0)->back)&&G3D_POINTS*sizeof(vec)<=Z_SIZE,"3D memory in the tables");
static uint8_t *memory(gfx_surface *s){return (uint8_t *)s->pix;}
static inline const void *scene(const gfx_3d *g,uint32_t at){return g->base+at;}
/* What is after the picture when the scene is in the large memory: the light table, the
 * list of textures, this, and then blocks of 256 bytes: the flats from the start, and
 * what they leave free holds textures of any size. */
enum { LIGHTS=G3D_LEVELS*256, BLOCK=256, SIZES=6, FREE=0xffff, BLOCKS=244 };
typedef struct g3d_kept {
    uint16_t next,first;            /* the block to use next: the oldest go first; before `first` are flats */
    uint16_t owner[BLOCKS];         /* texture * 8 + size, or FREE */
    uint8_t at[G3D_TEXTURES][SIZES];/* its first block + 1; 0: not here */
    uint8_t need[G3D_TEXTURES];     /* a bit for each size that this picture shows */
} kept;
enum { TEXTURES_AT=FLATS_AT+LIGHTS, LIST_AT=TEXTURES_AT+G3D_TEXTURES*sizeof(g3d_texture), LIST_SIZE=2*G3D_LISTED,
    KEPT_AT=LIST_AT+LIST_SIZE, BLOCKS_AT=sizeof(gfx_surface)-BLOCKS*BLOCK };
enum { CELLS=W/4+2 }; /* of the light: see `lamp` */
_Static_assert(KEPT_AT+sizeof(kept)+2*2*2*CELLS<=BLOCKS_AT&&BLOCKS<255,"kept textures");
static uint16_t *z_strip(gfx_screen *v,unsigned core){return (uint16_t *)(void *)((uint8_t *)v+offsetof(gfx_screen,symbol)+core*Z_SIZE);}

enum { RESERVED=G3D_RESERVED };
static uint8_t *over_memory(const gfx_3d *g){return g->large+g->large_size-G3D_OVER_SIZE;}
static uint8_t *fx_memory(const gfx_3d *g){return g->large+g->large_size-G3D_OVER_SIZE-sizeof(g3d_fx);}
static uint8_t *short_memory(const gfx_3d *g){return fx_memory(g)-2*G3D_SHORTS;}
static g3d_seen *seen_memory(const gfx_3d *g){return (g3d_seen *)(void *)(short_memory(g)-sizeof(g3d_seen));}
static g3d_below *below_memory(const gfx_3d *g){return (g3d_below *)(void *)((uint8_t *)seen_memory(g)-G3D_HERES*sizeof(g3d_below));}
static uint8_t *room_memory(const gfx_3d *g){return g->large+g->large_size-RESERVED;}

void g3d_start(gfx_3d *g){g->strip=STRIPS;g->row=H;g->wall=g->thing=0x80000000u;} /* there is nothing to draw */
static void enter(gfx_3d *g,gfx_screen *v){
    if(!g->on){g->on=1;g->ready=g->wanted=g->tri=0;g3d_start(g);}
    v->on=v->coded=0;
}
int g3d_leave(gfx_3d *g,gfx_surface *s){
    if(!g->on)return 0;
    g->on=g->ready=g->wanted=g->tri=0;g->kept=NULL;
    memset(s,0,sizeof *s);
    return 1;
}
int g3d_room(const gfx_3d *g,uint32_t at,uint32_t n){
    uint32_t size=G3D_SCENE_MAX;
    if(at>=G3D_STREAM)return n<=0x1000000u&&at-G3D_STREAM<=0x1000000u-n&&g->large_size>RESERVED;
    if(at>=G3D_SHORT){at-=G3D_SHORT;size=g->on&&g->ready&&g->large_size>=RESERVED?2*G3D_SHORTS:0;}
    else if(at>=G3D_FX){at-=G3D_FX;size=g->on&&g->large_size>=RESERVED?sizeof(g3d_fx):0;}
    else if(at>=G3D_OVER){at-=G3D_OVER;size=g->on&&g->large_size>=RESERVED?G3D_OVER_SIZE:0;}
    else if(at>=G3D_LIST){at-=G3D_LIST;size=g->on&&g->ready&&g->world?LIST_SIZE:0;}
    else if(at>=G3D_LARGE){at-=G3D_LARGE;size=g->tri?g3d_free(g):g->large_size>RESERVED?g->large_size-RESERVED:0;} /* triangles of the PC need nothing of ours there */
    return at<=size&&n<=size-at;
}
uint8_t g3d_write(gfx_3d *g,gfx_screen *v,gfx_surface *s,uint32_t at,const uint32_t *data,unsigned n){
    if(!g3d_room(g,at,n))return GFX_BAD_COORD;
    if(at>=G3D_STREAM){
        enter(g,v);g->ready=g->wanted=0;g->laid=0;
        return tri_stream(g,v,s,data,n);
    }
    if(at>=G3D_LIST){
        if(at-G3D_OVER<G3D_OVER_SIZE)g->laid=0;
        uint8_t *d=at>=G3D_SHORT?short_memory(g)+(at-G3D_SHORT):at>=G3D_FX?fx_memory(g)+(at-G3D_FX):at>=G3D_OVER?over_memory(g)+(at-G3D_OVER):memory(s)+LIST_AT+(at-G3D_LIST);
        for(unsigned i=0;i<n;i++)d[i]=gfx_word_byte(data,i);
        return GFX_OK;
    }
    enter(g,v);
    g->laid=0;g->ready=g->wanted=0; /* it has to be checked again */
    if(at<G3D_LARGE)g->tri=0;
    uint8_t *d=at<G3D_LARGE?memory(s)+SCENE_AT+at:g->large+(at-G3D_LARGE);
    for(unsigned i=0;i<n;i++)d[i]=gfx_word_byte(data,i);
    return GFX_OK;
}
/* After this no index in the scene can lead out of it. */
static int fits(uint32_t at,uint32_t count,uint32_t size,uint32_t end){
    return !(at&3)&&at<=end&&count*size<=end-at;
}
static inline const g3d_spots *spots(const g3d_wall *f){return (const g3d_spots *)(const void *)((const uint8_t *)(f+1)+((f->corners*6u+3)&~3u));}
static int check_map(const gfx_3d *g,uint32_t at,uint32_t end){
    const g3d_map *m=scene(g,at);
    if(!fits(at,1,sizeof *m,end)||!m->nodes||m->nodes>32767||!m->leaves||m->leaves>32768||m->orders>end||m->marks>end||m->seens>end)return 0;
    if(!fits(m->node_at,m->nodes,sizeof(g3d_node),end)||!fits(m->leaf_at,m->leaves,sizeof(g3d_leaf),end)||
       !fits(m->order_at,m->orders,2,end)||!fits(m->mark_at,m->marks,2,end)||!fits(m->seen_at,m->seens,1,end))return 0;
    const g3d_node *n=scene(g,m->node_at);
    for(unsigned i=0;i<m->nodes;i++,n++){
        for(unsigned j=0;j<2;j++){
            const int c=n->child[j];
            if(c>=0?c<=(int)i||c>=(int)m->nodes:-1-c>=(int)m->leaves)return 0;
        }
        if((i&&n->parent>=i)||n->first>m->orders||(uint32_t)n->walls[0]+n->walls[1]>m->orders-n->first)return 0;
    }
    const g3d_leaf *l=scene(g,m->leaf_at);
    for(unsigned i=0;i<m->leaves;i++,l++)if(l->parent>=m->nodes||l->first>m->marks||l->count>m->marks-l->first)return 0;
    return 1;
}
static int check(gfx_3d *g,gfx_screen *v,uint32_t end){
    const g3d_header *h=scene(g,0);
    if(end<sizeof *h||h->magic!=G3D_MAGIC)return 0;
    if(h->meshes>G3D_MESHES||h->objects>G3D_OBJECTS||h->textures>G3D_TEXTURES||!h->textures||h->background>255)return 0;
    if(!fits(h->point_at,h->points,sizeof(g3d_point),end)||!fits(h->tri_at,h->tris,sizeof(g3d_face),end)||
       !fits(h->mesh_at,h->meshes,sizeof(g3d_mesh),end)||!fits(h->object_at,h->objects,sizeof(g3d_place),end)||
       !fits(h->texture_at,h->textures,sizeof(g3d_texture),end)||!fits(h->light_at,G3D_LEVELS,256,end)||
       !fits(h->palette_at,256,2,end))return 0;
    const g3d_texture *t=scene(g,h->texture_at);
    for(unsigned i=0;i<h->textures;i++){
        if(t[i].how>G3D_SKY||(t[i].how==G3D_SKY&&(t[i].front>=h->textures||t[t[i].front].bits!=t[i].bits)))return 0;
        if(t[i].bits<3||t[i].bits>8||!t[i].levels||t[i].levels>t[i].bits-2)return 0;
        uint32_t size=0;
        for(unsigned l=0;l<t[i].levels;l++)size+=1u<<2*(t[i].bits-l);
        if(!fits(t[i].at,1,size,end))return 0;
    }
    const g3d_mesh *m=scene(g,h->mesh_at);
    const g3d_face *f=scene(g,h->tri_at);
    for(unsigned i=0;i<h->meshes;i++){
        if(m[i].points>G3D_POINTS||m[i].point+m[i].points>h->points||m[i].tri+m[i].tris>h->tris)return 0;
        for(unsigned j=m[i].tri;j<(unsigned)m[i].tri+m[i].tris;j++)
            for(unsigned k=0;k<3;k++)if(f[j].point[k]>=m[i].points||f[j].texture>=h->textures)return 0;
    }
    if(h->world_at){
        uint32_t at=h->world_at,n;
        if(!fits(at,1,4,end))return 0;
        const uint32_t *w=scene(g,at);
        n=*w++;
        if(n>=G3D_SET||!fits(at+4,n+1,4,end))return 0;
        for(unsigned i=0;i<n;i++){
            const g3d_wall *f=scene(g,w[i]);
            if(!fits(w[i],1,sizeof *f,end)||f->corners<3||f->corners>G3D_CORNERS||f->texture>=h->textures||
               !fits(w[i],1,sizeof *f+f->corners*6u,end))return 0;
            if(f->style==G3D_MAPPED){
                const g3d_spots *m=spots(f);
                const uint32_t at=(uint32_t)((const uint8_t *)m-g->base);
                if(!fits(at,1,sizeof *m,end)||!m->w||!m->h||!m->styles||m->styles>4||!fits(at,1,sizeof *m+(uint32_t)m->w*m->h*m->styles,end))return 0;
            }
        }
        at+=4*(n+1);w+=n;n=*w++;
        if(n>0xffff||!fits(at+4,n,4,end))return 0;
        for(unsigned i=0;i<n;i++){
            const g3d_model *m=scene(g,w[i]);
            if(!fits(w[i],1,sizeof *m,end)||!m->points||m->points>G3D_POINTS||m->texture>=h->textures)return 0;
            uint32_t tri=w[i]+sizeof *m+4u*m->points,frame=tri+8u*m->tris;
            if(!fits(tri,m->tris,8,end)||!fits(frame,m->frames,4u*m->points,end))return 0;
            const uint16_t *p=scene(g,tri);
            for(unsigned j=0;j<m->tris;j++,p+=4)if(p[0]>=m->points||p[1]>=m->points||p[2]>=m->points)return 0;
        }
        at+=4*(n+1);w+=n; /* the pictures; a scene for an older version has none */
        if(at<end){
            if(!fits(at,1,4,end))return 0;
            n=*w++;
            if(n>0xffff||!fits(at+4,n,4,end))return 0;
            for(unsigned i=0;i<n;i++){
                const g3d_picture *p=scene(g,w[i]);
                if(!fits(w[i],1,sizeof *p,end)||!p->w||!p->h||p->w>1024||p->h>1024||!fits(w[i],1,sizeof *p+(uint32_t)p->w*p->h,end))return 0;
            }
            g->pictures=w-1;
            at+=4*(n+1);w+=n; /* how it is divided; the same */
            if(at<end){
                if(!fits(at,1,4,end)||*w>1)return 0;
                if(*w){
                    if(!fits(at,2,4,end)||!check_map(g,w[1],end))return 0;
                    g->map=scene(g,w[1]);
                }
                at+=4*(1+*w);w+=1+*w; /* what moves together; the same */
                if(at<end){
                    if(!fits(at,1,4,end)||*w>0xffff||!fits(at+4,*w,sizeof(g3d_group),end))return 0;
                    const g3d_group *o=(const g3d_group *)(const void *)(w+1);
                    for(unsigned i=0;i<*w;i++,o++)if((uint32_t)o->wall+o->walls>*(const uint32_t *)scene(g,h->world_at))return 0;
                    g->groups=w;
                }
            }
        }
    }
    const g3d_place *o=scene(g,h->object_at);
    memset(g->object,0,sizeof g->object);
    for(unsigned i=0;i<h->objects;i++){
        if(o[i].mesh>=h->meshes)return 0;
        g->object[i]=o[i];
    }
    const uint16_t *pal=scene(g,h->palette_at);
    for(unsigned i=0;i<256;i++){v->pal[i]=pal[i];v->lut[i]=gfx_vga_color565(pal[i]);}
    return 1;
}
/* The large memory: a pattern that is different everywhere, or its opposite. */
static uint32_t large_check(gfx_3d *g,uint32_t at,unsigned what){
    uint32_t *p=(uint32_t *)(void *)(g->large+at),bad=0,flip=what&2?0xffffffffu:0;
    for(uint32_t i=0;i<G3D_PART/4;i++){
        uint32_t x=at/4+i,w=(x*2654435761u^x>>7)^flip;
        if(what&1)bad+=p[i]!=w;
        else p[i]=w;
    }
    return bad;
}
static void get_place(g3d_place *o,const uint8_t *p){
    for(unsigned i=0;i<3;i++)o->pos[i]=(int32_t)gfx_u32(p+4*i);
    o->yaw=gfx_u16(p+12);o->pitch=gfx_u16(p+14);o->roll=gfx_u16(p+16);
}
static void forget(kept *k){k->next=k->first=0;memset(k->owner,0xff,sizeof k->owner);memset(k->at,0,sizeof k->at);}
uint8_t g3d_command(gfx_3d *g,gfx_screen *v,gfx_surface *s,uint8_t op,const uint8_t *p,unsigned len,uint8_t *reply,uint8_t *replylen){
    if(op==GFX_3D_SCENE){
        if(len!=4&&len!=9)return GFX_BAD_LENGTH;
        if(!g->on)return GFX_BAD_IMAGE;
        uint32_t end=gfx_u32(p),at=len==9?gfx_u32(p+4):0;
        g->tri=0;g->wanted=0;g->frames=g->draw_us=g->frame_us=0;g->tris=g->dropped=0;g->copied=0;g->ready=0;
        if((at&7)||!g3d_room(g,at,end))return GFX_BAD_IMAGE;
        g->base=at<G3D_LARGE?memory(s)+SCENE_AT+at:g->large+(at-G3D_LARGE);
        g->flags=len==9?p[8]:0;g->pictures=NULL;g->map=NULL;g->groups=NULL;g->leaf=-1;g->laid=0;
        if(!check(g,v,end))return GFX_BAD_IMAGE;
        const g3d_header *h=scene(g,0);
        g->textures=scene(g,h->texture_at);g->light=scene(g,h->light_at);g->kept=NULL;g->world=NULL;
        g->flats=memory(s)+FLATS_AT;g->flats_size=SCENE_AT-FLATS_AT;
        if(at>=G3D_LARGE){
            uint8_t *fast=memory(s);
            g->light=memcpy(fast+FLATS_AT,g->light,LIGHTS);
            g->flats=fast+BLOCKS_AT;g->flats_size=BLOCKS*BLOCK;
            if(h->world_at){g->world=scene(g,h->world_at);g->models=g->world+1+*g->world;}
            g->textures=memcpy(fast+TEXTURES_AT,g->textures,h->textures*sizeof(g3d_texture));
            if(g->flags&G3D_KEEP){g->kept=(kept *)(void *)(fast+KEPT_AT);forget(g->kept);}
        }
        g->ready=1;
        return GFX_OK;
    }
    if(op==GFX_3D_MEMORY){ /* nothing: only its size. Or what to do, and where; the time comes from the caller */
        if(len&&len!=5)return GFX_BAD_LENGTH;
        gfx_put32(reply,g->large_size);gfx_put32(reply+4,0);gfx_put32(reply+8,0);
        if(len){
            uint32_t at=gfx_u32(p+1);
            if(p[0]>3||(at&7)||at>=g->large_size||g->large_size-at<G3D_PART)return GFX_BAD_COORD;
            g->ready=g->wanted=0; /* a scene there is gone */
            gfx_put32(reply+8,large_check(g,at,p[0]));
        }
        *replylen=12;
        return GFX_OK;
    }
    if(op==GFX_TRI_COUNT)return tri_count(g,v,p,len,reply,replylen);
    if(!g->on||!g->ready)return GFX_BAD_IMAGE;
    if(op==GFX_3D_READ){ /* what, first pixel: 26 pixels of the last picture as they were drawn, or 13 as they went to the monitor */
        if(len!=5)return GFX_BAD_LENGTH;
        const uint32_t at=gfx_u32(p+1);
        const unsigned n=p[0]?13:26;
        if(p[0]>1||at>=W*H||(p[0]&&!g->out))return GFX_BAD_COORD;
        for(unsigned i=0;i<n;i++){
            const uint32_t from=at+i<W*H?at+i:W*H-1;
            if(p[0])gfx_put16(reply+2*i,(uint16_t)g->out[from]);
            else reply[i]=((const uint8_t *)s->pix)[from];
        }
        *replylen=26;
        return GFX_OK;
    }
    if(op==GFX_3D_OBJECT){ /* number, mesh, shown, 0, place */
        const g3d_header *h=scene(g,0);
        if(len!=22)return GFX_BAD_LENGTH;
        if(p[0]>=G3D_OBJECTS||p[1]>=h->meshes)return GFX_BAD_COORD;
        g3d_place *o=&g->object[p[0]];
        o->mesh=p[1];o->shown=p[2];get_place(o,p+4);
        return GFX_OK;
    }
    /* GFX_3D_CAMERA: place, focus in pixels, flags; 2 more: how many numbers of the list; 1 more: the middle row */
    if(len!=21&&len!=23&&len!=24)return GFX_BAD_LENGTH;
    unsigned focus=gfx_u16(p+18);
    if(focus<40||focus>2000)return GFX_BAD_COORD;
    unsigned listed=len>21?gfx_u16(p+21):0,half=len>23?p[23]:H/2;
    if(half<8||half>H/2||(p[20]&(G3D_OVERLAY|G3D_COLORS|G3D_MOVING|G3D_FIND)&&g->large_size<RESERVED))return GFX_BAD_COORD;
    const int find=p[20]&G3D_FIND;
    if(find&&!(p[20]&G3D_MOVING)&&g->map)return GFX_BAD_COORD;
    if(listed>(find?(unsigned)G3D_SHORTS:(unsigned)G3D_LISTED)||(listed&&!g->world&&!find))return GFX_BAD_COORD;
    get_place(&g->camera,p);g->listed=(uint16_t)listed;
    g->focus=(float)focus;g->live=p[20]&G3D_LIVE;g->how=p[20]&(G3D_ALONE|G3D_LATE|G3D_OVERLAY|G3D_COLORS|G3D_MOVING|G3D_SWAY|G3D_FIND);g->half=(float)half;g->wanted=g->drawing=1;
    gfx_put32(reply,g->frames);gfx_put32(reply+4,g->draw_us);gfx_put32(reply+8,g->frame_us);
    gfx_put16(reply+12,(uint16_t)g->tris);gfx_put16(reply+14,(uint16_t)g->dropped);
    gfx_put16(reply+16,(uint16_t)g->copied);gfx_put16(reply+18,g->things_us);
    gfx_put16(reply+20,g->walls_us);gfx_put16(reply+22,g->sort_us);gfx_put16(reply+24,g->wait_us);
    *replylen=26;
    return GFX_OK;
}

/* Rows: where x, y and z of the thing point to. */
static void turn(float m[3][3],const g3d_place *o){
    const float k=6.2831853f/65536;
    float sy=sinf(o->yaw*k),cy=cosf(o->yaw*k),sp=sinf(o->pitch*k),cp=cosf(o->pitch*k),sr=sinf(o->roll*k),cr=cosf(o->roll*k);
    float right[3]={cy,0,-sy},up[3]={-sy*sp,cp,-cy*sp},ahead[3]={sy*cp,sp,cy*cp};
    for(unsigned i=0;i<3;i++){
        m[0][i]=cr*right[i]+sr*up[i];
        m[1][i]=cr*up[i]-sr*right[i];
        m[2][i]=ahead[i];
    }
}
/* Slopes per pixel right and down, and the value at 0,0. */
static inline void plane(float *p,const float *x,const float *y,float a,float b,float c,float k){
    float ab=b-a,ac=c-a;
    p[0]=(ab*(y[2]-y[0])-ac*(y[1]-y[0]))*k;
    p[1]=(ac*(x[1]-x[0])-ab*(x[2]-x[0]))*k;
    p[2]=a-x[0]*p[0]-y[0]*p[1];
}
/* The first row or column whose middle is not before this: a-0.5, rounded up. */
static inline int first(float a,int end){
#if defined(__ARM_ARCH_8M_MAIN__)
    int n;
    a-=0.5f;
    __asm("vcvtp.s32.f32 %1,%1\n vmov %0,%1":"=r"(n),"+t"(a)::);
#else
    int n=a>(float)end+1?end:a<0?0:(int)ceilf(a-0.5f);
#endif
    return n<0?0:n>end?end:n;
}
/* The same between two corners on the screen: what is there cannot be outside. */
static inline int next_to(float a){
#if defined(__ARM_ARCH_8M_MAIN__)
    int n;
    a-=0.5f;
    __asm("vcvtp.s32.f32 %1,%1\n vmov %0,%1":"=r"(n),"+t"(a)::);
    return n;
#else
    return (int)ceilf(a-0.5f);
#endif
}
/* Where each flat is, in words, in the order they came: in the memory of the first
 * core's Z, which is free until the strips start. */
enum { NOTHING=0xffff, OTHERS=512 /* triangles, at most */ };
enum { FLATS=BLOCKS*BLOCK/72 }; /* more walls than that do not fit: three corners each */
enum { THINGS_LEAVE=16384 }; /* that much for textures */
enum { FOUND=2560, TODO=1024 }; /* walls that the card finds itself: in the memory of the second core's Z, and what is left to do of the tree */
_Static_assert(2*(FOUND+G3D_LISTED+OTHERS)<=Z_SIZE&&2*(FOUND+TODO)<=Z_SIZE,"slots");
/* Memory for one more, for both cores. NULL: full. */
static inline g3d_flat *new_flat(gfx_3d *g,uint16_t *slot,unsigned n,unsigned more){
    uint32_t size=sizeof(g3d_flat)+4*(n+more),at=__atomic_load_n(&g->flats_end,__ATOMIC_RELAXED);
    do if(at+size>g->flats_size){__atomic_fetch_add(&g->dropped,1,__ATOMIC_RELAXED);return NULL;}
    while(!__atomic_compare_exchange_n(&g->flats_end,&at,at+size,0,__ATOMIC_RELAXED,__ATOMIC_RELAXED));
    __atomic_fetch_add(&g->tris,1,__ATOMIC_RELAXED);
    *slot=(uint16_t)(at/4);
    g3d_flat *t=(g3d_flat *)(void *)(g->flats+at);
    t->corners=(uint16_t)n;t->need=0;t->more=(uint8_t)more;
    return t;
}
typedef struct { uint16_t at[CUT][2];uint8_t y0,y1,near; } outline;
/* The corners on the screen, all of them inside it. 0: it shows no row. */
static inline int place_corner(outline *o,unsigned i,float px,float py,float pz,float focus,float half,float *low,float *high,float *near){
    float w=1/pz,x=W/2+px*focus*w,y=half-py*focus*w;
    x=x<0?0:x>W?W:x;y=y<0?0:y>H?H:y;
    o->at[i][0]=(uint16_t)(x*128+0.5f);o->at[i][1]=(uint16_t)(y*128+0.5f);
    y=o->at[i][1]*(1/128.0f);
    if(y<*low)*low=y;
    if(y>*high)*high=y;
    if(w>*near)*near=w;
    return 1;
}
static inline int rows_of(outline *o,float low,float high,float near){
    int y0=first(low,H),y1=first(high,H);
    o->y0=(uint8_t)y0;o->y1=(uint8_t)y1;
    near*=64;o->near=near<255?(uint8_t)near:255;
    return y0<y1;
}
static inline void put_outline(g3d_flat *t,const outline *o,unsigned n){
    t->y0=o->y0;t->y1=o->y1;t->near=o->near;
    for(unsigned i=0;i<n;i++){t->at[i][0]=o->at[i][0];t->at[i][1]=o->at[i][1];}
}
/* From the inner to the outer one, so that both neighbors of an edge get the same point.
 * a and b: how far each is inside. */
static inline corner cut(const corner *in,const corner *out,float a,float b){
    float k=a/(a-b);
    corner c={in->x+(out->x-in->x)*k,in->y+(out->y-in->y)*k,in->z+(out->z-in->z)*k,in->u+(out->u-in->u)*k,in->v+(out->v-in->v)*k,in->l+(out->l-in->l)*k};
    return c;
}
/* How far a point is inside of each limit of the view; the first is the nearest distance. */
static inline float inside(const corner *p,unsigned side,float right,float up){
    return side==0?p->z-NEAR:side==1?p->z*right-p->x:side==2?p->z*right+p->x:side==3?p->z*up-p->y:p->z*up+p->y;
}
/* Cuts off what is outside, at the sides in `cross`. The corners that stay; p holds CUT. */
static unsigned clip(corner *p,unsigned n,unsigned cross,float right,float up){
    corner q[CUT];
    for(unsigned side=0;side<5;side++)if(cross>>side&1){
        unsigned m=0;
        const corner *a=&p[n-1];
        float da=inside(a,side,right,up);
        for(unsigned i=0;i<n;i++){
            const corner *b=&p[i];
            float db=inside(b,side,right,up);
            if((da>=0)!=(db>=0)&&m<CUT)q[m++]=da>=0?cut(a,b,da,db):cut(b,a,db,da);
            if(db>=0&&m<CUT)q[m++]=*b;
            a=b;da=db;
        }
        if(m<3)return 0;
        n=m;memcpy(p,q,n*sizeof *p);
    }
    return n;
}
/* The sides that it crosses, or 0xff if it is outside. */
static unsigned crossed(const corner *p,unsigned n,float right,float up){
    unsigned any=0,all=31;
    for(unsigned i=0;i<n;i++){
        float x=p[i].z*right,y=p[i].z*up;
        unsigned o=(p[i].z<NEAR)|(p[i].x>x)<<1|(-p[i].x>x)<<2|(p[i].y>y)<<3|(-p[i].y>y)<<4;
        any|=o;all&=o;
    }
    return all?0xff:any;
}
static uint16_t *faces(gfx_3d *g,uint16_t *slot,const uint16_t *slot_end,const g3d_face *f,unsigned n,const vec *at,const g3d_texture *textures){
    const float right=(W/2)/g->focus,up=g->half/g->focus;
    for(;n--;f++){
        corner c[CUT];
        for(unsigned i=0;i<3;i++){const vec *p=&at[f->point[i]];c[i].x=p->x;c[i].y=p->y;c[i].z=p->z;}
        unsigned cross=crossed(c,3,right,up);
        if(cross==0xff)continue;
        /* seen from behind */
        float ux=c[1].x-c[0].x,uy=c[1].y-c[0].y,uz=c[1].z-c[0].z,vx=c[2].x-c[0].x,vy=c[2].y-c[0].y,vz=c[2].z-c[0].z;
        if(c[0].x*(uy*vz-uz*vy)+c[0].y*(uz*vx-ux*vz)+c[0].z*(ux*vy-uy*vx)>=0)continue;
        for(unsigned i=0;i<3;i++){c[i].u=f->uv[i][0]*(1/16.0f);c[i].v=f->uv[i][1]*(1/16.0f);c[i].l=f->light[i]*0.99f+0.5f;}
        unsigned m=3;
        if(cross&1){m=clip(c,3,1,right,up);if(!m)continue;} /* in front of the camera, where it can be projected */
        float x[3],y[3],w[3];
        for(unsigned i=0;i<3;i++){w[i]=1/c[i].z;x[i]=W/2+c[i].x*g->focus*w[i];y[i]=g->half-c[i].y*g->focus*w[i];}
        float det=(x[1]-x[0])*(y[2]-y[0])-(x[2]-x[0])*(y[1]-y[0]);
        if(!(det>1e-3f||det<-1e-3f))continue;
        g3d_flat r,*t=&r;
        const float k=1/det,scale=(float)(1u<<(16-textures[f->texture].bits));
        const float us=w[0]*scale,vs=w[1]*scale,ws=w[2]*scale; /* texels to 1/65536 of the texture */
        plane(t->w,x,y,w[0],w[1],w[2],k);
        plane(t->u,x,y,c[0].u*us,c[1].u*vs,c[2].u*ws,k);
        plane(t->v,x,y,c[0].v*us,c[1].v*vs,c[2].v*ws,k);
        plane(t->l,x,y,c[0].l*w[0]*LIGHT_SCALE,c[1].l*w[1]*LIGHT_SCALE,c[2].l*w[2]*LIGHT_SCALE,k);
        /* The same at the first corner, where nothing large cancels out. */
        float u0=c[0].u*us,v0=c[0].v*us;
        float fold=(t->u[0]*(t->v[1]*w[0]-v0*t->w[1])-t->u[1]*(t->v[0]*w[0]-v0*t->w[0])+u0*(t->v[0]*t->w[1]-t->v[1]*t->w[0]))/(scale*scale);
        t->fold=fold<0?-fold:fold;t->texture=f->texture;
        if(cross&~1u)m=clip(c,m,cross&~1u,right,up);
        if(!m)continue;
        outline o;
        float low=1e9f,high=-1,near=0;
        for(unsigned i=0;i<m;i++)place_corner(&o,i,c[i].x,c[i].y,c[i].z,g->focus,g->half,&low,&high,&near);
        if(!rows_of(&o,low,high,near))continue;
        if(slot==slot_end){g->dropped++;continue;}
        t=new_flat(g,slot,m,0);
        if(!t)continue;
        memcpy(t,&r,offsetof(g3d_flat,y0));t->texture=r.texture;put_outline(t,&o,m);
        slot++;
    }
    return slot;
}
/* The lights near a wall, such as an explosion: how many, and which. at: the camera, for a wall that has been moved. */
enum { NEAR_LIGHTS=4 };
static unsigned __attribute__((noinline)) wall_lights(const gfx_3d *g,const g3d_wall *from,const float *at,uint8_t *which){
    const g3d_fx *fx=g->fx;
    unsigned n=0;
    if(g->textures[from->texture].how||from->style==G3D_STEADY||(from->style==G3D_MAPPED&&from->share))return 0;
    for(unsigned i=0;i<fx->lights&&i<G3D_LIGHTS&&n<NEAR_LIGHTS;i++){
        float p[3],r=fx->light[i].radius,d=from->plane[3],away=0;
        for(unsigned j=0;j<3;j++){p[j]=fx->light[i].at[j]+at[j]-g->from[j];d+=from->plane[j]*p[j];}
        if(!(fabsf(d)<r))continue; /* from behind too, as in Quake */
        for(unsigned j=0;j<3;j++){ /* to the box around it */
            int low=32767,high=-32768;
            for(unsigned k=0;k<from->corners;k++){int a=from->at[k][j];if(a<low)low=a;if(a>high)high=a;}
            float a=(float)low*(1/256.0f)-p[j],b=p[j]-(float)high*(1/256.0f);
            if(b>a)a=b;
            if(a>0)away+=a*a;
        }
        if(away<r*r)which[n++]=(uint8_t)i;
    }
    return n;
}
/* What g3d_fx changes on a wall that is ready. For lights, after the corners: how long a unit of u and v is, and for
 * each light where it is in u and v, and what is left of its radius there. */
enum { SPOTS=3, UNEVEN=32 }; /* and for g3d_spots after those: where in the scene, and `from` as far as u and v have been moved. So with it `more` is odd. */
static void __attribute__((noinline)) wall_fx(const gfx_3d *g,const g3d_wall *from,const float *at,g3d_flat *t,int other,unsigned lights,const uint8_t *which){
    const g3d_fx *fx=g->fx;
    const unsigned texture=fx->texture[other][from->texture];
    if(texture<((const g3d_header *)scene(g,0))->textures)t->texture=(uint8_t)texture;
    if(from->style==G3D_MAPPED){
        const g3d_spots *m=spots(from);
        uint32_t *to=(uint32_t *)(void *)t->at[t->corners]+t->more-SPOTS;
        *to=(uint32_t)((const uint8_t *)m-g->base);
        for(unsigned k=0;k<2;k++){
            const float *a=k?from->t:from->s,here=a[0]*at[0]+a[1]*at[1]+a[2]*at[2]+a[3];
            ((float *)(void *)to)[1+k]=m->from[k]+131072*(float)(int32_t)(here*(1/131072.0f))*m->scale[k];
        }
    }else if(from->share){
        const float f=1+(float)from->share*(1/255.0f)*((float)fx->style[from->style&(G3D_STYLES-1)]*(1/66.0f)-1);
        for(unsigned i=0;i<3;i++)t->l[i]*=f;
    }
    if(!lights)return;
    float *to=(float *)(void *)t->at[t->corners];
    const float *axis[2]={from->s,from->t};
    for(unsigned k=0;k<2;k++){
        const float *a=axis[k];
        const float n=a[0]*from->plane[0]+a[1]*from->plane[1]+a[2]*from->plane[2],q=a[0]*a[0]+a[1]*a[1]+a[2]*a[2]-n*n;
        float here=a[0]*at[0]+a[1]*at[1]+a[2]*at[2]+a[3];
        here-=131072*(float)(int32_t)(here*(1/131072.0f)); /* as in wall() */
        to[k]=q>1?1/sqrtf(q):1;
        for(unsigned i=0;i<lights;i++){
            const float *p=fx->light[which[i]].at,*c=from->plane;
            float d=c[3],u=here;
            for(unsigned j=0;j<3;j++){d+=c[j]*(p[j]+at[j]-g->from[j]);u+=a[j]*(p[j]-g->from[j]);}
            to[2+4*i+k]=u-n*d;
            to[4+4*i]=fx->light[which[i]].radius-fabsf(d);to[5+4*i]=0;
        }
    }
}
/* One wall of the list. In fast memory, as the other core uses the flash's cache too. */
static void PGFX_FAST_X(wall)(gfx_3d *g,unsigned number,const float *at,uint16_t *slot,int other){
    const float (*eye)[3]=(const float (*)[3])g->eye;
    const float focus=g->focus,pixel=1/focus,right=(W/2)*pixel,half=g->half,up=half*pixel;
    if(number>=*g->world)return;
    const g3d_wall *from=scene(g,g->world[1+number]);
    float d=from->plane[0]*at[0]+from->plane[1]*at[1]+from->plane[2]*at[2]+from->plane[3];
    if(!(d>1e-4f))return; /* seen from behind */
    vec p[2][CUT],*c=p[0];
    unsigned n=from->corners,any=0,all=31;
    const int16_t *q=from->at[0];
    for(unsigned j=0;j<n;j++,q+=3){
        float x=q[0]*(1/256.0f)-at[0],y=q[1]*(1/256.0f)-at[1],z=q[2]*(1/256.0f)-at[2];
        float a=eye[0][0]*x+eye[0][1]*y+eye[0][2]*z,b=eye[1][0]*x+eye[1][1]*y+eye[1][2]*z;
        z=eye[2][0]*x+eye[2][1]*y+eye[2][2]*z;
        c[j].x=a;c[j].y=b;c[j].z=z;
        x=z*right;y=z*up;
        unsigned o=(z<NEAR)|(a>x)<<1|(-a>x)<<2|(b>y)<<3|(-b>y)<<4;
        any|=o;all&=o;
    }
    if(all)return;
    for(unsigned side=0;any>>side;side++)if(any>>side&1){ /* cut off what is outside */
        const float kx=side==1?-1:side==2?1:0,ky=side==3?-1:side==4?1:0,kz=side==0?1:side<3?right:up,k0=side?0:-NEAR;
        vec *to=c==p[0]?p[1]:p[0];
        const vec *a=&c[n-1];
        float da=a->x*kx+a->y*ky+a->z*kz+k0;
        unsigned m=0;
        for(unsigned i=0;i<n;i++){
            const vec *b=&c[i];
            float db=b->x*kx+b->y*ky+b->z*kz+k0;
            if((da>=0)!=(db>=0)&&m<CUT){ /* from the inner to the outer one, as in cut() */
                const vec *in=da>=0?a:b,*out=da>=0?b:a;
                float k=da>=0?da/(da-db):db/(db-da);
                to[m].x=in->x+(out->x-in->x)*k;to[m].y=in->y+(out->y-in->y)*k;to[m].z=in->z+(out->z-in->z)*k;m++;
            }
            if(db>=0&&m<CUT)to[m++]=*b;
            a=b;da=db;
        }
        if(m<3)return;
        n=m;c=to;
    }
    outline o;
    float low=1e9f,high=-1,near=0;
    for(unsigned i=0;i<n;i++)place_corner(&o,i,c[i].x,c[i].y,c[i].z,focus,half,&low,&high,&near);
    if(!rows_of(&o,low,high,near))return;
    uint8_t which[NEAR_LIGHTS];
    const unsigned lights=g->fx&&g->fx->lights?wall_lights(g,from,at,which):0;
    g3d_flat *t=new_flat(g,slot,n,(lights?2+4*lights:0)+(g->fx&&from->style==G3D_MAPPED?SPOTS:0));
    if(!t)return;
    put_outline(t,&o,n);
    /* What a value of the wall is, times 1/z, along the line of sight through a pixel. */
    const float *a=from->plane;
    float *to=t->w;
    for(unsigned j=0;j<4;j++,a+=4,to+=3){
        float x=(eye[0][0]*a[0]+eye[0][1]*a[1]+eye[0][2]*a[2])*pixel,y=(eye[1][0]*a[0]+eye[1][1]*a[1]+eye[1][2]*a[2])*-pixel;
        float z=eye[2][0]*a[0]+eye[2][1]*a[1]+eye[2][2]*a[2]-x*(W/2)-y*half;
        if(!j){float k=-1/d;to[0]=x*k;to[1]=y*k;to[2]=z*k;continue;}
        float here=a[0]*at[0]+a[1]*at[1]+a[2]*at[2]+a[3],k=j<3?1:LIGHT_SCALE;
        if(j<3)here-=131072*(float)(int32_t)(here*(1/131072.0f)); /* the texture repeats; waves in it only after two */
        to[0]=(x+here*t->w[0])*k;to[1]=(y+here*t->w[1])*k;to[2]=(z+here*t->w[2])*k;
    }
    t->fold=from->fine*pixel*pixel/d;t->texture=from->texture;
    if(g->fx)wall_fx(g,from,at,t,other,lights,which);
}
_Static_assert(offsetof(g3d_wall,s)==16&&offsetof(g3d_wall,t)==32&&offsetof(g3d_wall,light)==48&&
    offsetof(g3d_flat,u)==12&&offsetof(g3d_flat,v)==24&&offsetof(g3d_flat,l)==36,"wall() goes from one to the next");
/* The sizes of its texture that it shows, a bit for each: from how far its corners are. */
static uint8_t __attribute__((noinline)) sizes(const gfx_3d *g,const g3d_flat *t){
    float far=1e30f,near=0; /* 1/z, at the corners */
    for(unsigned j=0;j<t->corners;j++){
        float w=t->w[2]+(t->at[j][0]*t->w[0]+t->at[j][1]*t->w[1])*(1/128.0f);
        if(w<far)far=w;
        if(w>near)near=w;
    }
    far=far>1e-5f?1/far:1e5f;near=near>1e-5f?1/near:1e5f;
    float least=t->fold*near*near*near,most=t->fold*far*far*far;
    unsigned a=0,b=0,last=g->textures[t->texture].levels-1u;
    for(;least>2&&a<last;a++)least*=0.25f;
    for(;most>2&&b<last;b++)most*=0.25f;
    return (uint8_t)((2u<<b)-(1u<<a));
}
/* A core's part of the walls that do not move: a few at a time. */
static void __attribute__((noinline)) some_walls(gfx_3d *g,gfx_screen *v){
    const uint16_t *list=g->still;
    uint16_t *slot=z_strip(v,0);
    for(;;){
        uint32_t i=__atomic_fetch_add(&g->wall,4,__ATOMIC_ACQ_REL),n=0;
        while(__atomic_load_n(&g->finding,__ATOMIC_ACQUIRE)&&i+4>__atomic_load_n(&g->walls,__ATOMIC_ACQUIRE)){}
        const uint32_t end=__atomic_load_n(&g->walls,__ATOMIC_ACQUIRE);
        if(i>=end)return;
        for(;n<4&&i+n<end;n++){
            wall(g,list[i+n],g->from,&slot[i+n],0);
            if(slot[i+n]==NOTHING||!g->kept)continue;
            g3d_flat *t=(g3d_flat *)(void *)(g->flats+4u*slot[i+n]);
            t->need=sizes(g,t); /* here, as the other core does half of them */
        }
        __atomic_fetch_add(&g->walls_done,n,__ATOMIC_ACQ_REL);
    }
}
/* The list, on both cores if there are two. Its walls that have been moved are few: core 0. */
static void walls(gfx_3d *g,gfx_screen *v,gfx_surface *s,unsigned still){
    const uint16_t *list=(const uint16_t *)(const void *)(memory(s)+LIST_AT);
    uint16_t *slot=z_strip(v,0);
    int other=0;
    float at[3];
    unsigned i0=0;
    if(!(g->how&G3D_FIND)){
        while(still<g->listed&&list[still]<G3D_PICTURE)still++;
        g->still=list;i0=still;
        memset(slot,0xff,2u*g->listed);
    }else memset(slot+still,0xff,2u*g->listed);
    for(unsigned i=0;i<3;i++)g->from[i]=(float)g->camera.pos[i]*(1/65536.0f);
    if(!(g->how&G3D_ALONE)){
        if(!(g->how&G3D_FIND)){
            g->walls_done=0;g->walls=still;
            __atomic_store_n(&g->wall,0,__ATOMIC_RELEASE); /* the other core may start */
        }
        some_walls(g,v);
        while(__atomic_load_n(&g->walls_done,__ATOMIC_ACQUIRE)<still){}
    }else for(unsigned i=0;i<still;i++)wall(g,g->still[i],g->from,&slot[i],0);
    slot+=still-i0;
    for(unsigned i=i0;i<g->listed;i++){
        if(list[i]<G3D_PICTURE){wall(g,list[i],at,&slot[i],other);continue;}
        if(list[i]==G3D_OTHER){other=1;continue;}
        if(list[i]==G3D_PICTURE){i+=4;continue;} /* later, in moving() */
        if(list[i]==G3D_THING){
            if(i+G3D_THING_SIZE>g->listed)break;
            if(g->things<G3D_THINGS)g->thing_at[g->things++]=(uint16_t)i;
            else g->dropped++;
            i+=G3D_THING_SIZE-1;
            continue;
        }
        other=0;
        if(i+3>=g->listed)break;
        for(unsigned j=0;j<3;j++)at[j]=g->from[j]-(float)(int16_t)list[i+1+j]*(1/256.0f);
        i+=3;
    }
}
/* Pixels of a row, in pieces that differ only in their light; the last piece has n 0. uv holds both texture
 * coordinates, v in the upper half, each as a fraction of the whole texture, so that they wrap by themselves. The
 * upper five bits of l are the light level. This is where most of the time goes, and a compiler runs out of registers
 * here, so there is one for the Pico by hand. It takes four at a time where nothing has been drawn yet, without
 * comparing Z: near things come first, so that is most of what can be seen. EVEN in n is for one light level: `light`
 * is its row then, and l is not used. */
typedef struct { uint8_t *d;uint16_t *zb;uint32_t z,dz,uv,duv;const uint8_t *tex; } run;
typedef struct { uint32_t l,dl;const uint8_t *light;uint32_t n; } piece;
#define EVEN 0x80000000u
#if defined(__ARM_ARCH_8M_MAIN__)
#define TEXEL(b,to) "lsr r10,r4,#32-" #b "\n ubfx " to ",r4,#16-" #b ",#" #b "\n add r4,r5\n orr " to "," to ",r10,lsl #" #b "\n"
#define LIT "ldrb r11,[r8,r11]\n lsr r10,r6,#27\n add r6,r7\n orr r11,r11,r10,lsl #8\n"
#define ROW "ldrb r11,[r8,r11]\n"
#define TWO_Z "add r11,r2,r3\n pkhtb r10,r11,r2,asr #16\n str r10,[r1],#4\n add r2,r11,r3\n"
#define FOUR(b) TEXEL(b,"r11") LIT "ldrb lr,[r9,r11]\n" TEXEL(b,"r11") LIT "ldrb r11,[r9,r11]\n orr lr,lr,r11,lsl #8\n" \
    TEXEL(b,"r11") LIT "ldrb r11,[r9,r11]\n orr lr,lr,r11,lsl #16\n" TEXEL(b,"r11") LIT "ldrb r11,[r9,r11]\n orr lr,lr,r11,lsl #24\n"
#define FOUR_EVEN(b) TEXEL(b,"r11") "ldrb r11,[r8,r11]\n" TEXEL(b,"r6") "ldrb lr,[r9,r11]\n ldrb r6,[r8,r6]\n" \
    TEXEL(b,"r11") "ldrb r6,[r9,r6]\n ldrb r11,[r8,r11]\n" TEXEL(b,"r7") "orr lr,lr,r6,lsl #8\n ldrb r11,[r9,r11]\n ldrb r7,[r8,r7]\n" \
    "orr lr,lr,r11,lsl #16\n ldrb r7,[r9,r7]\n orr lr,lr,r7,lsl #24\n"
/* The numbers of its labels start with k. r1 may be odd halfwords: ldr can do that, ldrd cannot. */
#define LOOP(b,k,four,one,skip) \
        #k "0: subs r12,#4\n blo " #k "3f\n" \
        #k "1: ldr r10,[r1]\n ldr r11,[r1,#4]\n orrs r10,r11\n bne " #k "4f\n" TWO_Z TWO_Z four(b) "str lr,[r0],#4\n" \
        #k "2: subs r12,#4\n bhs " #k "1b\n" \
        #k "3: adds r12,#4\n beq 7b\n mov lr,r12\n movs r12,#0\n b " #k "5f\n" /* fewer than four left */ \
        #k "4: movs lr,#4\n" \
        #k "5: ldrh r10,[r1],#2\n cmp r10,r2,lsr #16\n bcs " #k "6f\n lsr r10,r2,#16\n strh r10,[r1,#-2]\n" \
        TEXEL(b,"r11") one "ldrb r11,[r9,r11]\n add r2,r3\n strb r11,[r0],#1\n subs lr,#1\n bne " #k "5b\n b " #k "2b\n" \
        #k "6: add r0,#1\n add r2,r3\n add r4,r5\n" skip "subs lr,#1\n bne " #k "5b\n b " #k "2b\n"
#define PIXELS(b,...) static void __attribute__((noinline,naked __VA_ARGS__)) pixels##b(const run *r __attribute__((unused)),const piece *p __attribute__((unused))){ \
    __asm volatile("push {r1,r4-r11,lr}\n ldm r0,{r0-r5,r8}\n" \
        "7: ldr lr,[sp]\n ldm lr!,{r6,r7,r9,r12}\n str lr,[sp]\n cmp r12,#0\n beq 9f\n bmi 8f\n" \
        LOOP(b,1,FOUR,LIT,"add r6,r7\n") \
        "8: bic r12,#0x80000000\n" LOOP(b,2,FOUR_EVEN,ROW,"") \
        "9: pop {r1,r4-r11,pc}\n"); }
#define IN_RAM ,section(".time_critical.pixels")
PIXELS(3,) PIXELS(4,IN_RAM) PIXELS(5,IN_RAM) PIXELS(6,IN_RAM) PIXELS(7,IN_RAM) PIXELS(8,) /* the others are rare */
#else
#define PIXELS(b) static void pixels##b(const run *r,const piece *p){ \
    uint32_t z=r->z,uv=r->uv,i=0; \
    for(;p->n;p++){ \
        uint32_t l=p->n&EVEN?0:p->l; \
        const uint32_t dl=p->n&EVEN?0:p->dl; \
        for(uint32_t n=p->n&~EVEN;n--;i++,z+=r->dz,uv+=r->duv,l+=dl)if(z>>16>r->zb[i]){ \
            r->zb[i]=(uint16_t)(z>>16); \
            r->d[i]=p->light[l>>27<<8|r->tex[uv>>(32-b)<<b|(uv&0xffff)>>(16-b)]]; \
        } \
    } }
PIXELS(3) PIXELS(4) PIXELS(5) PIXELS(6) PIXELS(7) PIXELS(8)
#endif
static void (*const PGFX_IN_DATA size[6])(const run *,const piece *)={pixels3,pixels4,pixels5,pixels6,pixels7,pixels8}; /* bits of the texture - 3 */
/* One piece: from l to about le. */
static inline void one_piece(piece *p,const uint8_t *light,uint32_t l,uint32_t dl,uint32_t le,unsigned n){
    const uint32_t even=(l^le)>>27?0:EVEN;
    p->l=l;p->dl=dl;p->light=even?light+(l>>27<<8):light;p->n=n|even;p[1].n=0;
}
typedef struct { const uint8_t *texel[6]; unsigned bits,levels;int16_t *values; } skin; /* values: for a lamp */
/* For 16 pixels of a row: no Z there is less than this. What is behind that is not
 * looked at pixel by pixel; near things come first, so this is about half of all. */
typedef uint16_t row_cells[W/16];
/* Light that a line has carried a little too far */
static inline float lit(float l){
    const float most=4294967040.0f;
#if defined(__ARM_ARCH_8M_MAIN__)
    __asm("vmaxnm.f32 %0,%0,%1\n vminnm.f32 %0,%0,%2":"+t"(l):"t"(0.0f),"t"(most));
    return l;
#else
    return l<0?0:l>most?most:l;
#endif
}
static inline uint32_t z_word(float w){w*=Z_SCALE;return w>4.2949e9f?0xffff0000u:w>0?(uint32_t)w:0;}
/* What g3d_fx does to a liquid or a sky at one of the exact points: u and v of a liquid go in waves, those of a sky
 * are where the line of sight meets a flat dome. */
typedef struct { const gfx_3d *g;const uint8_t *front;float time;uint32_t shift;unsigned bits;uint8_t how; } bend;
typedef struct { float u,v; } spot;
static float wave(float x){x-=2*floorf(x*0.5f);return x<1?4*x*(1-x):4*(x-1)*(x-2);} /* nearly a sine; 2 is once around */
static void __attribute__((noinline)) bent(const bend *b,spot *p,float x,float y){
    const gfx_3d *g=b->g;
    if(b->how==G3D_LIQUID){ /* 8 texels of 64, once in 128 */
        const float u=p->u;
        p->u+=8192+8192*wave(p->v*(1/65536.0f)+b->time);
        p->v+=8192+8192*wave(u*(1/65536.0f)+b->time);
        return;
    }
    float d[3],a=(x-W/2)/g->focus,c=(H/2-y)/g->focus; /* Quake takes the middle of the screen here, not that of the view */
    for(unsigned i=0;i<3;i++)d[i]=g->eye[0][i]*a+g->eye[1][i]*c+g->eye[2][i];
    const float k=378*512/sqrtf(d[0]*d[0]+9*d[1]*d[1]+d[2]*d[2]); /* 1/65536 of 128 texels */
    p->u=d[2]*k+b->time;p->v=-d[0]*k+b->time;
}
static void __attribute__((noinline)) sky(const run *r,unsigned n,const uint8_t *light,const bend *b){
    uint32_t z=r->z,uv=r->uv;
    const unsigned B=b->bits;
    for(unsigned i=0;i<n;i++,z+=r->dz,uv+=r->duv)if(z>>16>r->zb[i]){
        const uint32_t f=(uv&0xffff0000u)+(b->shift&0xffff0000u)+((uv+b->shift)&0xffff);
        uint8_t c=b->front[f>>(32-B)<<B|(f&0xffff)>>(16-B)];
        if(!c)c=r->tex[uv>>(32-B)<<B|(uv&0xffff)>>(16-B)];
        r->zb[i]=(uint16_t)(z>>16);r->d[i]=light[c];
    }
}
/* The light of an uneven wall, or one with lights near it, in a strip: exact in a few of its rows, there each few
 * pixels, and in between it goes straight. How many depends on how uneven it is, and how small it is on the screen. */
enum { PIECES=14 };
typedef struct {
    const gfx_3d *g;const g3d_flat *t;
    const g3d_spots *map; /* or NULL: only lights */
    const float *more;unsigned lights;
    float x[3],y[3];      /* where in the map, times 1/z: per pixel, per row, at 0,0 */
    float least;          /* 1/z; what is outside of the wall may be anything */
    int cell,gap;         /* pixels, as a shift; rows */
    int low,high,last;    /* cells, and the last row */
    int row[2];           /* the exact ones above and below, from the first row */
    int32_t part;         /* 1/65536 of the way to the next, for a row */
    int16_t *at[2],*values; /* 1/128; room for two rows */
} lamp;
/* What the lights near it add. In flash, as they are rare. */
static int __attribute__((noinline)) lamp_lights(const lamp *a,float X,float Y,float z){
    const g3d_flat *t=a->t;
    const float u=(t->u[2]+X*t->u[0]+Y*t->u[1])*z,v=(t->v[2]+X*t->v[0]+Y*t->v[1])*z;
    float sum=a->map?0:(t->l[2]+X*t->l[0]+Y*t->l[1])*z*(1/LIGHT_SCALE);
    for(unsigned i=0;i<a->lights;i++){
        const float *o=a->more+2+4*i,f=fabsf(u-o[0])*a->more[0],h=fabsf(v-o[1])*a->more[1],r=o[2]-(f>h?f+0.5f*h:h+0.5f*f); /* about how far, as Quake */
        if(r>0)sum+=r*32;
    }
    return (int)((sum<0?0:sum>255?255:sum)*128);
}
/* An exact row. */
static void PGFX_FAST(lamp_row)(const lamp *a,int row,int16_t *to){
    const g3d_flat *t=a->t;
    const g3d_spots *m=a->map;
    const float X=(float)(a->low<<a->cell)+0.5f,Y=(float)row+0.5f,step=(float)(1<<a->cell);
    float w=t->w[2]+X*t->w[0]+Y*t->w[1],x=a->x[2]+X*a->x[0]+Y*a->x[1],y=a->y[2]+X*a->y[0]+Y*a->y[1];
    const float dw=step*t->w[0],dx=step*a->x[0],dy=step*a->y[0],least=a->least;
    const uint8_t *q=(const uint8_t *)(m+1);
    const int wide=m?m->w:0,right=wide>1,down=m&&m->h>1?wide:0,xe=right?(wide-1)*256-1:0,ye=down?(m->h-1)*256-1:0;
    const int styles=m&&(m->styles>1||m->style[0])?m->styles:0;
    int c=a->low;
    for(;c<=a->high;c++,w+=dw,x+=dx,y+=dy){
        const float z=256/(w>least?w:least);
        int v=0;
        if(m){
            int i=(int)(x*z),j=(int)(y*z);
            i=i<0?0:i>xe?xe:i;j=j<0?0:j>ye?ye:j;
            const uint8_t *p=q+(j>>8)*wide+(i>>8);
            i&=255;j&=255;
            for(int k=0;;){
                const int e=p[0]*256+(p[right]-p[0])*i,f=p[down]*256+(p[down+right]-p[down])*i,l=(e*256+(f-e)*j)>>9;
                if(!styles){v=l;break;}
                v+=m->style[k]?(int)((uint32_t)l*a->g->fx->style[m->style[k]&(G3D_STYLES-1)]*31u>>11):l;
                if(++k>=styles)break;
                p+=wide*m->h;
            }
        }
        if(a->lights)v+=lamp_lights(a,(float)(c<<a->cell)+0.5f,Y,z*(1/256.0f));
        to[c]=(int16_t)(v<4*128?4*128:v>248*128?248*128:v);
    }
}
static void __attribute__((noinline)) lamp_of(const gfx_3d *g,const g3d_flat *t,const int16_t (*side)[G3D_STRIP],int y0,int y1,int16_t *values,lamp *a){
    int first=0,last=y1-y0-1,low=W,high=0;
    const uint32_t *more=(const uint32_t *)(const void *)t->at[t->corners];
    a->g=g;a->t=t;a->more=(const float *)(const void *)more;a->lights=t->more/4u;a->map=NULL;
    for(int i=0;i<3;i++)a->x[i]=a->y[i]=0;
    while(first<last&&side[1][first]<=side[0][first])first++;
    while(last>first&&side[1][last]<=side[0][last])last--;
    for(int i=first;i<=last;i++){
        const int l=side[0][i],r=side[1][i]-1;
        if(r<l)continue;
        if(l<low)low=l;
        if(r>high)high=r;
    }
    if(low>high)low=high=0;
    a->least=1e9f;
    for(unsigned i=0;i<t->corners;i++){ /* all of the wall lies between them */
        const float w=t->w[2]+((float)t->at[i][0]*t->w[0]+(float)t->at[i][1]*t->w[1])*(1/128.0f);
        if(w<a->least)a->least=w;
    }
    a->least*=0.5f;
    if(!(a->least>1e-6f))a->least=1e-6f;
    int cell=4,gap=8;
    if(t->more&1){
        const g3d_spots *m=a->map=scene(g,more[t->more-SPOTS]);
        const float *from=a->more+t->more-SPOTS+1;
        a->lights=(t->more-SPOTS)/4u;
        for(int i=0;i<3;i++){a->x[i]=t->u[i]*m->scale[0]+t->w[i]*from[0];a->y[i]=t->v[i]*m->scale[1]+t->w[i]*from[1];}
        /* How many of its values a pixel is, across and down: the larger one of both ends. */
        const float Y=0.5f*(float)(first+last)+(float)y0,uneven=(float)m->rough*(1.0f/UNEVEN);
        float e[2]={0,0};
        for(int k=0;k<2;k++){
            const float X=(float)(k?high:low);
            float w=t->w[2]+X*t->w[0]+Y*t->w[1];
            w=1/(w>a->least?w:a->least);
            const float x=(a->x[2]+X*a->x[0]+Y*a->x[1])*w,y=(a->y[2]+X*a->y[0]+Y*a->y[1])*w;
            for(int i=0;i<2;i++){
                const float p=fabsf(a->x[i]-x*t->w[i])*w*uneven,q=fabsf(a->y[i]-y*t->w[i])*w*uneven;
                if(p>e[i])e[i]=p;
                if(q>e[i])e[i]=q;
            }
        }
        while(cell>2&&e[0]*(float)(1<<cell)>1)cell--;
        while(gap>2&&e[1]*(float)gap>1)gap>>=1;
    }
    a->cell=cell;a->gap=gap;a->low=low>>cell;a->high=(high>>cell)+1;a->last=last;
    a->values=values;a->at[0]=values;a->at[1]=values+CELLS;
    a->row[0]=a->row[1]=-1; /* none yet */
}
/* The exact rows around this one, counted from y0. */
static void __attribute__((noinline)) lamp_to(lamp *a,int row,int y0){
    if(a->row[1]<0){lamp_row(a,y0+row,a->at[1]);a->row[0]=a->row[1]=row;a->at[0]=a->at[1];a->part=0;return;}
    int from=a->row[1],to;
    from+=(row-1-from)/a->gap*a->gap; /* some may have been hidden */
    to=from+a->gap;
    if(to+a->gap/2>a->last)to=a->last;
    int16_t *free=a->at[1]==a->values?a->values+CELLS:a->values;
    if(from==a->row[1])a->at[0]=a->at[1];
    else{a->at[0]=free;lamp_row(a,y0+from,free);free=free==a->values?a->values+CELLS:a->values;}
    a->at[1]=free;lamp_row(a,y0+to,free);
    a->row[0]=from;a->row[1]=to;a->part=65536/(to-from);
}
/* The light of n pixels from x on. */
static inline void __attribute__((always_inline)) lamp_pieces(piece *to,const lamp *a,int row,int x,int n,const uint8_t *light){
    const int cell=a->cell,wide=1<<cell;
    const int16_t *u=a->at[0]+(x>>cell),*d=a->at[1]+(x>>cell);
    const int32_t part=(row-a->row[0])*a->part;
    int v=*u+((*d-*u)*part>>16),skip=x&(wide-1);
    piece *p=to;
    uint32_t before=0;
    const uint8_t *now=NULL;
    for(;;){
        u++;d++;
        const int next=*u+((*d-*u)*part>>16),m=n<wide-skip?n:wide-skip;
        const uint32_t dl=(uint32_t)(next-v)<<(17-cell),l=((uint32_t)v<<17)+(uint32_t)skip*dl,le=l+(uint32_t)(m-1)*dl;
        if((l^le)>>27){p=to++;p->l=l;p->dl=dl;p->light=light;p->n=before=(uint32_t)m;now=NULL;}
        else{
            const uint8_t *r=light+(l>>27<<8);
            if(r==now)p->n=before+=(uint32_t)m;
            else{p=to++;p->light=now=r;p->n=before=(uint32_t)m|EVEN;}
        }
        n-=m;
        if(!n)break;
        skip=0;v=next;
    }
    to->n=0;
}
/* Where each row starts and ends: the edges that go up, and down. */
static inline void __attribute__((always_inline)) edges(const g3d_flat *t,int16_t (*side)[G3D_STRIP],int y0,int y1){
    const uint16_t *a=t->at[t->corners-1];
    for(unsigned i=0;i<t->corners;i++){
        const uint16_t *b=t->at[i],*top=a,*low=b;
        int down=b[1]>a[1];
        if(!down){top=b;low=a;}
        a=b;
        int from=(top[1]+63)>>7,to=(low[1]+63)>>7; /* rows with their middle between them */
        if(from<y0)from=y0;
        if(to>y1)to=y1;
        if(from>=to)continue;
        float step=((float)low[0]-(float)top[0])/((float)low[1]-(float)top[1]),x=((float)top[0]+((float)(from*128+64)-(float)top[1])*step)*(1/128.0f);
        for(;from<to;from++,x+=step)side[down][from-y0]=(int16_t)next_to(x);
    }
}
/* What of a row may be seen, from *x on: how many pixels. And the cells that it fills. wy: 1/z at the left edge of the screen. */
static inline int __attribute__((always_inline)) open_part(uint16_t *cell,int *x,int end,float wy,float wx,uint32_t dz){
    uint16_t *c0=cell+(*x>>4),*c1=cell+((end-1)>>4);
    const float w=wy+(float)*x*wx,other=wy+(float)(end-1)*wx;
    const uint32_t high=(z_word(w>other?w:other)>>16)+1;
    while(c0<=c1&&high<=*c0)c0++;
    if(c0>c1)return 0;
    while(high<=*c1)c1--;
    int from=(int)(c0-cell)*16,to=(int)(c1-cell)*16+16;
    if(from>*x)*x=from;
    if(to<end)end=to;
    c0=cell+((*x+15)>>4);c1=cell+(end>>4);
    if(c0<c1){
        uint32_t z=z_word(wy+(float)((c0-cell)*16)*wx);
        if((int32_t)dz<0)z+=15*dz;
        for(;c0<c1;c0++,z+=16*dz)if(z>>16>*c0+1u)*c0=(uint16_t)((z>>16)-1); /* 1: rounding */
    }
    return end-*x;
}
static void PGFX_FAST(rows)(const gfx_3d *lamps,const g3d_flat *t,const skin *k,const uint8_t *light,uint8_t *px,uint16_t *zbuf,row_cells *cells,int y0,int y1){
    int16_t side[2][G3D_STRIP]={{0}};
    edges(t,side,y0,y1);
    lamp a;
    a.t=NULL;
    piece pieces[PIECES];
    const float wx=t->w[0],ux=t->u[0],vx=t->v[0],lx=t->l[0];
    float m=(float)y0+0.5f; /* and these at the left edge of the screen */
    float wy=t->w[2]+m*t->w[1]+0.5f*wx,uy=t->u[2]+m*t->u[1]+0.5f*ux,vy=t->v[2]+m*t->v[1]+0.5f*vx,ly=t->l[2]+m*t->l[1]+0.5f*lx;
    /* The next exact point is so far on that a line to it is less than a texel wrong: 16 pixels, or more if all of it
     * is at about the same distance, as a floor is. */
    const float steep=512*fabsf(wx);
    run now;
    now.dz=(uint32_t)(int32_t)(wx*Z_SCALE);
    for(int row=0;row<y1-y0;row++,px+=W,zbuf+=W,wy+=t->w[1],uy+=t->u[1],vy+=t->v[1],ly+=t->l[1]){
        int x=side[0][row];
        if(side[1][row]<=x)continue;
        int n=open_part(cells[row],&x,side[1][row],wy,wx,now.dz);
        if(!n)continue;
        if(lamps){
            if(!a.t)lamp_of(lamps,t,(const int16_t (*)[G3D_STRIP])side,y0,y1,k->values,&a); /* only if it is not hidden */
            if(row>a.row[1])lamp_to(&a,row,y0);
        }
        now.d=px+x;now.zb=zbuf+x;
        const float half=0.5f*(float)(n-1),turn=half*wx,mx=(float)x+half,mw=wy+mx*wx,far=mw-fabsf(turn);
        const int end=x+n,most=far>16*steep?lamps?8<<a.cell:128:far>4*steep?lamps&&a.cell<3?32:64:far>steep?32:16;
        float w,u,v,l=0,z;
        int32_t us,vs,dl;
        uint32_t ls=0,le=0;
        int last;
        unsigned level=0;
        if(n<=SPAN&&fabsf(turn)*12<mw){
            /* Short, and at about the same distance: one exact point in the middle, and the
             * slopes there. That is as good as a line between two exact points. */
            z=1/mw;u=(uy+mx*ux)*z;v=(vy+mx*vx)*z;
            const float du=(ux-u*wx)*z,dv=(vx-v*wx)*z;
            now.z=z_word(mw-turn);
            now.uv=((uint32_t)(int32_t)(v-half*dv)<<16)+((uint32_t)(int32_t)(u-half*du)&0xffff);
            now.duv=((uint32_t)(int32_t)dv<<16)+(uint32_t)(int32_t)du;
            float r=t->fold*z*z*z;
            while(r>2&&level+1<k->levels){r*=0.25f;level++;}
            l=(ly+mx*lx)*z;
            const float dm=(lx-l*wx)*z;
            ls=(uint32_t)lit(l-half*dm);le=(uint32_t)lit(l+half*dm);
            dl=(int32_t)dm;
            if(dl>0?ls>le:ls<le)dl=0; /* it was cut off at an end */
            last=1;
            goto draw;
        }
        w=wy+(float)x*wx;u=uy+(float)x*ux;v=vy+(float)x*vx;z=1/w;
        us=(int32_t)(u*z);vs=(int32_t)(v*z);
        if(!lamps){l=ly+(float)x*lx;ls=(uint32_t)lit(l*z);}
        for(;;){
            now.z=z_word(w);
            now.uv=((uint32_t)vs<<16)+((uint32_t)us&0xffff);
            float r=t->fold*z*z*z;
            for(level=0;r>2&&level+1<k->levels;level++)r*=0.25f;
            int to=(x+most+7)&~15;
            last=to+4>=end; /* then the exact point is the last pixel; it is always inside */
            if(last)to=end;
            n=to-x;
            const float s=(float)(n-last),q=n>last?1/s:0;
            w+=wx*s;u+=ux*s;v+=vx*s;
            z=1/w;
            const int32_t ue=(int32_t)(u*z),ve=(int32_t)(v*z);
            now.duv=((uint32_t)(int32_t)((float)(int32_t)((uint32_t)ve-(uint32_t)vs)*q)<<16)+(uint32_t)(int32_t)((float)(int32_t)((uint32_t)ue-(uint32_t)us)*q);
            us=ue;vs=ve;
            if(!lamps){l+=lx*s;le=(uint32_t)lit(l*z);dl=(int32_t)((float)(int32_t)(le-ls)*q);}
        draw:
            now.tex=k->texel[level];
            if(lamps)lamp_pieces(pieces,&a,row,x,n,light);
            else one_piece(pieces,light,ls,(uint32_t)dl,le,(unsigned)n);
            size[k->bits-level-3](&now,pieces);
            if(last)break;
            x+=n;now.d+=n;now.zb+=n;ls=le;
        }
    }
}
/* The same for a liquid or a sky: an exact point each 8 pixels. In flash: there are few of them, and no room for it. */
static void __attribute__((noinline)) rows_fx(const gfx_3d *g,const g3d_flat *t,const skin *k,const uint8_t *front,const uint8_t *light,uint8_t *px,uint16_t *zbuf,row_cells *cells,int y0,int y1){
    enum { STEP=SPAN/2 };
    const unsigned how=g->textures[t->texture].how;
    bend b;
    b.g=g;b.how=(uint8_t)how;
    b.time=how==G3D_SKY?(float)(g->fx->now%16000)*(65536/16000.0f):(float)(g->fx->now%6400)*(1/3200.0f);
    b.front=front;b.bits=k->bits;b.shift=(uint32_t)b.time&0xffff;b.shift|=b.shift<<16;
    int16_t side[2][G3D_STRIP]={{0}};
    edges(t,side,y0,y1);
    piece p1[2];
    run now;
    now.dz=(uint32_t)(int32_t)(t->w[0]*Z_SCALE);
    for(int y=y0;y<y1;y++,px+=W,zbuf+=W){
        const float Y=(float)y+0.5f,wy=t->w[2]+Y*t->w[1]+0.5f*t->w[0];
        int x=side[0][y-y0],n=side[1][y-y0]-x;
        if(n<=0||!(n=open_part(cells[y-y0],&x,x+n,wy,t->w[0],now.dz)))continue;
        spot at={0,0};
        uint32_t ls=0;
        float z=0;
        for(int first=1,s=0;;first=0){ /* s: from the exact point before to this one */
            const float X=(float)(x+s)+0.5f,w=wy+(float)(x+s)*t->w[0],z0=z;
            z=1/w;
            const spot from=at;
            at.u=(t->u[2]+X*t->u[0]+Y*t->u[1])*z;at.v=(t->v[2]+X*t->v[0]+Y*t->v[1])*z;
            bent(&b,&at,X,Y);
            const uint32_t le=(uint32_t)lit((t->l[2]+X*t->l[0]+Y*t->l[1])*z);
            if(!first){
                const int all=n<=STEP,m=all?n:STEP;
                const float q=s?1/(float)s:0;
                float r=t->fold*z0*z0*z0;
                unsigned level=0;
                while(r>2&&level+1<k->levels){r*=0.25f;level++;}
                now.d=px+x;now.zb=zbuf+x;now.tex=k->texel[level];
                now.z=z_word(wy+(float)x*t->w[0]);
                now.uv=((uint32_t)(int32_t)from.v<<16)+((uint32_t)(int32_t)from.u&0xffff);
                now.duv=((uint32_t)(int32_t)((at.v-from.v)*q)<<16)+(uint32_t)(int32_t)((at.u-from.u)*q);
                one_piece(p1,light,ls,(uint32_t)(int32_t)((float)(int32_t)(le-ls)*q),le,(unsigned)m);
                if(how==G3D_SKY)sky(&now,(unsigned)m,light+(ls>>27<<8),&b);
                else size[k->bits-level-3](&now,p1);
                if(all)break;
                x+=m;n-=m;
            }
            ls=le;s=n<=STEP?n-1:STEP;
        }
    }
}
static void points(vec *to,const g3d_point *p,unsigned n,float m[3][3],const float *t){
    for(;n--;p++,to++){
        float x=p->x,y=p->y,z=p->z;
        to->x=t[0]+x*m[0][0]+y*m[0][1]+z*m[0][2];
        to->y=t[1]+x*m[1][0]+y*m[1][1]+z*m[1][2];
        to->z=t[2]+x*m[2][0]+y*m[2][1]+z*m[2][2];
    }
}
/* ---- the light on a thing: of the floor below it, as in Quake */
/* That of a wall at the point on it that is above or below p. */
static int light_there(const gfx_3d *g,const g3d_wall *w,const float *p){
    const float *n=w->plane,at[3]={p[0],-(n[0]*p[0]+n[2]*p[2]+n[3])/n[1],p[2]};
    const uint8_t *style=g->fx->style;
    if(w->style!=G3D_MAPPED){
        const float l=w->light[0]*at[0]+w->light[1]*at[1]+w->light[2]*at[2]+w->light[3];
        return (int)(l*(1+(float)w->share*(1/255.0f)*((float)style[w->style&(G3D_STYLES-1)]*(1/66.0f)-1)));
    }
    const g3d_spots *m=spots(w);
    int c[2];
    for(unsigned k=0;k<2;k++){
        const float *a=k?w->t:w->s,most=(float)(k?m->h:m->w)-1,x=(a[0]*at[0]+a[1]*at[1]+a[2]*at[2]+a[3])*m->scale[k]+m->from[k];
        c[k]=(int)(x>0?x<most?x:most:0);
    }
    const uint8_t *b=(const uint8_t *)(m+1)+c[1]*m->w+c[0];
    unsigned sum=0;
    for(unsigned k=0;k<m->styles;k++,b+=m->w*m->h)sum+=m->style[k]?*b*style[m->style[k]&(G3D_STYLES-1)]/66u:*b;
    return (int)sum;
}
/* Is a point of its plane, seen from above, inside the wall? A little outside too: the next one has nearly the same light. */
static int below(const g3d_wall *w,float x,float z){
    unsigned out=0;
    x*=256;z*=256;
    for(unsigned i=0,j=w->corners-1u;i<w->corners;j=i++){
        const float ax=w->at[j][0],az=w->at[j][2],bx=(float)w->at[i][0]-ax,bz=(float)w->at[i][2]-az,c=bx*(z-az)-bz*(x-ax),a=2*(fabsf(bx)+fabsf(bz));
        out|=(c>a)|(c<-a)<<1;
    }
    return out<3;
}
/* The first wall straight down from there, or 0xffff. */
static unsigned __attribute__((noinline)) floor_below(const gfx_3d *g,const float *p){
    const g3d_map *m=g->map;
    const g3d_node *node=scene(g,m->node_at);
    const uint16_t *order=scene(g,m->order_at);
    struct { float middle,low; int16_t node,side; } todo[24];
    const float x=p[0]*32,z=p[2]*32;
    float top=p[1]*32,low=top-2048;
    unsigned n=0;
    for(int i=0;;){
        while(i>=0){
            const g3d_node *o=&node[i];
            const float d=o->plane[0]*x+o->plane[2]*z-o->plane[3],a=d+o->plane[1]*top,b=d+o->plane[1]*low;
            const int side=a<0;
            if(side!=(b<0)&&n<24){
                todo[n].low=low;low=top+(low-top)*a/(a-b);
                todo[n].middle=low;todo[n].node=(int16_t)i;todo[n++].side=(int16_t)side;
            }
            i=o->child[side];
        }
        if(!n)return 0xffff;
        const g3d_node *o=&node[todo[--n].node];
        const uint16_t *w=order+o->first;
        for(unsigned k=(unsigned)o->walls[0]+o->walls[1];k--;w++)if(*w<*g->world){
            const g3d_wall *f=scene(g,g->world[1+*w]);
            if(!g->textures[f->texture].how&&(f->plane[1]>0.01f||f->plane[1]<-0.01f)&&below(f,p[0],p[2]))return *w;
        }
        top=todo[n].middle;low=todo[n].low;i=o->child[!todo[n].side];
    }
}
/* As in Quake: the light from all around, and times 256 what is added on the side of the light. */
static unsigned shades(float l,float more){
    const int a=l+more>128?128:(int)(l+more),b=l>192-(float)a?192-a:(int)l;
    return (unsigned)a|(unsigned)b<<8;
}
static unsigned __attribute__((noinline)) light_of(const gfx_3d *g,unsigned number,int held){
    if(!g->map||!g->fx)return shades(128,0);
    g3d_below *b=&below_memory(g)[number];
    float p[3],more=0;
    for(unsigned i=0;i<3;i++)p[i]=held?g->from[i]:(float)b->at[i]*(1/256.0f);
    if(held||!(b->known&1)){b->wall=(uint16_t)floor_below(g,p);b->known|=1;}
    int l=b->wall<*g->world?light_there(g,scene(g,g->world[1+b->wall]),p):0;
    if(l<(held?24:0))l=held?24:0;
    for(unsigned i=0;i<g->fx->lights&&i<G3D_LIGHTS;i++){
        float away=0;
        for(unsigned j=0;j<3;j++){const float d=g->fx->light[i].at[j]-p[j];away+=d*d;}
        const float r=g->fx->light[i].radius-sqrtf(away);
        if(r>0)more+=r*32;
    }
    return shades((float)l,more);
}
enum { SEEN=0, BEHIND=1, OUTSIDE=2, CUTS=48 /* so many triangles of a thing can be cut */ };
#define THING_NEAR (5/32.0f) /* as Quake */
/* A point of a thing that is z ahead: where it is on the screen. */
static inline unsigned place_spot(const gfx_3d *g,g3d_spot *o,float x,float y,float z,int held){
    float w=1/z,k=g->focus*16*w,sx=x*k,sy=y*k;
    if(!(sx>-15000&&sx<15000&&sy>-15000&&sy<15000))return OUTSIDE;
    o->x=(int16_t)((int)(sx+16384.5f)-16384+8*W);o->y=(int16_t)((int)(16384.5f+16*g->half-sy)-16384);
    w*=Z_SCALE/65536;
    o->z=(uint16_t)(held?w*0.25f+48000:w); /* in front of all walls but the nearest */
    return SEEN;
}
/* A triangle that goes on behind the eye, such as the end of a weapon that kicks: the part ahead of it, one or two
 * triangles with new points, from spot[*points] on. In flash, as it is rare. */
static unsigned __attribute__((noinline)) cut_off(const gfx_3d *g,g3d_spot *spot,unsigned *points,const uint8_t *p,const uint16_t *tri,const float r[3][3],const float *t,int held,uint16_t to[2][3]){
    float at[3][3];
    unsigned n=0,first=*points;
    uint16_t part[4];
    for(unsigned i=0;i<3;i++)for(unsigned j=0;j<3;j++){const uint8_t *q=p+4u*tri[i];at[i][j]=t[j]+r[j][0]*q[0]+r[j][1]*q[1]+r[j][2]*q[2];}
    for(unsigned i=0,k=2;i<3;k=i++){
        const float a=at[k][2]-THING_NEAR,b=at[i][2]-THING_NEAR;
        if((a<0)!=(b<0)){
            const g3d_spot *A=&spot[tri[k]],*B=&spot[tri[i]];
            g3d_spot *o=&spot[first];
            const float f=a/(a-b);
            if(place_spot(g,o,at[k][0]+f*(at[i][0]-at[k][0]),at[k][1]+f*(at[i][1]-at[k][1]),THING_NEAR,held)!=SEEN)return 0;
            o->u=(uint16_t)((float)A->u+f*((float)B->u-(float)A->u));o->v=(uint16_t)((float)A->v+f*((float)B->v-(float)A->v));
            o->light=(uint8_t)((float)A->light+f*((float)B->light-(float)A->light));o->zero=SEEN;
            part[n++]=(uint16_t)first++;
        }
        if(b>=0){if(spot[tri[i]].zero!=SEEN)return 0;part[n++]=tri[i];}
    }
    if(n<3)return 0;
    *points=first;
    for(unsigned i=0;i<n-2;i++){to[i][0]=part[0];to[i][1]=part[i+1];to[i][2]=part[i+2];}
    return n-2;
}
/* A triangle for the list, if it is seen from the front and somewhere on the screen. */
static inline uint32_t *front(const g3d_spot *spot,const uint16_t *tri,uint32_t *next){
    const g3d_spot *A=&spot[tri[0]],*B=&spot[tri[1]],*C=&spot[tri[2]];
    if((B->x-A->x)*(C->y-A->y)-(C->x-A->x)*(B->y-A->y)<=0)return next; /* from behind */
    int y0=A->y<B->y?A->y:B->y,y1=A->y>B->y?A->y:B->y,x0=A->x<B->x?A->x:B->x,x1=A->x>B->x?A->x:B->x;
    if(C->y<y0)y0=C->y;
    if(C->y>y1)y1=C->y;
    if(C->x<x0)x0=C->x;
    if(C->x>x1)x1=C->x;
    y0=(y0+7)>>4;y1=(y1+7)>>4; /* rows with their middle in it */
    if(y0<0)y0=0;
    if(y1>H)y1=H;
    if(y0>=y1||(x0+7)>>4>=(x1+7)>>4||x1<=8||x0>=16*W-8)return next;
    y0/=G3D_STRIP;y1=(y1-1)/G3D_STRIP;
    *next++=(uint32_t)tri[0]|(uint32_t)tri[1]<<9|(uint32_t)tri[2]<<18|(uint32_t)y0<<27|(uint32_t)(y1>y0)<<31;
    return next;
}
/* The corners of one thing: where on the screen, and which triangles are seen from the front. */
static void thing(gfx_3d *g,const uint16_t *a,g3d_shown *to){
    const float focus=g->focus;
    to->tris=0;to->held=0;
    if(a[1]>=g->models[0])return;
    const g3d_model *m=scene(g,g->models[1+a[1]]);
    if(a[2]>=m->frames)return;
    const uint16_t *uv=(const uint16_t *)(const void *)(m+1),*tri=uv+2*m->points;
    const uint8_t *p=(const uint8_t *)(tri+4*m->tris)+4u*m->points*a[2],*const frame=p;
    const int held=a[3]&G3D_HELD;
    const unsigned light=a[3]&G3D_LOOK?light_of(g,a[3]&255u,held):shades((float)(a[3]&255u),0);
    float place[3],away=0;
    for(unsigned i=0;i<3;i++){place[i]=held?(float)(int16_t)a[4+i]*(1/2048.0f):(float)(int16_t)a[4+i]*(1/256.0f)-g->from[i];away+=place[i]*place[i];}
    const unsigned cuts=away<16&&m->points+2*CUTS<=G3D_POINTS?CUTS:0; /* near enough to go on behind the eye */
    uint32_t size=(m->points+2*cuts)*sizeof(g3d_spot)+4u*(m->tris+cuts),at=__atomic_load_n(&g->shown_end,__ATOMIC_RELAXED);
    uint8_t *mine=NULL;
    while(at+size<=g->shown_size)if(__atomic_compare_exchange_n(&g->shown_end,&at,at+size,0,__ATOMIC_RELAXED,__ATOMIC_RELAXED)){mine=g->flats+at;break;}
    if(!mine&&g->large_size>=RESERVED){ /* slower, but the thing is there */
        at=__atomic_fetch_add(&g->room_end,size,__ATOMIC_RELAXED);
        if(at+size<=G3D_ROOM)mine=room_memory(g)+at;
    }
    if(!mine){__atomic_fetch_add(&g->dropped,1,__ATOMIC_RELAXED);return;}
    g3d_spot *spot=(g3d_spot *)(void *)mine;
    uint32_t *seen=(uint32_t *)(void *)(spot+m->points+2*cuts);
    to->spot=spot;to->tri=seen;to->texture=m->texture;to->held=held!=0;
    float r[3][3],t[3],lamp[3]; /* lamp: which way the light comes from, as the thing sees it: always the same in the level */
    g3d_place o;
    float own[3][3];
    o.yaw=a[7];o.pitch=a[8];o.roll=a[9];
    turn(own,&o);
    for(unsigned i=0;i<3;i++){
        if(held){
            for(unsigned j=0;j<3;j++)r[i][j]=own[j][i];
            t[i]=place[i];lamp[i]=own[i][0]*g->eye[0][2]+own[i][1]*g->eye[1][2]+own[i][2]*g->eye[2][2];
        }else{
            const float *e=g->eye[i];
            lamp[i]=own[i][2];
            t[i]=e[0]*place[0]+e[1]*place[1]+e[2]*place[2];
            for(unsigned j=0;j<3;j++)r[i][j]=e[0]*own[j][0]+e[1]*own[j][1]+e[2]*own[j][2];
        }
    }
    const float far=held?0.4f:t[2]<1?1:t[2],fold=m->fine/(focus*focus)*far*far;
    const g3d_texture *x=&g->textures[m->texture];
    float f=fold;
    for(to->level=0;f>2&&to->level+1<x->levels;to->level++)f*=0.25f;
    for(unsigned i=0;i<3;i++){
        t[i]+=r[i][0]*m->from[0]+r[i][1]*m->from[1]+r[i][2]*m->from[2];
        for(unsigned j=0;j<3;j++)r[i][j]*=m->size[j];
    }
    const float all=(float)(light&255),side=(float)(light>>8)*(1/127.0f);
    for(unsigned i=0;i<m->points;i++,p+=4,uv+=2,spot++){
        float X=p[0],Y=p[1],Z=p[2],z=t[2]+r[2][0]*X+r[2][1]*Y+r[2][2]*Z;
        float shade=0;
        if(p[3]<G3D_NORMALS){const int8_t *q=normals[p[3]];shade=(float)q[0]*lamp[0]+(float)q[1]*lamp[1]+(float)q[2]*lamp[2];}
        const unsigned b=(unsigned)(shade>0?all+side*shade:all);
        spot->u=uv[0];spot->v=uv[1];spot->light=(uint8_t)(b<4?4:b>247?247:b);
        spot->zero=(uint8_t)(z<THING_NEAR?BEHIND:place_spot(g,spot,t[0]+r[0][0]*X+r[0][1]*Y+r[0][2]*Z,t[1]+r[1][0]*X+r[1][1]*Y+r[1][2]*Z,z,held));
    }
    spot=(g3d_spot *)(void *)mine;
    uint32_t *next=seen;
    unsigned points=m->points;
    for(unsigned i=0;i<m->tris;i++,tri+=4){
        const unsigned zero=spot[tri[0]].zero|spot[tri[1]].zero|spot[tri[2]].zero;
        if(!zero){next=front(spot,tri,next);continue;}
        uint16_t part[2][3];
        if(zero&BEHIND&&points+2<=m->points+2*cuts)for(unsigned j=cut_off(g,spot,&points,frame,tri,r,t,held,part);j--;)next=front(spot,part[j],next);
    }
    to->tris=(uint16_t)(next-seen);
}
/* A core's part of the things. */
static void __attribute__((noinline)) some_things(gfx_3d *g,gfx_surface *s){
    const uint16_t *list=(const uint16_t *)(const void *)(memory(s)+LIST_AT);
    for(;;){
        uint32_t i=__atomic_fetch_add(&g->thing,1,__ATOMIC_ACQ_REL);
        if(i>=g->things)return;
        thing(g,list+g->thing_at[i],&g->shown[i]);
        __atomic_fetch_add(&g->things_done,1,__ATOMIC_ACQ_REL);
    }
}
/* Near ones first, so that less is drawn that is covered later. */
static void __attribute__((noinline)) sort(gfx_3d *g,const uint16_t *slot,const uint16_t *end){
    uint16_t at[256]={0};
    unsigned n=0;
    g->order=(uint16_t *)(void *)(g->flats+g->flats_end);
    for(const uint16_t *i=slot;i<end;i++)if(*i!=NOTHING)at[((const g3d_flat *)(const void *)(g->flats+4u**i))->near]++;
    for(unsigned i=256;i--;){unsigned c=at[i];at[i]=(uint16_t)n;n+=c;}
    for(const uint16_t *i=slot;i<end;i++)if(*i!=NOTHING)g->order[at[((const g3d_flat *)(const void *)(g->flats+4u**i))->near]++]=*i;
}
/* The rows y0 to y0+15 of a thing. px and zbuf: the first of them. Its triangles are small, so
 * that texture and light can go straight across. */
static void PGFX_FAST(patches)(const g3d_shown *o,const uint8_t *tex,unsigned bits,const uint8_t *light,uint8_t *px,uint16_t *zbuf,int y0){
    const unsigned strip=(unsigned)y0/G3D_STRIP;
    run now;
    piece p1[2];
    now.tex=tex;
    for(const uint32_t *next=o->tri,*end=next+o->tris;next<end;){
        const uint32_t tri=*next++;
        const unsigned from=tri>>27&15;
        if(from>strip||(from<strip&&!(tri>>31)))continue;
        const g3d_spot *p[3]={&o->spot[tri&511],&o->spot[tri>>9&511],&o->spot[tri>>18&511]};
        int16_t side[2][G3D_STRIP];
        int top=y0+G3D_STRIP,low=y0;
        const g3d_spot *a=p[2];
        for(unsigned i=0;i<3;i++){
            const g3d_spot *b=p[i],*u=a,*d=b;
            const int down=b->y>a->y;
            if(!down){u=b;d=a;}
            a=b;
            int r=(u->y+7)>>4,to=(d->y+7)>>4;
            if(r<y0)r=y0;
            if(to>y0+G3D_STRIP)to=y0+G3D_STRIP;
            if(r>=to)continue;
            if(r<top)top=r;
            if(to>low)low=to;
            float step=(float)(d->x-u->x)/(float)(d->y-u->y),x=((float)u->x+(float)(r*16+8-u->y)*step)*(1/16.0f);
            for(;r<to;r++,x+=step)side[down][r-y0]=(int16_t)next_to(x);
        }
        if(top>=low)continue;
        a=p[0];
        const int x1=p[1]->x-a->x,y1=p[1]->y-a->y,x2=p[2]->x-a->x,y2=p[2]->y-a->y;
        const float k=16/(float)(x1*y2-x2*y1),ax=(float)y2*k,bx=(float)y1*k,ay=(float)x2*k,by=(float)x1*k;
        const float left=0.5f-(float)a->x*(1/16.0f),above=(float)top+0.5f-(float)a->y*(1/16.0f);
#define SLOPES(f,scale) const float f##1=(float)(p[1]->f-a->f)*(scale),f##2=(float)(p[2]->f-a->f)*(scale),f##x=f##1*ax-f##2*bx,f##y=f##2*by-f##1*ay; \
        float f##0=(float)a->f*(scale)+left*f##x+above*f##y;
        SLOPES(z,65536.0f) SLOPES(u,1) SLOPES(v,1) SLOPES(light,16777216.0f)
        now.dz=(uint32_t)(int32_t)zx;now.duv=((uint32_t)(int32_t)vx<<16)+(uint32_t)(int32_t)ux;
        const uint32_t dl=(uint32_t)(int32_t)lightx;
        for(;top<low;top++,z0+=zy,u0+=uy,v0+=vy,light0+=lighty){
            int x=side[0][top-y0],n=side[1][top-y0];
            if(x<0)x=0;
            if(n>W)n=W;
            n-=x;
            if(n<=0)continue;
            const unsigned at=(unsigned)(top-y0)*W+(unsigned)x;
            const float fx=(float)x;
            now.d=px+at;now.zb=zbuf+at;
            now.z=(uint32_t)(z0+fx*zx);
            now.uv=((uint32_t)(int32_t)(v0+fx*vx)<<16)+((uint32_t)(int32_t)(u0+fx*ux)&0xffff);
            const uint32_t l=(uint32_t)lit(light0+fx*lightx);
            one_piece(p1,light,l,dl,l+(uint32_t)(n-1)*dl,(unsigned)n);
            size[bits-3](&now,p1);
        }
    }
}
static void PGFX_FAST_S(things)(gfx_3d *g,gfx_surface *s,const uint8_t *light,uint8_t *px,uint16_t *zbuf,int y,int held){
    const kept *here=g->kept;
    const uint8_t *blocks=memory(s)+BLOCKS_AT;
    for(unsigned i=0;i<g->things;i++){
            const g3d_shown *o=&g->shown[i];
            if(!o->tris||o->held!=held)continue;
            const g3d_texture *x=&g->textures[o->texture];
            const uint8_t *p=scene(g,x->at);
            for(unsigned j=0;j<o->level;j++)p+=1u<<2*(x->bits-j);
            if(here&&here->at[o->texture][o->level])p=blocks+(here->at[o->texture][o->level]-1u)*BLOCK;
            patches(o,p,(unsigned)x->bits-o->level,light,px,zbuf,y);
    }
}
/* The kinds of bursts, as in Quake; its units, 32 to one of ours. */
typedef struct { float spread,speed,grow,grow_up,fall,life,life_more,rate;const uint8_t *ramp;uint8_t steps,from; } burst_kind;
static const uint8_t ramp1[]={0x6f,0x6d,0x6b,0x69,0x67,0x65,0x63,0x61},ramp2[]={0x6f,0x6e,0x6d,0x6c,0x6b,0x6a,0x68,0x66},ramp3[]={0x6d,0x6b,6,5,4,3};
enum { DOTS=1500 }; /* in a picture */
enum { SPRAY, BOOM, BOOM2, BLOB, BLOB2, COLORS, LAVA, TELEPORT, FIRE, SMOKE, BLOOD, TRACER, VOOR, KINDS };
static const burst_kind kinds[KINDS]={ /* grow: its speed changes by e to this in a second */
    [SPRAY]={8,0,0,0,40,0.03f,0.4f,0,NULL,8,0},[BOOM]={16,256,4,4,40,5,0,10,ramp1,8,0},[BOOM2]={16,256,-1,-1,40,5,0,15,ramp2,8,0},
    [BLOB]={16,256,4,4,40,1,0.4f,0,NULL,6,0},[BLOB2]={16,256,-4,0,40,1,0.4f,0,NULL,6,0},[COLORS]={16,256,4,4,40,0.3f,0,0,NULL,8,0},
    [LAVA]={4,0,0,0,40,2,0.6f,0,NULL,8,0},[TELEPORT]={2,0,0,0,40,0.2f,0.14f,0,NULL,8,0},
    [FIRE]={3,0,0,0,-40,2,0,5,ramp3,6,0},[SMOKE]={3,0,0,0,-40,2,0,5,ramp3,6,2},[BLOOD]={3,0,0,0,40,2,0,0,NULL,4,0},
    [TRACER]={0,0,0,0,0,0.5f,0,0,NULL,1,0},[VOOR]={8,0,0,0,0,0.3f,0,0,NULL,4,0}};
static float grown(float k,float t){return k==0?t:(expf(k*t)-1)/k;}
static inline float some(uint32_t bits){return (float)(int)(bits&255)*(2/255.0f)-1;} /* -1 to 1 */
static uint32_t shuffled(uint32_t x){x^=x>>16;x*=0x85ebca6bu;x^=x>>13;x*=0xc2b2ae35u;return x^x>>16;}
/* The dots of all bursts, and the pictures of the list, on the screen. */
static void __attribute__((noinline)) moving(gfx_3d *g,const uint16_t *list){
    const g3d_fx *fx=g->fx;
    const float focus=g->focus,*from=g->from;
    float (*e)[3]=g->eye;
    g->shown_end=(g->shown_end+7)&~7u;
    g3d_sprite *q=(g3d_sprite *)(void *)(g->flats+g->shown_end);
    for(unsigned i=0;g->pictures&&i<g->listed;i++){
        const unsigned c=list[i];
        if(c==G3D_THING)i+=G3D_THING_SIZE-1;
        else if(c==G3D_MOVE)i+=3;
        if(c!=G3D_PICTURE||i+4>=g->listed)continue;
        const unsigned number=list[i+1];
        float p[3],at[3];
        for(unsigned j=0;j<3;j++)p[j]=(float)(int16_t)list[i+2+j]*(1/256.0f)-from[j];
        i+=4;
        for(unsigned j=0;j<3;j++)at[j]=e[j][0]*p[0]+e[j][1]*p[1]+e[j][2]*p[2];
        if(number>=*g->pictures||at[2]<0.25f)continue;
        if(g->shown_end+sizeof *q>g->flats_size){g->dropped++;break;}
        const g3d_picture *o=scene(g,g->pictures[1+number]);
        const float w=1/at[2];
        q->p=o;q->scale=focus*w*(1/32.0f);q->x=W/2+at[0]*focus*w+(float)o->left*q->scale;q->y=g->half-at[1]*focus*w-(float)o->up*q->scale;
        q->z=(uint16_t)(w*(Z_SCALE/65536));q++;g->sprites++;g->shown_end+=sizeof *q;
    }
    g->shown_end=(g->shown_end+7)&~7u;
    g->sprite=q-g->sprites;
    if(!fx)return;
    g3d_dot *d=(g3d_dot *)(void *)(g->flats+g->shown_end),*const start=d;
    const g3d_dot *end=(const g3d_dot *)(const void *)(g->flats+(g->flats_size&~7u));
    if(end>d+DOTS)end=d+DOTS; /* the textures need that memory too */
    for(unsigned i=0;i<fx->bursts&&i<G3D_BURSTS;i++){
        const g3d_burst *b=&fx->burst[(fx->first+i)%G3D_BURSTS];
        const float t=(float)(int32_t)(fx->now-b->born)*0.001f;
        if(b->kind>=KINDS||t<0||t>5||!b->count||b->count>1024)continue;
        const burst_kind *k=&kinds[b->kind];
        if(t>k->life+k->life_more||(k->ramp&&t*k->rate>k->steps))continue;
        const float side=grown(k->grow,t)*(1/32.0f),up=grown(k->grow_up,t)*(1/32.0f),fall=-k->fall*0.5f*t*t*(1/32.0f),spread=k->spread*(1/32.0f),each=1/(float)b->count;
        const int trail=b->kind>=FIRE;
        float at[3],to[3];
        for(unsigned j=0;j<3;j++){at[j]=b->at[j]*(1/256.0f)-from[j];to[j]=b->to[j]*(1/256.0f);if(trail)to[j]-=b->at[j]*(1/256.0f);}
        for(unsigned n=0;n<b->count&&d<end;n++){
            const uint32_t r=shuffled(b->seed*7919u+n),v=shuffled(r+n);
            unsigned c=v>>24;
            if(t>k->life+k->life_more*(float)(r>>24)*(1/255.0f))continue;
            if(k->ramp){
                c=(unsigned)((float)((c&3)+k->from)+t*k->rate);
                if(c>=k->steps)continue;
                c=k->ramp[c];
            }else c=b->color+c%k->steps;
            float p[3]={at[0]+spread*some(r),at[1]+spread*some(r>>8)+fall,at[2]+spread*some(r>>16)};
            if(b->kind==LAVA||b->kind==TELEPORT){ /* out of a flat round, or of the shape of a person */
                float a[3];
                if(b->kind==LAVA){a[0]=(float)(int)(n%32)-16;a[2]=(float)(int)(n/32)-16;a[1]=8;for(unsigned j=0;j<3;j+=2)p[j]+=a[j]*0.25f;p[1]+=2*(float)(v&63)*(1/64.0f);}
                else{a[0]=(float)(int)(n%8)-3.5f;a[2]=(float)(int)(n/8%8)-3.5f;a[1]=(float)(int)(n/64)-6;for(unsigned j=0;j<3;j++)p[j]+=a[j]*0.125f;}
                const float f=(50+(float)(v>>8&63))*t*(1/32.0f)/sqrtf(a[0]*a[0]+a[1]*a[1]+a[2]*a[2]+0.01f);
                for(unsigned j=0;j<3;j++)p[j]+=a[j]*f;
            }else if(trail){
                const float f=(float)n*each;
                for(unsigned j=0;j<3;j++)p[j]+=to[j]*f;
                if(b->kind==TRACER){ /* to both sides */
                    const float f=(n&1?30:-30)*t*(1/32.0f)/sqrtf(to[0]*to[0]+to[2]*to[2]+1e-4f);
                    p[0]+=to[2]*f;p[2]-=to[0]*f;
                }
            }else{
                p[0]+=k->speed*some(v)*side+to[0]*t;p[1]+=k->speed*some(v>>8)*up+to[1]*t;p[2]+=k->speed*some(v>>16)*side+to[2]*t;
            }
            const float z=e[2][0]*p[0]+e[2][1]*p[1]+e[2][2]*p[2];
            if(z<0.25f)continue;
            const float w=1/z,x=W/2+(e[0][0]*p[0]+e[0][1]*p[1]+e[0][2]*p[2])*focus*w,y=g->half-(e[1][0]*p[0]+e[1][1]*p[1]+e[1][2]*p[2])*focus*w;
            if(!(x>=0&&x<W&&y>=0&&y<H))continue;
            d->x=(int16_t)x;d->y=(int16_t)y;d->z=(uint16_t)(w*(Z_SCALE/65536));d->color=(uint8_t)c;
            const int large=(int)(8*w);
            d->size=(uint8_t)(large<1?1:large>4?4:large);
            d++;
        }
    }
    g->dot=start;g->dots=(uint16_t)(d-start);g->shown_end+=(uint32_t)((uint8_t *)d-(uint8_t *)start);
}
/* Those of a strip, after everything else, as one can look through them. */
static void __attribute__((noinline)) small(const gfx_3d *g,uint8_t *px,uint16_t *zbuf,int y0){
    const int y1=y0+G3D_STRIP;
    for(unsigned i=0;i<g->sprites;i++){
        const g3d_sprite *q=&g->sprite[i];
        const int w=q->p->w,h=q->p->h;
        const uint8_t *from=(const uint8_t *)(q->p+1);
        if(q->y>=(float)y1||q->y+(float)h*q->scale<=(float)y0||q->x>=W||q->x+(float)w*q->scale<=0)continue;
        const float each=1/q->scale;
        int x0=q->x<0?0:(int)q->x,x1=q->x+(float)w*q->scale>W?W:(int)(q->x+(float)w*q->scale);
        const int32_t step=(int32_t)(each*65536),first_u=(int32_t)(((float)x0+0.5f-q->x)*each*65536);
        for(int y=y0;y<y1;y++){
            const float v=((float)y+0.5f-q->y)*each;
            if(v<0||v>=(float)h)continue;
            const uint8_t *line=from+(int)v*w;
            uint8_t *d=px+(y-y0)*W;
            uint16_t *z=zbuf+(y-y0)*W;
            int32_t u=first_u;
            for(int x=x0;x<x1;x++,u+=step)if(u>=0&&u>>16<w&&line[u>>16]!=255&&q->z>z[x]){z[x]=q->z;d[x]=line[u>>16];}
        }
    }
    for(const g3d_dot *d=g->dot,*end=d+g->dots;d<end;d++){
        if(d->y>=y1||d->y+d->size<=y0)continue;
        const int x1=d->x+d->size>W?W:d->x+d->size;
        for(int y=d->y<y0?y0:d->y;y<d->y+d->size&&y<y1;y++)for(int x=d->x;x<x1;x++){
            const unsigned i=(unsigned)((y-y0)*W+x);
            if(d->z>zbuf[i]){zbuf[i]=d->z;px[i]=d->color;}
        }
    }
}
/* 255 in each byte that is 255, or else 0. */
static inline uint32_t holes(uint32_t w){return (((w&0x7f7f7f7fu)+0x01010101u)&w&0x80808080u)/128*255;}
/* What lies over a strip. px: its picture. */
static void __attribute__((noinline)) lay_over(const uint8_t *over,unsigned strip,uint8_t *px){
    const uint16_t *tile=(const uint16_t *)(const void *)over+strip*80;
    for(unsigned i=0;i<80;i++){
        const unsigned kind=tile[i]>>14;
        if(!kind)continue;
        const uint32_t *p=(const uint32_t *)(const void *)(over+G3D_OVER_TILES+(tile[i]&(G3D_TILES_KEPT-1u))*64),*end=p+16;
        uint32_t *d=(uint32_t *)(void *)(px+i/40*8*W+i%40*8);
        if(kind==G3D_SOLID)for(;p<end;p+=2,d+=W/4){d[0]=p[0];d[1]=p[1];}
        else for(;p<end;p+=2,d+=W/4)for(unsigned x=0;x<2;x++){
            const uint32_t w=p[x],hole=holes(w);
            if(hole!=0xffffffffu)d[x]=(d[x]&hole)|(w&~hole);
        }
    }
}
/* Is all of a strip covered? Then it is in the picture after this, but for G3D_SWAY; what is not new still is from the picture before. */
static int __attribute__((noinline)) hidden(gfx_3d *g,const uint8_t *over,unsigned strip,uint8_t *px){
    const uint16_t *tile=over?(const uint16_t *)(const void *)over+strip*80:NULL;
    const uint32_t bit=1u<<strip;
    unsigned n=over?0:80,all=!!over;
    for(;n<80&&all;n++)all=tile[n]>>14==G3D_SOLID;
    if(!all||g->sway){__atomic_fetch_and(&g->laid,~bit,__ATOMIC_RELAXED);return (int)all;}
    if(!(__atomic_load_n(&g->laid,__ATOMIC_RELAXED)&bit)){lay_over(over,strip,px);__atomic_fetch_or(&g->laid,bit,__ATOMIC_RELAXED);}
    return 1;
}
static void PGFX_FAST_S(strips)(gfx_3d *g,gfx_screen *v,gfx_surface *s,unsigned core){
    const uint8_t background=(uint8_t)((const g3d_header *)scene(g,0))->background;
    const g3d_texture *textures=g->textures;
    const kept *here=g->kept;
    const uint8_t *light=g->light,*blocks=memory(s)+BLOCKS_AT;
    uint16_t *zbuf=z_strip(v,core);
    const uint8_t *over=g->how&G3D_OVERLAY?over_memory(g):NULL;
    unsigned strip;
    row_cells cells[G3D_STRIP];
    while((strip=__atomic_fetch_add(&g->strip,1,__ATOMIC_ACQ_REL))<STRIPS){
        int y=(int)strip*G3D_STRIP;
        uint8_t *px=memory(s)+y*W;
        if(hidden(g,over,strip,px))goto done;
        memset(px,background,W*G3D_STRIP);
        memset(zbuf,0,Z_SIZE);
        memset(cells,0,sizeof cells);
        things(g,s,light,px,zbuf,y,1); /* the weapon first: nothing behind it has to be drawn */
        for(unsigned i=0;i<g->tris;i++){
            const g3d_flat *t=(const g3d_flat *)(const void *)(g->flats+4u*g->order[i]);
            int y0=t->y0>y?t->y0:y,y1=t->y1<y+G3D_STRIP?t->y1:y+G3D_STRIP;
            if(y0>=y1)continue;
            const g3d_texture *x=&textures[t->texture];
            skin k;
            k.bits=x->bits;k.levels=x->levels;k.values=(int16_t *)(void *)(memory(s)+KEPT_AT+sizeof(kept))+core*2*CELLS;
            const uint8_t *p=scene(g,x->at);
            for(unsigned j=0;j<k.levels;j++){
                k.texel[j]=here&&here->at[t->texture][j]?blocks+(here->at[t->texture][j]-1u)*BLOCK:p;
                p+=1u<<2*(k.bits-j);
            }
            if(g->fx&&x->how){
                const unsigned f=x->front;
                rows_fx(g,t,&k,here&&here->at[f][0]?blocks+(here->at[f][0]-1u)*BLOCK:scene(g,textures[f].at),light,px+(y0-y)*W,zbuf+(y0-y)*W,cells+(y0-y),y0,y1);
            }else rows(t->more?g:NULL,t,&k,light,px+(y0-y)*W,zbuf+(y0-y)*W,cells+(y0-y),y0,y1);
        }
        things(g,s,light,px,zbuf,y,0);
        if(g->dots|g->sprites)small(g,px,zbuf,y);
        if(over&&!g->sway)lay_over(over,strip,px);
    done:
        __atomic_fetch_add(&g->strips,1,__ATOMIC_ACQ_REL);
    }
}
static void drop(kept *k,unsigned o){
    unsigned b=k->at[o>>3][o&7]-1u;
    k->at[o>>3][o&7]=0;
    for(;b<BLOCKS&&k->owner[b]==o;b++)k->owner[b]=FREE;
}
/* Free room for a texture, not where one of this picture is. Its first block, or BLOCKS. */
static unsigned room_for(kept *k,unsigned n){
    if(n+k->first>BLOCKS)return BLOCKS;
    unsigned at=k->next<k->first?k->first:k->next,run=0;
    for(unsigned i=0;i<BLOCKS-k->first+n;i++,at++){
        if(at>=BLOCKS){at=k->first;run=0;}
        unsigned o=k->owner[at];
        run=o!=FREE&&k->need[o>>3]>>(o&7)&1&&k->at[o>>3][o&7]?0:run+1;
        if(run<n)continue;
        at-=n-1;
        for(unsigned j=at;j<at+n;j++){
            o=k->owner[j];
            if(o==FREE)continue;
            drop(k,o);
        }
        k->next=(uint16_t)(at+n);
        return at;
    }
    return BLOCKS;
}
/* Copies the textures of this picture to the fast memory, each in the sizes it needs.
 * What finds no room is drawn from the large memory, which is only slower. */
static void __attribute__((noinline)) keep(gfx_3d *g,gfx_surface *s){
    kept *k=g->kept;
    uint8_t *blocks=memory(s)+BLOCKS_AT;
    if(g->flags&G3D_FORGET)forget(k);
    k->first=(uint16_t)((g->shown_end+BLOCK-1)/BLOCK);
    for(unsigned i=0;i<k->first;i++)if(k->owner[i]!=FREE)drop(k,k->owner[i]);
    memset(k->need,0,sizeof k->need);
    for(uint32_t i=0;i<g->flats_end;){
        const g3d_flat *t=(const g3d_flat *)(const void *)(g->flats+i);
        i+=sizeof *t+4u*(t->corners+t->more);
        k->need[t->texture]|=t->need?t->need:sizes(g,t);
        if(g->textures[t->texture].how==G3D_SKY){k->need[t->texture]=1;k->need[g->textures[t->texture].front]|=1;}
    }
    for(unsigned i=0;i<g->things;i++)if(g->shown[i].tris)k->need[g->shown[i].texture]|=(uint8_t)(1u<<g->shown[i].level);
    for(unsigned i=0;i<G3D_TEXTURES;i++)if(k->need[i]){
        const g3d_texture *x=&g->textures[i];
        const uint8_t *from=scene(g,x->at);
        for(unsigned j=0;j<x->levels;j++){
            unsigned size=1u<<2*(x->bits-j),n=(size+BLOCK-1)/BLOCK;
            if((k->need[i]>>j&1)&&!k->at[i][j]){
                unsigned at=room_for(k,n);
                if(at<BLOCKS){
                    memcpy(blocks+at*BLOCK,from,size);g->copied+=size;
                    for(unsigned b=at;b<at+n;b++)k->owner[b]=(uint16_t)(i<<3|j);
                    k->at[i][j]=(uint8_t)(at+1);
                }
            }
            from+=size;
        }
    }
}
/* ---- which walls can be seen, for G3D_FIND */
static void mark(uint8_t *bits,unsigned i){bits[i>>3]|=(uint8_t)(1u<<(i&7));}
static int marked(const uint8_t *bits,unsigned i){return bits[i>>3]>>(i&7)&1;}
/* All that can be seen from somewhere in this leaf. */
static void look_from(const gfx_3d *g,unsigned leaf){
    const g3d_map *m=g->map;
    g3d_seen *to=seen_memory(g);
    const g3d_node *node=scene(g,m->node_at);
    const g3d_leaf *l=scene(g,m->leaf_at);
    const uint16_t *walls=scene(g,m->mark_at);
    const uint8_t *p=scene(g,m->seen_at),*end=p+m->seens;
    const int all=!leaf||l[leaf].seen>=m->seens; /* 0: in the rock */
    memset(to,0,sizeof *to);
    if(!all)p+=l[leaf].seen;
    for(unsigned i=1;i<m->leaves;){
        unsigned bits=255;
        if(!all){
            if(p>=end)break;
            bits=*p++;
            if(!bits){if(p>=end)break;i+=8u**p++;continue;}
        }
        for(unsigned j=0;j<8&&i<m->leaves;j++,i++)if(bits>>j&1){
            mark(to->leaf,i);
            for(unsigned k=0;k<l[i].count;k++)mark(to->wall,walls[l[i].first+k]);
            for(unsigned n=l[i].parent;!marked(to->node,n);n=node[n].parent){mark(to->node,n);if(!n)break;}
        }
    }
}
static unsigned leaf_of(const gfx_3d *g,const float *at){
    const g3d_node *node=scene(g,g->map->node_at);
    int i=0;
    while(i>=0){
        const g3d_node *o=&node[i];
        i=o->child[(o->plane[0]*at[0]+o->plane[1]*at[1]+o->plane[2]*at[2])*32<=o->plane[3]];
    }
    return (unsigned)(-1-i);
}
/* The sides of the view: a point is inside of each if this times where it is from the camera is not less than 0. */
static void limits(const gfx_3d *g,float limit[4][3]){
    for(unsigned j=0;j<3;j++){
        const float *e=g->eye[0]+j;
        limit[0][j]=e[6]*(W/2)+e[0]*g->focus;limit[1][j]=e[6]*(W/2)-e[0]*g->focus;
        limit[2][j]=e[6]*g->half+e[3]*g->focus;limit[3][j]=e[6]*g->half-e[3]*g->focus;
    }
}
/* Those in the view, near ones first. todo: for the tree's far sides. */
static unsigned walk(gfx_3d *g,uint16_t *list,unsigned most,uint16_t *todo,unsigned room,uint32_t *lost){
    const g3d_map *m=g->map;
    const g3d_node *node=scene(g,m->node_at);
    const uint16_t *order=scene(g,m->order_at);
    const g3d_seen *seen=seen_memory(g);
    float at[3],limit[4][3];
    unsigned n=0,waiting=0;
    for(unsigned j=0;j<3;j++)at[j]=g->from[j]*32;
    limits(g,limit);
    for(int i=0;;){
        while(i>=0&&marked(seen->node,(unsigned)i)){
            const g3d_node *o=&node[i];
            unsigned side=0;
            for(;side<4;side++){
                const float *l=limit[side];
                float d=0;
                for(unsigned j=0;j<3;j++)d+=l[j]*((float)o->box[l[j]>0?3+j:j]-at[j]);
                if(d<0)break;
            }
            if(side<4||waiting==room)break;
            const int back=o->plane[0]*at[0]+o->plane[1]*at[1]+o->plane[2]*at[2]<=o->plane[3];
            todo[waiting++]=(uint16_t)(i<<1|back);
            i=o->child[back];
        }
        if(!waiting)return n;
        const unsigned t=todo[--waiting],back=t&1;
        const g3d_node *o=&node[t>>1];
        const uint16_t *w=order+o->first+(back?o->walls[0]:0);
        for(unsigned k=o->walls[back];k--;w++)if(marked(seen->wall,*w)){if(n<most)list[n++]=*w;else ++*lost;}
        __atomic_store_n(&g->walls,n,__ATOMIC_RELEASE);
        i=o->child[!back];
    }
}
/* ---- what the card draws over the picture. It goes down the screen in bands of 32 rows in the fast memory, each with all commands,
 * so that a tile comes from the large memory and goes back there once, however much is drawn over each other. */
enum { BAND=32, BAND_TILES=BAND/8*(W/8), UNTOUCHED=0, HERE, EMPTY };
typedef struct { uint8_t *over,*px,*state; int y0,y1; } band; /* px: BAND_TILES of 64 pixels */
_Static_assert(64*BAND_TILES<=Z_SIZE&&2*G3D_SHORTS+BAND_TILES<=Z_SIZE,"band");
/* A row of a tile, to draw there. y: in the band. */
static inline uint8_t *flat_row(const band *b,unsigned x,unsigned y){
    const unsigned i=y/8*(W/8)+x/8;
    uint8_t *p=b->px+64*i;
    if(b->state[i]!=HERE){
        const unsigned number=(unsigned)b->y0/8*(W/8)+i,tile=((const uint16_t *)(const void *)b->over)[number];
        if(b->state[i]==EMPTY||tile>>14==0||(tile&0x3fffu)!=number)memset(p,255,64);
        else memcpy(p,b->over+G3D_OVER_TILES+64*number,64);
        b->state[i]=HERE;
    }
    return p+(y&7)*8+(x&7);
}
static void flat_fill(const band *b,unsigned x0,unsigned y0,unsigned x1,unsigned y1,unsigned color){
    for(unsigned y=y0,down;y<y1;y+=down){
        down=8-(y&7);if(down>y1-y)down=y1-y;
        for(unsigned x=x0,n;x<x1;x+=n){
            n=8-(x&7);if(n>x1-x)n=x1-x;
            if(n==8&&down==8&&color==255){b->state[y/8*(W/8)+x/8]=EMPTY;continue;}
            uint8_t *d=flat_row(b,x,y);
            for(unsigned j=0;j<down;j++,d+=8)memset(d,(int)color,n);
        }
    }
}
/* n pixels. hole: not drawn; 256: all are. table: or NULL. */
static void __attribute__((noinline)) flat_pixels(const band *b,unsigned x,unsigned y,unsigned n,const uint8_t *p,unsigned hole,const uint8_t *table){
    while(n){
        unsigned m=8-(x&7);
        if(m>n)m=n;
        if(m==8&&!table){
            uint32_t w[2],h[2]={0,0};
            memcpy(w,p,8);
            if(hole==0&&!(w[0]|w[1]))goto next;
            if(hole==255){h[0]=holes(w[0]);h[1]=holes(w[1]);}
            else if(hole==0){h[0]=holes(~w[0]);h[1]=holes(~w[1]);}
            uint32_t *d=(uint32_t *)(void *)flat_row(b,x,y);
            d[0]=(d[0]&h[0])|(w[0]&~h[0]);d[1]=(d[1]&h[1])|(w[1]&~h[1]);
        }else{
            uint8_t *d=flat_row(b,x,y);
            for(unsigned i=0;i<m;i++){
                const unsigned c=p[i];
                if(c!=hole)d[i]=(uint8_t)(!table?c:(c&0xf0)==0x10?table[c-0x10]:(c&0xf0)==0x60?table[c-0x50]:c);
            }
        }
    next:
        x+=m;n-=m;p+=m;
    }
}
/* All commands in a band. 0: something was wrong. */
static int flat_band(const band *b,const uint16_t *p,unsigned n){
    static const uint8_t size[]={0,6,7,8,5,1,4};
    const uint8_t *art=b->over+G3D_ART;
    const int y0=b->y0,y1=b->y1;
    while(n){
        const unsigned op=p[0],need=op&&op<sizeof size?size[op]:0;
        if(!need||need>n)return 0;
        const unsigned x=need>4?p[1]:0,y=need>4?p[2]:0,w=need>4?p[3]:0,h=need>5?p[4]:0;
        unsigned more=0;
        if(need>5&&(x>W||y>H||w>W-x||h>H-y))return 0;
        const int from_y=(int)y<y0?y0:(int)y,to_y=(int)(y+h)>y1?y1:(int)(y+h); /* its rows in the band */
        if(op==G3D_FLAT_FILL){
            if(from_y<to_y)flat_fill(b,x,(unsigned)(from_y-y0),x+w,(unsigned)(to_y-y0),p[5]&255u);
        }else if(op==G3D_FLAT_IMAGE){
            const uint8_t *from=art+8u*p[5],*table=p[6]&G3D_CHANGED?(const uint8_t *)(p+7):NULL;
            more=table?16:0;
            if(8u*p[5]+w*h>G3D_ART_SIZE||need+more>n)return 0;
            for(int i=from_y;i<to_y;i++)flat_pixels(b,x,(unsigned)(i-y0),w,from+((unsigned)i-y)*w,p[6]&G3D_HOLES?255:256,table);
        }else if(op==G3D_FLAT_REPEAT){
            const unsigned tw=p[6],th=p[7];
            if(!tw||!th||tw>W||th>H||8u*p[5]+tw*th>G3D_ART_SIZE)return 0;
            for(int i=from_y;i<to_y;i++)for(unsigned j=x,m;j<x+w;j+=m){
                m=tw-j%tw;if(m>x+w-j)m=x+w-j;
                flat_pixels(b,j,(unsigned)(i-y0),m,art+8u*p[5]+(unsigned)i%th*tw+j%tw,256,NULL);
            }
        }else if(op==G3D_FLAT_TEXT){
            const int top=(int16_t)p[2];
            const uint8_t *letter=(const uint8_t *)(p+5),*from=art+8u*p[4];
            more=(w+1)/2;
            if(top<-8||top>H-8||x>W||8*w>W-x||8u*p[4]+128*128>G3D_ART_SIZE||need+more>n)return 0;
            if(top+8>y0&&top<y1)for(unsigned i=0;i<w;i++)for(int j=top<y0?y0-top:0;j<8&&top+j<y1;j++)
                flat_pixels(b,x+8*i,(unsigned)(top+j-y0),8,from+(letter[i]>>4)*1024u+(letter[i]&15u)*8+(unsigned)j*128,0,NULL);
        }else if(op==G3D_FLAT_FADE){
            for(int i=y0;i<y1;i+=8)for(unsigned j=0;j<W;j+=8){
                uint32_t *d=(uint32_t *)(void *)flat_row(b,j,(unsigned)(i-y0));
                for(unsigned k=0;k<16;k+=4){d[k]&=0xffu;d[k+1]&=0xffu;d[k+2]&=0xff0000u;d[k+3]&=0xff0000u;}
            }
        }else{ /* G3D_FLAT_CURTAIN */
            const unsigned rows=p[1],high=p[3];
            if(rows>H||high>H||8u*p[2]+W*high>G3D_ART_SIZE)return 0;
            for(int i=y0;i<y1&&(unsigned)i<rows&&high;i++)flat_pixels(b,0,(unsigned)(i-y0),W,art+8u*p[2]+(H-rows+(unsigned)i)*high/H*W,256,NULL);
        }
        p+=need+more;n-=need+more;
    }
    return 1;
}
/* 0: something was wrong. */
static int __attribute__((noinline)) flat(gfx_3d *g,gfx_screen *v,const uint16_t *p,unsigned n){
    band b={over_memory(g),(uint8_t *)z_strip(v,0),(uint8_t *)z_strip(v,1)+2*G3D_SHORTS,0,0}; /* free until walls are looked for */
    uint16_t *map=(uint16_t *)(void *)b.over;
    int good=1;
    p=memcpy(z_strip(v,1),p,2*n);
    for(;b.y0<H;b.y0+=BAND){
        b.y1=b.y0+BAND<H?b.y0+BAND:H;
        memset(b.state,UNTOUCHED,BAND_TILES);
        good&=flat_band(&b,p,n);
        for(unsigned i=0,number=(unsigned)b.y0/8*(W/8);i<(unsigned)(b.y1-b.y0)/8*(W/8);i++,number++){
            if(b.state[i]==EMPTY){if(map[number]!=number)map[number]=(uint16_t)number;}
            if(b.state[i]!=HERE)continue;
            const uint32_t *t=(const uint32_t *)(const void *)(b.px+64*i);
            uint32_t some=0,all=0;
            for(unsigned j=0;j<16;j++){some|=~t[j];all|=holes(t[j]);}
            map[number]=(uint16_t)(number|(!all?G3D_SOLID:some?1u:0u)<<14);
            if(some)memcpy(b.over+G3D_OVER_TILES+64*number,t,64);
            g->laid&=~(1u<<number/80);
        }
    }
    return good;
}
/* What the PC sent for this picture, as in the list of walls. to: NULL: only what is new in g3d_fx goes there, and what is over the picture is drawn. */
static unsigned unpack(gfx_3d *g,gfx_screen *v,const uint16_t *p,unsigned n,uint16_t *to,unsigned most,uint32_t *lost){
    unsigned size=0;
    for(unsigned i=0;i<n;){
        const unsigned c=p[i],have=n-i;
        unsigned take=c==G3D_THING?G3D_THING_SIZE:c==G3D_PICTURE?5:c==G3D_MOVE?4:c==G3D_BOX?6:c==G3D_SET?3:c==G3D_FLAT?2:1,need=take;
        if(take>have)break;
        if(c==G3D_SET){
            const uint32_t at=p[i+1],bytes=2u*p[i+2];
            take+=p[i+2];need=0;
            if(take>have)break;
            if(!to&&!(at&1)&&at<=sizeof(g3d_fx)&&bytes<=sizeof(g3d_fx)-at)memcpy(fx_memory(g)+at,p+i+3,bytes);
        }
        if(c==G3D_FLAT){
            take+=p[i+1];need=0;
            if(take>have)break;
            if(!to&&!flat(g,v,p+i+2,p[i+1]))++*lost;
        }
        const unsigned walls=c==G3D_BOX?p[i+5]&32767u:0,other=c==G3D_BOX?p[i+5]>>15:0;
        if(c==G3D_BOX)need=4+other+walls;
        if(size+need>most){if(to)++*lost;i+=take;continue;}
        if(to){
            uint16_t *d=to+size;
            if(c==G3D_BOX){
                *d++=G3D_MOVE;*d++=p[i+1];*d++=p[i+2];*d++=p[i+3];
                if(other)*d++=G3D_OTHER;
                for(unsigned k=0;k<walls;k++)*d++=(uint16_t)(p[i+4]+k);
            }else for(unsigned k=0;k<need;k++)d[k]=p[i+k];
        }
        size+=need;i+=take;
    }
    return size;
}
/* Those of g3d_fx.here that can be seen, near ones first, to the list from n on. How long it is then. */
typedef struct { float away; uint32_t i; } near_one;
_Static_assert(G3D_HERES*sizeof(near_one)<=2*TODO,"near ones");
static unsigned __attribute__((noinline)) choose(const gfx_3d *g,uint16_t *list,unsigned n,unsigned most,near_one *seen,uint32_t *lost){
    const g3d_fx *fx=g->fx;
    const g3d_group *group=g->groups?(const g3d_group *)(const void *)(g->groups+1):NULL;
    float limit[4][3];
    unsigned count=0,things=0;
    limits(g,limit);
    const float focus=g->focus,wide=sqrtf((W/2)*(W/2)+focus*focus),high=sqrtf(g->half*g->half+focus*focus);
    for(unsigned i=0;i<fx->heres&&i<G3D_HERES;i++){
        const g3d_here *h=&fx->here[i];
        const unsigned kind=h->what&G3D_KIND;
        float p[3],at[3],low[3],up[3],away=0;
        if(!kind||(h->what&G3D_IN_HAND&&kind!=G3D_MODEL))continue;
        for(unsigned j=0;j<3;j++){at[j]=(float)h->at[j]*(1/256.0f);p[j]=low[j]=up[j]=at[j]-g->from[j];}
        if(kind==G3D_MODEL){
            if(h->which>=g->models[0])continue;
            g3d_below *b=&below_memory(g)[i];
            if(b->at[0]!=h->at[0]||b->at[1]!=h->at[1]||b->at[2]!=h->at[2]){
                for(unsigned j=0;j<3;j++)b->at[j]=h->at[j];
                b->known=0;
            }
            if(h->what&G3D_FIXED&&!(b->known&2)){b->leaf=(uint16_t)leaf_of(g,at);b->known|=2;}
            if(h->what&G3D_IN_HAND)away=-1;
            else{
                const g3d_model *m=scene(g,g->models[1+h->which]);
                float r=0;
                for(unsigned j=0;j<3;j++){const float a=fabsf(m->from[j]),c=fabsf(m->from[j]+255*m->size[j]),d=a>c?a:c;r+=d*d;}
                r=-sqrtf(r);
                unsigned side=0;
                for(;side<4;side++)if(limit[side][0]*p[0]+limit[side][1]*p[1]+limit[side][2]*p[2]<r*(side<2?wide:high))break;
                if(side<4||(h->what&G3D_FIXED&&!marked(seen_memory(g)->leaf,b->leaf)))continue;
            }
        }else if(kind==G3D_GROUP){
            if(!g->groups||h->which>=*g->groups)continue;
            const int16_t *box=group[h->which].box;
            for(unsigned j=0;j<3;j++){low[j]+=(float)box[j]*(1/32.0f);up[j]+=(float)box[3+j]*(1/32.0f);p[j]=(low[j]+up[j])*0.5f;}
            unsigned side=0;
            for(;side<4;side++){
                const float *l=limit[side];
                float d=0;
                for(unsigned j=0;j<3;j++)d+=l[j]*(l[j]>0?up[j]:low[j]);
                if(d<0)break;
            }
            if(side<4)continue;
        }
        if(away==0)away=p[0]*p[0]+p[1]*p[1]+p[2]*p[2];
        unsigned j=count++;
        for(;j&&seen[j-1].away>away;j--)seen[j]=seen[j-1];
        seen[j].away=away;seen[j].i=i;
    }
    for(unsigned i=0;i<count;i++){
        const unsigned number=seen[i].i;
        const g3d_here *h=&fx->here[number];
        const unsigned kind=h->what&G3D_KIND,other=h->what&G3D_PRESSED?1:0;
        const unsigned walls=kind==G3D_GROUP?group[h->which].walls:0,need=kind==G3D_MODEL?G3D_THING_SIZE:kind==G3D_IMAGE?5:4+other+walls;
        if(n+need>most||(kind==G3D_MODEL&&things++>=G3D_THINGS)){++*lost;continue;}
        uint16_t *d=list+n;
        n+=need;
        if(kind==G3D_MODEL){
            *d++=G3D_THING;*d++=h->which;*d++=h->frame;*d++=(uint16_t)(G3D_LOOK|(h->what&G3D_IN_HAND?G3D_HELD:0)|number);
            for(unsigned j=0;j<3;j++)d[j]=(uint16_t)h->at[j];
            d[3]=h->what&G3D_SPINS?(uint16_t)-(int32_t)(fx->now%3600*65536/3600):h->turn[0];d[4]=h->turn[1];d[5]=h->turn[2];
        }else{
            *d++=kind==G3D_IMAGE?G3D_PICTURE:G3D_MOVE;
            if(kind==G3D_IMAGE)*d++=h->which;
            for(unsigned j=0;j<3;j++)*d++=(uint16_t)h->at[j];
            if(other)*d++=G3D_OTHER;
            for(unsigned j=0;j<walls;j++)*d++=(uint16_t)(group[h->which].wall+j);
        }
    }
    return n;
}
static unsigned __attribute__((noinline)) find(gfx_3d *g,gfx_screen *v,gfx_surface *s){
    const g3d_map *m=g->map;
    uint16_t *list=(uint16_t *)(void *)(memory(s)+LIST_AT);
    const uint16_t *sent=(const uint16_t *)(const void *)short_memory(g);
    uint32_t lost=0;
    unpack(g,v,sent,g->listed,NULL,G3D_LISTED,&lost);
    if(!m){g->listed=g->world?(uint16_t)unpack(g,v,sent,g->listed,list,G3D_LISTED,&lost):0;g->dropped+=lost;return 0;}
    for(unsigned j=0;j<3;j++)g->from[j]=(float)g->camera.pos[j]*(1/65536.0f);
    if(g->leaf<0)memset(below_memory(g),0,G3D_HERES*sizeof(g3d_below)); /* another level */
    const int leaf=(int)leaf_of(g,g->from);
    if(leaf!=g->leaf){g->leaf=leaf;look_from(g,(unsigned)leaf);}
    uint16_t *found=z_strip(v,1);
    g->still=found;g->walls=0;g->walls_done=0;
    if(!(g->how&G3D_ALONE)){ /* the other core may start with those that have been found */
        memset(z_strip(v,0),0xff,2*FOUND);
        __atomic_store_n(&g->finding,1,__ATOMIC_SEQ_CST);
        __atomic_store_n(&g->wall,0,__ATOMIC_RELEASE);
    }
    const unsigned n=walk(g,found,FOUND,found+FOUND,TODO,&lost);
    __atomic_store_n(&g->finding,0,__ATOMIC_RELEASE);
    unsigned listed=unpack(g,v,sent,g->listed,list,G3D_LISTED,&lost);
    if(g->fx)listed=choose(g,list,listed,G3D_LISTED,(near_one *)(void *)(found+FOUND),&lost); /* what was left to do is done */
    g->listed=(uint16_t)listed;g->dropped+=lost;
    return n;
}
static uint32_t now(const gfx_3d *g){return g->clock?g->clock():0;}
static uint16_t since(const gfx_3d *g,uint32_t t){t=now(g)-t;return t<65535?(uint16_t)t:65535;}
void g3d_draw(gfx_3d *g,gfx_screen *v,gfx_surface *s){
    const g3d_header *h=scene(g,0);
    const g3d_mesh *meshes=scene(g,h->mesh_at);
    vec *at=(vec *)(void *)z_strip(v,1);
    float (*eye)[3]=g->eye;
    const uint32_t start=now(g),most=g->flats_size;
    g->wanted=0;g->tris=g->dropped=0;g->strips=0;g->copied=0;g->flats_end=0;g->things=0;g->things_us=0;
    turn(g->eye,&g->camera);
    if(g->how&G3D_COLORS){ /* now, as the picture before has been shown */
        const uint16_t *pal=(const uint16_t *)(const void *)(over_memory(g)+G3D_OVER_COLORS);
        for(unsigned i=0;i<256;i++){v->pal[i]=pal[i];v->lut[i]=gfx_vga_color565(pal[i]);}
    }
    g->walls=0;g->fx=g->world&&g->how&G3D_MOVING?(const g3d_fx *)(const void *)fx_memory(g):NULL;g->sway=g->fx&&g->how&G3D_SWAY;g->sway_time=g->fx?g->fx->now:0;g->dots=g->sprites=0;
    __atomic_store_n(&g->wall,0x80000000u,__ATOMIC_SEQ_CST);__atomic_store_n(&g->thing,0x80000000u,__ATOMIC_SEQ_CST);
    if(g->how&G3D_FIND)g->flats_size-=2*(FLATS+(h->objects?OTHERS:0)); /* the order goes behind them */
    const unsigned still=g->how&G3D_FIND?find(g,v,s):0;
    uint16_t *slots=z_strip(v,0),*slot=slots+still+g->listed;
    const uint16_t *slot_end=slot+(h->objects?OTHERS:0);
    if(!(g->how&G3D_FIND))g->flats_size-=2*(uint32_t)(slot_end-slots);
    if(still|g->listed)walls(g,v,s,still);
    g->walls_us=since(g,start);
    const uint32_t then=now(g);
    const float right=(W/2)/g->focus,up=g->half/g->focus,far_x=sqrtf(1+right*right),far_y=sqrtf(1+up*up);
    for(unsigned i=0;i<G3D_OBJECTS;i++){
        const g3d_place *o=&g->object[i];
        if(!o->shown)continue;
        const g3d_mesh *mesh=&meshes[o->mesh];
        float own[3][3],m[3][3],d[3],t[3];
        turn(own,o);
        for(unsigned r=0;r<3;r++)d[r]=(float)(int32_t)((uint32_t)o->pos[r]-(uint32_t)g->camera.pos[r])*(1/65536.0f);
        for(unsigned r=0;r<3;r++){
            t[r]=eye[r][0]*d[0]+eye[r][1]*d[1]+eye[r][2]*d[2];
            for(unsigned c=0;c<3;c++)m[r][c]=(eye[r][0]*own[c][0]+eye[r][1]*own[c][1]+eye[r][2]*own[c][2])*(1/256.0f);
        }
        vec c;
        g3d_point middle={mesh->center[0],mesh->center[1],mesh->center[2],0};
        points(&c,&middle,1,m,t);
        float radius=mesh->radius*(1/256.0f),ax=fabsf(c.x),ay=fabsf(c.y);
        if(c.z+radius<NEAR||ax-c.z*right>radius*far_x||ay-c.z*up>radius*far_y)continue;
        points(at,(const g3d_point *)scene(g,h->point_at)+mesh->point,mesh->points,m,t);
        slot=faces(g,slot,slot_end,(const g3d_face *)scene(g,h->tri_at)+mesh->tri,mesh->tris,at,g->textures);
    }
    sort(g,slots,slot);
    g->flats_size=most;
    g->shown_end=(g->flats_end+2*g->tris+7)&~7u;
    if(g->shown_end+g->things*sizeof(g3d_shown)>most){g->dropped+=g->things;g->things=0;}
    if(g->things){
        const uint32_t start=now(g);
        g->shown=(g3d_shown *)(void *)(g->flats+g->shown_end);g->shown_end+=g->things*sizeof *g->shown;g->room_end=0;
        g->shown_size=g->large_size>=RESERVED&&most>THINGS_LEAVE?most-THINGS_LEAVE:most;
        g->things_done=0;
        __atomic_store_n(&g->thing,0,__ATOMIC_RELEASE); /* the other core may start */
        some_things(g,s);
        while(__atomic_load_n(&g->things_done,__ATOMIC_ACQUIRE)<g->things){}
        if(g->shown_end>most)g->shown_end=most;
        g->things_us=since(g,start);
    }
    if(g->fx)moving(g,(const uint16_t *)(const void *)(memory(s)+LIST_AT));
    if(g->kept)keep(g,s);
    g->sort_us=(uint16_t)(since(g,then)-g->things_us);
    __atomic_store_n(&g->strip,0,__ATOMIC_RELEASE); /* the other core may start */
    strips(g,v,s,0);
    const uint32_t mine=now(g);
    while(__atomic_load_n(&g->strips,__ATOMIC_ACQUIRE)<STRIPS){}
    g->wait_us=since(g,mine);
    __atomic_store_n(&g->drawing,0,__ATOMIC_RELEASE);
}
/* Under water: each row goes to and fro, each column up and down, as Quake's D_WarpScreen. What lies over it does
 * not, so it comes only now. */
static const uint8_t to_and_fro[128]={3,3,3,3,3,3,3,4,4,4,4,4,4,4,4,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,6,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,4,4,4,4,4,4,4,4,3,3,3,3,3,3,3,2,2,2,2,2,2,1,1,1,1,1,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1,2,2,2,2,2,2};
static void __attribute__((noinline)) swayed(const gfx_3d *g,const gfx_screen *v,const gfx_surface *s,gfx_out *out,unsigned y0,unsigned y1){
    const uint8_t *px=(const uint8_t *)s->pix,*over=g->how&G3D_OVERLAY?over_memory(g):NULL;
    const unsigned rows=2*(unsigned)g->half,t=g->sway_time/50,y_scale=rows*65536/(rows+6);
    for(unsigned y=y0;y<y1;y++){
        uint8_t line[W];
        const uint32_t *lut=v->lut;
        if(y<rows){
            const uint32_t first=to_and_fro[(y+t)&127];
            for(unsigned x=0;x<W;x++)line[x]=px[((y+to_and_fro[(x+t)&127])*y_scale>>16)*W+((first+x)*64329>>16)];
        }else memcpy(line,px+y*W,W);
        if(over){
            const uint16_t *tile=(const uint16_t *)(const void *)over+y/8*40;
            for(unsigned i=0;i<40;i++)if(tile[i]>>14){
                const uint8_t *p=over+G3D_OVER_TILES+(tile[i]&(G3D_TILES_KEPT-1u))*64+(y&7)*8;
                for(unsigned x=0;x<8;x++)if(p[x]!=255)line[8*i+x]=p[x];
            }
        }
        gfx_out *to=out+y*W;
        for(unsigned x=0;x<W;x++)to[x]=(gfx_out)lut[line[x]];
    }
}
void __attribute__((noinline)) PGFX_FAST(g3d_rows)(const gfx_3d *g,const gfx_screen *v,const gfx_surface *s,gfx_out *out,unsigned y0,unsigned y1){
    if(g->sway){swayed(g,v,s,out,y0,y1);return;}
    const uint32_t *lut=v->lut,*p=(const uint32_t *)(const void *)s->pix,*end=p+y1*W/4;
    p+=y0*W/4;
    uint32_t *to=(uint32_t *)(void *)(out+y0*W); /* two pixels each */
    while(p<end){
        uint32_t w=*p++;
        to[0]=lut[w&255]|lut[w>>8&255]<<16;to[1]=lut[w>>16&255]|lut[w>>24]<<16;
        to+=2;
    }
}
/* A core's part of the rows. */
static void PGFX_FAST_S(some_rows)(gfx_3d *g,const gfx_screen *v,const gfx_surface *s){
    unsigned y;
    while((y=__atomic_fetch_add(&g->row,8,__ATOMIC_ACQ_REL))<H){
        unsigned n=H-y<8?H-y:8;
        g3d_rows(g,v,s,g->out,y,y+n);
        __atomic_fetch_add(&g->rows,n,__ATOMIC_ACQ_REL);
    }
}
void PGFX_FAST_S(g3d_help)(gfx_3d *g,gfx_screen *v,gfx_surface *s){
    if(__atomic_load_n(&g->wall,__ATOMIC_ACQUIRE)<g->walls)some_walls(g,v);
    if(__atomic_load_n(&g->thing,__ATOMIC_ACQUIRE)<g->things)some_things(g,s);
    if(__atomic_load_n(&g->strip,__ATOMIC_ACQUIRE)<STRIPS)strips(g,v,s,1);
    if(__atomic_load_n(&g->row,__ATOMIC_ACQUIRE)<H)some_rows(g,v,s);
}
void g3d_show(gfx_3d *g,const gfx_screen *v,const gfx_surface *s,gfx_out *out,unsigned y){
    g->out=out;g->rows=y;
    __atomic_store_n(&g->row,y,__ATOMIC_RELEASE); /* the other core may start */
    some_rows(g,v,s);
    while(__atomic_load_n(&g->rows,__ATOMIC_ACQUIRE)<H){}
}
