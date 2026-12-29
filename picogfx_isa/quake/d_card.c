/* SPDX-License-Identifier: GPL-2.0-or-later
 * The status bar, console, menus and text of Quake for the PicoGFX: in place of draw.c of WinQuake.
 * The card has the pictures and letters and draws them by itself; here is only what to draw where.
 * After draw.c, Copyright (C) 1996-1997 Id Software, Inc. */
#include "quakedef.h"
#include "card.h"
#ifdef PGQ_CHECK /* draw.c does the same for Quake's own picture */
#include "check.h"
#define SOFT(call) call
#else
#define SOFT(call) /* only in check.c */
#endif
qpic_t *draw_disc;
static byte *letters;static qpic_t *back;
qpic_t *Draw_PicFromWad(char *name){return W_GetLumpName(name);}
/* A file is read once and stays where it is, as the card knows it by its address. */
qpic_t *Draw_CachePic(char *path){
    enum { PICS=128 };
    static struct { char name[MAX_QPATH];qpic_t *pic; } kept[PICS];static int n;
    int i,h,size;qpic_t *p;
    for(i=0;i<n;i++)if(!strcmp(path,kept[i].name))return kept[i].pic;
    size=COM_OpenFile(path,&h);
    if(h==-1||n==PICS||strlen(path)>=MAX_QPATH||!(p=(qpic_t *)malloc(size+8)))Sys_Error("Draw_CachePic: failed to load %s",path);
    Sys_FileRead(h,p,size);COM_CloseFile(h);
    SwapPic(p);
    if(size<8||p->width<1||p->height<1||p->width>320||p->height>240||p->width*p->height>size-8)Sys_Error("Draw_CachePic: %s is damaged",path);
    strcpy(kept[n].name,path);kept[n++].pic=p;
    return p;
}
void Draw_Init(void){
    letters=W_GetLumpName("conchars");draw_disc=W_GetLumpName("disc");back=W_GetLumpName("backtile");
    SOFT(soft_Draw_Init();)
}
void Draw_Character(int x,int y,int num){card_letter(x,y,num&255,letters);SOFT(soft_Draw_Character(x,y,num);)}
void Draw_String(int x,int y,char *s){for(;*s;s++,x+=8)Draw_Character(x,y,*s);}
void Draw_DebugChar(char num){(void)num;}
static void picture(int x,int y,qpic_t *p,int holes,byte *table){
    if(x<0||y<0||x+p->width>(int)vid.width||y+p->height>(int)vid.height)Sys_Error("Draw_Pic: bad coordinates");
    card_image(x,y,p->width,p->height,p->data,holes,table);
}
void Draw_Pic(int x,int y,qpic_t *p){picture(x,y,p,0,NULL);SOFT(soft_Draw_Pic(x,y,p);)}
void Draw_TransPic(int x,int y,qpic_t *p){picture(x,y,p,1,NULL);SOFT(soft_Draw_TransPic(x,y,p);)}
void Draw_TransPicTranslate(int x,int y,qpic_t *p,byte *table){picture(x,y,p,1,table);SOFT(soft_Draw_TransPicTranslate(x,y,p,table);)}
void Draw_ConsoleBackground(int lines){
    static qpic_t *p;
    if(!p){ /* with the version in its corner */
        char text[20];int i,x,y;
        p=Draw_CachePic("gfx/conback.lmp");
        if(p->width!=320||p->height!=200)Sys_Error("gfx/conback.lmp is not 320x200");
        sprintf(text,"%4.2f",VERSION);
        for(i=0;text[i];i++)for(y=0;y<8;y++)for(x=0;x<8;x++){
            byte c=letters[(text[i]>>4)*1024+(text[i]&15)*8+y*128+x];
            if(c)p->data[320*(186+y)+320-43+8*i+x]=(byte)(0x60+c);
        }
    }
    card_curtain(lines,p->data,p->height);
    SOFT(soft_Draw_ConsoleBackground(lines);)
}
void Draw_TileClear(int x,int y,int w,int h){card_repeat(x,y,w,h,back->data,back->width,back->height);SOFT(soft_Draw_TileClear(x,y,w,h);)}
void Draw_Fill(int x,int y,int w,int h,int c){card_fill(x,y,w,h,c);SOFT(soft_Draw_Fill(x,y,w,h,c);)}
void Draw_FadeScreen(void){card_fade();SOFT(soft_Draw_FadeScreen();)}
void Draw_BeginDisc(void){}
void Draw_EndDisc(void){}
