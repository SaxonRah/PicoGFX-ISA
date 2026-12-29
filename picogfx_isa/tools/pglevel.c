/* SPDX-License-Identifier: GPL-2.0-or-later
 * PGLEVEL: a level of your own Quake, drawn by the card. The level goes to the card's
 * 8 MB once; for each picture the PC only finds out which walls can be seen, as Quake
 * does, and sends their numbers and the camera, and where monsters, items and the weapon are.
 *   PGLEVEL PAK0.PAK [DEMO1]        Quake's recorded demo, three times, then fly around yourself
 *   PGLEVEL PAK0.PAK DEMO1 TEST     without the flying; results also in PGLEVEL.TXT
 *   PGLEVEL PAK0.PAK DEMO1 FLY      only the flying
 * Build: wcl386 -bt=dos -l=causeway -ox -fp5 -fpi87 pglevel.c */
#include <dos.h>
#include "pgfx_dos.h"
#include "../common/pgfx_quake.h"
enum { OP_INFO=1, OP_3D_SCENE=15, OP_3D_CAMERA=17, OP_3D_MEMORY=18, MEMORY=3, LARGE=0x100, LIST=0x200 /* times 65536 */, KEEP=1, FOCUS=160,
    LIVE=1 /* do not wait for the monitor */, EMPTY=0x100 /* no monsters, items or weapon; not for the card */ };
static qk_level level;static const u8 *from;
static void fill(u8 *b,u32 at,unsigned n){memcpy(b,from+at,n);}
static u32 twice; /* parts that did not arrive the first time */
static int to_card(u32 at,const void *p,u32 n){
    while(n){
        unsigned c=n<32768u?(unsigned)n:32768u;int r;
        from=(const u8 *)p;
        r=pg_block((u16)at,(u16)(at>>16),(u16)c,1,MEMORY,fill);
        if(r){say("Refused at %08lX\n",at);return r;}
        twice+=pg_again;
        at+=c;p=(const u8 *)p+c;n-=c;
    }
    return PG_OK;
}
static u32 get32(const u8 *p){return get16(p)|(u32)get16(p+2)<<16;}
/* What the card says about the picture before this one */
static struct { u32 frames,draw_us,frame_us,copied;u16 walls,dropped,walls_us,sort_us,wait_us,things_us; } card;
/* Microseconds, from the timer chip and the BIOS's count of its rounds. */
static double ticks(void){
    static double last;double t;u32 a,b;unsigned n;
    volatile u32 *round=(volatile u32 *)0x46c;
    do{a=*round;outp(0x43,0);n=inp(0x40);n|=inp(0x40)<<8;b=*round;}while(a!=b);
    t=a*65536.0+(65536.0-(n?n:65536.0));
    while(t<last&&last-t<70000.0)t+=65536.0; /* a round that has not been counted yet */
    last=t;
    return t*(1e6/1193182.0);
}
static void ticks_start(void){outp(0x43,0x34);outp(0x40,0);outp(0x40,0);} /* one by one, not two by two; still 18.2 rounds a second */
/* Where the PC's time went for a picture: finding what is visible, sending that, sending the camera */
typedef struct { double look,send,go; } pc_time;
static pc_time pc,pc_before;
static int listed,lost;
static int picture(const qk_view *v,int how){
    static unsigned short list[QK_LIST];
    long pos[3];unsigned short yaw,pitch,roll;u8 d[23];int i,r;
    double t0=ticks(),t1,t2;
    pc_before=pc;
    listed=qk_visible(&level,v,FOCUS,list,&lost);t1=ticks();
    if(listed){r=to_card((u32)LIST<<16,list,2ul*listed);if(r)return r;}
    qk_camera(v,pos,&yaw,&pitch,&roll);
    for(i=0;i<3;i++)put32(d+4*i,(u32)pos[i]);
    put16(d+12,yaw);put16(d+14,pitch);put16(d+16,roll);put16(d+18,FOCUS);d[20]=(u8)how;put16(d+21,(u16)listed);
    t2=ticks();
    r=pg_command(OP_3D_CAMERA,d,23,1,3);if(r)return r;
    pc.look=t1-t0;pc.send=t2-t1;pc.go=ticks()-t2;
    card.frames=get32(pg_reply);card.draw_us=get32(pg_reply+4);card.frame_us=get32(pg_reply+8);
    card.walls=get16(pg_reply+12);card.dropped=get16(pg_reply+14);card.copied=get16(pg_reply+16);card.things_us=get16(pg_reply+18);
    card.walls_us=get16(pg_reply+20);card.sort_us=get16(pg_reply+22);card.wait_us=get16(pg_reply+24);
    return PG_OK;
}
/* how with LIVE: every picture of the demo as fast as it can, as Quake's timedemo.
 * Otherwise at its own speed, in step with the monitor. */
static int demo(int how,const char *name){
    double t=0,all=0,draw=0,prepare=0,sort=0,wait=0,things=0,walls=0,sent=0,copied=0,end=level.view[level.views-1].t;
    u32 worst=0,slow=0;unsigned n=0,over=0,late=0,most=0,left=0;int i=0,live=how&LIVE;pc_time sum={0,0,0},top={0,0,0},slow_sum={0,0,0};double slow_draw=0;
    for(;live?i<level.views:t<end;i++){
        qk_view v;int r;u32 before=card.frames;
        if(live)v=level.view[i];else qk_at(&level,t,&v);
        if(how&EMPTY){v.before=NULL;v.weapon=0;}
        r=picture(&v,how&255);
        if(r){say("The card stopped answering: %d\n",r);return 0;}
        sent+=listed;left+=lost;
        if(card.frames!=before&&i>4){
            n++;all+=card.frame_us;draw+=card.draw_us;prepare+=card.walls_us;sort+=card.sort_us;wait+=card.wait_us;things+=card.things_us;walls+=card.walls;copied+=card.copied;left+=card.dropped;
            if(card.draw_us>slow)slow=card.draw_us;
            if(card.draw_us>30000ul)over++;
            if(card.frame_us>worst)worst=card.frame_us;
            sum.look+=pc_before.look;sum.send+=pc_before.send;sum.go+=pc_before.go;
            if(pc_before.look>top.look)top.look=pc_before.look;
            if(pc_before.send>top.send)top.send=pc_before.send;
            if(pc_before.go>top.go)top.go=pc_before.go;
            if(card.frame_us>40000ul){late++;slow_sum.look+=pc_before.look;slow_sum.send+=pc_before.send;slow_sum.go+=pc_before.go;slow_draw+=card.draw_us;}
            if(card.walls>most)most=card.walls;
        }
        t+=card.frame_us&&card.frame_us<200000ul?card.frame_us/1e6:0.02;
        if(kbhit()&&getch()==27)return 0;
    }
    if(!n){say("No pictures\n");return 0;}
    say("%s: %u pictures, %.1f a second, the slowest %.1f ms\n",name,n,n*1e6/all,worst/1e3);
    if(!live)say("  %u of them (%.1f%%) came later than 1/30 second after the one before\n",late,100.0*late/n);
    say("  the card draws one in %.1f ms on average, %.1f ms at most, %u took more than 30 ms\n",draw/n/1e3,slow/1e3,over);
    say("  of that %.1f ms for the walls, %.1f ms for their order and textures, %.1f ms for monsters' corners, %.1f ms for the pixels, the last %.1f ms of them waiting for the other core\n",
        prepare/n/1e3,sort/n/1e3,things/n/1e3,(draw-prepare-sort-things)/n/1e3,wait/n/1e3);
    say("  the PC: %.1f ms to find what is visible (%.1f at most), %.1f ms to send it (%.1f), %.1f ms for the camera (%.1f), both with waiting for the card\n",
        sum.look/n/1e3,top.look/1e3,sum.send/n/1e3,top.send/1e3,sum.go/n/1e3,top.go/1e3);
    if(!live&&late)say("  the late ones: %.1f ms to find what is visible, %.1f ms to send it, %.1f ms for the camera, %.1f ms to draw\n",slow_sum.look/late/1e3,slow_sum.send/late/1e3,slow_sum.go/late/1e3,slow_draw/late/1e3);
    say("  %.0f walls on average, %u at most, %u left out; %.0f sent; %.1f KB of textures copied\n",walls/n,most,left,sent/i,copied/n/1024);
    return 1;
}
static volatile u8 key[128];
static void (__interrupt __far *old_int9)(void);
static void __interrupt __far int9(void){
    u8 c=(u8)inp(0x60);
    if(c!=0xe0&&c!=0xe1)key[c&127]=(u8)!(c&128);
    _chain_intr(old_int9);
}
static int fly(void){
    qk_view v=level.view[0];int r=PG_OK;
    puts("Fly: arrow keys or W A S D, Page Up and Page Down look up and down, Shift is faster, Esc ends.");
    v.roll=0;v.pitch=0;
    memset((void *)key,0,sizeof key);
    old_int9=_dos_getvect(9);_dos_setvect(9,int9);
    while(!key[1]){
        double s=card.frame_us&&card.frame_us<200000ul?card.frame_us/1e6:0.02,k=3.14159265358979/180,f,g,go[3];int i;
        v.yaw+=(float)(s*110*((key[0x4b]!=0)-(key[0x4d]!=0)));
        v.pitch+=(float)(s*70*((key[0x51]!=0)-(key[0x49]!=0)));
        if(v.pitch>80)v.pitch=80;
        if(v.pitch<-80)v.pitch=-80;
        f=s*(key[0x2a]||key[0x36]?600:250);g=f*((key[0x20]!=0)-(key[0x1e]!=0));f*=(key[0x48]||key[0x11])-(key[0x50]||key[0x1f]);
        go[0]=f*cos(v.yaw*k)*cos(v.pitch*k)+g*sin(v.yaw*k);go[1]=f*sin(v.yaw*k)*cos(v.pitch*k)-g*cos(v.yaw*k);go[2]=-f*sin(v.pitch*k);
        for(i=0;i<3;i++){ /* not into a wall */
            float to[3];
            memcpy(to,v.at,sizeof to);to[i]+=(float)(go[i]+(go[i]>0?12:go[i]<0?-12:0));
            if(level.leaves[qk_leaf_at(&level,to)].what!=-2)v.at[i]+=(float)go[i];
        }
        v.t+=s;
        r=picture(&v,0);
        if(r)break;
        while(kbhit())getch();
    }
    _dos_setvect(9,old_int9);
    while(kbhit())getch();
    if(r)say("The card stopped answering: %d\n",r);
    return !r;
}
static int failed(const char *why,int r){say("RESULT: FAIL, %s",why);if(r)say(": %d",r);say("\n");return 1;}
int main(int ac,char **av){
    int test=ac<4||!stricmp(av[3],"TEST"),go=ac<4||!stricmp(av[3],"FLY"),r;
    char name[80];FILE *pak;u8 d[9];clock_t t;u32 large;
    if(ac<2||(!test&&!go)){puts("PGLEVEL PAK0.PAK [DEMO1 [TEST or FLY]]");return 1;}
    if(test)pg_log=fopen("PGLEVEL.TXT","w");
    if(!pg_open())return failed("no PicoGFX at port 2A0h",0);
    r=pg_command(OP_INFO,0,0,1,3);
    if(r)return failed("the Pico Plus 2 does not answer",r);
    if(pg_reply[0]<17)return failed("the Pico Plus 2 needs firmware v0.24: .\\pgfx.ps1 flash-pico",0);
    r=pg_command(OP_3D_MEMORY,0,0,1,3);large=r?0:get32(pg_reply);
    if(!large)return failed("the card finds no 8 MB memory",r);
    pak=fopen(av[1],"rb");
    if(!pak)return failed("the PAK0.PAK of Quake is not there",0);
    sprintf(name,"%.60s.dem",ac>2?av[2]:"demo1");strlwr(name);
    if(!qk_demo(&level,pak,name)||!qk_scene(&level,pak))return failed(level.why?level.why:"not enough memory",0);
    fclose(pak);
    if(level.size>large)return failed("the level is larger than the card's memory",0);
    t=clock();
    r=to_card((u32)LARGE<<16,level.scene,level.size);
    if(!r){put32(d,level.size);put32(d+4,(u32)LARGE<<16);d[8]=KEEP;r=pg_command(OP_3D_SCENE,d,9,1,3);}
    if(r)return failed("the level did not arrive",r);
    say("%s, %s: %u walls, %lu KB, on the card in %.1f s, %lu parts sent twice\n",name,level.map,level.walls,level.size/1024,(double)(clock()-t)/CLOCKS_PER_SEC,twice);
    twice=0;
    if(test){
        printf("The demo as fast as it can, without and with monsters, then at its own speed (%.0f seconds). Esc ends.\n",level.view[level.views-1].t);
        ticks_start();
        if(!demo(LIVE|EMPTY,"As fast as it can, only walls")||!demo(LIVE,"As fast as it can, with monsters, items and the weapon")||!demo(0,"In step with the monitor"))return failed("not finished",0);
        say("%lu parts of the lists sent twice\n",twice);
        say("RESULT: PASS\n");
    }
    if(go&&!fly())return 1;
    return 0;
}
