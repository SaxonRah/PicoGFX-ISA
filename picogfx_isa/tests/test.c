#include <assert.h>
#include <stdio.h>
#include "pgfx_protocol.h"
#include "frameplan.h"
static struct {uint32_t pre;gfx_surface s;uint32_t post;} guarded;
#define s (guarded.s)
static gfx_packet req,rsp;
static uint32_t row[VGA_WORDS],prev[VGA_WORDS];
static uint32_t expanded[PGFX_SCANOUT_PIXELS],blank_hi[VGA_WORDS],blank_lo[VGA_WORDS];
static unsigned span_words,span_count;
static void verify_span(const uint32_t *p,unsigned n){
    assert(n>0);
    ++span_count;
    for(unsigned i=0;i<n;i++){
        unsigned y=span_words/VGA_WORDS,x=span_words%VGA_WORDS;
        assert(y<VGA_LINES);
        if(x==0)gfx_scanline(row,&s,y);
        assert(p[i]==row[x]);
        ++span_words;
    }
}

static void cmd(uint8_t op,const uint8_t *d,uint8_t n,uint8_t expect){
    gfx_packet_make(&req,GFX_REQ,op,0x71,d,n);
    gfx_execute(&s,&req,&rsp);
    assert(gfx_packet_valid(&rsp,GFX_RSP));assert(rsp.b[1]==expect);assert(rsp.b[2]==0x71);
    assert(guarded.pre==0xaabbccdd && guarded.post==0x11223344);
}
int main(void){
    guarded.pre=0xaabbccdd;guarded.post=0x11223344;
    assert(gfx_crc((const uint8_t*)"123456789",9)==0x29b1);
    cmd(GFX_INFO,NULL,0,GFX_OK); assert(rsp.b[3]==7&&rsp.b[4]==GFX_VERSION&&gfx_u16(rsp.b+5)==320&&gfx_u16(rsp.b+7)==240&&rsp.b[9]==16);
    uint8_t c=0x1c;cmd(GFX_CLEAR,&c,1,GFX_OK);
    for(unsigned i=0;i<PGFX_W*PGFX_H;i++)assert(s.pix[i]==0x07e0);
    uint8_t r[26];
    gfx_put16(r,318);gfx_put16(r+2,238);gfx_put16(r+4,65535);gfx_put16(r+6,65535);r[8]=0xe0;
    cmd(GFX_RECT,r,9,GFX_OK);
    for(unsigned y=0;y<PGFX_H;y++)for(unsigned x=0;x<PGFX_W;x++)assert(s.pix[y*PGFX_W+x]==((x>=318&&y>=238)?0xf800:0x07e0));
    gfx_put16(r,320);cmd(GFX_RECT,r,9,GFX_BAD_COORD);cmd(GFX_RECT,r,8,GFX_BAD_LENGTH);
    gfx_put16(r,319);gfx_put16(r+2,239);r[4]=0x03;cmd(GFX_PIXELS,r,5,GFX_OK);
    assert(s.pix[239*320+319]==0x001f);cmd(GFX_PIXELS,r,6,GFX_BAD_COORD);
    cmd(0xff,NULL,0,GFX_BAD_OPCODE);
    cmd(GFX_CLEAR,&c,1,GFX_OK);req.b[4]^=0xff;gfx_execute(&s,&req,&rsp);assert(rsp.b[1]==GFX_BAD_PACKET&&s.pix[0]==0x07e0);
    gfx_packet_make(&req,GFX_REQ,GFX_CLEAR,42,&c,1);req.b[3]=255;gfx_put16(req.b+30,gfx_crc(req.b,30));
    gfx_execute(&s,&req,&rsp);assert(rsp.b[1]==GFX_BAD_PACKET);

    /* Native colors and actual MicroRender primitives. */
    gfx_put16(r,0x1234);cmd(GFX_CLEAR565,r,2,GFX_OK);assert(s.pix[0]==0x1234 && s.pix[76799]==0x1234);
    gfx_put16(r,4);gfx_put16(r+2,5);gfx_put16(r+4,2);gfx_put16(r+6,3);gfx_put16(r+8,0xabcd);
    cmd(GFX_RECT565,r,10,GFX_OK);assert(s.pix[5*320+4]==0xabcd&&s.pix[7*320+5]==0xabcd&&s.pix[7*320+6]==0x1234);
    gfx_put16(r,10);gfx_put16(r+2,10);gfx_put16(r+4,20);gfx_put16(r+6,20);gfx_put16(r+8,0xaaaa);
    cmd(GFX_LINE565,r,10,GFX_OK);for(unsigned i=10;i<=20;i++)assert(s.pix[i*320+i]==0xaaaa);
    gfx_put16(r,40);gfx_put16(r+2,40);gfx_put16(r+4,80);gfx_put16(r+6,40);gfx_put16(r+8,60);gfx_put16(r+10,80);gfx_put16(r+12,0x5555);
    cmd(GFX_TRI565,r,14,GFX_OK);assert(s.pix[50*320+60]==0x5555);
    gfx_put16(r,65535);cmd(GFX_TRI565,r,14,GFX_BAD_COORD);
    gfx_put16(r,100);gfx_put16(r+2,100);gfx_put16(r+4,0xf81f);r[6]=1;r[7]='A';cmd(GFX_TEXT565,r,8,GFX_OK);
    unsigned count=0;for(unsigned y=100;y<107;y++)for(unsigned x=100;x<105;x++)count+=s.pix[y*320+x]==0xf81f;assert(count>0);
    r[7]=1;cmd(GFX_TEXT565,r,8,GFX_BAD_PACKET);
    gfx_put16(r,0);gfx_put16(r+2,239);gfx_put16(r+4,0x051f);gfx_put16(r+6,0xbbaa);cmd(GFX_PIXELS565,r,8,GFX_OK);
    assert(s.pix[239*320]==0x051f&&s.pix[239*320+1]==0xbbaa);
    cmd(GFX_PIXELS565,r,7,GFX_BAD_LENGTH);

    for(unsigned i=0;i<26;i++)r[i]=(uint8_t)(i*37+1);
    cmd(GFX_ECHO,r,26,GFX_OK);assert(rsp.b[3]==26&&!memcmp(rsp.b+4,r,26));
    for(unsigned i=0;i<8;i++)gfx_put_word(&req,i,gfx_word(&rsp,i));
    assert(!memcmp(&req,&rsp,sizeof req)&&gfx_word(&rsp,0)>>24==GFX_RSP);
    /* Nothing outside the rows that gfx_dirty_rows names may change. */
    static gfx_surface before;uint32_t rnd=1;unsigned drawn=0;
    for(unsigned n=0;n<4000;n++){
        for(unsigned i=0;i<26;i++){rnd=rnd*1664525u+1013904223u;r[i]=(uint8_t)(rnd>>24);}
        for(unsigned i=0;i<12;i+=2)gfx_put16(r+i,(uint16_t)(gfx_u16(r+i)%((i&2)?240:320)));
        static const uint8_t lens[]={0,0,1,9,26,0,2,10,10,14,12,26,26};
        uint8_t op=(uint8_t)(rnd%13);
        if(op==GFX_TEXT565){r[6]=(uint8_t)(1+r[6]%4);for(unsigned i=7;i<12;i++)r[i]=(uint8_t)(33+r[i]%90);}
        before=s;
        gfx_packet_make(&req,GFX_REQ,op,1,r,lens[op]);gfx_execute(&s,&req,&rsp);
        if(rsp.b[1]!=GFX_OK){assert(!memcmp(&before,&s,sizeof s));continue;}
        unsigned y0,y1;gfx_dirty_rows(&req,&y0,&y1);assert(y1<=PGFX_H);drawn+=y1>y0;
        for(unsigned y=0;y<PGFX_H;y++)if(y<y0||y>=y1)assert(!memcmp(before.pix+y*PGFX_W,s.pix+y*PGFX_W,PGFX_W*2));
    }
    assert(drawn>1500);

    cmd(GFX_PATTERN,NULL,0,GFX_OK);assert(s.pix[0]==0xffff&&s.pix[319]==0);
    assert(gfx_vga_color565(0xf800)==31&&gfx_vga_color565(0x07e0)==(31u<<6)&&gfx_vga_color565(0x001f)==(31u<<11));
    assert(gfx_vga_color565(0xffff)==(31|(31u<<6)|(31u<<11)));
    for(unsigned i=0;i<=65535;i++)assert(!(gfx_vga_color565(i)&(1u<<5)));
    unsigned hlow=0,vlow=0,visible=0;
    for(unsigned y=0;y<VGA_LINES;y++){
        gfx_scanline(row,&s,y);
        for(unsigned i=0;i<VGA_WORDS;i++){
            unsigned h=(row[i]&VGA_H)!=0,v=(row[i]&VGA_V)!=0;
            assert(h==(i<328||i>=376));assert(v==(y!=490&&y!=491));hlow+=!h;vlow+=!v;
            assert(!(row[i]&~0x3ffffu));assert(!(row[i]&(1u<<5)));
            if(y<480&&i<320){assert((row[i]&0xffff)==gfx_vga_color565(s.pix[(y/2)*PGFX_W+i]));visible++;}
            else assert(!(row[i]&0xffff));
        }
        if(y<480&&(y&1))assert(!memcmp(row,prev,sizeof row));
        memcpy(prev,row,sizeof row);
    }
    assert(hlow==48*525&&vlow==2*400&&visible==320*480);
    assert(guarded.pre==0xaabbccdd&&guarded.post==0x11223344);
    gfx_vga_expand(expanded,&s,0,PGFX_H);
    gfx_scanline(blank_hi,&s,480);gfx_scanline(blank_lo,&s,490);
    for(unsigned frame=0;frame<2;frame++){
        span_words=span_count=0;
        gfx_vga_frame_plan(expanded,blank_hi,blank_lo,verify_span);
        assert(span_words==VGA_WORDS*VGA_LINES&&span_count==PGFX_DMA_BLOCKS);
    }
    puts("PASS: both frames of autonomous DMA schedule exactly match all 210000 expected words");
    puts("PASS: echo, link words, and the changed rows of 4000 random commands");
    puts("PASS: v1 RGB332 packet compatibility; v2 RGB565 commands; actual MicroRender fill, line, triangle, font and pixels; clipping, CRC, 65536-color mapping, all 525 VGA scanlines.");
    return 0;
}
