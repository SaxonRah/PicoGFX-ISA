/* SPDX-License-Identifier: GPL-2.0-or-later
 * Quake's view of the PicoGFX: a level goes to the card once, then for each picture
 * the camera and what has changed. The card finds out what can be seen. card.c has it apart from Quake's own headers. */
#ifndef PGQ_CARD_H
#define PGQ_CARD_H
typedef struct { int id,model,frame,skin,fixed;float at[3],turn[3]; } card_thing; /* id: the same in the next picture, 0-799; model: its number in the level's list; fixed: only where its place can be seen */
typedef struct {
    float at[3],yaw,pitch,roll,focus;double time;  /* focus: pixels, of a picture of 320x240 */
    int half;                                      /* the row with what is straight ahead, 0: the middle one */
    int sway;                                      /* the picture does, as under water */
    const card_thing *thing;int things;            /* monsters, items, boxes, doors */
    const float (*light)[4];int lights;            /* that come and go: where, radius */
    const unsigned char *style;                    /* 64: how bright each is now, 66 is normal */
    int weapon,weapon_frame;float weapon_at[3],weapon_turn[3]; /* right, up, ahead of the eye; degrees to the right, up, and its roll as the eye sees it */
} card_view;
/* These give NULL, or what went wrong. */
const char *card_port(unsigned port);              /* before card_open, on real DOS: where the card is, not at 2A0h */
const char *card_open(void);
const char *card_level(const char *const *name,int names,unsigned char *(*load)(const char *,unsigned long *)); /* name[1] is the map */
const char *card_colors(const unsigned char *rgb);  /* 256 */
enum { CARD_SPRAY, CARD_BOOM, CARD_BOOM2, CARD_BLOB, CARD_BLOB2, CARD_COLORS, CARD_LAVA, CARD_TELEPORT, CARD_FIRE, CARD_SMOKE, CARD_BLOOD, CARD_TRACER, CARD_VOOR };
/* What lies over the picture, of 320x240 pixels: the card draws it when the next picture comes, and it stays there. It also
 * keeps the pictures and letters, by their address, so what is at one must not change. */
void card_fill(int x,int y,int w,int h,int color);  /* 255: there is nothing any more */
void card_image(int x,int y,int w,int h,const unsigned char *px,int holes,const unsigned char *table); /* holes: a pixel of 255 is not drawn; table: 256 colors, of which 16-31 and 96-111 may be others, or NULL */
void card_repeat(int x,int y,int w,int h,const unsigned char *px,int pw,int ph); /* a small one again and again */
void card_letter(int x,int y,int letter,const unsigned char *letters); /* 16x16 of them, each 8x8 pixels */
void card_fade(void);                               /* darker, behind a menu */
void card_curtain(int n,const unsigned char *px,int h); /* the lowest n rows of a picture 320 wide and as high as the screen, at the top */
/* Many small dots that fly on by themselves; to: how fast they start, in a second, or from CARD_FIRE on where the trail ends. */
void card_burst(int kind,int color,int count,const float *at,const float *to,double time);
const char *card_picture(const card_view *v);       /* NULL: only what lies over it, if that is new */
const char *card_read(unsigned char *px,int shown); /* 320x240: the last picture as the card has drawn it, or as it went to the monitor, which is slower */
const char *card_about(void);       /* the level, in a line */
const char *card_times(void);       /* with card_port: how long the card took to answer, in a line */
void card_report(const char *file); /* times of all pictures so far */
double card_seconds(void);
#endif
