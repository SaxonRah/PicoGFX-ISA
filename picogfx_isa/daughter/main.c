/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/sync.h"
#include <stdio.h>
#include "pgfx_protocol.h"
#include "video.h"

static gfx_surface surface;
enum { SPI_RX=20,SPI_CS=21,SPI_SCK=18,SPI_TX=19,READY=22 };
enum { WAIT_IDLE, WAIT_CS, RX_FRAME, WAIT_RENDER, HOLD_LOW };
enum { LINK_GOOD, EARLY_CS, CLOCK_RISE_TIMEOUT, CLOCK_FALL_TIMEOUT,
       EXTRA_CLOCK, CS_RELEASE_TIMEOUT };
enum { MB_FREE, MB_PENDING };
enum { EDGE_TIMEOUT_US=100000, READY_LOW_US=2000 };

/* Core 1 owns the wires and polls slow SPI mode 0 without using PL022.
 * Core 0 owns rendering and USB; only the mailbox crosses cores.
 * READY stays high through CS-low, until the frame is consumed or aborted.
 * These aligned 32-bit diagnostic snapshots are observational only. */
static gfx_packet mb_rx,mb_tx;
static volatile uint32_t mb_state=MB_FREE;
static volatile uint32_t link_state=WAIT_IDLE, link_frames, link_errors;
static volatile uint32_t link_bits, link_last_bits, link_reason;
static volatile uint32_t last_header, last_crc, last_status, good_requests, bad_requests;
static uint32_t last_command;

static void link_init(void) {
    const uint inputs[]={SPI_RX,SPI_CS,SPI_SCK};
    for(unsigned i=0;i<3;i++){
        gpio_init(inputs[i]);gpio_set_dir(inputs[i],GPIO_IN);
        if(inputs[i]==SPI_CS)gpio_pull_up(inputs[i]);
        else gpio_pull_down(inputs[i]);
    }
    gpio_init(SPI_TX);gpio_put(SPI_TX,0);gpio_set_dir(SPI_TX,GPIO_OUT);
    gpio_init(READY);gpio_put(READY,0);gpio_set_dir(READY,GPIO_OUT);
}

/* A missed edge or short frame must not leave the slave blocked forever.
 * The 32-bit timer delta is safe across wrap for this short timeout. */
static unsigned wait_clock(bool high,unsigned timeout_reason) {
    uint32_t t=time_us_32();
    for(;;){
        if(gpio_get(SPI_CS))return EARLY_CS;
        if(gpio_get(SPI_SCK)==high)return LINK_GOOD;
        if((uint32_t)(time_us_32()-t)>=EDGE_TIMEOUT_US)return timeout_reason;
        tight_loop_contents();
    }
}
static unsigned receive_frame(const gfx_packet *tx,gfx_packet *rx) {
    link_bits=0;
    memset(rx,0,sizeof *rx);
    for(unsigned i=0;i<GFX_BYTES;i++){
        uint8_t out=tx->b[i],in=0;
        for(unsigned bit=0;bit<8;bit++){
            /* The first reply bit is also preloaded before READY-high. */
            gpio_put(SPI_TX,(out&0x80)!=0);out<<=1;
            unsigned r=wait_clock(true,CLOCK_RISE_TIMEOUT);
            if(r!=LINK_GOOD)return r;
            in=(uint8_t)((in<<1)|gpio_get(SPI_RX));
            ++link_bits;
            r=wait_clock(false,CLOCK_FALL_TIMEOUT);
            if(r!=LINK_GOOD)return r;
        }
        rx->b[i]=in;
    }
    uint32_t t=time_us_32();
    while(!gpio_get(SPI_CS)){
        if(gpio_get(SPI_SCK))return EXTRA_CLOCK;
        if((uint32_t)(time_us_32()-t)>=EDGE_TIMEOUT_US)return CS_RELEASE_TIMEOUT;
        tight_loop_contents();
    }
    return LINK_GOOD;
}
static void link_worker(void) {
    gfx_packet tx,rx;
    gfx_packet_make(&tx,GFX_RSP,GFX_OK,0,NULL,0);
    for(;;){
        link_state=WAIT_IDLE;
        while(!gpio_get(SPI_CS)||gpio_get(SPI_SCK))tight_loop_contents();
        gpio_put(SPI_TX,(tx.b[0]&0x80)!=0);
        link_bits=0;
        link_state=WAIT_CS;
        gpio_put(READY,1);
        while(gpio_get(SPI_CS))tight_loop_contents();
        link_state=RX_FRAME;
        unsigned r=receive_frame(&tx,&rx);
        gpio_put(READY,0);
        link_last_bits=link_bits;
        link_reason=r;
        if(r==LINK_GOOD){
            ++link_frames;
            mb_rx=rx;
            link_state=WAIT_RENDER;
            __dmb();mb_state=MB_PENDING;
            while(mb_state!=MB_FREE)tight_loop_contents();
            __dmb();tx=mb_tx;
        } else {
            ++link_errors;
            gfx_packet_make(&tx,GFX_RSP,GFX_BAD_PACKET,rx.b[2],NULL,0);
        }
        link_state=HOLD_LOW;
        gpio_put(SPI_TX,0);
        /* Give the host a reliably observable low before accepting again. */
        busy_wait_us_32(READY_LOW_US);
    }
}

static const char *state_name(unsigned s) {
    switch(s){
        case WAIT_IDLE:return "WAIT_IDLE";
        case WAIT_CS:return "WAIT_CS";
        case RX_FRAME:return "RX_FRAME";
        case WAIT_RENDER:return "WAIT_RENDER";
        case HOLD_LOW:return "HOLD_LOW";
        default:return "?";
    }
}
static const char *reason_name(unsigned r) {
    switch(r){
        case LINK_GOOD:return "OK";
        case EARLY_CS:return "EARLY_CS";
        case CLOCK_RISE_TIMEOUT:return "CLOCK_RISE_TIMEOUT";
        case CLOCK_FALL_TIMEOUT:return "CLOCK_FALL_TIMEOUT";
        case EXTRA_CLOCK:return "EXTRA_CLOCK";
        case CS_RELEASE_TIMEOUT:return "CS_RELEASE_TIMEOUT";
        default:return "?";
    }
}
int main(void){
    stdio_init_all();
    gpio_init(25);gpio_set_dir(25,GPIO_OUT);gpio_put(25,0);
    link_init();
    gfx_draw_pattern(&surface);
    if(!gfx_video_start(&surface)){
        while(true){printf("PicoGFX video DMA initial FIFO timeout\n");sleep_ms(1000);}
    }
    gpio_put(25,1);
    printf("PicoGFX v0.5 VGA DMA started; software SPI core1\n");
    multicore_launch_core1(link_worker);
    uint32_t last_log=time_us_32();
    for(;;){
        if(mb_state==MB_PENDING){
            __dmb();
            uint32_t h=(uint32_t)mb_rx.b[0]|((uint32_t)mb_rx.b[1]<<8)|
                       ((uint32_t)mb_rx.b[2]<<16)|((uint32_t)mb_rx.b[3]<<24);
            last_header=h;
            last_crc=(uint32_t)gfx_u16(mb_rx.b+30)|((uint32_t)gfx_crc(mb_rx.b,30)<<16);
            if(gfx_packet_valid(&mb_rx,GFX_REQ))++good_requests;
            else ++bad_requests;
            gfx_execute(&surface,&mb_rx,&mb_tx);
            last_status=mb_tx.b[1];
            if(mb_rx.b[1]!=GFX_NOP)last_command=(uint32_t)mb_rx.b[1]|((uint32_t)mb_rx.b[2]<<8)|((uint32_t)mb_tx.b[1]<<16);
            if(mb_tx.b[1]==GFX_OK && mb_rx.b[1]>=GFX_CLEAR)
                gfx_video_refresh(&surface);
            __dmb();mb_state=MB_FREE;
        }
        uint32_t now=time_us_32();
        if((uint32_t)(now-last_log)>=1000000){
            last_log=now;
            uint32_t h=last_header,c=last_crc;
            printf("v0.5 VGA OK state=%s ready=%u cs=%u sck=%u mosi=%u miso=%u "
                   "frames=%lu ok=%lu bad=%lu framing=%lu bits=%lu last=%s/%lu "
                   "rx=%02x %02x %02x %02x crc=%04x calc=%04x status=%02lx cmd=%lu/%lu/%02lx\n",
                   state_name(link_state),(unsigned)gpio_get(READY),
                   (unsigned)gpio_get(SPI_CS),(unsigned)gpio_get(SPI_SCK),
                   (unsigned)gpio_get(SPI_RX),(unsigned)gpio_get(SPI_TX),
                   (unsigned long)link_frames,(unsigned long)good_requests,
                   (unsigned long)bad_requests,(unsigned long)link_errors,
                   (unsigned long)link_bits,reason_name(link_reason),(unsigned long)link_last_bits,
                   (unsigned)(h&255),(unsigned)((h>>8)&255),(unsigned)((h>>16)&255),
                   (unsigned)(h>>24),(unsigned)(c&65535),(unsigned)(c>>16),
                   (unsigned long)last_status,(unsigned long)(last_command&255),
                   (unsigned long)((last_command>>8)&255),(unsigned long)(last_command>>16));
        }
        tight_loop_contents();
    }
}
