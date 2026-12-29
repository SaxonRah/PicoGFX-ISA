/* SPDX-License-Identifier: GPL-2.0-or-later
 * PGCHECK: of a demo or a game, a picture each -every ones (40): how Quake's own renderer draws it, how the card has drawn it, and
 * the difference, next to each other in a BMP file, and how much differs in a list. Without dots, as they fly by chance. */
#include "quakedef.h"
#include "d_local.h"
#include "card.h"
#include "check.h"
static byte colors[768];static int pictures,taken,done,every,playing;
static double last,all_same,all_near,all_off;static char lines[100][80];
void check_colors(const unsigned char *palette){memcpy(colors,palette,sizeof colors);}
void check_start(unsigned char *palette){
    int i=COM_CheckParm("-every"),n=D_SurfaceCacheForRes(320,240);void *cache=malloc(n);
    every=i&&i+1<com_argc?atoi(com_argv[i+1]):40;if(every<1)every=40;
    vid.maxwarpheight=WARP_HEIGHT;
    d_pzbuffer=(short *)malloc(320*240*2);
    if(!cache||!d_pzbuffer)Sys_Error("Not enough memory");
    D_InitCaches(cache,n);
    check_colors(palette);
}
static void put(byte *p,unsigned v){int i;for(i=0;i<4;i++)p[i]=(byte)(v>>8*i);}
/* Three pictures next to each other, 8 bits a pixel. */
static int bmp(const char *name,const byte *a,const byte *b,const byte *c){
    static byte head[54+1024];int i,y,good;FILE *f=fopen(name,"wb");
    if(!f)return 0;
    memset(head,0,sizeof head);
    head[0]='B';head[1]='M';put(head+2,sizeof head+960*240);put(head+10,sizeof head);put(head+14,40);put(head+18,960);put(head+22,240);
    head[26]=1;head[28]=8;put(head+34,960*240);put(head+46,256);
    for(i=0;i<256;i++){head[54+4*i]=colors[3*i+2];head[55+4*i]=colors[3*i+1];head[56+4*i]=colors[3*i];}
    good=fwrite(head,1,sizeof head,f)==sizeof head;
    for(y=239;y>=0;y--)good=good&&fwrite(a+320*y,1,320,f)==320&&fwrite(b+320*y,1,320,f)==320&&fwrite(c+320*y,1,320,f)==320;
    return !fclose(f)&&good;
}
const char *check_picture(const card_view *v,const unsigned char *soft,const char *folder){
    static byte card[320*240],off[320*240];int i,j,same=0,near_one=0;double sum=0;const char *wrong;char name[MAX_OSPATH];
    if(playing&&(!cls.demoplayback||cls.signon!=SIGNONS||cl.time<last)){key_dest=key_console;Cbuf_AddText("quit\n");playing=0;done=1;return NULL;} /* the demo is over; from the console it quits without a question */
    if(done||!v||cls.signon!=SIGNONS)return NULL;
    playing=cls.demoplayback;last=cl.time; /* a game goes on until it is left */
    if(pictures++%every||taken>=100)return NULL;
    wrong=card_read(card,v->sway);if(wrong)return wrong; /* what sways is only right on its way to the monitor */
    for(i=0;i<320*240;i++){
        const byte *a=colors+3*soft[i],*b=colors+3*card[i];int most=0;
        for(j=0;j<3;j++){int d=abs(a[j]-b[j]);if(d>most)most=d;sum+=d;}
        same+=soft[i]==card[i];near_one+=most<=16;
        off[i]=(byte)(most/16); /* the first 16 colors are gray */
    }
    sprintf(name,"%.100s/CHECK%02d.BMP",folder,taken);
    if(!bmp(name,soft,card,off))return "a picture could not be written";
    sprintf(lines[taken],"%3d  %7.2f s  %5.1f%% the same, %5.1f%% nearly, %5.2f off on average",taken,cl.time,same/768.0,near_one/768.0,sum/230400);
    taken++;all_same+=same/768.0;all_near+=near_one/768.0;all_off+=sum/230400;
    return NULL;
}
int check_report(const char *file){
    int i,good=taken&&all_near/taken>=90;FILE *f=fopen(file,"w"); /* 95 to 99 is usual */
    if(!f)return 0;
    fprintf(f,"%s\nQuake's own pictures and those of the card, CHECK00.BMP and so on: left, middle, and the difference.\nNearly: no more than 16 of 255 off in red, green and blue.\n",card_about());
    for(i=0;i<taken;i++)fprintf(f,"%s\n",lines[i]);
    if(taken)fprintf(f,"all            %5.1f%% the same, %5.1f%% nearly, %5.2f off on average\n",all_same/taken,all_near/taken,all_off/taken);
    fputs(card_times(),f);
    fprintf(f,"RESULT: %s\n",good?"PASS, the card draws what Quake does":taken?"FAIL, less than 90% is nearly the same":"FAIL, no picture was compared");
    fclose(f);return good;
}
