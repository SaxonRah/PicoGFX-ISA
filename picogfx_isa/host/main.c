/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/pio.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"
#include "pgfx_protocol.h"
#include "port.h"
#ifndef GFX_LINK_ONLY
#include "isa_io.pio.h"
_Static_assert((GFX_PORT & 7u)==0 && GFX_PORT<=0x3f8u, "GFX_PORT must fit 10-bit ISA decode");
#endif
/* Rev 2.0 only. GP28 is INPUT, never use stock MIDI/UART alongside this. */
enum { PIN_MOSI=16, PIN_SCK=17, PIN_CS=18, PIN_MISO=24, PIN_READY=28 };
#ifndef GFX_LINK_ONLY
enum { PIN_LED=23 };
#endif
static void link_init(void) {
    const uint outputs[]={PIN_MOSI,PIN_SCK,PIN_CS};
    for(unsigned i=0;i<3;i++){ gpio_init(outputs[i]); gpio_put(outputs[i],outputs[i]==PIN_CS); gpio_set_dir(outputs[i],GPIO_OUT); }
    gpio_init(PIN_MISO); gpio_set_dir(PIN_MISO,GPIO_IN); gpio_pull_down(PIN_MISO);
    gpio_init(PIN_READY); gpio_set_dir(PIN_READY,GPIO_IN); gpio_pull_down(PIN_READY);
}
static bool wait_ready(bool high) {
    absolute_time_t t=make_timeout_time_ms(500);
    while(gpio_get(PIN_READY)!=high) { if(time_reached(t))return false; tight_loop_contents(); }
    return true;
}
/* Deliberately slow and generous for the wired prototype. Mode 0,
 * full 32-byte transaction under one CS assertion. */
enum { HALF_US=10, CS_US=30 };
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
static bool exchange(const gfx_packet *tx,gfx_packet *rx,const char *phase) {
    (void)phase;
    if(!wait_ready(true)){link_report(phase,"READY_HIGH_TIMEOUT",NULL);return false;}
    busy_wait_us_32(CS_US);
    if(!gpio_get(PIN_READY)){link_report(phase,"READY_DROPPED_BEFORE_CS",NULL);return false;}
    gpio_put(PIN_CS,0);
    busy_wait_us_32(CS_US);
    for(unsigned i=0;i<GFX_BYTES;i++){
        uint8_t out=tx->b[i],in=0;
        for(unsigned bit=0;bit<8;bit++){
            gpio_put(PIN_MOSI,(out&0x80)!=0); out<<=1;
            busy_wait_us_32(HALF_US);
            gpio_put(PIN_SCK,1); busy_wait_us_32(HALF_US);
            in=(uint8_t)((in<<1)|gpio_get(PIN_MISO));
            gpio_put(PIN_SCK,0);
        }
        rx->b[i]=in;
    }
    busy_wait_us_32(CS_US); gpio_put(PIN_CS,1);
    /* Each transfer must be consumed before the next READY-high. */
    if(!wait_ready(false)){link_report(phase,"READY_LOW_TIMEOUT",rx);return false;}
    return true;
}
static void submit_link(const gfx_packet *req,gfx_packet *rsp) {
    gfx_packet ignored,nop;
    if(!gfx_packet_valid(req,GFX_REQ)){
        gfx_packet_make(rsp,GFX_RSP,GFX_BAD_PACKET,req->b[2],NULL,0); return;
    }
    gfx_packet_make(&nop,GFX_REQ,GFX_NOP,(uint8_t)(req->b[2]^0x80),NULL,0);
    if(exchange(req,&ignored,"request") && exchange(&nop,rsp,"reply")){
        if(rsp->b[0]!=GFX_RSP)link_report("reply","BAD_MAGIC",rsp);
        else if(rsp->b[3]>GFX_PAYLOAD)link_report("reply","BAD_LENGTH",rsp);
        else if(gfx_u16(rsp->b+30)!=gfx_crc(rsp->b,30))link_report("reply","BAD_CRC",rsp);
        else if(rsp->b[2]!=req->b[2])link_report("reply","BAD_SEQUENCE",rsp);
        else return;
    }
    gfx_packet_make(rsp,GFX_RSP,GFX_LINK_ERROR,req->b[2],NULL,0);
}
#ifdef GFX_LINK_ONLY
static void bench_command(uint8_t op,uint8_t seq,const uint8_t *d,uint8_t n) {
    gfx_packet req,rsp; gfx_packet_make(&req,GFX_REQ,op,seq,d,n); submit_link(&req,&rsp);
    printf("op %u seq %u status %02x length %u\n",op,seq,rsp.b[1],rsp.b[3]);
    if(op==GFX_INFO && rsp.b[1]==GFX_OK && rsp.b[3]>=7)
        printf("PicoGFX v%u %ux%u RGB%u\n",rsp.b[4],gfx_u16(rsp.b+5),gfx_u16(rsp.b+7),rsp.b[9]);
}
int main(void){
    stdio_init_all(); link_init();
    printf("PicoGFX v0.5 link bench; ISA disabled; mode 0 <=50 kHz.\n");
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
/* Single-producer/single-consumer mailbox. Core 0 owns staging and the ISA
 * port, core 1 owns link while PENDING. Publish with data barriers. */
enum { MB_IDLE=0, MB_PENDING=1, MB_REPLY=2 };
static volatile uint32_t mb_state=MB_IDLE;
static gfx_packet mb_tx,mb_rx;
static uint8_t tx_count,rx_count,local_error;
static void link_worker(void){
    for(;;){
        if(mb_state==MB_PENDING){ __dmb(); submit_link(&mb_tx,&mb_rx); __dmb(); mb_state=MB_REPLY; }
        tight_loop_contents();
    }
}
static void port_write(unsigned off,uint8_t v){
    uint32_t st=mb_state;
    if(off==GFX_REG_DATA){
        if(st==MB_IDLE && tx_count<GFX_BYTES)mb_tx.b[tx_count++]=v;
        else local_error=1;
    } else if(off==GFX_REG_CONTROL){
        if(v==GFX_CTL_SUBMIT){
            if(st==MB_IDLE && tx_count==GFX_BYTES){tx_count=0;rx_count=0;local_error=0;__dmb();mb_state=MB_PENDING;}
            else local_error=1;
        } else if(v==GFX_CTL_RESET || v==GFX_CTL_ACK){
            if(st!=MB_PENDING){tx_count=rx_count=local_error=0;__dmb();mb_state=MB_IDLE;}
            else local_error=1;
        }
    }
}
static uint8_t port_read(unsigned off){
    uint32_t st=mb_state; if(st==MB_REPLY)__dmb();
    switch(off){
        case GFX_REG_ID:return GFX_ID;
        case GFX_REG_STATUS:return (st==MB_PENDING?GFX_ST_BUSY:0)|(st==MB_REPLY?GFX_ST_REPLY:0)|
            ((local_error || (st==MB_REPLY && mb_rx.b[1]!=GFX_OK))?GFX_ST_ERROR:0);
        case GFX_REG_DATA:return st==MB_REPLY && rx_count<GFX_BYTES?mb_rx.b[rx_count++]:0xff;
        case GFX_REG_COUNT:return st==MB_REPLY?GFX_BYTES-rx_count:tx_count;
        case GFX_REG_VERSION:return GFX_VERSION;
        default:return 0xff;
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
            if(p>=GFX_PORT && p<GFX_PORT+8){
                pio_sm_put(pio0,0,0xffffffffu);
                port_write(p-GFX_PORT,(uint8_t)v);
            }
            pio_sm_put(pio0,0,0u);
        }
        if(!pio_sm_is_rx_fifo_empty(pio0,1)){
            uint32_t p=pio_sm_get(pio0,1);
            if(p>=GFX_PORT && p<GFX_PORT+8){
                pio_sm_put(pio0,1,0xffffffffu);pio_sm_put(pio0,1,0x0000ff00u|port_read(p-GFX_PORT));
                gpio_xor_mask(1u<<PIN_LED);
            } else pio_sm_put(pio0,1,0u);
        }
    }
}
#endif
