/* SPDX-License-Identifier: GPL-2.0-or-later
 * Quake on the PC for the PicoGFX: files, clock, keyboard and mouse. 32-bit DOS, Open Watcom. In place of sys_dos.c, vid_*.c and
 * in_dos.c of WinQuake; the key tables and the way of the mouse are from there,
 * Copyright (C) 1996-1997 Id Software, Inc. */
#include <dos.h>
#include <conio.h>
#include <direct.h>
#include <float.h>
#include <i86.h>
#include "quakedef.h"
#include "dosisms.h"
#include "card.h"
#ifdef PGQ_CHECK
#include "check.h"
#endif
qboolean isDedicated;extern const card_view *r_view;
static int screen_on,at_port;static const char *save_dir="PGQUAKE";
#ifdef PGQ_CHECK
#define PROGRAM "PGCHECK"
#else
#define PROGRAM "PGQUAKE"
#endif
/* ---- files */
enum { FILES=40 };
static FILE *file[FILES];
int Sys_FileOpenRead(char *path,int *handle){
    int i,n;
    for(i=1;i<FILES&&file[i];i++){}
    if(i==FILES)Sys_Error("Too many files are open");
    *handle=-1;
    file[i]=fopen(path,"rb");if(!file[i])return -1;
    fseek(file[i],0,SEEK_END);n=ftell(file[i]);fseek(file[i],0,SEEK_SET);
    *handle=i;return n;
}
int Sys_FileOpenWrite(char *path){
    int i;
    for(i=1;i<FILES&&file[i];i++){}
    if(i==FILES)Sys_Error("Too many files are open");
    file[i]=fopen(path,"wb");if(!file[i])Sys_Error("Cannot write %s",path);
    return i;
}
void Sys_FileClose(int h){fclose(file[h]);file[h]=NULL;}
void Sys_FileSeek(int h,int at){fseek(file[h],at,SEEK_SET);}
int Sys_FileRead(int h,void *to,int n){return fread(to,1,n,file[h]);}
int Sys_FileWrite(int h,void *from,int n){return fwrite(from,1,n,file[h]);}
int Sys_FileTime(char *path){FILE *f=fopen(path,"rb");if(!f)return -1;fclose(f);return 1;}
void Sys_mkdir(char *path){mkdir(path);}
/* ---- the screen. That of the PC stays as it is, as text */
static byte pixels[320*240]; /* nobody draws there but the check program; Quake wants to know where it is */
static void must(const char *wrong){if(wrong)Sys_Error("%s",wrong);}
void VID_SetPalette(unsigned char *p){
#ifdef PGQ_CHECK
    check_colors(p);
#endif
    if(screen_on)must(card_colors(p));}
void VID_ShiftPalette(unsigned char *p){VID_SetPalette(p);}
void VID_Init(unsigned char *palette){
    must(card_open());
    vid.width=vid.conwidth=vid.maxwarpwidth=320;vid.height=vid.conheight=vid.maxwarpheight=240;
    vid.aspect=1;vid.numpages=1;
    vid.colormap=host_colormap;vid.fullbright=256-LittleLong(*((int *)vid.colormap+2048));
    vid.buffer=vid.conbuffer=pixels;vid.rowbytes=vid.conrowbytes=320;
    memset(pixels,255,sizeof pixels);
#ifdef PGQ_CHECK
    check_start(palette);
#endif
    puts(at_port?"\nQuake is on the monitor of the PicoGFX.":
        "\nQuake is on the monitor of the PicoGFX. Keyboard and mouse work while this window has them:\nclick into it once.");
    screen_on=1;
    VID_SetPalette(palette);
    /* settings and saved games go to a folder of their own (-save), not to that of the user's Quake */
    COM_AddGameDirectory((char *)save_dir);
}
void VID_Shutdown(void){screen_on=0;}
void VID_Update(vrect_t *r){
    const card_view *v=r_view;
    r_view=NULL;
    must(card_picture(v));
#ifdef PGQ_CHECK
    must(check_picture(v,pixels,save_dir));
#endif
}
/* ---- keyboard */
static byte keys[128]={
    0,27,'1','2','3','4','5','6','7','8','9','0','-','=',K_BACKSPACE,9,
    'q','w','e','r','t','y','u','i','o','p','[',']',13,K_CTRL,'a','s',
    'd','f','g','h','j','k','l',';','\'','`',K_SHIFT,'\\','z','x','c','v',
    'b','n','m',',','.','/',K_SHIFT,'*',K_ALT,' ',0,K_F1,K_F2,K_F3,K_F4,K_F5,
    K_F6,K_F7,K_F8,K_F9,K_F10,0,0,K_HOME,K_UPARROW,K_PGUP,'-',K_LEFTARROW,'5',K_RIGHTARROW,'+',K_END,
    K_DOWNARROW,K_PGDN,K_INS,K_DEL,0,0,0,K_F11,K_F12};
static volatile byte typed[256];static volatile unsigned typed_n;static unsigned read_n;
static void (__interrupt __far *old_int9)(void);
static void __interrupt __far int9(void){
    typed[typed_n&255]=(byte)inp(0x60);typed_n++;
    outp(0x61,inp(0x61)|0x80);outp(0x61,inp(0x61)&0x7f);outp(0x20,0x20);
}
static void keys_off(void){if(old_int9){_dos_setvect(9,old_int9);old_int9=0;}}
/* The number pad types digits in the console and in messages, and is Home, End and so on elsewhere, as in WinQuake. */
void Sys_SendKeyEvents(void){
    static byte sent[128],extended;
    while(read_n!=typed_n){
        byte c=typed[read_n++&255],k=c&127,key=keys[k];
        if(c==0xe0||c==0xe1){extended=c;continue;}
        if((extended==0xe0&&(k==0x2a||k==0x36))||extended==0xe1){extended=0;continue;} /* not a key: a Shift that the keyboard puts around the arrows, and Pause */
        if(!(c&128)){
            if(!extended&&k>=0x47&&k<=0x53&&(key_dest==key_console||key_dest==key_message||(key_dest==key_game&&con_forcedup)))
                key="789-456+1230."[k-0x47];
            sent[k]=key;
        }else if(sent[k]){key=sent[k];sent[k]=0;}
        extended=0;
        if(key)Key_Event(key,!(c&128));
    }
}
/* ---- mouse */
static cvar_t m_filter={"m_filter","0"};
static int mouse,buttons,old_x,old_y;
static int mouse_call(int f,int *x,int *y){
    union REGS r;
    memset(&r,0,sizeof r);r.w.ax=(unsigned short)f;int386(0x33,&r,&r);
    if(x){*x=(short)r.w.cx;*y=(short)r.w.dx;}
    return f?r.w.bx:r.w.ax;
}
void IN_Init(void){
    Cvar_RegisterVariable(&m_filter);
    if(COM_CheckParm("-nomouse"))return;
    mouse=mouse_call(0,NULL,NULL)!=0;
    Con_Printf(mouse?"Mouse found\n":"No mouse\n");
}
void IN_Shutdown(void){}
void IN_Commands(void){
    int now,i;
    if(!mouse)return;
    now=mouse_call(3,NULL,NULL);
    for(i=0;i<3;i++)if((now^buttons)>>i&1)Key_Event(K_MOUSE1+i,now>>i&1);
    buttons=now;
}
void IN_Move(usercmd_t *cmd){
    int mx,my;float x,y;
    if(!mouse)return;
    mouse_call(11,&mx,&my);
    x=mx;y=my;
    if(m_filter.value){x=(mx+old_x)*0.5;y=(my+old_y)*0.5;}
    old_x=mx;old_y=my;
    x*=sensitivity.value;y*=sensitivity.value;
    if((in_strafe.state&1)||(lookstrafe.value&&(in_mlook.state&1)))cmd->sidemove+=m_side.value*x;
    else cl.viewangles[YAW]-=m_yaw.value*x;
    if(in_mlook.state&1)V_StopPitchDrift();
    if((in_mlook.state&1)&&!(in_strafe.state&1)){
        cl.viewangles[PITCH]+=m_pitch.value*y;
        if(cl.viewangles[PITCH]>80)cl.viewangles[PITCH]=80;
        if(cl.viewangles[PITCH]<-70)cl.viewangles[PITCH]=-70;
    }else if((in_strafe.state&1)&&noclip_anglehack)cmd->upmove-=m_forward.value*y;
    else cmd->forwardmove-=m_forward.value*y;
}
/* ---- what snd_dos.c needs: memory below 1 MB is at its own address */
int dos_inportb(int port){return inp(port);}
void dos_outportb(int port,int v){outp(port,v);}
unsigned int ptr2real(void *p){return (unsigned int)p;}
void *real2ptr(unsigned int p){return (void *)p;}
void *dos_getmemory(int size){
    union REGS r;
    memset(&r,0,sizeof r);r.w.ax=0x100;r.w.bx=(unsigned short)((size+15)/16);
    int386(0x31,&r,&r);
    return r.w.cflag?NULL:(void *)((unsigned)r.w.ax<<4);
}
qboolean GUS_Init(void){return false;}
int GUS_GetDMAPos(void){return 0;}
void GUS_Shutdown(void){}
void VCR_Init(void){}
void Con_NotifyBox(char *text);
/* ---- the rest */
double Sys_FloatTime(void){return card_seconds();}
void Sys_Printf(char *f,...){va_list a;if(screen_on)return;va_start(a,f);vprintf(f,a);va_end(a);}
char *Sys_ConsoleInput(void){return NULL;}
void Sys_Sleep(void){}
void Sys_HighFPPrecision(void){}
void Sys_LowFPPrecision(void){}
void Sys_MakeCodeWriteable(unsigned long at,unsigned long n){}
static char bench_text[100];
static void leave(int code,const char *text){
    char name[MAX_OSPATH];
    keys_off();
    sprintf(name,"%.100s/%s.TXT",save_dir,PROGRAM);
#ifdef PGQ_CHECK
    if(!check_report(name)&&!code)code=2;
#else
    card_report(name);
#endif
    if(*bench_text){FILE *f=fopen(name,"a");if(f){fprintf(f,"%s\n",bench_text);fclose(f);}}
    if(*text){FILE *f=fopen(name,"a");if(f){fprintf(f,"%s\n",text);fclose(f);}}
    printf("%s\n",text);
    exit(code);
}
void Sys_Error(char *f,...){
    static int again;static char text[1024];va_list a;
    va_start(a,f);vsprintf(text,f,a);va_end(a);
    if(!again){again=1;Host_Shutdown();}
    leave(1,text);
}
void Sys_Quit(void){Host_Shutdown();leave(0,"");}
/* -bench: leaves when the +timedemo is over, with its result, counted as Quake does. 1: that did not work */
static void bench(void){
    static int began;static double first;
    if(!first)first=realtime;
    if(cls.timedemo){began=1;return;}
    if(began){
        int n=host_framecount-1-cls.td_startframe-1;double t=realtime-cls.td_starttime;
        if(t<=0)t=1;
        sprintf(bench_text,"timedemo: %d frames %.1f seconds %.1f fps",n,t,n/t);
        Sys_Quit();
    }
    if(realtime-first>10)Sys_Error("-bench: no timedemo has started");
}
int main(int argc,char **argv){
    static quakeparms_t parms;double before,now;int i,benching=0;
    _control87(MCW_EM,MCW_EM);
    for(i=1;i<argc;i++){
        if(!strcmp(argv[i],"-bench"))benching=1;
        if(i+1<argc&&!strcmp(argv[i],"-save"))save_dir=argv[i+1];
        if(i+1<argc&&!strcmp(argv[i],"-port")){ /* real DOS */
            const char *why=card_port((unsigned)strtoul(argv[i+1],NULL,16));
            if(why){puts(why);return 1;}
            at_port=1;
        }
    }
    mkdir(save_dir);
    parms.memsize=16*1024*1024;parms.basedir=".";parms.membase=malloc(parms.memsize);
    if(!parms.membase){puts("Quake needs 32 MB of memory.");return 1;}
    COM_InitArgv(argc,argv);
    parms.argc=com_argc;parms.argv=com_argv;
    card_seconds();
    old_int9=_dos_getvect(9);_dos_setvect(9,int9);
    Host_Init(&parms);
    /* the console comes at once: each step on its way would be a new picture for the card */
    Cvar_Set("scr_conspeed","100000");
    before=Sys_FloatTime();
    for(;;){now=Sys_FloatTime();Host_Frame(now-before);before=now;if(benching)bench();}
}
