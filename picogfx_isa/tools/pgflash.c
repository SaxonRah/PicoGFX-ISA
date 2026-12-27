/* SPDX-License-Identifier: GPL-2.0-or-later
 * PGFLASH <file.bin>: new firmware for the PicoGUS over the ISA bus. The card
 * checks the whole image before it touches its flash. Needs firmware build 3
 * or later on the card; the first time, flash it over USB.
 * Build: wcl -bt=dos -ms -ox pgflash.c */
#include "pgfx_dos.h"
static u32 crc_add(u32 c,u8 v){unsigned i;c^=v;for(i=0;i<8;i++)c=(c>>1)^((c&1)?0xedb88320ul:0);return c;}
int main(int ac,char **av){
    FILE *f;u8 d[26];u32 size=0,crc=0xfffffffful,at=0;int c,r;unsigned n,tries;u16 build;clock_t t;
    if(ac!=2){say("PGFLASH <file.bin>\n");return 1;}
    pg_log=fopen("PGFLASH.TXT","w");
    f=fopen(av[1],"rb");
    if(!f){say("Cannot open %s\n",av[1]);return 1;}
    while((c=getc(f))!=EOF){crc=crc_add(crc,(u8)c);size++;}
    crc=~crc;rewind(f);
    if(!pg_open()){say("PicoGFX ID not found. Run it8888ctl setup first, and check the port.\n");return 1;}
    build=pg_host_build();
    if(!build){say("The firmware on the card is too old for this. Flash it over USB once.\n");return 1;}
    say("Card has build %u. Sending %lu bytes.\n",build,size);
    put32(d,size);put32(d+4,crc);
    r=pg_command(OP_FW_BEGIN,d,8,1,5);
    if(r!=PG_OK){say("RESULT: FAIL, the card refused the size (%d). Nothing was changed.\n",r);return 1;}
    while((n=(unsigned)fread(d+4,1,22,f))>0){
        put32(d,at);
        for(tries=0;tries<4;tries++)if((r=pg_command(OP_FW_DATA,d,(u8)(n+4),1,5))==PG_OK)break;
        if(r!=PG_OK){say("RESULT: FAIL at byte %lu (%d). Nothing was changed.\n",at,r);return 1;}
        at+=n;
    }
    fclose(f);
    say("Writing. Do not switch the PC off.\n");
    r=pg_command(OP_FW_WRITE,0,0,1,30);
    if(r==5){say("RESULT: FAIL, not a good PicoGFX image for the PicoGUS. Nothing was changed.\n");return 1;}
    if(r!=PG_OK){say("RESULT: FAIL while writing (%d). The old firmware still runs: try again before you switch off.\n",r);return 1;}
    t=clock();while(clock()-t<CLOCKS_PER_SEC);
    while(inp(GFX_PORT+GFX_REG_ID)!=GFX_ID)
        if(clock()-t>8*CLOCKS_PER_SEC){say("RESULT: FAIL, the card did not come back after its restart.\n");return 1;}
    say("RESULT: PASS, the card now has build %u\n",pg_host_build());
    return 0;
}
