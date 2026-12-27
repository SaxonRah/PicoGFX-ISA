/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/pio.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"
#include "hardware/structs/io_bank0.h"
#include "link.pio.h"
#include "mailbox.h"
#ifndef GFX_LINK_ONLY
#include "isa_io.pio.h"
#include "fw_update.h"
_Static_assert((GFX_PORT & 15u)==0 && GFX_PORT<=0x3f0u, "GFX_PORT must fit 10-bit ISA decode");
#endif
/* Rev 2.0 only. GP28 is INPUT, never use stock MIDI/UART alongside this. */
enum { PIN_MOSI=16, PIN_SCK=17, PIN_CS=18, PIN_MISO=24, PIN_READY=28 };
#ifndef GFX_LINK_ONLY
enum { PIN_LED=23 };
#endif
static const uint16_t link_div[GFX_LINK_SPEEDS]=GFX_LINK_DIV;
volatile uint32_t link_speed=GFX_LINK_DEFAULT;
static uint link_sm,link_off;
static pio_sm_config link_cfg;
static void link_init(void) {
    const uint outputs[]={PIN_MOSI,PIN_SCK,PIN_CS};
    for(unsigned i=0;i<3;i++){ gpio_init(outputs[i]); gpio_put(outputs[i],outputs[i]==PIN_CS); gpio_set_dir(outputs[i],GPIO_OUT); }
    gpio_init(PIN_MISO); gpio_set_dir(PIN_MISO,GPIO_IN); gpio_pull_down(PIN_MISO);
    gpio_init(PIN_READY); gpio_set_dir(PIN_READY,GPIO_IN); gpio_pull_down(PIN_READY);
    /* pio0 belongs to the ISA bus. */
    link_sm=(uint)pio_claim_unused_sm(pio1,true);
    link_off=(uint)pio_add_program(pio1,&link_master_program);
    link_cfg=link_master_program_get_default_config(link_off);
    sm_config_set_out_pins(&link_cfg,PIN_MOSI,1);
    sm_config_set_in_pins(&link_cfg,PIN_MISO);
    sm_config_set_sideset_pins(&link_cfg,PIN_SCK);
    sm_config_set_out_shift(&link_cfg,false,true,32);
    sm_config_set_in_shift(&link_cfg,false,true,32);
    pio_sm_set_pins_with_mask(pio1,link_sm,0,(1u<<PIN_MOSI)|(1u<<PIN_SCK));
    pio_sm_set_consecutive_pindirs(pio1,link_sm,PIN_MOSI,2,true);
    pio_gpio_init(pio1,PIN_MOSI);pio_gpio_init(pio1,PIN_SCK);
}
/* READY can be low for less time than a USB interrupt takes, so its falling
 * edge is read from the pin's edge latch, not from its level. */
static bool ready_fell(void){
    return ((io_bank0_hw->intr[PIN_READY/8]>>(4*(PIN_READY%8)))&GPIO_IRQ_EDGE_FALL)!=0;
}
static bool wait_ready(bool high) {
    absolute_time_t t=make_timeout_time_ms(500);
    while(high?!gpio_get(PIN_READY):!ready_fell()) { if(time_reached(t))return false; tight_loop_contents(); }
    return true;
}
enum { CS_US=2 }; /* busy_wait_us_32(1) can return at once */
#ifdef GFX_LINK_ONLY
static void link_report(const char *phase,const char *reason,const gfx_packet *rx) {
    printf("link %s: %s ready=%u cs=%u sck=%u mosi=%u miso=%u",
           phase,reason,(unsigned)gpio_get(PIN_READY),(unsigned)gpio_get(PIN_CS),
           (unsigned)gpio_get(PIN_SCK),(unsigned)gpio_get(PIN_MOSI),
           (unsigned)gpio_get(PIN_MISO));
    if(rx)printf(" rx=%02x %02x %02x %02x crc=%04x calc=%04x",
                 rx->b[0],rx->b[1],rx->b[2],rx->b[3],
                 gfx_u16(rx->b+30),gfx_crc(rx->b,30));
    printf("\n");
}
#else
#define link_report(phase,reason,rx) ((void)0)
#endif
/* Send n words. The answer is in the first eight that come back. */
static bool exchange(const uint32_t *tx,unsigned n,gfx_packet *rx,const char *phase) {
    (void)phase;
    if(!wait_ready(true)){link_report(phase,"READY_HIGH_TIMEOUT",NULL);return false;}
    gpio_acknowledge_irq(PIN_READY,GPIO_IRQ_EDGE_FALL);
    sm_config_set_clkdiv_int_frac8(&link_cfg,link_div[link_speed],0);
    pio_sm_init(pio1,link_sm,link_off,&link_cfg);
    gpio_put(PIN_CS,0);
    busy_wait_us_32(CS_US);
    pio_sm_set_enabled(pio1,link_sm,true);
    absolute_time_t t=make_timeout_time_ms(150);
    bool done=true;
    for(unsigned sent=0,got=0;got<n;){
        if(sent<n && !pio_sm_is_tx_fifo_full(pio1,link_sm))pio_sm_put(pio1,link_sm,tx[sent++]);
        if(!pio_sm_is_rx_fifo_empty(pio1,link_sm)){
            uint32_t w=pio_sm_get(pio1,link_sm);
            if(got<GFX_BYTES/4)gfx_put_word(rx,got,w);
            got++;
        }
        if(time_reached(t)){done=false;break;}
    }
    /* The last clock is still high when the last word arrives. It falls one PIO
     * cycle later, up to 2.5 us. Wait for it: the daughter does not get ready
     * again while SCK is high, and nothing would lower it before the next frame. */
    while(done && gpio_get(PIN_SCK) && !time_reached(t))tight_loop_contents();
    pio_sm_set_enabled(pio1,link_sm,false);
    pio_sm_set_pins_with_mask(pio1,link_sm,0,1u<<PIN_SCK);
    busy_wait_us_32(CS_US);
    gpio_put(PIN_CS,1);
    if(!done){link_report(phase,"CLOCK_TIMEOUT",NULL);return false;}
    if(!wait_ready(false)){link_report(phase,"READY_LOW_TIMEOUT",rx);return false;}
    return true;
}
/* One frame to the daughter, then a NOP for its reply. */
void link_send(const uint32_t *frame,unsigned words,uint8_t seq,gfx_packet *rsp) {
    gfx_packet ignored,nop;
    uint32_t w[GFX_BYTES/4];
    gfx_packet_make(&nop,GFX_REQ,GFX_NOP,(uint8_t)(seq^0x80),NULL,0);
    for(unsigned i=0;i<GFX_BYTES/4;i++)w[i]=gfx_word(&nop,i);
    if(exchange(frame,words,&ignored,"request") && exchange(w,GFX_BYTES/4,rsp,"reply")){
        if(rsp->b[0]!=GFX_RSP)link_report("reply","BAD_MAGIC",rsp);
        else if(rsp->b[3]>GFX_PAYLOAD)link_report("reply","BAD_LENGTH",rsp);
        else if(gfx_u16(rsp->b+30)!=gfx_crc(rsp->b,30))link_report("reply","BAD_CRC",rsp);
        else if(rsp->b[2]!=seq)link_report("reply","BAD_SEQUENCE",rsp);
        else return;
    }
    gfx_packet_make(rsp,GFX_RSP,GFX_LINK_ERROR,seq,NULL,0);
}
#ifdef GFX_LINK_ONLY
static void bench_command(uint8_t op,uint8_t seq,const uint8_t *d,uint8_t n) {
    gfx_packet req,rsp; uint32_t w[GFX_BYTES/4];
    gfx_packet_make(&req,GFX_REQ,op,seq,d,n);
    for(unsigned i=0;i<GFX_BYTES/4;i++)w[i]=gfx_word(&req,i);
    link_send(w,GFX_BYTES/4,seq,&rsp);
    printf("op %u seq %u status %02x length %u\n",op,seq,rsp.b[1],rsp.b[3]);
    if(op==GFX_INFO && rsp.b[1]==GFX_OK && rsp.b[3]>=7)
        printf("PicoGFX v%u %ux%u RGB%u\n",rsp.b[4],gfx_u16(rsp.b+5),gfx_u16(rsp.b+7),rsp.b[9]);
}
int main(void){
    stdio_init_all(); link_init();
    printf("PicoGFX v0.7 link bench; ISA disabled; 8.3 MHz.\n");
    uint8_t seq=0;
    for(;;){
        bench_command(GFX_INFO,seq++,NULL,0);
        const uint8_t clear=0x03; bench_command(GFX_CLEAR,seq++,&clear,1);
        uint8_t box[9]; gfx_put16(box,32);gfx_put16(box+2,24);gfx_put16(box+4,256);gfx_put16(box+6,192);box[8]=0xe0;
        bench_command(GFX_RECT,seq++,box,9);
        uint8_t tri[14]; gfx_put16(tri,80);gfx_put16(tri+2,185);gfx_put16(tri+4,160);gfx_put16(tri+6,40);
        gfx_put16(tri+8,240);gfx_put16(tri+10,185);gfx_put16(tri+12,0x07e0);
        bench_command(GFX_TRI565,seq++,tri,14);
        sleep_ms(1000);
        bench_command(GFX_PATTERN,seq++,NULL,0); sleep_ms(3000);
    }
}
#else
/* What the bus did last, for bus_watch: port, bit 16 = read, and a count. */
static volatile uint32_t last_port,port_beat,accesses; /* accesses: all but picture bytes */
static void note(unsigned line,const char *text){
    uint8_t d[GFX_PAYLOAD],n=0;
    gfx_packet p,r;
    uint32_t w[GFX_BYTES/4];
    gfx_put16(d,8);gfx_put16(d+2,(uint16_t)(8+24*line));gfx_put16(d+4,0xffe0);d[6]=2;
    while(text[n] && n<19){d[7+n]=(uint8_t)text[n];n++;}
    gfx_packet_make(&p,GFX_REQ,GFX_TEXT565,(uint8_t)(line+1),d,(uint8_t)(7+n));
    for(unsigned i=0;i<GFX_BYTES/4;i++)w[i]=gfx_word(&p,i);
    link_send(w,GFX_BYTES/4,p.b[2],&r);
}
static void note_hex(unsigned line,const char *name,uint32_t v,unsigned digits){
    char s[20];
    unsigned n=0;
    while(name[n]){s[n]=name[n];n++;}
    while(digits--)s[n++]="0123456789ABCDEF"[(v>>(4*digits))&15];
    s[n]=0;
    note(line,s);
}
static void note_state(const char *what){
    mailbox_view v;
    uint32_t p=last_port,beat=port_beat,n=accesses,pins=gpio_get_all();
    mailbox_state(&v);
    note(0,what);
    note_hex(1,(p>>16)&1?"LAST READ ":"LAST WRITE ",p&0x3ff,3);
    note_hex(2,"STATE/TX/RX ",v.state<<16|v.tx<<8|v.rx,6);
    note_hex(3,"LEFT ",v.left,5);
    note_hex(4,"FRAME ",v.frame<<4|v.error,4);
    note_hex(5,"IOW/IOR/RDY ",((pins>>IOW_PIN)&1)<<8|((pins>>IOR_PIN)&1)<<4|((pins>>IOCHRDY_PIN)&1),3);
    note_hex(6,"ADDRESS ",(pins>>AD0_PIN)&0x3ff,3);
    note_hex(7,"COUNT ",n,8);
    busy_wait_us_32(1000);
    note(8,port_beat!=beat?"CARD CPU RUNS":"CARD CPU STOPPED");
}
/* When the PC freezes it cannot tell where, but this board and the monitor still
 * work: say it there. Two signs: an ISA read or write that does not end (they
 * last about a microsecond), and, if the PC asked for it (GFX_CTL_WATCH), no
 * access to our ports for three seconds. If it is this card that holds the bus,
 * let go of it. */
void bus_watch(void){
    static uint32_t since,before,quiet,seen,seen_left;
    static bool low,told,forced,told_quiet;
    uint32_t now=time_us_32(),pins=gpio_get_all();
    bool rd=!((pins>>IOR_PIN)&1),wr=!((pins>>IOW_PIN)&1);
    if((!rd && !wr) || !low || now-before>20){ /* not watched all the time: from the start */
        low=rd||wr;since=now;told=false;
        if(forced){gpio_set_outover(IOCHRDY_PIN,GPIO_OVERRIDE_NORMAL);forced=false;}
    } else if(!forced && now-since>1000 && ((pins>>IOCHRDY_PIN)&1)){
        gpio_set_outover(IOCHRDY_PIN,GPIO_OVERRIDE_LOW);forced=true;
    } else if(!told && now-since>500000){
        note_state(forced?"HELD BY THIS CARD":rd?"BUS STUCK IN READ":"BUS STUCK IN WRITE");
        told=told_quiet=true;
        now=time_us_32();
    }
    if(seen!=accesses || seen_left!=bulk_left || !mailbox_watched()){
        seen=accesses;seen_left=bulk_left;quiet=now;told_quiet=false;
    } else if(!told_quiet && now-quiet>3000000){
        note_state("PC STOPPED");
        told_quiet=true;
        now=time_us_32();
    }
    before=now;
}
static void link_worker(void){
    for(;;){
        if(mailbox_work()){mailbox_wait_ack();fw_restart();}
        bus_watch();
    }
}
int main(void){
    /* Keep ISA PIO timing based on the actual configured system clock. */
    link_init();
    gpio_init(IRQ_PIN);gpio_put(IRQ_PIN,0);gpio_set_dir(IRQ_PIN,GPIO_OUT);
    gpio_init(22);gpio_put(22,0);gpio_set_dir(22,GPIO_OUT); /* DRQ idle */
    gpio_init(DACK_PIN);gpio_set_dir(DACK_PIN,GPIO_IN);gpio_disable_pulls(DACK_PIN);
    for(unsigned i=AD0_PIN;i<AD0_PIN+10;i++){gpio_init(i);gpio_disable_pulls(i);}
    gpio_init(IOW_PIN);gpio_disable_pulls(IOW_PIN);gpio_init(IOR_PIN);gpio_disable_pulls(IOR_PIN);
    gpio_init(IOCHRDY_PIN);gpio_put(IOCHRDY_PIN,0);gpio_pull_down(IOCHRDY_PIN);gpio_set_dir(IOCHRDY_PIN,GPIO_OUT);
    gpio_init(ADS_PIN);gpio_put(ADS_PIN,0);gpio_set_dir(ADS_PIN,GPIO_OUT);
    gpio_put(ADS_PIN,1);busy_wait_ms(10);gpio_put(ADS_PIN,0);gpio_set_slew_rate(ADS_PIN,GPIO_SLEW_RATE_FAST);
    pio_sm_claim(pio0,0);pio_sm_claim(pio0,1);
    uint w=pio_add_program(pio0,&iow_program),r=pio_add_program(pio0,&ior_program);
    float d=(float)clock_get_hz(clk_sys)/183000000.0f;
    if(d<1.0f)d=1.0f;
    iow_program_init(pio0,0,w,d);ior_program_init(pio0,1,r);
    multicore_launch_core1(link_worker);
    /* PicoGUS 2.0 LED: on = this ISA image runs; it flips at every read of our
     * ports. The link bench leaves it off. */
    gpio_init(PIN_LED);gpio_set_dir(PIN_LED,GPIO_OUT);gpio_put(PIN_LED,1);
    for(;;){
        if(!pio_sm_is_rx_fifo_empty(pio0,0)){
            uint32_t v=pio_sm_get(pio0,0),p=v>>8;
            if(p>=GFX_PORT+GFX_REG_BULK && p<GFX_PORT+GFX_PORTS){
                /* A picture byte: the bus goes on at once. The next one is some
                 * 800 ns away and waits in the PIO's FIFO if we are late. */
                pio_sm_put(pio0,0,0u);
                bulk_write((uint8_t)v);
                last_port=p;
            } else {
                if(p>=GFX_PORT && p<GFX_PORT+GFX_PORTS){
                    pio_sm_put(pio0,0,0xffffffffu);
                    port_write(p-GFX_PORT,(uint8_t)v);
                    last_port=p;accesses=accesses+1;
                }
                pio_sm_put(pio0,0,0u);
            }
        } else port_beat=port_beat+1;
        if(!pio_sm_is_rx_fifo_empty(pio0,1)){
            uint32_t p=pio_sm_get(pio0,1);
            if(p>=GFX_PORT && p<GFX_PORT+GFX_PORTS){
                last_port=p|1u<<16;accesses=accesses+1;
                pio_sm_put(pio0,1,0xffffffffu);pio_sm_put(pio0,1,0x0000ff00u|port_read(p-GFX_PORT));
                gpio_xor_mask(1u<<PIN_LED);
            } else pio_sm_put(pio0,1,0u);
        }
    }
}
#endif
