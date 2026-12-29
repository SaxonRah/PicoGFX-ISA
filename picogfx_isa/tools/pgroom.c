/* SPDX-License-Identifier: GPL-2.0-or-later
 * PGROOM: 3D on the card. The room (PGROOM.DAT) goes to the card once; after that
 * each picture is one camera and two moving things, about a hundred bytes.
 *   PGROOM        a check of the card's 8 MB memory, the same timed flight with the room
 *                 in the fast and in the 8 MB memory, then walk around yourself
 *   PGROOM TEST   without the walk; results also in PGROOM.TXT
 *   PGROOM WALK   only the walk
 * Build: wcl -bt=dos -ms -ox -fpi pgroom.c */
#include <dos.h>
#include "pgfx_dos.h"
#include "../common/pgfx_tour.h"
enum { OP_INFO=1, OP_3D_SCENE=15, OP_3D_OBJECT=16, OP_3D_CAMERA=17, OP_3D_MEMORY=18, MEMORY=3, FOCUS=170, LARGE=256 /* times 65536 */, KEEP=1, FORGET=2 };
#define PART 262144ul
static FILE *scene;static long size;
static u32 fill_at;
static void fill_scene(u8 *b,u32 at,unsigned n){
    if(at!=fill_at)fseek(scene,(long)at,SEEK_SET);
    memset(b,0,n);fread(b,1,n,scene);fill_at=at+n;
}
static void put_place(u8 *p,const long *pos,u16 yaw,u16 pitch){
    int i;
    for(i=0;i<3;i++)put32(p+4*i,(u32)pos[i]);
    put16(p+12,yaw);put16(p+14,pitch);put16(p+16,0);
}
/* What the card says about the picture before this one */
static struct { u32 frames,draw_us,frame_us;u16 tris,dropped;u32 copied; } card;
static int object(u8 n,const long *pos,u16 yaw,u16 pitch){
    u8 d[22];
    d[0]=d[1]=n;d[2]=1;d[3]=0;put_place(d+4,pos,yaw,pitch);
    return pg_command(OP_3D_OBJECT,d,22,0,3);
}
static u32 get32(const u8 *p){return get16(p)|(u32)get16(p+2)<<16;}
static int picture(double t,const long *pos,u16 yaw,u16 pitch,int live){
    long p[3];u16 a,b;u8 d[21];int r;
    tour_ring(t,p,&a,&b);r=object(TOUR_RING,p,a,b);if(r)return r;
    tour_crate(t,p,&a,&b);r=object(TOUR_CRATE,p,a,b);if(r)return r;
    put_place(d,pos,yaw,pitch);put16(d+18,FOCUS);d[20]=(u8)live;
    r=pg_command(OP_3D_CAMERA,d,21,1,3);if(r)return r;
    card.frames=get32(pg_reply);card.draw_us=get32(pg_reply+4);card.frame_us=get32(pg_reply+8);
    card.tris=get16(pg_reply+12);card.dropped=get16(pg_reply+14);card.copied=get32(pg_reply+16);
    return PG_OK;
}
/* The room to the card, and how it should use it. large: 0, or LARGE */
static int send_room(u16 large,int flags){
    u8 d[9];int r;
    fill_at=0xfffffffful;
    r=pg_block(0,large,(u16)size,1,MEMORY,fill_scene);if(r)return r;
    put32(d,(u32)size);put16(d+4,0);put16(d+6,large);d[8]=(u8)flags;
    return pg_command(OP_3D_SCENE,d,9,1,3);
}
/* Only how the card uses a room that is there already */
static int use_room(int flags){
    u8 d[9];
    put32(d,(u32)size);put16(d+4,0);put16(d+6,LARGE);d[8]=(u8)flags;
    return pg_command(OP_3D_SCENE,d,9,1,3);
}
static u32 large_size(void){return pg_command(OP_3D_MEMORY,0,0,1,3)==PG_OK?get32(pg_reply):0;}
/* Fills all of the large memory with a pattern and then reads all of it; twice, the second time with every bit the other way. */
static int check_large(u32 bytes){
    double us[2];u32 at,bad=0;int what,r;u8 d[5];
    us[0]=us[1]=0;
    for(what=0;what<4;what++)for(at=0;at<bytes;at+=PART){
        d[0]=(u8)what;put32(d+1,at);
        r=pg_command(OP_3D_MEMORY,d,5,1,3);
        if(r){say("The card stopped answering: %d\n",r);return 0;}
        us[what&1]+=get32(pg_reply+4);bad+=get32(pg_reply+8);
    }
    say("%lu MB memory: %lu errors; written with %.1f MB/s, read with %.1f MB/s\n",bytes>>20,bad,2.0*bytes/us[0],2.0*bytes/us[1]);
    return !bad;
}
static double mean_ms[4];static int flights;
static int flight(int live,double seconds,const char *name){
    double t=0,all=0,draw=0,copied=0;u32 worst=0,slow=0;u16 most=0,least=0xffff;unsigned n=0,lost=0;
    clock_t start=clock();
    while(t<seconds&&clock()-start<(clock_t)(3*seconds)*CLOCKS_PER_SEC){
        long pos[3];u16 yaw,pitch;int r;u32 before=card.frames;
        tour_camera(t,pos,&yaw,&pitch);
        r=picture(t,pos,yaw,pitch,live);
        if(r){say("The card stopped answering: %d\n",r);return 0;}
        /* The first two answers are about pictures from before this flight. */
        if(card.frames!=before&&t>0.3){
            n++;all+=card.frame_us;draw+=card.draw_us;lost+=card.dropped;copied+=card.copied;
            if(card.draw_us>slow)slow=card.draw_us;
            if(card.frame_us>worst)worst=card.frame_us;
            if(card.tris>most)most=card.tris;
            if(card.tris<least)least=card.tris;
        }
        t+=card.frame_us&&card.frame_us<200000ul?card.frame_us/1e6:0.02;
        if(kbhit()&&getch()==27)return 0;
    }
    if(!n){say("No pictures\n");return 0;}
    say("%s: %u pictures, %.1f a second, the slowest %.1f ms\n",name,n,n*1e6/all,worst/1e3);
    say("  the card draws one in %.1f ms on average, %.1f ms at most; %u to %u triangles, %u left out\n",draw/n/1e3,slow/1e3,least,most,lost);
    if(copied>0)say("  %.1f KB of textures copied for a picture on average\n",copied/n/1024);
    if(live&&flights<4)mean_ms[flights++]=draw/n/1e3;
    return 1;
}
static volatile u8 key[128];
static void (__interrupt __far *old_int9)(void);
static void __interrupt __far int9(void){
    u8 c=(u8)inp(0x60);
    if(c!=0xe0&&c!=0xe1)key[c&127]=(u8)!(c&128);
    _chain_intr(old_int9);
}
/* What cannot be walked through: middle, half width */
static const double solid[][3]={{-2.5,-2.5,0.4},{2.5,-2.5,0.4},{-2.5,2.5,0.4},{2.5,2.5,0.4},{-4.9,1.2,0.6},{1.0,-5.1,0.6}};
static int free_at(double x,double z){
    unsigned i;
    if(fabs(x)>5.65||fabs(z)>5.65)return 0;
    for(i=0;i<sizeof solid/sizeof *solid;i++)
        if(fabs(x-solid[i][0])<solid[i][2]+0.3&&fabs(z-solid[i][1])<solid[i][2]+0.3)return 0;
    return 1;
}
static void walk(void){
    double x=0,z=-4.2,yaw=0,pitch=0,t=0;int r=PG_OK;
    puts("Walk: arrow keys or W A S D, Page Up and Page Down look up and down, Esc ends.");
    memset((void *)key,0,sizeof key);
    old_int9=_dos_getvect(9);_dos_setvect(9,int9);
    while(!key[1]){
        long pos[3];double s,f,g,nx,nz;
        s=card.frame_us&&card.frame_us<200000ul?card.frame_us/1e6:0.02;
        t+=s;
        yaw+=s*0.28*((key[0x4d]!=0)-(key[0x4b]!=0));
        pitch+=s*0.15*((key[0x49]!=0)-(key[0x51]!=0));
        if(pitch>0.2)pitch=0.2;
        if(pitch<-0.2)pitch=-0.2;
        f=s*3*((key[0x48]||key[0x11])-(key[0x50]||key[0x1f]));
        g=s*2.5*((key[0x20]!=0)-(key[0x1e]!=0));
        nx=x+f*sin(yaw*TOUR_TURN)+g*cos(yaw*TOUR_TURN);
        nz=z+f*cos(yaw*TOUR_TURN)-g*sin(yaw*TOUR_TURN);
        if(free_at(nx,z))x=nx;
        if(free_at(x,nz))z=nz;
        pos[0]=tour_pos(x);pos[1]=tour_pos(1.6);pos[2]=tour_pos(z);
        r=picture(t,pos,tour_angle(yaw),tour_angle(pitch),0);
        if(r)break;
        while(kbhit())getch();
    }
    _dos_setvect(9,old_int9);
    while(kbhit())getch();
    if(r)say("The card stopped answering: %d\n",r);
}
static int failed(const char *why,int r){say("RESULT: FAIL, %s",why);if(r)say(": %d",r);say("\n");return 1;}
int main(int ac,char **av){
    int test=ac<2||!stricmp(av[1],"TEST"),go=ac<2||!stricmp(av[1],"WALK"),r;
    u32 large;
    if(!test&&!go){puts("PGROOM, PGROOM TEST or PGROOM WALK");return 1;}
    if(test)pg_log=fopen("PGROOM.TXT","w");
    if(!pg_open()){say("RESULT: FAIL, no PicoGFX at port %Xh\n",GFX_PORT);return 1;}
    r=pg_command(OP_INFO,0,0,1,3);
    if(r)return failed("the Pico Plus 2 does not answer",r);
    if(pg_reply[0]<8)return failed("the Pico Plus 2 needs firmware v0.11: .\\pgfx.ps1 flash-pico",0);
    scene=fopen("PGROOM.DAT","rb");
    if(!scene)return failed("no PGROOM.DAT here",0);
    fseek(scene,0,SEEK_END);size=ftell(scene);
    if(size<=0||size>65535L)return failed("PGROOM.DAT is damaged",0);
    large=large_size();
    if(test){
        if(!large)say("The card finds no 8 MB memory (PSRAM), so only the fast memory is measured\n");
        else if(!check_large(large))return failed("the 8 MB memory is not reliable",0);
        r=send_room(0,0);if(r)return failed("the room did not arrive",r);
        say("The room is on the card: %ld bytes, %u parts sent twice\n",size,pg_again);
        printf("%d flights of 20 seconds. Esc ends.\n",large?5:2);
        if(!flight(1,TOUR_SECONDS,"Fast memory, as fast as it can"))return failed("not finished",0);
        if(!large){if(!flight(0,TOUR_SECONDS,"Fast memory, in step with the monitor"))return failed("not finished",0);}
        else{
            r=send_room(LARGE,0);if(r)return failed("the room did not arrive in the 8 MB",r);
            if(!flight(1,TOUR_SECONDS,"8 MB memory, textures read from there"))return failed("not finished",0);
            r=use_room(KEEP|FORGET);if(r)return failed("the card refused the room",r);
            if(!flight(1,TOUR_SECONDS,"8 MB memory, textures copied for every picture"))return failed("not finished",0);
            r=use_room(KEEP);if(r)return failed("the card refused the room",r);
            if(!flight(1,TOUR_SECONDS,"8 MB memory, textures in use kept in the fast memory"))return failed("not finished",0);
            if(!flight(0,TOUR_SECONDS,"The same in step with the monitor"))return failed("not finished",0);
            say("Time to draw against the fast memory: read there %+.0f%%, copied every time %+.0f%%, kept %+.0f%%\n",
                (mean_ms[1]/mean_ms[0]-1)*100,(mean_ms[2]/mean_ms[0]-1)*100,(mean_ms[3]/mean_ms[0]-1)*100);
        }
        say("RESULT: PASS\n");
    }else{
        r=send_room(large?LARGE:0,KEEP);if(r)return failed("the room did not arrive",r);
    }
    if(go)walk();
    return 0;
}
