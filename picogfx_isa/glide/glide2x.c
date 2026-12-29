/* SPDX-License-Identifier: GPL-2.0-or-later
 * GLIDE2X.OVL for DOS games made for 3dfx cards: the same functions, but the triangles go to the PicoGFX. Written from what the
 * functions do; nothing in it is 3dfx's. The card's picture is 320x240, so larger ones are made smaller here.
 *
 * It is a DLL without a C library, as the game may have another one: see glide/build.sh. The texture memory of the 3dfx card, 2 MB, is
 * kept here. A texture goes to the card when the game draws with it and the card does not have the same one already: the card keeps
 * the last ones, the oldest make room. One with a palette goes there as it is, and the palettes by themselves, so the same texture in
 * other colors, of which games make hundreds, costs nothing. When a picture needs more new textures than there is time for, they come in
 * small first and the rest with the next pictures. */
#define PG_NO_SAY
#define PG_OUTD(port,v) outpd(port,v)
#define PG_IND(port) inpd(port)
#include "../tools/pgfx_stream.h"
typedef float vertex[15]; /* x, y, z, red, green, blue, 65535/z, alpha, 1/w, s/w, t/w... */
typedef struct { int small,large,aspect,format;const u8 *data; } tex_info;
/* In the card: the textures, pixels, palettes */
enum { TEXTURES=0x200000, PIXELS=0x700000, TILES=64, PALETTES=0x780000, SLOTS=896, KEPT=8192, NAMES=16384, MANY=12288 /* bytes of textures in a picture */, WIDE=640, HIGH=480, HOLE=0x0841, HOLES=0x08410841 };
enum { AT_X, AT_Y, AT_Z, AT_R, AT_G, AT_B, AT_OOZ, AT_A, AT_OOW, AT_S, AT_T };

/* What the compiler wants of a C library */
int fltused_,_8087x;
#pragma aux fltused_ "_*";
#pragma aux _8087x "__8087";
#pragma aux _DLLstart_ "_*";
int _DLLstart_(void){return 1;}
void *(memcpy)(void *to,const void *from,size_t n){char *a=(char *)to;const char *b=(const char *)from;while(n--)*a++=*b++;return to;}
void *(memset)(void *to,int v,size_t n){char *a=(char *)to;while(n--)*a++=(char)v;return to;}
int (memcmp)(const void *x,const void *y,size_t n){const u8 *a=(const u8 *)x,*b=(const u8 *)y;for(;n;n--,a++,b++)if(*a!=*b)return *a-*b;return 0;}
clock_t clock(void){return (clock_t)(*(volatile u32 *)0x46cul*(55ul*CLOCKS_PER_SEC/1000));}
long whole(float); /* the nearest */
#pragma aux whole = "sub esp,4" "fistp dword ptr [esp]" "pop eax" parm [8087] value [eax] modify exact [eax 8087];
static int dos_make(const char *);
#pragma aux dos_make = "mov ah,3ch" "xor ecx,ecx" "int 21h" "jnc ok" "mov eax,-1" "ok:" parm [edx] value [eax] modify [ecx];
static int dos_write(int,const void *,unsigned);
#pragma aux dos_write = "mov ah,40h" "int 21h" parm [ebx] [edx] [ecx] value [eax];
static void dos_close(int);
#pragma aux dos_close = "mov ah,3eh" "int 21h" parm [ebx] modify [eax];

/* A few lines of text to PGGLIDE.TXT, and with -dTRACE what the game does to GLIDE.LOG */
static char text[16384];static unsigned text_n;
static void put_s(const char *p){while(*p&&text_n<sizeof text)text[text_n++]=*p++;}
static void put_n(long v){
    char t[12];int i=0;u32 u=(u32)v;
    if(v<0){put_s("-");u=0-u;}
    do t[i++]=(char)('0'+u%10);while(u/=10);
    while(i&&text_n<sizeof text)text[text_n++]=t[--i];
}
#ifdef TRACE
static int log_file=-1;
static void dos_flush(int);
#pragma aux dos_flush = "mov ah,68h" "int 21h" parm [ebx] modify [eax];
static void log_out(void){if(log_file<0)log_file=dos_make("C:\\GLIDE.LOG");dos_write(log_file,text,text_n);dos_flush(log_file);text_n=0;}
static u32 log_frame;
static void put_x(u32 v){int i;for(i=28;i>=0;i-=4)if(text_n<sizeof text)text[text_n++]="0123456789ABCDEF"[v>>i&15];put_s(" ");}
#define LOG(x) {if(log_frame%TRACE==0){x;put_s("\r\n");if(text_n>(log_frame<3?0:15000))log_out();}}
#else
#define LOG(x)
#endif

static struct {
    int open,wide,high,flip,textured,source,alpha,key_on,fog,depth_mode,depth_mask,depth_test,invert;
    u32 constant,key,flags,pictures,fogcolor;int color_mask;
    int format,from,onto,least,alpha_test,bias,clamp_s,clamp_t;
    int x0,y0,x1,y1;
    float scale_x,scale_y;
    int have,across,down;          /* a texture is chosen; log2 */
    u32 at;                        /* where it is in the memory of the 3dfx card */
    float texels;                  /* sixteenths for 1/256 of its longer side */
    int state_new,texture_new,fogged;
    u32 haze[16];                  /* 64 bytes: how much, for each step of w */
} now;
static u8 memory[TEXTURES];          /* the texture memory of the 3dfx card */
static u32 sum[TEXTURES/8];          /* of the texture that begins there; 0: not known */
/* What the card has: a ring in the order of their places, and lists by sum. */
typedef struct { u32 sum,at,end,name,sent,when;short next;u8 across,down,there; } item; /* there: 0: nothing, 1: small, 2: all of it */
static item kept[KEPT];static short names[NAMES];static int oldest,newest;static u32 kept_free; /* oldest to newest-1 */
static struct { u32 sum,key,used;short next; } palette[SLOTS];static short palette_names[SLOTS];static int palette_at; /* the ones in the card */
static u32 budget=MANY,lacking; /* what this picture may still send, and what it had to leave out */
/* How fast it goes in the pictures with many triangles (busy), as the BIOS counts time, 18.2 a second. */
static u32 busy,busy_ticks,busy_worst,last_tick,last_drawn;
static u32 colors[256],colors_sum; /* 0: not known */
static u32 uses,sent_textures,sent_bytes,sent_palettes,drawn,seen;

static void fog_out(void);
static void find_rest(void){ /* how many loops take 0.05 ms */
    volatile u32 *tick=(volatile u32 *)0x46cul;u32 n,t,spin;
    pg_rest=0;
    for(n=20000;n<0x10000000ul;n*=2){
        t=*tick;for(spin=0;*tick==t&&spin<0x4000000ul;spin++){}
        t=*tick;pg_loop(n);t=*tick-t;
        if(t>=2)break;
    }
    if(t)pg_rest=n/(t*1098ul)+1;
}
static int trouble(const char *what){
    int f;
    text_n=0;put_s("PicoGFX: ");put_s(what);put_s(" (");put_n(ps_wrong);put_s(")\r\n");
    f=dos_make("PGGLIDE.TXT");if(f>=0){dos_write(f,text,text_n);dos_close(f);}
    text_n=0;
    return 0;
}
static int state_there;
static void forget(void){pk_forget();state_there=0;now.state_new=now.texture_new=1;}

/* --- textures --- */
static int log2_of(int n){int k=0;while(n>1){n>>=1;k++;}return k;}
static void size_of(const tex_info *t,int lod,int *w,int *h){
    int a=t->aspect;
    *w=*h=256>>lod;
    if(a<3)*h>>=3-a;else *w>>=a-3;
    if(!*w)*w=1;if(!*h)*h=1;
}
static u32 bytes_of(const tex_info *t){
    int i,w,h;u32 n=0;
    for(i=t->large;i<=t->small;i++){size_of(t,i,&w,&h);n+=(u32)w*h;}
    return ((t->format>=8?2*n:n)+7)&~7ul;
}
static void bytes_out(u32 to,const u8 *p,u32 n);
static u32 sum_of(const u8 *p,u32 n){
    u32 a=0x811c9dc5ul,b=n,i;const u32 *q=(const u32 *)p;
    for(i=0;i<n/4;i++){a=(a^q[i])*0x01000193ul;b=(b<<7|b>>25)+q[i]*0x9e3779b1ul;}
    for(i*=4;i<n;i++)a=(a^p[i])*0x01000193ul;
    a^=b^a>>15;
    return a?a:1;
}
static int slot_for(void){ /* the palette and the color that is not there, in the card */
    const u32 key=now.key&0xffffff,name=colors_sum^(key+16)*0x9e3779b1ul;int i,n;short *p;u16 c[256];
    for(i=palette_names[name%SLOTS];i>=0;i=palette[i].next)if(palette[i].sum==colors_sum&&palette[i].key==key){palette[i].used=now.pictures;return i;}
    for(n=0;n<SLOTS;n++){ /* the next one that was not in use just now */
        palette_at=(palette_at+1)%SLOTS;
        if(palette[palette_at].used+1<now.pictures||!palette[palette_at].sum)break;
    }
    i=palette_at;
    if(palette[i].sum){
        for(p=&palette_names[(palette[i].sum^(palette[i].key+16)*0x9e3779b1ul)%SLOTS];*p!=i;)p=&palette[*p].next;
        *p=palette[i].next;
    }
    palette[i].sum=colors_sum;palette[i].key=key;palette[i].used=now.pictures;palette[i].next=palette_names[name%SLOTS];palette_names[name%SLOTS]=(short)i;
    for(n=0;n<256;n++){const u32 v=colors[n]&0xffffff;c[n]=(u16)(v>>19|(v>>11&31)<<6|(v>>3&31)<<11|(v==key?0:PS_THERE));}
    bytes_out(PALETTES+512ul*i,(const u8 *)c,512);sent_palettes++;
    return i;
}
static void kept_clear(void){
    int i;
    memset(names,-1,sizeof names);memset(palette_names,-1,sizeof palette_names);oldest=newest=0;kept_free=0;
    for(i=0;i<SLOTS;i++)palette[i].sum=palette[i].used=0;
}
static void drop_oldest(void){
    short *p=&names[kept[oldest].sum&(NAMES-1)];
    while(*p!=oldest)p=&kept[*p].next;
    *p=kept[oldest].next;oldest=(oldest+1)%KEPT;
}
/* The texture with this sum and name and now's size; when it is not there, a place for so many bytes. */
static item *kept_for(u32 w,u32 name,u32 bytes){
    int k;item *a;
    for(k=names[w&(NAMES-1)];k>=0;k=kept[k].next)
        if(kept[k].sum==w&&kept[k].across==now.across&&kept[k].down==now.down&&kept[k].name==name)return kept+k;
    bytes=(bytes+31)&~31ul;
    if(kept_free+bytes>PIXELS){while(oldest!=newest&&kept[oldest].at>=kept_free)drop_oldest();kept_free=0;}
    while(oldest!=newest&&kept[oldest].at<kept_free+bytes&&kept[oldest].end>kept_free)drop_oldest();
    k=newest;
    if((k+1)%KEPT==oldest)drop_oldest();
    newest=(k+1)%KEPT;
    a=kept+k;
    a->sum=w;a->at=kept_free;a->end=kept_free+bytes;a->name=name;a->across=(u8)now.across;a->down=(u8)now.down;a->sent=0;a->there=0;a->when=0xfffffffful;
    a->next=names[w&(NAMES-1)];names[w&(NAMES-1)]=(short)k;
    kept_free+=bytes;
    return a;
}
/* Bytes to the card between the triangles. */
static void bytes_out(u32 to,const u8 *p,u32 n){
    while(n){
        unsigned k,have=ps_open>4?ps_open-3:PS_PART-4;u32 *q;
        if(have<16&&n>64)have=PS_PART-4;
        k=n/4<have?(unsigned)(n+3)/4:have;
        q=ps_room(2+k);q[0]=ps_code(PS_BYTES,0,k);q[1]=to;memcpy(q+2,p,4*k);
        p+=4*k;to+=4*k;n=n>4ul*k?n-4*k:0;
    }
}
/* Any format but the one with a palette, as the card has them: with 4 bits of alpha, or without. */
static int with_alpha(int format){return format==2||format==4||format==8||format==12||format==13;}
static u16 texel_from(int format,u32 v,u32 key){
    u32 a=15,r=0,g=0,b=0; /* 8 bits each, a 4 */
    switch(format){
        case 0:case 8:r=(v>>5&7)*255/7;g=(v>>2&7)*255/7;b=(v&3)*85;a=v>>12;break; /* 332 */
        case 2:r=g=b=255;a=v>>4;break;
        case 4:r=g=b=(v&15)*17;a=v>>4;break;
        case 10:r=(v>>11)<<3|v>>13;g=(v>>5&63)<<2|(v>>9&3);b=(v&31)<<3|(v>>2&7);break;
        case 11:r=(v>>10&31)<<3|(v>>12&7);g=(v>>5&31)<<3|(v>>7&7);b=(v&31)<<3|(v>>2&7);break;
        case 12:return (u16)v;
        default:r=g=b=v&255;a=v>>12; /* 3 and 13: grey; the others look odd */
    }
    if(with_alpha(format))return (u16)(a<<12|r>>4<<8|g>>4<<4|b>>4);
    return (u16)(r>>3|g>>3<<6|b>>3<<11|((r<<16|g<<8|b)==key||(format==11&&!(v>>15))?0:PS_THERE));
}
static u16 *unpacked(void){ /* the texture and its smaller sizes */
    static u16 out[256*256+256*256/3+8];
    const u32 key=now.key_on?now.key&0xffffff:0xfffffffful;u32 n=1ul<<(now.across+now.down),i;int a=now.across,b=now.down;
    u16 *q=out;const u16 *from=out;const u8 *p=memory+now.at;
    for(i=0;i<n;i++)*q++=texel_from(now.format,now.format>=8?((const u16 *)p)[i]:p[i],key);
    for(;a&&b;a--,b--){
        const int w=1<<a,h=1<<b,four=with_alpha(now.format);int x,y,j,k;
        for(y=0;y<h;y+=2)for(x=0;x<w;x+=2){
            u32 sum=0;
            for(j=0;j<4;j++){ /* each part of its own */
                const u16 v=from[(y+(j>>1))*w+x+(j&1)];
                if(four)sum+=(v&15)|(u32)(v>>4&15)<<8|(u32)(v>>8&15)<<16|(u32)(v>>12)<<24;
                else sum+=(v&31)|(u32)(v>>6&31)<<8|(u32)(v>>11)<<16|(u32)(v>>5&1)<<24;
            }
            k=(int)(sum>>24);
            *q++=four?(u16)((sum>>2&15)|(sum>>10&15)<<4|(sum>>18&15)<<8|(u32)(k>>2)<<12)
                :(u16)((sum>>2&31)|(sum>>10&31)<<6|(sum>>18&31)<<11|(k>1?PS_THERE:0));
        }
        from+=n;n>>=2;
    }
    return out;
}
static u32 picked;static int picked_colors;
static void smaller_ones(u32 at,int across,int down,int slot){ /* the card makes them */
    const int levels=(across<down?across:down)+1;u32 *p;
    if(levels<2)return;
    p=ps_room(6);p[0]=ps_code(PS_UNPACK,1,0);p[1]=at;p[2]=0;p[3]=across|down<<4|levels<<8;p[4]=PALETTES+512ul*slot;p[5]=0;
}
/* The texture that is chosen: in the card, all of it or in small. slot: of its palette, -1: it has none */
static const item *in_card(int slot){
    const u32 texels=1ul<<(now.across+now.down);u32 all=texels,w,left,big,i;const int levels=(now.across<now.down?now.across:now.down)+1;
    const u8 *from;item *k;
    if(!sum[now.at/8])sum[now.at/8]=sum_of(memory+now.at,now.format>=8?2*texels:texels);
    w=sum[now.at/8];
    if(slot<0&&now.key_on)w^=(now.key&0xffffff)*0x9e3779b1ul;
    for(i=1;i<(u32)levels;i++)all+=texels>>2*i;
    k=kept_for(w,now.format,slot<0?2*all:all);
    if(k->there==2)return k;
    if(slot<0){from=(const u8 *)unpacked();all*=2;}else{from=memory+now.at;all=texels;}
    big=slot<0?2*(texels+texels/4):texels; /* the two largest sizes, or what the others come from */
    left=(k->there?big:all)-k->sent;
    if(now.across<4||now.down<4||all<=1024||left<=budget){
        bytes_out(k->at+k->sent,from+k->sent,(left+3)&~3ul);
        if(slot>=0)smaller_ones(k->at,now.across,now.down,slot);
        budget-=left<budget?left:budget;k->there=2;
        sent_textures++;sent_bytes+=all;
        return k;
    }
    if(!k->there){
        if(slot<0)bytes_out(k->at+big,from+big,(all-big+3)&~3ul);
        else{
            static u8 tiny[64*64];const u32 a=k->at+texels+texels/4;u32 x,y;u8 *q=tiny;
            for(y=1;y<1ul<<now.down;y+=4)for(x=2;x<1ul<<now.across;x+=4)*q++=from[(y<<now.across)+x];
            bytes_out(a,tiny,texels/16);smaller_ones(a,now.across-2,now.down-2,slot);
        }
        k->there=1;
    }
    if(budget){
        const u32 n=budget&~3ul;
        if(n){bytes_out(k->at+k->sent,from+k->sent,n);k->sent+=n;left-=n;}
        budget=0;
    }
    if(k->when!=now.pictures){k->when=now.pictures;lacking+=left;}
    return k;
}
static void need_texture(void){
    int slot=-1;const item *k;u32 v;
    if(now.format==5){
        if(!colors_sum)colors_sum=sum_of((const u8 *)colors,1024);
        slot=slot_for();
        if(slot!=picked_colors){ps_packed();pk_colors(PALETTES/512ul+slot);picked_colors=slot;}
    }
    k=in_card(slot);
    v=k->at/32|(u32)(now.across*7+now.down-now.across+3)<<18|(k->there==2?0:0x80000000ul);
    if(v!=picked){ps_packed();pk_pick(v&0xffffff,k->there!=2);picked=v;}
    now.texture_new=0;
}
static void need_state(void){
    static u32 f_card,bias_card,x_card,y_card;static int fog_card,indexed_card;
    const int textured=now.textured&&now.have,indexed=textured&&now.format==5;u32 f=PS_COLOR,x,y,*p;
    if(textured)f|=PS_TEXTURE|(now.key_on?PS_SOLID:0)|(now.clamp_s?PS_CLAMP_S:0)|(now.clamp_t?PS_CLAMP_T:0)|(with_alpha(now.format)?PS_4444:0);
    f|=now.depth_mode?(u32)now.depth_test<<2|(now.depth_mask?PS_Z:0)|(now.depth_mode&1?0:PS_W):PS_ANY;
    if(!(now.from==4&&now.onto==0)){
        /* what is there times (1 - color): the only use of a color turned around so far */
        const int onto=now.invert&&now.from==0&&now.onto==2?6:now.onto;
        f|=PS_BLEND|(u32)now.from<<PS_FROM|(u32)onto<<PS_ONTO;
    }
    else if(now.fog&3)f|=PS_FOG|PS_SHARED;
    now.fogged=now.fog&3;
    if((now.alpha_test==4||now.alpha_test==6)&&!(f&PS_FOG))f|=(u32)(now.least+(now.alpha_test==4&&now.least<255))<<PS_LEAST;
    x=now.x0|(u32)now.y0<<16;y=now.x1|(u32)now.y1<<16;
    if(!state_there||f!=f_card||now.bias!=bias_card||now.fog!=fog_card||x!=x_card||y!=y_card||indexed!=indexed_card){
        if(indexed&&picked_colors<0){*ps_room(1)=PS_COLORS|(PALETTES/512ul)<<8;picked_colors=0;} /* any will do here too */
        p=ps_room(6);
        /* any texture will do: PS_PICK comes behind it */
        p[0]=ps_code(PS_STATE,0,0);p[1]=f;p[2]=0;p[3]=(u32)now.bias<<16|1<<8|(now.fog&2?PS_TABLE:0)|(indexed?PS_INDEXED:0);p[4]=x;p[5]=y;
        f_card=f;fog_card=now.fog;bias_card=now.bias;x_card=x;y_card=y;indexed_card=indexed;state_there=1;picked=0xfffffffful;now.texture_new=1;
    }
    if(textured&&now.texture_new)need_texture();
    now.state_new=0;
}

static int pixels_there;static void pixels_out(int all);

/* --- triangles --- */
static u32 byte_of(float v){long n=whole(v);return n<0?0:n>255?255:(u32)n;}
static void place_of(ps_corner *c,const float *v){
    float x=v[AT_X],y=v[AT_Y];long n;
    if(x>=262144)x-=786432; /* games add this to get rid of what is below 1/16 */
    if(y>=262144)y-=786432;
    if(now.flip)y=now.high-y;
    n=whole(x*now.scale_x);c->x=(short)(n<-30000?-30000:n>30000?30000:n);
    n=whole(y*now.scale_y);c->y=(short)(n<-30000?-30000:n>30000?30000:n);
}
static void color_of(ps_corner *c,const float *v){
    union { float f;u32 u; } q;u32 a;long n;float shade=1;
    q.f=v[AT_OOW];
    if(q.f>1)q.f=1;
    if(q.f<=1/65536.0f){c->w=0;c->z=0;}
    else{c->w=(u16)((q.u>>12)-(111ul<<11));c->z=(u16)(q.u<<4)&0xc000;}
    if(now.depth_mode&1){n=whole(v[AT_OOZ]);c->z=(u16)(n<0?0:n>65535?65535:n);}
    a=now.alpha==1||now.alpha==3?byte_of(v[AT_A]):now.alpha==2?255:now.constant>>24;
    if(now.fog&1){ /* with the table, 2, the card does it */
        const float h=v[AT_A]*(1/255.0f);
        if(h>0){shade=1-h;if(now.from==4&&now.onto==0){a=255-byte_of(h*255);if(a>251)a=255;}}
        else if(now.from==4&&now.onto==0)a=255;
    }else if(now.from==4&&now.onto==0)a=255; /* nobody looks at it */
    if(now.source==1)c->color=byte_of(v[AT_R]*shade)<<16|byte_of(v[AT_G]*shade)<<8|byte_of(v[AT_B]*shade)|a<<24;
    else c->color=(now.source==0?now.constant&0xffffff:now.source==2?0xffffff:0)|a<<24;
    c->s=c->t=0;
}
static void corner_of(ps_corner *c,const float *v){place_of(c,v);color_of(c,v);}
/* Is there the middle of a pixel in it? Not asked for the larger ones. */
static int something(const ps_corner *c,long area){
    int i,j,x,y,x0=c[0].x,x1=x0,y0=c[0].y,y1=y0;
    for(i=1;i<3;i++){if(c[i].x<x0)x0=c[i].x;if(c[i].x>x1)x1=c[i].x;if(c[i].y<y0)y0=c[i].y;if(c[i].y>y1)y1=c[i].y;}
    x0=(x0+7)>>4;x1=(x1+7)>>4;y0=(y0+7)>>4;y1=(y1+7)>>4;
    if(x0==x1||y0==y1||x1<=0||y1<=0||x0>=320||y0>=240)return 0;
    if((x1-x0)*(y1-y0)>12)return 1;
    for(y=y0;y<y1;y++)for(x=x0;x<x1;x++){
        const int px=16*x+8,py=16*y+8;
        for(i=0;i<3;i++){
            j=i==2?0:i+1;
            {const long e=(long)(c[j].x-c[i].x)*(py-c[i].y)-(long)(c[j].y-c[i].y)*(px-c[i].x);if(area>0?e<0:e>0)break;}
        }
        if(i==3)return 1;
    }
    return 0;
}
static void one(ps_corner *c){
    int i,wide=now.depth_mode&1;
    seen++;
    if(pixels_there)pixels_out(0);
    if(now.state_new||now.texture_new)need_state();
    for(i=0;i<3;i++)if(c[i].x<-1024||c[i].x>7100||c[i].y<-1024||c[i].y>7100||c[i].s<-8192||c[i].s>8191||c[i].t<-8192||c[i].t>8191)wide=1;
    if(wide){memset(pk_filled,0,3);ps_fan(c,3);return;}
    ps_packed();pk_triangle(c);
}
/* Where in the texture: s and t of a corner can be far out, so whole textures are taken away, the same for all three. */
static void texels_of(ps_corner *c,const float *const *v){
    int i,k;
    for(k=0;k<2;k++){
        long q[3],least,size=16l<<(k?now.down:now.across);
        for(i=0;i<3;i++){const float w=v[i][AT_OOW];q[i]=whole(w>0?v[i][AT_S+k]/w*now.texels:0);}
        least=q[0]<q[1]?q[0]:q[1];if(q[2]<least)least=q[2];
        least=(k?now.clamp_t:now.clamp_s)?0:least&~(size-1);
        for(i=0;i<3;i++){long n=q[i]-least;if(n>32000)n=32000;if(n<-32000)n=-32000;if(k)c[i].t=(short)n;else c[i].s=(short)n;}
    }
}
static void three(const float *a,const float *b,const float *d){
    ps_corner c[3];const float *v[3];long area;int i;
    if(!now.open)return;
    drawn++;
    v[0]=a;v[1]=b;v[2]=d;
    for(i=0;i<3;i++)place_of(c+i,v[i]);
    area=((long)c[1].x-c[0].x)*(c[2].y-c[0].y)-((long)c[2].x-c[0].x)*(c[1].y-c[0].y);
    if(!area||!something(c,area))return;
    for(i=0;i<3;i++)color_of(c+i,v[i]);
    if(now.textured&&now.have)texels_of(c,v);
    LOG(put_s("T ");for(i=0;i<12;i++)put_x(((u32 *)c)[i]);)
    one(c);
}
static void line(const float *a,const float *b){ /* one pixel of the card wide */
    ps_corner e[2],c[3];int dx,dy,i;
    if(!now.open)return;
    corner_of(e,a);corner_of(e+1,b);
    if(now.textured&&now.have){const float *v[3];ps_corner q[3];v[0]=a;v[1]=v[2]=b;texels_of(q,v);e[0].s=q[0].s;e[0].t=q[0].t;e[1].s=q[1].s;e[1].t=q[1].t;}
    dx=e[1].x-e[0].x;dy=e[1].y-e[0].y;
    if((dx<0?-dx:dx)>=(dy<0?-dy:dy)){if(dx<0){c[0]=e[0];e[0]=e[1];e[1]=c[0];}dx=0;dy=8;e[1].x+=8;e[0].x-=8;}
    else{if(dy<0){c[0]=e[0];e[0]=e[1];e[1]=c[0];}dx=8;dy=0;e[1].y+=8;e[0].y-=8;}
    for(i=0;i<2;i++){
        c[0]=e[0];c[1]=e[1];c[2]=e[!i];
        c[0].x-=dx;c[0].y-=dy;c[1].x+=dx;c[1].y+=dy;
        if(i){c[2].x+=dx;c[2].y+=dy;c[2]=e[0];c[2].x+=dx;c[2].y+=dy;}else{c[2].x-=dx;c[2].y-=dy;}
        one(c);
    }
}

/* --- pixels that the game writes itself --- */
static u16 pixels[2][HIGH][1024]; /* the second one is for a game that wants to read: it is empty */
/* How many numbers are left of n when one is not v, * 2 + 1; 0: all are. */
static u32 other_than(const u32 *,u32,u32);
#pragma aux other_than = "repe scasd" "setnz al" "movzx eax,al" "lea eax,[eax+ecx*2]" parm [edi] [eax] [ecx] value [eax] modify exact [eax ecx edi];
static int pixels_left;
static struct { u32 sum,used;int place; } had[TILES];static u16 has[TILES][64*64]; /* what the card has */
/* A tile for the card. A gauge changes only a few pixels: then what changed goes into the tile that was there before. */
static int tile_for(const u16 *tile,int place){
    const u32 name=sum_of((const u8 *)tile,sizeof has[0]),*p=(const u32 *)tile,*q;int i,j,k,old=0,best=-1,least=33,a=0,b=0;
    for(i=0;i<TILES;i++){
        if(had[i].sum==name){had[i].used=++uses;return i;}
        if(had[i].used<had[old].used)old=i;
        if(!had[i].sum||had[i].place!=place)continue;
        for(j=k=0;j<64&&k<least;j++)k+=memcmp(tile+64*j,has[i]+64*j,128)!=0;
        if(k<least){least=k;best=i;}
    }
    i=best<0?old:best;q=(const u32 *)has[i];
    if(best<0)bytes_out(PIXELS+(u32)sizeof has[0]*i,(const u8 *)tile,sizeof has[0]);
    else{
        for(j=0;j<2048;j+=32){
            int from=j,to=j+32;
            while(from<to&&p[from]==q[from])from++;
            if(from==to)continue;
            while(p[to-1]==q[to-1])to--;
            if(b&&from-b>2){bytes_out(PIXELS+(u32)sizeof has[0]*i+4*a,(const u8 *)(p+a),4*(b-a));b=0;}
            if(!b)a=from;
            b=to;
        }
        if(b)bytes_out(PIXELS+(u32)sizeof has[0]*i+4*a,(const u8 *)(p+a),4*(b-a));
    }
    memcpy(has[i],tile,sizeof has[0]);had[i].sum=name;had[i].place=place;had[i].used=++uses;
    return i;
}
/* Before the next triangle it is enough to look at each fourth row: letters and pictures are higher. What that does not find comes last. */
static void pixels_out(int all){
    static u16 tile[64*64];static u8 in[HIGH/128+1][WIDE/128];int x,y,i,j,found=0;
    if(!pixels_there&&!(all&&pixels_left))return;
    pixels_there=0;pixels_left=!all;
    memset(in,0,sizeof in);
    for(y=all?0:2;y<now.high&&y<HIGH;y+=all?1:4)for(x=0;x<WIDE/2;){
        const u32 *row=(const u32 *)pixels[0][y];
        const u32 left=other_than(row+x,HOLES,WIDE/2-x);
        if(!left)break;
        x=(int)(WIDE/2-(left>>1)-1)/64;in[y/128][x]=1;found=1;x=(x+1)*64;
    }
    if(!found)return;
    for(y=0;y<now.high&&y<HIGH;y+=128)for(x=0;x<now.wide&&x<WIDE;x+=128){
        u32 from;
        if(!in[y/128][x/128])continue;
        for(j=0;j<64;j++){
            u16 *to=tile+64*j;u32 *up=(u32 *)&pixels[0][y+2*j][x],*low=up+512;
            if(y+2*j>=HIGH){memset(to,0,128);continue;}
            for(i=0;i<64;i++,up++,low++){
                const u32 v=*up,w=*low;u32 t=0;int n=0;
                if(v==HOLES&&w==HOLES){to[i]=0;continue;}
                *up=*low=HOLES;
                #define ADD(q) if((q)!=HOLE){t+=((q)|(q)<<16)&0x07e0f81ful;n++;}
                ADD(v&0xffff)ADD(v>>16)ADD(w&0xffff)ADD(w>>16)
                if(n==4)t>>=2;else if(n==2)t>>=1;else if(n==3)t=((t&0x1fe00000ul)/3&0x07e00000ul)|((t&0x3f800)/3&0xf800)|(t&0x7f)/3;
                to[i]=(u16)((t>>11&31)|(t>>22&31)<<6|(t&31)<<11|PS_THERE);
            }
        }
        /* menus write the same picture again and again: only what the card does not have goes there */
        from=PIXELS+(u32)sizeof tile*tile_for(tile,y+x/128);
        {
            ps_corner c[4];u32 *p=ps_room(6);
            p[0]=ps_code(PS_STATE,0,0);p[1]=PS_TEXTURE|PS_COLOR|PS_ANY|PS_SOLID;p[2]=from;p[3]=6|6<<4|1<<8;p[4]=0;p[5]=320ul|240ul<<16;
            memset(c,0,sizeof c);
            for(i=0;i<4;i++){
                const int right=i==1||i==2,low=i>1;
                c[i].x=(short)((x/2+right*64)*16);c[i].y=(short)((y/2+low*64)*16);c[i].s=(short)(right*1024);c[i].t=(short)(low*1024);
                c[i].w=ps_w(1);c[i].color=0xfffffffful;
            }
            ps_fan(c,4);
        }
        forget();
    }
}

/* --- the functions of Glide that Redguard calls, and those next to them --- */
#define FN(type) type __stdcall
FN(void) grGlideInit(void){}
FN(void) grSstWinClose(void);
FN(void) grGlideShutdown(void){grSstWinClose();}
FN(void) grGlideGetVersion(char *s){memcpy(s,"Glide Version 2.43 PicoGFX",27);}
FN(void) grSstSelect(int n){(void)n;}
FN(int) grSstQueryBoards(u32 *q){q[0]=1;return 1;}
FN(int) grSstQueryHardware(u32 *q){q[0]=1;q[1]=0;q[2]=2;q[3]=2;q[4]=1;q[5]=0;q[6]=1;q[7]=2;return 1;}
FN(u32) grSstScreenWidth(void){return now.wide;}
FN(u32) grSstScreenHeight(void){return now.high;}
FN(int) grSstWinOpen(u32 window,int size,int rate,int format,int origin,int color,int aux){
    static const short sizes[][2]={{320,200},{320,240},{400,256},{512,384},{640,200},{640,350},{640,400},{640,480}};
    int i,r,x,y;
    (void)window;(void)rate;(void)format;(void)color;(void)aux;
    if(size<0||size>7)return 0;
    find_rest();ps_wrong=ps_waits=0;
    if(!pg_open()){ps_wrong=-1;return trouble("no card at port 2A0h");}
    pg_ahead=inpw(GFX_PORT+GFX_REG_AHEAD)==GFX_AHEAD;
    for(i=0;i<4;i++){r=pg_command(1,0,0,1,3);if(!r)break;}
    if(r){ps_wrong=r;return trouble("the Pico Plus 2 does not answer");}
    if(pg_reply[0]<21){ps_wrong=pg_reply[0];return trouble("it needs firmware v0.31: .\\pgfx.ps1 flash-pico");}
    memset(&now,0,sizeof now);
    now.open=1;now.wide=sizes[size][0];now.high=sizes[size][1];now.flip=origin==1;
    now.scale_x=320*16.0f/now.wide;now.scale_y=240*16.0f/now.high;
    now.source=1;now.from=4;now.depth_test=1;now.color_mask=1;now.constant=0xfffffffful;now.alpha_test=7;
    now.x1=320;now.y1=240;
    memset(had,0,sizeof had);memset(sum,0,sizeof sum);kept_clear();picked_colors=-1;budget=MANY;lacking=0;
    for(i=0;i<2;i++)for(y=0;y<HIGH;y++)for(x=0;x<1024;x++)pixels[i][y][x]=HOLE;
    forget();
    fog_out();ps_clear(65535u,0);ps_send();ps_end();
    if(ps_wrong)return trouble("the first picture did not arrive");
    {u32 c[6];ps_count(c);}
    return 1;
}
/* To PGGLIDE.TXT, now and then, as not every game says when it ends. */
static float all[5],real_ms,pc_ms;static u32 told,card_clock,pc_clock;static int timed;
/* What the card has counted. While pictures are busy also how far its clock and that of the PC went: DOSBox-X can be late with its own. */
static void count_up(void){
    u32 c[6],t;int f;
    ps_count(c);
    if(ps_wrong)return;
    t=*(volatile u32 *)0x46cul;
    if(timed){real_ms+=(float)((c[5]-card_clock)/1000);pc_ms+=(float)(t-pc_clock)*54.925f;}
    card_clock=c[5];pc_clock=t;
    for(f=0;f<5;f++)all[f]+=(float)c[f];
}
static void tell(void){
    int f;u32 c[6];
    count_up();
    if(ps_wrong)return;
    for(f=1;f<5;f++)c[f]=all[0]>0?(u32)whole(all[f]/all[0]):0;
    c[0]=(u32)whole(all[0]);
    text_n=0;
    put_s("PicoGFX, Glide: ");put_n(c[0]);put_s(" pictures, ");put_n(now.pictures?drawn/now.pictures:0);put_s(" triangles in one, ");put_n(now.pictures?seen/now.pictures:0);
    put_s(" of them seen, ");put_n(now.pictures?ps_bytes/now.pictures:0);put_s(" bytes; ");put_n(sent_textures);put_s(" textures, ");put_n(sent_bytes/1024);put_s(" KB, and ");put_n(sent_palettes);put_s(" palettes\r\nthe card draws one in ");put_n(c[3]);put_s(" us, ");put_n(c[2]);put_s(" pixels, and waits ");put_n(c[4]);put_s(" us for the monitor\r\nwith more than 500 triangles: ");put_n(busy);put_s(" pictures, ");
    put_n(busy_ticks&&real_ms>0?(long)whole((float)busy*182/(float)busy_ticks*pc_ms/real_ms):busy_ticks?(long)(busy*182/busy_ticks):0);put_s(" in 10 seconds, the slowest took ");put_n(busy_worst*55);put_s(" ms\r\nthe PC's clock went at ");put_n(real_ms>0?whole(100*pc_ms/real_ms):0);put_s(" percent of its speed\r\nDOSBox-X sends to the card ");put_s(pg_ahead?"while the game goes on\r\n":"while the game waits: a newer isa8888.cpp makes it faster\r\n");
    f=dos_make("PGGLIDE.TXT");if(f>=0){dos_write(f,text,text_n);dos_close(f);}
    text_n=0;
}
FN(void) grSstWinClose(void){
    if(!now.open)return;
    tell();now.open=0;
#ifdef TRACE
    log_out();
#endif
    if(ps_wrong){trouble("the card stopped answering");return;}
}
FN(void) grRenderBuffer(int b){(void)b;}
FN(void) grBufferClear(u32 color,int alpha,u16 depth){
    u32 *p;
    (void)alpha;
    if(!now.open)return;
    pixels_out(1);
    if(now.state_new)need_state(); /* it keeps to the clip window */
    LOG(put_s("clear ");put_x(color);put_n(depth))
    p=ps_room(2);p[0]=ps_code(PS_CLEAR,(now.color_mask?1:0)|(now.depth_mask||!now.depth_mode?2:0),depth);p[1]=color;
}
FN(void) grBufferSwap(int wait){
    (void)wait;
    if(!now.open)return;
    pixels_out(1);
    ps_swap(0);ps_send();ps_pace();now.pictures++;
    budget=MANY+lacking/16;lacking=0; /* a level that begins is sharp after a second or two */
    {
        const u32 t=*(volatile u32 *)0x46cul,took=t-last_tick;
        if(drawn-last_drawn>500&&took<18){busy++;busy_ticks+=took;if(took>busy_worst)busy_worst=took;if(!timed||t-pc_clock>90){count_up();timed=1;}}
        else timed=0;
        last_tick=t;last_drawn=drawn;
        if(t-told>364){tell();told=*(volatile u32 *)0x46cul;last_tick=told;}
    }
    LOG(put_s("== picture ");put_n(now.pictures);put_s(" drawn ");put_n(drawn);put_s(" seen ");put_n(seen);put_s(" bytes ");put_n(ps_bytes);put_s(" textures ");put_n(sent_textures);put_s(" wrong ");put_n(ps_wrong);put_s(" tick ");put_n(last_tick))
#ifdef TRACE
    log_frame=now.pictures;if(text_n)log_out();
#endif
}
FN(void) grColorMask(int rgb,int a){(void)a;now.color_mask=rgb;}
FN(void) grConstantColorValue(u32 c){now.constant=c;}
FN(void) grAlphaBlendFunction(int from,int onto,int a,int b){
    (void)a;(void)b;
    if(from==3)from=4;if(onto==3)onto=4;if(from==7||from>7)from=0;if(onto==15)onto=2;if(onto==7||onto>7)onto=0;
    if(now.from!=from||now.onto!=onto){now.from=from;now.onto=onto;now.state_new=1;LOG(put_s("blend ");put_n(from);put_s(" ");put_n(onto))}
}
FN(void) grAlphaTestFunction(int f){now.alpha_test=f;now.state_new=1;}
FN(void) grAlphaTestReferenceValue(int v){now.least=v&255;now.state_new=1;}
FN(void) grChromakeyMode(int on){if(now.key_on!=on){now.key_on=on;now.state_new=1;LOG(put_s("key ");put_n(on))}}
FN(void) grChromakeyValue(u32 v){if(now.key!=v){now.key=v;now.texture_new=now.state_new=1;}}
FN(void) grClipWindow(int x0,int y0,int x1,int y1){
    now.x0=(int)(x0*320l/now.wide);now.x1=(int)(x1*320l/now.wide);now.y0=(int)(y0*240l/now.high);now.y1=(int)(y1*240l/now.high);
    if(now.flip){const int k=now.y0;now.y0=240-now.y1;now.y1=240-k;}
    if(now.x0<0)now.x0=0;if(now.y0<0)now.y0=0;if(now.x1>320)now.x1=320;if(now.y1>240)now.y1=240;
    if(now.x0>now.x1)now.x0=now.x1;if(now.y0>now.y1)now.y0=now.y1;
    now.state_new=1;
}
FN(void) grCullMode(int m){(void)m;}
FN(void) grDepthBufferMode(int m){now.depth_mode=m;now.state_new=1;LOG(put_s("depth mode ");put_n(m))}
FN(void) grDepthBufferFunction(int f){if(now.depth_test!=f){LOG(put_s("test ");put_n(f))now.depth_test=f;now.state_new=1;}}
FN(void) grDepthMask(int on){if(now.depth_mask!=on){LOG(put_s("mask ");put_n(on))now.depth_mask=on;now.state_new=1;}}
FN(void) grDepthBiasLevel(int n){if(now.bias!=n){now.bias=n;now.state_new=1;LOG(put_s("bias ");put_n(n))}}
FN(void) grDitherMode(int m){(void)m;}
FN(void) grFogMode(int m){if(now.fog!=m){now.fog=m;now.state_new=1;LOG(put_s("fog mode ");put_n(m))}}
/* The table to the card, and its color. */
static void fog_out(void){u32 *p=ps_room(18);p[0]=ps_code(PS_HAZE,1,0);p[1]=now.fogcolor;memcpy(p+2,now.haze,64);}
FN(void) grFogColorValue(u32 c){if(now.fogcolor!=c){now.fogcolor=c;if(now.open)fog_out();}LOG(put_s("fog color ");put_n(c))}
FN(void) grFogTable(const u8 *t){if(memcmp(now.haze,t,64)){memcpy(now.haze,t,64);if(now.open)fog_out();}LOG(put_s("fog table ");{int i;for(i=0;i<64;i++){put_n(t[i]);put_s(" ");}})(void)t;}
FN(void) grGammaCorrectionValue(float g){(void)g;LOG(put_s("gamma ");put_n(whole(g*100)))}
FN(void) guAlphaSource(int m){now.alpha=m;}
FN(void) guColorCombineFunction(int f){
    /* 0: 0, 1: the constant color, 2 and 3: that of the corners, 4: the texture, 5: times the constant color, 6 and more: times that of the corners */
    const int textured=f>=4&&f<16;
    now.source=f==1||f==5?0:f==4||f==16?2:f==0?3:1;
    if(now.textured!=textured){now.textured=textured;now.state_new=1;}
    now.invert=0;
    LOG(put_s("combine ");put_n(f))
}
/* (other * factor) and more, of Glide's own list: only what comes out of it is chosen here, the texture, the corners, one color or two of them
 * multiplied. local: 0 the corners, 1 the constant color; other: 0 the corners, 1 the texture, 2 the constant color */
FN(void) grColorCombine(int f,int factor,int local,int other,int invert){
    int textured=0,source=3; /* black */
    if(f==1||f==2)source=local?0:1;
    else if(f>=3){
        if((factor&7)==0&&factor!=8)source=f==3?3:local?0:1;
        else{
            textured=other==1;
            if((factor&7)==1)source=local?0:1;
            else source=textured?2:other?0:1;
        }
    }
    now.source=source;now.invert=invert;
    if(now.textured!=textured)now.textured=textured;
    now.state_new=1;
    LOG(put_s("color combine ");put_n(f);put_s(" ");put_n(factor);put_s(" ");put_n(local);put_s(" ");put_n(other);put_s(" ");put_n(invert))
}
FN(void) grAlphaCombine(int f,int factor,int local,int other,int invert){
    (void)invert;
    if(f==1||f==2||(f>=3&&(factor&7)==0&&factor!=8))now.alpha=local?0:1;
    else if(f>=3)now.alpha=other==1?((factor&7)&&factor!=8&&!local?3:2):other?0:1;
    now.state_new=1;
    LOG(put_s("alpha combine ");put_n(f);put_s(" ");put_n(factor);put_s(" ");put_n(local);put_s(" ");put_n(other))
}
FN(void) guTexCombineFunction(int tmu,int f){(void)tmu;(void)f;}
FN(void) grTexClampMode(int tmu,int s,int t){(void)tmu;now.clamp_s=s;now.clamp_t=t;now.state_new=1;}
FN(void) grTexFilterMode(int tmu,int a,int b){(void)tmu;(void)a;(void)b;}
FN(void) grTexMipMapMode(int tmu,int m,int b){(void)tmu;(void)m;(void)b;}
FN(u32) grTexMinAddress(int tmu){(void)tmu;return 0;}
FN(u32) grTexMaxAddress(int tmu){(void)tmu;return TEXTURES-8;}
FN(u32) grTexTextureMemRequired(int odd,const tex_info *t){(void)odd;return bytes_of(t);}
FN(u32) grTexCalcMemRequired(int small,int large,int aspect,int format){tex_info t;t.small=small;t.large=large;t.aspect=aspect;t.format=format;t.data=0;return bytes_of(&t);}
FN(void) grTexDownloadMipMap(int tmu,u32 at,int odd,const tex_info *t){
    u32 n=bytes_of(t),i;int w,h;const u8 *p=t->data;u8 *q=memory+at;
    (void)tmu;(void)odd;
    size_of(t,t->large,&w,&h);i=(u32)w*h<<(t->format>=8);
    if(at>=TEXTURES||n>TEXTURES-at||at&7)return;
    LOG(put_s("load ");put_n(at);put_s(" ");put_n(n);put_s(memcmp(p,q,i)?" new":" same"))
    if(!memcmp(p,q,i))return;
    for(i=0;i<n/8;i++)sum[at/8+i]=0;
    for(i=0,n=(u32)w*h<<(t->format>=8);i<n/4;i++)((u32 *)q)[i]=((const u32 *)p)[i];
    for(i*=4;i<n;i++)q[i]=p[i];
    now.texture_new=1;
}
FN(void) grTexDownloadTable(int tmu,int type,const u32 *t){
    (void)tmu;
    if(type==2&&memcmp(colors,t,1024)){memcpy(colors,t,1024);colors_sum=0;now.texture_new=now.state_new=1;}
}
FN(void) grTexSource(int tmu,u32 at,int odd,const tex_info *t){
    int w,h,a,b;
    (void)tmu;(void)odd;
    size_of(t,t->large,&w,&h);a=log2_of(w);b=log2_of(h);
    LOG(put_s("source ");put_n(at);put_s(" ");put_n(w);put_s(" ");put_n(h))
    if(at>=TEXTURES||at&7||t->format<0||t->format>15){now.have=0;now.state_new=1;return;}
    if(now.have&&now.at==at&&now.across==a&&now.down==b&&now.format==t->format)return;
    now.have=1;now.format=t->format;now.at=at;now.across=a;now.down=b;now.texels=(w>h?w:h)*16/256.0f;now.texture_new=now.state_new=1;
}
/* Glide can also give out the texture memory itself. A texture's number is its place in this list. */
static struct { u32 at;tex_info t;int s,k; } given[1024];static int given_n;static u32 given_at;
FN(void) guTexMemReset(void){given_n=0;given_at=0;}
FN(u32) guTexMemQueryAvail(int tmu){(void)tmu;return TEXTURES-given_at;}
FN(int) guTexAllocateMemory(int tmu,int odd,int w,int h,int format,int mode,int small,int large,int aspect,int clamp_s,int clamp_t,int a,int b,float bias,int blend){
    tex_info t;u32 n;
    (void)tmu;(void)odd;(void)w;(void)h;(void)mode;(void)a;(void)b;(void)bias;(void)blend;
    t.small=small;t.large=large;t.aspect=aspect;t.format=format;t.data=0;n=bytes_of(&t);
    LOG(put_s("allocate ");put_n(w);put_s(" ");put_n(h);put_s(" format ");put_n(format);put_s(" ");put_n(small);put_s(" ");put_n(large);put_s(" ");put_n(aspect);put_s(" = ");put_n(given_n);put_s(" at ");put_n(given_at))
    if(given_n==1024||n>TEXTURES-given_at)return -1;
    given[given_n].at=given_at;given[given_n].t=t;given[given_n].s=clamp_s;given[given_n].k=clamp_t;given_at+=n;
    return given_n++;
}
FN(void) guTexSource(int n){
    LOG(put_s("source of ");put_n(n))
    if(n<0||n>=given_n)return;
    grTexClampMode(0,given[n].s,given[n].k);grTexSource(0,given[n].at,3,&given[n].t);
}
FN(void) guTexDownloadMipMap(int n,const void *p,const void *table){
    tex_info t;
    (void)table;
    if(n<0||n>=given_n)return;
    t=given[n].t;t.data=(const u8 *)p;grTexDownloadMipMap(0,given[n].at,3,&t);
}
FN(void) guFogGenerateLinear(u8 *to,float from,float all){
    int i;
    for(i=0;i<64;i++){
        const float w=(float)(1l<<(3+(i>>2)))/(8-(i&3)),k=all>from?(w-from)/(all-from)*255:255;
        to[i]=(u8)(k<0?0:k>255?255:whole(k));
    }
}
FN(void) grDisableAllEffects(void){
    grAlphaBlendFunction(4,0,4,0);grAlphaTestFunction(7);grChromakeyMode(0);grDepthBufferMode(0);grFogMode(0);
}
FN(void) grDrawTriangle(const float *a,const float *b,const float *c){three(a,b,c);}
FN(void) grDrawPoint(const float *a){line(a,a);}
FN(void) grDrawLine(const float *a,const float *b){line(a,b);}
FN(int) grLfbLock(int type,int buffer,int mode,int origin,int pipe,u32 *q){
    (void)mode;(void)origin;(void)pipe;
    LOG(put_s("lock ");put_n(type);put_s(" ");put_n(buffer);put_s(" mode ");put_n(mode))
    q[1]=(u32)pixels[type&1?0:1];q[2]=2048;q[3]=0;q[4]=0;
    (void)buffer;
    return 1;
}
FN(int) grLfbUnlock(int type,int buffer){
    (void)buffer;
    if(type&1&&now.open)pixels_there=1;
    return 1;
}
FN(void) grDrawPolygonVertexList(int n,const vertex *v){int i;for(i=2;i<n;i++)three(v[0],v[i-1],v[i]);}
FN(void) grDrawPolygon(int n,const int *k,const vertex *v){int i;for(i=2;i<n;i++)three(v[k[0]],v[k[i-1]],v[k[i]]);}
FN(void) grDrawPlanarPolygonVertexList(int n,const vertex *v){int i;for(i=2;i<n;i++)three(v[0],v[i-1],v[i]);}
FN(void) grDrawPlanarPolygon(int n,const int *k,const vertex *v){int i;for(i=2;i<n;i++)three(v[k[0]],v[k[i-1]],v[k[i]]);}
FN(void) grAADrawPolygonVertexList(int n,const vertex *v){int i;for(i=2;i<n;i++)three(v[0],v[i-1],v[i]);}
FN(void) grAADrawPolygon(int n,const int *k,const vertex *v){int i;for(i=2;i<n;i++)three(v[k[0]],v[k[i-1]],v[k[i]]);}
FN(void) grAADrawTriangle(const float *a,const float *b,const float *c,int x,int y,int z){(void)x;(void)y;(void)z;three(a,b,c);}
FN(void) grAADrawLine(const float *a,const float *b){line(a,b);}
FN(void) grAADrawPoint(const float *a){line(a,a);}
FN(void) guDrawTriangleWithClip(const float *a,const float *b,const float *c){three(a,b,c);}
#include "others.h" /* build.sh makes it: the rest does nothing */
