/* SPDX-License-Identifier: GPL-2.0-or-later
 * See card.h. The level reader and the search for what is visible are those of PGLEVEL. */
#include <dos.h>
#include <conio.h>
/* In DOSBox-X the card is at 2A0h. On real DOS it is where the ISA8888 has it, such as 86A0h (-port), and each access is
 * timed then, alone and with interrupts off, so that nothing else that the PC does counts: one of 20 ms or more means that
 * the bus is in trouble, and nothing touches the card any more. */
static unsigned card_at=0x2a0;
#define GFX_PORT card_at
#define PG_IN(port) card_in(port)
#define PG_OUT(port,v) card_out(port,v)
#define PG_OUTW(port,v) card_outw(port,v)
#define PG_OUTSD(port,p,n) card_outsd(port,p,n)
static unsigned long tsc_us,slow_us,slow_port,most_us,most_gap,accesses; /* tsc_us: counts in a microsecond; 0: not timed; most_gap: from one access to the next at the same port, so what an interrupt takes */
static unsigned long last_end;static unsigned last_port;
unsigned long tsc(void);
#pragma aux tsc = ".586" "rdtsc" value [eax] modify [edx];
unsigned long has_tsc(void);
#pragma aux has_tsc = ".586" "pushfd" "pop eax" "mov ecx,eax" "xor eax,200000h" "push eax" "popfd" "pushfd" "pop eax" "xor eax,ecx" \
    "and eax,200000h" "jz none" "mov eax,1" "cpuid" "mov eax,edx" "and eax,16" "none:" value [eax] modify [ebx ecx edx];
static void timed(unsigned long from,unsigned port){
    unsigned long us=(tsc()-from)/tsc_us;
    if(port==last_port){unsigned long gap=(from-last_end)/tsc_us;if(gap>most_gap)most_gap=gap;}
    last_port=port;last_end=tsc();
    _enable();accesses++;
    if(us>most_us)most_us=us;
    if(us>=20000&&!slow_us){slow_us=us;slow_port=port;}
}
static unsigned card_in(unsigned port){
    unsigned long t;unsigned v;
    if(!tsc_us)return inp(port);
    if(slow_us)return 255;
    _disable();t=tsc();v=inp(port);timed(t,port);return v;
}
#define ACCESS(what) {unsigned long t;if(!tsc_us){what;return;}if(slow_us)return;_disable();t=tsc();what;timed(t,port);}
static void card_out(unsigned port,unsigned v)ACCESS(outp(port,v))
static void card_outw(unsigned port,unsigned v)ACCESS(outpw(port,v))
void pg_outsd(unsigned port,const void *p,unsigned dwords);
static void card_outsd(unsigned port,const void *p,unsigned n);
#include "../tools/pgfx_dos.h"
static void card_outd(unsigned port,unsigned long v)ACCESS(outpd(port,v))
static void card_outsd(unsigned port,const void *p,unsigned n){
    const unsigned long *w=(const unsigned long *)p;
    if(!tsc_us){pg_outsd(port,p,n);return;}
    while(n--)card_outd(port,*w++);
}
#include "../common/pgfx_quake.h"
#include "card.h"
enum { OP_INFO=1, OP_3D_SCENE=15, OP_3D_CAMERA=17, OP_3D_MEMORY=18, OP_3D_READ=19, MEMORY=3, LARGE=0x100, LIST=0x500 /* times 65536: G3D_SHORT */, KEEP=1, OVER=0x300,
    WITH_OVER=8, WITH_COLORS=16, MOVING=32, SWAY=64, FIND=128, FX=0x400, COLORS=2400, ART=2944+64*1200, OVER_SIZE=2944+64*8192ul, ART_SIZE=OVER_SIZE-ART, LIGHTS=16, BURSTS=256, FX_SIZE=848+32*BURSTS+16*QK_HERES, SHORTS=4096, OTHER_SIZE=2*SHORTS+4096+8192+4096+12*QK_HERES+65536 }; /* as in common/pgfx_3d.h */
static qk_level level;static const u8 *from;static u32 large;static int ready;
static struct { u32 pictures,late,over,left;double walls,things,sort,copied,most_walls,bytes,draw,look,send,frame,most_draw,most_look,most_send,most_frame;double start,pc; } sum;
/* Writing takes real time that DOSBox-X does not count. It makes up for that, but not for more than 20 ms at once,
 * so the PC's clock has to go on between two parts. */
static void fill(u8 *b,u32 at,unsigned n){memcpy(b,from+at,n);if(at)pg_loop(pg_rest*8);}
static u32 get32(const u8 *p){return get16(p)|(u32)get16(p+2)<<16;}
static const char *wrong(const char *what,int r){
    static char s[200];
    if(slow_us)sprintf(s,"One access to the card took %lu us (port %lX, number %lu). Switch the PC off at the wall for 30 seconds.",slow_us,slow_port,accesses);
    else sprintf(s,"PicoGFX: %.80s (%d)",what,r);
    return s;
}
/* Microseconds, from the timer chip and the BIOS's count of its rounds. */
#ifndef REST_US
#define REST_US 200.0
#endif
static double ticks(void){
    static double last,days;double t;u32 a,b;unsigned n;
    volatile u32 *round=(volatile u32 *)0x46c;
    static int started;
    if(!started){started=1;outp(0x43,0x34);outp(0x40,0);outp(0x40,0);} /* one by one, not two by two */
    do{a=*round;outp(0x43,0);n=inp(0x40);n|=inp(0x40)<<8;b=*round;}while(a!=b);
    t=days+a*65536.0+(65536.0-(n?n:65536.0));
    while(t<last&&last-t<70000.0)t+=65536.0; /* a round that has not been counted yet */
    if(t<last){days+=1573040.0*65536.0;t+=1573040.0*65536.0;} /* midnight */
    last=t;
    return t*(1e6/1193182.0);
}
double card_seconds(void){static double first;double t=ticks();if(first==0)first=t;return (t-first)/1e6;}
/* One command. A disturbance on the wires between the two boards spoils one frame, not the next, and
 * none of the commands here does harm twice: send it again, as the PicoGUS does with the frames of a block. */
enum { LINK_ERROR=0xf0, BAD_PACKET=1, TRIES=4 };
static unsigned repeats,repeats_open;
static int ask(u8 op,const u8 *d,u8 n){
    int r,i;
    for(i=1;;i++){
        r=pg_command(op,d,n,1,3);
        if((r!=LINK_ERROR&&r!=BAD_PACKET&&r!=PG_BAD_REPLY)||i==TRIES)return r;
        repeats++;
    }
}
static int to_card(u32 at,const void *p,u32 n){
    while(n){
        unsigned c=n<32768u?(unsigned)n:32768u;int r;
        from=(const u8 *)p;
        r=pg_block((u16)at,(u16)(at>>16),(u16)c,1,MEMORY,fill);
        if(r)return r;
        at+=c;p=(const u8 *)p+c;n-=c;
    }
    return PG_OK;
}
/* A scene with nothing in it, so that the console can be seen before there is a level. */
static int nothing(void){
    enum { LIGHT=64, PALETTE=LIGHT+8192, TEXTURE=PALETTE+512, WORLD=TEXTURE+64, SIZE=WORLD+8 };
    static u32 room[SIZE/4+1];u8 *b=(u8 *)room,d[9];int r,i;
    put32(b,0x44334750ul);put16(b+12,1);
    for(i=0;i<5;i++)put32(b+16+4*i,48);
    put32(b+36,LIGHT);put32(b+40,PALETTE);put32(b+44,WORLD);
    put32(b+48,TEXTURE);b[52]=3;b[53]=1;
    r=to_card((u32)LARGE<<16,b,SIZE);if(r)return r;
    put32(d,SIZE);put32(d+4,(u32)LARGE<<16);d[8]=0;
    return ask(OP_3D_SCENE,d,9);
}
static u16 list[SHORTS];static int listed; /* all for a picture, so that it takes one block */
/* What lies over the picture: the card draws it, and keeps it for the next pictures. Here is what is new for this one.
 * As each command gives a pixel a value or leaves it, the same ones again would change nothing, and are not sent. */
enum { FLAT=0xfff9, FILL=1, IMAGE, REPEAT, TEXT, FADE, CURTAIN, FLATS=1800 };
static u16 flat[FLATS],flat_before[FLATS];static int flat_n,flat_before_n=-1,flat_text; /* where the last command is, if it is a text; + 1 */
static u8 colors[512];static int colors_new=1;static const char *flat_wrong;
/* The pictures and letters that the card has, by where they are in our memory; the oldest go first. */
enum { ARTS=256 };
static struct { const u8 *p;u32 at,size,used; } art[ARTS];static int arts;static u32 art_next,flat_time=1;
static int art_at(const u8 *p,u32 size){ /* in 8s; -1: no room */
    int i,r,rounds=0;u32 at=art_next,end;
    for(i=0;i<arts;i++)if(art[i].p==p&&art[i].size==size){art[i].used=flat_time;return (int)(art[i].at/8);}
    for(i=0;;){
        end=at+((size+7)&~7ul);
        if(end>ART_SIZE){if(rounds++)return -1;at=0;i=0;continue;}
        for(;i<arts;i++)if(art[i].at<end&&at<art[i].at+art[i].size&&art[i].used==flat_time)break;
        if(i==arts)break;
        at=(art[i].at+art[i].size+7)&~7ul;i=0; /* that one is in this picture */
    }
    for(i=0;i<arts;)if(art[i].at<end&&at<art[i].at+art[i].size)art[i]=art[--arts];else i++;
    if(arts==ARTS)return -1;
    r=to_card(((u32)OVER<<16)+ART+at,p,size);
    if(r){flat_wrong=wrong("a picture for the status bar or a menu did not arrive",r);return -1;}
    art[arts].p=p;art[arts].at=at;art[arts].size=size;art[arts++].used=flat_time;art_next=end;
    return (int)(at/8);
}
static u16 *flat_add(int op,int numbers){
    u16 *p=flat+flat_n;
    if(flat_n+1+numbers>FLATS)return NULL;
    *p=(u16)op;flat_n+=1+numbers;flat_text=0;
    return p+1;
}
static void flat_box(u16 *p,int x,int y,int w,int h){p[0]=(u16)x;p[1]=(u16)y;p[2]=(u16)w;p[3]=(u16)h;}
void card_fill(int x,int y,int w,int h,int color){
    u16 *p;
    if(w<1||h<1||!(p=flat_add(FILL,5)))return;
    flat_box(p,x,y,w,h);p[4]=(u16)color;
}
void card_image(int x,int y,int w,int h,const unsigned char *px,int holes,const unsigned char *table){
    int at=art_at(px,(u32)w*h);u16 *p;
    if(at<0||!(p=flat_add(IMAGE,table?22:6)))return;
    flat_box(p,x,y,w,h);p[4]=(u16)at;p[5]=(u16)((holes?1:0)|(table?2:0));
    if(table){memcpy(p+6,table+16,16);memcpy(p+14,table+96,16);}
}
void card_repeat(int x,int y,int w,int h,const unsigned char *px,int pw,int ph){
    int at;u16 *p;
    if(w<1||h<1||(at=art_at(px,(u32)pw*ph))<0||!(p=flat_add(REPEAT,7)))return;
    flat_box(p,x,y,w,h);p[4]=(u16)at;p[5]=(u16)pw;p[6]=(u16)ph;
}
void card_letter(int x,int y,int letter,const unsigned char *letters){
    int at;u16 *p;
    if(y<=-8||y>232||x<0||x>312||(at=art_at(letters,128*128))<0)return;
    if(flat_text){ /* goes on with it? */
        p=flat+flat_text;
        if(p[1]==(u16)y&&p[0]+8*p[2]==x&&p[3]==(u16)at){
            if(p[2]&1)p[4+p[2]/2]|=(u16)(letter<<8);
            else if(flat_n==FLATS)return;
            else flat[flat_n++]=(u16)(letter&255);
            p[2]++;return;
        }
    }
    p=flat_add(TEXT,5);if(!p)return;
    p[0]=(u16)x;p[1]=(u16)y;p[2]=1;p[3]=(u16)at;p[4]=(u16)(letter&255);flat_text=(int)(p-flat);
}
void card_fade(void){flat_add(FADE,0);}
void card_curtain(int n,const unsigned char *px,int h){
    int at=art_at(px,320ul*h);u16 *p;
    if(at<0||n<1||!(p=flat_add(CURTAIN,3)))return;
    p[0]=(u16)n;p[1]=(u16)at;p[2]=(u16)h;
}
static int flat_new(void){return flat_n!=flat_before_n||memcmp(flat,flat_before,2*flat_n);}
static void flat_send(void){ /* to the list of this picture */
    if(flat_n&&flat_new()){
        list[listed++]=FLAT;list[listed++]=(u16)flat_n;memcpy(list+listed,flat,2*flat_n);listed+=flat_n;
        memcpy(flat_before,flat,2*flat_n);flat_before_n=flat_n;
    }
    flat_n=flat_text=0;flat_time++;
}
const char *card_colors(const unsigned char *rgb){
    u8 c[512];int i,r;
    for(i=0;i<256;i++,rgb+=3)put16(c+2*i,(u16)((rgb[0]>>3)<<11|(rgb[1]>>2)<<5|rgb[2]>>3));
    if(!memcmp(c,colors,sizeof c))return NULL;
    memcpy(colors,c,sizeof c);colors_new=1;
    r=to_card(((u32)OVER<<16)+COLORS,c,sizeof c);
    return r?wrong("the colors did not arrive",r):NULL;
}
/* How many loops take 0.05 ms by the PC's clock */
static void find_rest(void){
    u32 n;double t=0;
    for(n=1000;n<0x10000000ul;n*=2){t=ticks();pg_loop(n);t=ticks()-t;if(t>=5000)break;}
    pg_rest=(u32)(n*(REST_US/t))+1;
}
const char *card_port(unsigned port){
    double t;unsigned long from;
    if(port<0x100||port>0xfff0||port&15)return "-port needs the card's port, such as 86A0.";
    if(!has_tsc())return "This CPU has no clock counter, which -port needs.";
    card_at=port;
    for(t=ticks(),from=tsc();ticks()-t<20000;){}
    tsc_us=(unsigned long)((tsc()-from)/(ticks()-t));
    return tsc_us?NULL:"The CPU's clock counter does not work here.";
}
const char *card_open(void){
    static char s[60];int r;
    if(!tsc_us)find_rest(); /* on real DOS waiting is time like any other */
    r=pg_open();
    if(slow_us)return wrong("",0);
    if(!r){sprintf(s,"There is no PicoGFX at port %Xh.",card_at);return s;}
    r=ask(OP_INFO,0,0);repeats_open=repeats;
    if(r)return wrong("the Pico Plus 2 does not answer, 4 times. Restart it: .\\pgfx.ps1 flash-pico",r);
    if(pg_reply[0]<17)return "The Pico Plus 2 needs firmware v0.24: .\\pgfx.ps1 flash-pico";
    r=ask(OP_3D_MEMORY,0,0);large=r?0:get32(pg_reply);
    if(large<=OVER_SIZE+FX_SIZE+OTHER_SIZE)return wrong("it finds no 8 MB memory",r);
    large-=OVER_SIZE+FX_SIZE+OTHER_SIZE;
    card_fill(0,0,320,240,255); /* what was over the last picture before we came */
    r=nothing();
    return r?wrong("the 3D does not start",r):NULL;
}
/* What changes in a level: g3d_fx of common/pgfx_3d.h. Only what is new goes to the card. */
typedef struct { u32 born;u16 seed,count;short at[3],to[3];u8 kind,color,zero[10]; } burst;
static struct { u32 now;u16 first,bursts,lights,heres,zero[2];float light[LIGHTS][4];u8 style[64],texture[2][256];burst b[BURSTS];qk_place here[QK_HERES]; } fx;
static qk_table table;
static int fx_there,fresh; /* fresh: the last ones are not on the card yet */
static void turned(short *to,const float *v){ /* 1/256 units of the card, and its axes */
    int i;double a[3];
    a[0]=-v[1];a[1]=v[2];a[2]=v[0];
    for(i=0;i<3;i++){double x=floor(a[i]*8+0.5);to[i]=(short)(x<-32767?-32767:x>32767?32767:x);}
}
void card_burst(int kind,int color,int count,const float *at,const float *to,double time){
    static u16 seed;burst *b;
    if(!ready||count<1||time<0)return;
    if(fx.bursts==BURSTS){fx.first=(u16)((fx.first+1)%BURSTS);fx.bursts--;if(fresh==BURSTS)fresh--;}
    b=&fx.b[(fx.first+fx.bursts++)%BURSTS];fresh++;
    memset(b,0,sizeof *b);
    b->born=(u32)(time*1000);b->seed=++seed;b->count=(u16)(count>1024?1024:count);b->kind=(u8)kind;b->color=(u8)color;
    turned(b->at,at);turned(b->to,to);
}
static int fx_part(const void *p,unsigned n){
    u32 at=(u32)((const u8 *)p-(const u8 *)&fx);
    if(at&1){at--;p=(const u8 *)p-1;n++;}
    if(n&1)n++;
    if(listed+3+(int)n/2>SHORTS-QK_LIST)return to_card(((u32)FX<<16)+at,p,n);
    list[listed++]=0xfffa;list[listed++]=(u16)at;list[listed++]=(u16)(n/2);memcpy(list+listed,p,n);listed+=n/2;
    return PG_OK;
}
/* Where monsters, items, doors and the weapon are: only the numbers that have changed. */
static int send_places(void){
    static qk_place there[QK_HERES];const u16 *now=(const u16 *)(const void *)fx.here;u16 *old=(u16 *)(void *)there;
    enum { NUMBERS=sizeof there/2, APART=4 };int i,end,last,r;
    if(!fx_there)memset(there,0xff,sizeof there);
    for(i=0;i<NUMBERS;i=end){
        end=i+1;
        if(now[i]==old[i])continue;
        for(last=i;end<NUMBERS&&end-last<=APART;end++)if(now[end]!=old[end])last=end; /* a few more cost less than another part */
        end=last+1;memcpy(old+i,now+i,2*(end-i));
        r=fx_part(now+i,2*(end-i));if(r)return r;
    }
    return PG_OK;
}
static int send_fx(const card_view *v){
    u8 now[2][256];int i,k,r;
    fx.now=(u32)(v->time*1000);
    while(fx.bursts&&(long)(fx.now-fx.b[fx.first].born)>2700){fx.first=(u16)((fx.first+1)%BURSTS);fx.bursts--;}
    if(fresh>fx.bursts)fresh=fx.bursts;
    fx.lights=(u16)(v->lights>LIGHTS?LIGHTS:v->lights);
    for(i=0;i<fx.lights;i++){fx.light[i][0]=-v->light[i][1]/32;fx.light[i][1]=v->light[i][2]/32;fx.light[i][2]=v->light[i][0]/32;fx.light[i][3]=v->light[i][3]/32;}
    fx.heres=(u16)table.count;
    r=fx_part(&fx,16+16*fx.lights);
    if(!r)r=send_places();
    if(!r&&(!fx_there||memcmp(fx.style,v->style,64))){memcpy(fx.style,v->style,64);r=fx_part(fx.style,64);}
    qk_textures_now(&level,v->time,now);
    for(k=0;k<2;k++){
        int a=0,b=256;
        if(fx_there){while(a<b&&now[k][a]==fx.texture[k][a])a++;while(b>a&&now[k][b-1]==fx.texture[k][b-1])b--;}
        memcpy(fx.texture[k],now[k],256);
        if(!r&&a<b)r=fx_part(fx.texture[k]+a,b-a);
    }
    while(!r&&fresh){
        int at=(fx.first+fx.bursts-fresh)%BURSTS,n=at+fresh>BURSTS?BURSTS-at:fresh;
        r=fx_part(&fx.b[at],n*sizeof(burst));fresh-=n;
    }
    fx_there=1;
    return r;
}
const char *card_level(const char *const *name,int names,unsigned char *(*load)(const char *,unsigned long *)){
    u8 d[9];int i,r;
    ready=0;qk_free(&level);level.load=load;level.game=1;
    for(i=1;i<names&&i<256;i++)if(name[i]){
        qk_kind *k=&level.kind[i];
        strncpy(k->name,name[i],sizeof k->name-1);k->used=1;
        if(*name[i]=='*')k->brush=atoi(name[i]+1);
    }
    strncpy(level.map,name[1],sizeof level.map-1);
    level.moves=(short (*)[QK_MOVED][3])calloc(1,sizeof *level.moves);
    if(!level.moves||!qk_scene(&level,NULL))return level.why?level.why:"not enough memory";
    if(level.size>large)return "The level is larger than the card's memory.";
    r=to_card((u32)LARGE<<16,level.scene,level.size);
    if(!r){put32(d,level.size);put32(d+4,(u32)LARGE<<16);d[8]=KEEP;r=ask(OP_3D_SCENE,d,9);}
    if(r)return wrong("the level did not arrive",r);
    ready=1;sum.start=0;
    fx_there=0;fx.first=fx.bursts=fresh=0;memset(&table,0,sizeof table);
    return NULL;
}
const char *card_about(void){
    static char s[120];
    sprintf(s,"PicoGFX: %d walls, %d models, %lu KB, %d textures, %d left out",level.walls,level.models_done,level.size/1024,
        level.scene?((const unsigned short *)(const void *)level.scene)[6]:0,level.things_lost);
    return s;
}
const char *card_picture(const card_view *v){
    static qk_here here[256];static double was[2];static u32 before;static int placed; /* the player was in the level: before that all of it is in view */
    qk_view q;long pos[3];unsigned short yaw,pitch,roll;u8 d[24];int i,j,r,lost=0;double t0=ticks(),t1,t2;
    static const card_view none={{0}};
    if(!v){ /* nothing but what lies over it */
        if(!colors_new&&(!flat_n||!flat_new())&&!flat_wrong){flat_n=flat_text=0;flat_time++;return NULL;}
        v=&none;
    }
    colors_new=0;
    if(flat_wrong)return flat_wrong;
    memset(&q,0,sizeof q);memset(level.hidden,1,sizeof level.hidden);level.here_count=0;
    for(i=0;i<v->things;i++){
        const card_thing *t=&v->thing[i];int b;
        if(t->model<=0||t->model>=256)continue;
        b=level.kind[t->model].brush;
        if(b>0){
            if(b>=QK_MOVED)continue;
            level.hidden[b]=0;level.other[b]=(u8)(t->frame!=0);
            for(j=0;j<3;j++)level.moves[0][b][j]=(short)floor(t->at[j]*8+0.5);
        }else if(level.here_count<256){
            qk_here *h=&here[level.here_count++];
            h->kind=t->model;h->frame=t->frame<0?0:t->frame;h->skin=t->skin<0?0:t->skin;h->fixed=t->fixed;h->id=t->id;
            for(j=0;j<3;j++){h->at[j]=t->at[j];h->turn[j]=t->turn[j];}
        }
    }
    level.here=here;
    for(j=0;j<3;j++){q.at[j]=v->at[j];level.weapon_at[j]=v->weapon_at[j];level.weapon_turn[j]=v->weapon_turn[j];}
    q.t=v->time;q.yaw=v->yaw;q.pitch=v->pitch;q.roll=v->roll;q.weapon=(unsigned char)v->weapon;q.weapon_frame=(unsigned char)v->weapon_frame;
    listed=0;t1=t0;
    flat_send();
    if(ready&&v!=&none){
        qk_tell(&level,&q,&table,fx.here);lost=table.lost;
        r=send_fx(v);if(r)return wrong("the lights did not arrive",r);
        t1=ticks();
    }
    if(listed){
        r=to_card((u32)LIST<<16,list,2ul*listed);if(r)return wrong("the list of a picture did not arrive",r);
        sum.bytes+=2ul*listed;
    }
    qk_camera(&q,pos,&yaw,&pitch,&roll);
    for(i=0;i<3;i++)put32(d+4*i,(u32)pos[i]);
    put16(d+12,yaw);put16(d+14,pitch);put16(d+16,roll);put16(d+18,(u16)(v->focus<40?40:v->focus>2000?2000:v->focus+0.5));
    d[20]=(u8)(WITH_OVER|WITH_COLORS|FIND|(ready?MOVING|(v->sway?SWAY:0):0));put16(d+21,(u16)listed);d[23]=(u8)(v->half?v->half:120);
    t2=ticks();
    r=ask(OP_3D_CAMERA,d,24);if(r)return wrong("no answer to the camera",r);
    if(get32(pg_reply)!=before){ /* what the card says about the picture before this one */
        static double last;double draw=get32(pg_reply+4),frame=get32(pg_reply+8),t=ticks(),pc=t-last;
        last=t;
        before=get32(pg_reply);
        if(sum.start==0)sum.start=t0;
        else if(frame<500000.0){
            sum.pictures++;sum.pc+=pc;sum.draw+=draw;sum.frame+=frame;sum.look+=was[0];sum.send+=was[1];sum.left+=lost+(placed?get16(pg_reply+14):0);
            sum.copied+=get16(pg_reply+16);sum.things+=get16(pg_reply+18);sum.walls+=get16(pg_reply+20);sum.sort+=get16(pg_reply+22);
            if(get16(pg_reply+20)>sum.most_walls)sum.most_walls=get16(pg_reply+20);
            if(draw>30000)sum.over++;
            if(frame>40000)sum.late++;
            if(draw>sum.most_draw)sum.most_draw=draw;
            if(frame>sum.most_frame)sum.most_frame=frame;
            if(was[0]>sum.most_look)sum.most_look=was[0];
            if(was[1]>sum.most_send)sum.most_send=was[1];
        }
    }
    was[0]=t1-t0;was[1]=t2-t1;placed=ready&&v!=&none&&table.count>0;
    return NULL;
}
/* As the monitor got it: colors, 5 bits each, blue on top. The first of the palette that is the same. */
const char *card_read(unsigned char *px,int shown){
    static u8 of[32768];int i,j,r,n=shown?13:26;u8 d[5];
    if(shown){
        memset(of,255,sizeof of);
        for(i=255;i>=0;i--){unsigned c=get16(colors+2*i);of[c>>11|(c&0x7c0)>>1|(c&31)<<10]=(u8)i;}
    }
    d[0]=(u8)shown;
    for(i=0;i<320*240;i+=n){
        put32(d+1,i);
        r=ask(OP_3D_READ,d,5);if(r)return wrong("a picture did not come back",r);
        for(j=0;j<n&&i+j<320*240;j++){
            unsigned c=shown?get16(pg_reply+2*j):0;
            px[i+j]=shown?of[(c&31)|(c>>6&31)<<5|(c>>11&31)<<10]:pg_reply[j];
        }
    }
    return NULL;
}
const char *card_times(void){
    static char s[160];
    if(tsc_us)sprintf(s,"  port %Xh, %lu accesses to the card, the slowest %lu us; the longest interrupt between two %lu us\n",card_at,accesses,most_us,most_gap);
    return s;
}
void card_report(const char *file){
    double n=sum.pictures;FILE *f;
    if(!n)return;
    f=fopen(file,"w");if(!f)return;
    fprintf(f,"%s\n%lu pictures, %.1f a second, %lu of them (%.1f%%) later than 1/30 second after the one before, the slowest %.1f ms\n",
        card_about(),sum.pictures,n*1e6/sum.frame,sum.late,100.0*sum.late/n,sum.most_frame/1e3);
    fprintf(f,"  the card draws one in %.1f ms on average, %.1f ms at most, %lu took more than 30 ms\n",sum.draw/n/1e3,sum.most_draw/1e3,sum.over);
    fprintf(f,"  of that %.1f ms for finding walls and their corners (%.1f at most), %.1f ms for monsters' corners, %.1f ms for order and textures (%.1f KB copied), %.1f ms for the pixels\n",
        sum.walls/n/1e3,sum.most_walls/1e3,sum.things/n/1e3,sum.sort/n/1e3,sum.copied/n/1024,(sum.draw-sum.walls-sum.things-sum.sort)/n/1e3);
    fprintf(f,"  the PC: %.1f ms to find what moves (%.1f at most), %.1f ms to send it and wait for the picture before (%.1f), %.1f ms for the game and the monitor\n    %.0f bytes for a picture\n",
        sum.look/n/1e3,sum.most_look/1e3,sum.send/n/1e3,sum.most_send/1e3,(sum.frame-sum.look-sum.send)/n/1e3,sum.bytes/n); /* DOSBox-X does not count waiting for the card as time until later, so not apart */
    fprintf(f,"  the PC's clock went at %.0f%% of its speed\n",100*sum.pc/sum.frame);
    fprintf(f,"  %lu walls and things left out\n",sum.left);
    fputs(card_times(),f);
    fprintf(f,"  %u commands sent again after an error between the two boards, %u of them at the start\n",repeats,repeats_open);
    fclose(f);
}
