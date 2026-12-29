/* SPDX-License-Identifier: GPL-2.0-or-later
 * The renderer of Quake for the PicoGFX: in place of r_*.c and d_*.c of WinQuake.
 * For the status bar, console and menus see d_card.c.
 * R_SetVrect and R_InitTextures are from r_main.c, Copyright (C) 1996-1997 Id Software, Inc. */
#include "quakedef.h"
#include "r_local.h"
#include "card.h"
#ifdef PGQ_CHECK /* Quake's own renderer is there too, and draws the same (check.c): what both need is there */
#include "check.h"
extern cvar_t r_drawviewmodel,r_drawentities,r_waterwarp;
#define r_drawviewmodel_ r_drawviewmodel
#define r_drawentities_ r_drawentities
#define r_waterwarp_ r_waterwarp
#define SOFT(call) call
#else
#define SOFT(call) /* only in check.c */
refdef_t r_refdef;
vec3_t r_origin,vpn,vright,vup;
texture_t *r_notexture_mip;
int r_pixbytes=1;
qboolean r_cache_thrash;
static cvar_t r_drawviewmodel_={"r_drawviewmodel","1"},r_drawentities_={"r_drawentities","1"},r_waterwarp_={"r_waterwarp","1"};
#endif
unsigned short d_8to16table[256];
static vrect_t seen; /* the part of the screen that shows the level; Quake's own renderer has a smaller one under water */
static int level_there;const card_view *r_view; /* the picture to show next */

#ifdef PGQ_CHECK
void R_Init(void){soft_R_Init();}
void R_InitTextures(void){soft_R_InitTextures();}
#else
void R_Init(void){Cvar_RegisterVariable(&r_drawviewmodel_);Cvar_RegisterVariable(&r_drawentities_);Cvar_RegisterVariable(&r_waterwarp_);}
void R_InitTextures(void){
    int x,y,m;byte *dest;
    r_notexture_mip=Hunk_AllocName(sizeof(texture_t)+16*16+8*8+4*4+2*2,"notexture");
    r_notexture_mip->width=r_notexture_mip->height=16;
    r_notexture_mip->offsets[0]=sizeof(texture_t);
    r_notexture_mip->offsets[1]=r_notexture_mip->offsets[0]+16*16;
    r_notexture_mip->offsets[2]=r_notexture_mip->offsets[1]+8*8;
    r_notexture_mip->offsets[3]=r_notexture_mip->offsets[2]+4*4;
    for(m=0;m<4;m++){
        dest=(byte *)r_notexture_mip+r_notexture_mip->offsets[m];
        for(y=0;y<(16>>m);y++)for(x=0;x<(16>>m);x++)*dest++=(y<(8>>m))^(x<(8>>m))?0:0xff;
    }
}
#endif
void R_SetVrect(vrect_t *in,vrect_t *out,int lineadj){
    float size=scr_viewsize.value>100?100:scr_viewsize.value;int h;
    if(cl.intermission){size=100;lineadj=0;}
    size/=100;
    h=in->height-lineadj;
    out->width=in->width*size;
    if(out->width<96){size=96.0/in->width;out->width=96;}
    out->width&=~7;
    out->height=in->height*size;
    if(out->height>h)out->height=h;
    out->height&=~1;
    out->x=(in->width-out->width)/2;out->y=(h-out->height)/2;
}
void R_ViewChanged(vrect_t *in,int lineadj,float aspect){(void)aspect;R_SetVrect(in,&seen,lineadj);r_refdef.vrect=seen;SOFT(soft_R_ViewChanged(in,lineadj,aspect);)}

/* A file of the game for card.c */
static unsigned char *load(const char *name,unsigned long *size){
    int h,n=COM_OpenFile((char *)name,&h);unsigned char *p;
    if(h==-1)return NULL;
    p=(unsigned char *)malloc(n+16);
    if(p){Sys_FileRead(h,p,n);memset(p+n,0,16);*size=n;}
    COM_CloseFile(h);
    return p;
}
void R_NewMap(void){
    static const char *name[MAX_MODELS];const char *wrong;int i,n=0;
    memset(name,0,sizeof name);
    for(i=1;i<MAX_MODELS;i++)if(cl.model_precache[i]){name[i]=cl.model_precache[i]->name;n=i+1;}
    level_there=0;
    wrong=card_level(name,n,load);
    if(wrong)Sys_Error("%s",wrong);
    Con_Printf("%s\n",card_about());
    level_there=1;
    SOFT(soft_R_NewMap();)
}
/* The number of a model in the level's list */
static int number_of(const model_t *m){
    static int last;int i;
    if(last&&cl.model_precache[last]==m)return last;
    for(i=1;i<MAX_MODELS;i++)if(cl.model_precache[i]==m)return last=i;
    return 0;
}
static void add(card_thing *t,int *n,const entity_t *e,int fixed,int id){
    card_thing *to=&t[*n];
    if(!e->model)return;
    to->model=number_of(e->model);if(!to->model)return;
    to->id=id;to->frame=e->frame;to->skin=e->skinnum;to->fixed=fixed;
    VectorCopy(e->origin,to->at);VectorCopy(e->angles,to->turn);
    ++*n;
}
/* Lights that come and go, the largest first if there are more than the card takes */
static float light[MAX_DLIGHTS][4];
static int lights(void){
    int i,j,n=0;
    for(i=0;i<MAX_DLIGHTS;i++){
        const dlight_t *l=&cl_dlights[i];
        if(l->die<cl.time||l->radius<=0)continue;
        for(j=n++;j>0&&light[j-1][3]<l->radius;j--)memcpy(light[j],light[j-1],sizeof light[j]);
        VectorCopy(l->origin,light[j]);light[j][3]=l->radius;
    }
    return n;
}
/* As R_AnimateLight, a quarter of its numbers */
static const byte *styles(void){
    static byte to[64];int i,t=(int)(cl.time*10);
    for(i=0;i<64;i++){
        int c=cl_lightstyle[i].length?(cl_lightstyle[i].map[t%cl_lightstyle[i].length]-'a')*22/4:64;
        to[i]=(byte)(c<0?0:c>255?255:c);
    }
    return to;
}
void R_RenderView(void){
    static card_thing thing[MAX_VISEDICTS+MAX_STATIC_ENTITIES];
    static card_view v;int i,n=0,where;vec3_t d,angles,ahead,right,up;double rise;
    card_fill(seen.x,seen.y,seen.width,seen.height,255);
    VectorCopy(r_refdef.vieworg,r_origin);
    AngleVectors(r_refdef.viewangles,vpn,vright,vup);
    if(!level_there||!cl.worldmodel)return;
    where=Mod_PointInLeaf(r_origin,cl.worldmodel)->contents;V_SetContentsColor(where); /* the tint under water */
    if(r_drawentities_.value){
        for(i=0;i<cl_numvisedicts;i++)if(cl_visedicts[i]!=&cl_entities[cl.viewentity]||chase_active.value){
            const entity_t *e=cl_visedicts[i];
            add(thing,&n,e,0,e>=cl_entities&&e<cl_entities+MAX_EDICTS?e-cl_entities:MAX_EDICTS+MAX_STATIC_ENTITIES+(e-cl_temp_entities));
        }
        for(i=0;i<cl.num_statics;i++)add(thing,&n,&cl_static_entities[i],1,MAX_EDICTS+i);
    }
    memset(&v,0,sizeof v);
    VectorCopy(r_refdef.vieworg,v.at);
    v.yaw=r_refdef.viewangles[YAW];v.pitch=r_refdef.viewangles[PITCH];v.roll=r_refdef.viewangles[ROLL];
    v.focus=seen.width*0.5/tan(r_refdef.fov_x*M_PI/360);v.time=cl.time;
    v.half=seen.y+seen.height/2;
    v.sway=r_waterwarp_.value&&where<=CONTENTS_WATER&&seen.width==320; /* not around a smaller one */
    v.thing=thing;v.things=n;
    v.light=light;v.lights=lights();v.style=styles();
    if(r_drawviewmodel_.value&&r_drawentities_.value&&!chase_active.value&&cl.viewent.model&&cl.stats[STAT_HEALTH]>0&&!(cl.items&IT_INVISIBILITY)){
        v.weapon=number_of(cl.viewent.model);v.weapon_frame=cl.viewent.frame;
        VectorSubtract(cl.viewent.origin,r_refdef.vieworg,d);
        v.weapon_at[0]=DotProduct(d,vright);v.weapon_at[1]=DotProduct(d,vup);v.weapon_at[2]=DotProduct(d,vpn);
        VectorCopy(cl.viewent.angles,angles);angles[PITCH]=-angles[PITCH]; /* as R_AliasSetUpTransform */
        AngleVectors(angles,ahead,right,up); /* it does not lean or kick with the view */
        rise=DotProduct(ahead,vup);
        v.weapon_turn[0]=atan2(DotProduct(ahead,vright),DotProduct(ahead,vpn))*180/M_PI;v.weapon_turn[1]=asin(rise>1?1:rise<-1?-1:rise)*180/M_PI;
        v.weapon_turn[2]=atan2(DotProduct(right,vup),DotProduct(up,vup))*180/M_PI;
    }
    r_view=&v;
    SOFT(soft_R_RenderView();)
}
#ifdef PGQ_CHECK
#define card_burst(kind,color,count,at,to,time) ((void)(kind),(void)(color)) /* they fly by chance, not where Quake's do */
#endif
/* Dots: the card has the kinds of r_part.c and moves them by itself */
void R_RunParticleEffect(vec3_t org,vec3_t dir,int color,int count){
    vec3_t v;
    if(count==1024){R_ParticleExplosion(org);return;} /* a rocket */
    VectorScale(dir,15,v);
    card_burst(CARD_SPRAY,color&~7,count,org,v,cl.time);
}
void R_ParseParticleEffect(void){
    vec3_t org,dir;int i,count,color;
    for(i=0;i<3;i++)org[i]=MSG_ReadCoord();
    for(i=0;i<3;i++)dir[i]=MSG_ReadChar()*(1.0/16);
    count=MSG_ReadByte();color=MSG_ReadByte();
    R_RunParticleEffect(org,dir,color,count==255?1024:count);
}
void R_ParticleExplosion(vec3_t org){card_burst(CARD_BOOM,0,512,org,vec3_origin,cl.time);card_burst(CARD_BOOM2,0,512,org,vec3_origin,cl.time);}
void R_BlobExplosion(vec3_t org){card_burst(CARD_BLOB,66,512,org,vec3_origin,cl.time);card_burst(CARD_BLOB2,150,512,org,vec3_origin,cl.time);}
void R_ParticleExplosion2(vec3_t org,int start,int length){card_burst(CARD_COLORS,start,512,org,vec3_origin,cl.time);}
void R_LavaSplash(vec3_t org){card_burst(CARD_LAVA,224,1024,org,vec3_origin,cl.time);}
void R_TeleportSplash(vec3_t org){card_burst(CARD_TELEPORT,7,896,org,vec3_origin,cl.time);}
void R_RocketTrail(vec3_t start,vec3_t end,int type){
    static const byte kind[7]={CARD_FIRE,CARD_SMOKE,CARD_BLOOD,CARD_TRACER,CARD_BLOOD,CARD_TRACER,CARD_VOOR},color[7]={0,0,67,52,67,230,152};
    static int turn;vec3_t v;float n;
    if(type<0||type>6)return;
    VectorSubtract(end,start,v);n=Length(v)/(type==4?6:3);
    card_burst(kind[type],color[type]+(kind[type]==CARD_TRACER?(turn++&4)<<1:0),(int)(n+0.999),start,end,cl.time);
}
void R_EntityParticles(entity_t *e){}
void R_PushDlights(void){SOFT(soft_R_PushDlights();)}
/* The card finds these by itself */
void R_InitSky(texture_t *t){SOFT(soft_R_InitSky(t);)}
void R_AddEfrags(entity_t *e){SOFT(soft_R_AddEfrags(e);)}
void R_RemoveEfrags(entity_t *e){SOFT(soft_R_RemoveEfrags(e);)}
void D_FlushCaches(void){SOFT(soft_D_FlushCaches();)}
void D_BeginDirectRect(int x,int y,byte *p,int w,int h){}
void D_EndDirectRect(int x,int y,int w,int h){}
void D_EnableBackBufferAccess(void){}
void D_DisableBackBufferAccess(void){}
void D_UpdateRects(vrect_t *r){}
