/* SPDX-License-Identifier: GPL-2.0-or-later
 * PGSPEED: tries each clock speed of the wires between the PicoGUS and the
 * Pico Plus 2 with random data and counts errors. Then it takes the fastest
 * speed but one that had none, tests that for longer and times full pictures.
 * PGSPEED <n> only tests speed n and stays there. Writes PGSPEED.TXT.
 * Build: wcl -bt=dos -ms -ox pgspeed.c */
#include "pgfx_dos.h"
static const u16 khz[GFX_LINK_SPEEDS]=GFX_LINK_KHZ;
static u32 rnd=0x12345678ul;
static u8 next(void){rnd=rnd*1664525ul+1013904223ul;return (u8)(rnd>>24);}

/* returns the number of errors; stops early after 8 */
static unsigned test(unsigned speed,unsigned count){
    unsigned i,k,sent=0,request=0,reply=0,wrong=0,other=0,bad;
    clock_t t;
    u8 d[26];
    outp(GFX_PORT+GFX_REG_CONTROL,GFX_CTL_RESET);
    outp(GFX_PORT+GFX_REG_SPEED,speed);
    if(inp(GFX_PORT+GFX_REG_SPEED)!=speed){say("speed %u: the card did not take it\n",speed);return 99;}
    t=clock();
    for(i=0;i<count;i++){
        int r;
        for(k=0;k<26;k++)d[k]=next();
        if(i&1)memset(d,(i&2)?0xff:0x55,8);
        r=pg_command(OP_ECHO,d,26,1,3);
        sent++;
        if(r==PG_OK){if(pg_reply_len!=26||memcmp(pg_reply,d,26))wrong++;}
        else if(r==1)request++;     /* the daughter got a damaged request */
        else if(r==0xf0)reply++;    /* the PicoGUS got a damaged or no reply */
        else other++;
        if(request+reply+wrong+other>=8)break;
    }
    t=clock()-t;
    bad=request+reply+wrong+other;
    say("%2u %6u kHz %6u sent %3u to card %3u back %3u wrong %3u other %5lu us each  %s\n",speed,khz[speed],
        sent,request,reply,wrong,other,(u32)t*(1000000ul/CLOCKS_PER_SEC)/sent,bad?"ERRORS":"ok");
    return bad;
}
static void gradient(u8 *buf,u32 at,unsigned n){
    unsigned x=(unsigned)(at/2%320),y=(unsigned)(at/640),i;
    for(i=0;i<n;i+=2){
        put16(buf+i,(u16)((x/10<<11)|(y/4<<5)|((319-x)/10&31)));
        if(++x==320){x=0;y++;}
    }
}
static void rings(u8 *buf,u32 at,unsigned n){
    int x=(int)(at%320),y=(int)(at/320);unsigned i;
    for(i=0;i<n;i++){
        long dx=x-160,dy=y-120;
        buf[i]=(u8)((dx*dx+dy*dy)>>6);
        if(++x==320){x=0;y++;}
    }
}
static int picture(const char *name,u8 format,void (*fill)(u8 *,u32,unsigned)){
    static u8 buf[PG_CHUNK];
    unsigned i,again=0;int r=0;clock_t t=clock();u32 ms,draw,at,total=format?76800ul:153600ul;
    for(i=0;i<5;i++)for(at=0;at<total;at+=PG_CHUNK)fill(buf,at,PG_CHUNK); /* without the card */
    draw=(u32)(clock()-t)*(1000ul/CLOCKS_PER_SEC)/5;
    t=clock();
    for(i=0;i<5&&!r;i++){r=pg_block(0,0,320,240,format,fill);again+=pg_again;}
    if(r){say("%s: ERROR %d\n",name,r);return 0;}
    ms=(u32)(clock()-t)*(1000ul/CLOCKS_PER_SEC)/5;
    say("%s: %lu.%02lu s each, %lu.%02lu s of it to make the picture, %u frames sent twice\n",
        name,ms/1000,ms%1000/10,draw/1000,draw%1000/10,again);
    return 1;
}
/* PGWALK.DAT: 60 pictures of a 3D game, each a length and a packed block.
 * Reading the file is timed alone first and taken off. */
static FILE *walk;
static void from_file(u8 *buf,u32 at,unsigned n){(void)at;if(fread(buf,1,n,walk)!=n)memset(buf,0,n);}
static int walking(void){
    static u8 buf[PG_CHUNK];
    u8 h[4];unsigned pass,n=0,again=0;int r=0;u32 left,bytes=0,ms[2];clock_t t;
    walk=fopen("PGWALK.DAT","rb");
    if(!walk){say("no PGWALK.DAT here: the packed pictures are not tested\n");return 1;}
    setvbuf(walk,NULL,_IOFBF,8192);
    for(pass=0;pass<2;pass++){
        t=clock();
        for(n=0;!r&&fread(h,1,4,walk)==4;n++){
            left=get16(h)|(u32)get16(h+2)<<16;
            if(pass){bytes+=left;r=pg_packed(left,from_file);again+=pg_again;}
            else for(;left;left-=left<PG_CHUNK?left:PG_CHUNK)from_file(buf,0,left<PG_CHUNK?(unsigned)left:PG_CHUNK);
        }
        ms[pass]=(u32)(clock()-t)*(1000ul/CLOCKS_PER_SEC);
        rewind(walk);
    }
    fclose(walk);
    if(r||!n){say("packed pictures: ERROR %d at picture %u\n",r,n);return 0;}
    ms[1]=ms[1]>ms[0]?ms[1]-ms[0]:1;
    say("packed 320x200 pictures of a 3D walk: %u in %lu ms, %lu a second, %lu bytes each, %u frames sent twice\n",
        n,ms[1],(u32)n*1000ul/ms[1],bytes/n,again);
    return 1;
}
/* Pictures that DOSBox-X kept (screen file), one after the other. The number on
 * the screen is the one that is being sent. */
static int replay(const char *name){
    u8 h[4];unsigned n=0,again=0;int r=0;u32 left,bytes=0,ms;clock_t t;
    walk=fopen(name,"rb");
    if(!walk){say("no %s here\n",name);return 0;}
    setvbuf(walk,NULL,_IOFBF,8192);
    t=clock();
    while(!r&&fread(h,1,4,walk)==4){
        left=get16(h)|(u32)get16(h+2)<<16;
        printf("picture %u, %lu bytes   \r",++n,left);fflush(stdout);
        r=pg_packed(left,from_file);bytes+=left;again+=pg_again;
    }
    ms=(u32)(clock()-t)*(1000ul/CLOCKS_PER_SEC);
    fclose(walk);
    say("\n%s: %u pictures, %lu bytes in %lu ms, %u frames sent twice\n",name,n,bytes,ms,again);
    if(r)say("ERROR %d at picture %u\n",r,n);
    return !r;
}
int main(int ac,char **av){
    int i,best=-1,use,blocks;
    u16 build;
    if(!pg_open()){puts("PicoGFX ID not found. Run it8888ctl setup first, and check the port.");return 1;}
    pg_log=fopen("PGSPEED.TXT","w");
    build=pg_host_build();
    say("PGSPEED: PicoGUS firmware build %u\n",build);
    if(!build){say("This firmware has one fixed speed. Flash the new one first.\n");return 1;}
    if(pg_command(1,0,0,1,3)!=PG_OK){say("The Pico Plus 2 does not answer. Check its power, its firmware and the wires.\n");return 1;}
    if(pg_reply[0]<3){say("The Pico Plus 2 has old firmware (version %u). Flash the new one first.\n",pg_reply[0]);return 1;}
    blocks=build>=5&&pg_reply[0]>=4;
    if(ac>1){
        use=atoi(av[1]);
        if(use<0||use>=GFX_LINK_SPEEDS){say("Speeds are 0 to %u\n",GFX_LINK_SPEEDS-1);return 1;}
    }else{
        for(i=0;i<GFX_LINK_SPEEDS;i++){if(test(i,500))break;best=i;}
        if(best<0){say("RESULT: FAIL, errors at the slowest speed\n");return 1;}
        use=best>0?best-1:0; /* one step below the edge */
    }
    if(ac>2&&!stricmp(av[2],"watch")){
        outp(GFX_PORT+GFX_REG_CONTROL,GFX_CTL_WATCH);
        say("In 3 seconds the card's monitor should say PC STOPPED in yellow.\n");
        return 0;
    }
    if(ac>2){
        outp(GFX_PORT+GFX_REG_SPEED,use);
        i=replay(av[2]);
        say("RESULT: %s\n",i?"PASS":"FAIL");
        return !i;
    }
    say("longer test:\n");
    if(test(use,5000)){outp(GFX_PORT+GFX_REG_SPEED,2);say("RESULT: FAIL, errors in the longer test at %u kHz\n",khz[use]);return 1;}
    if(!blocks)say("No picture test: flash the new firmware on both boards first.\n");
    else if(!picture("full picture, 65536 colors",0,gradient)||!picture("full picture, 256 colors",1,rings)){
        say("RESULT: FAIL, a picture did not arrive\n");return 1;
    }
    if(build<8||pg_command(1,0,0,1,3)!=PG_OK||pg_reply[0]<5)say("No packed pictures: they need PicoGUS build 8 and version 5 on the Pico Plus 2.\n");
    else if(blocks&&!walking()){say("RESULT: FAIL, a packed picture did not arrive\n");return 1;}
    say("RESULT: PASS, fastest clean %u kHz, now set to %u kHz (speed %u)\n",best<0?khz[use]:khz[best],khz[use],use);
    return 0;
}
