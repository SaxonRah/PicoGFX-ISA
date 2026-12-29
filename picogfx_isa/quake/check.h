/* SPDX-License-Identifier: GPL-2.0-or-later
 * PGCHECK: Quake's own renderer and the card draw the same moment. */
#ifndef PGQ_CHECK_H
#define PGQ_CHECK_H
void soft_R_Init(void);
void soft_R_InitTextures(void);
void soft_R_ViewChanged(vrect_t *in,int lineadj,float aspect);
void soft_R_NewMap(void);
void soft_R_RenderView(void);
void soft_R_PushDlights(void);
void soft_R_InitSky(texture_t *t);
void soft_R_AddEfrags(entity_t *e);
void soft_R_RemoveEfrags(entity_t *e);
void soft_D_FlushCaches(void);
void soft_Draw_Init(void);
void soft_Draw_Character(int x,int y,int num);
void soft_Draw_Pic(int x,int y,qpic_t *p);
void soft_Draw_TransPic(int x,int y,qpic_t *p);
void soft_Draw_TransPicTranslate(int x,int y,qpic_t *p,byte *table);
void soft_Draw_ConsoleBackground(int lines);
void soft_Draw_TileClear(int x,int y,int w,int h);
void soft_Draw_Fill(int x,int y,int w,int h,int c);
void soft_Draw_FadeScreen(void);
void check_start(unsigned char *palette);
void check_colors(const unsigned char *palette);
const char *check_picture(const card_view *v,const unsigned char *soft,const char *folder); /* after a picture, NULL: without 3D; what went wrong */
int check_report(const char *file);
#endif
