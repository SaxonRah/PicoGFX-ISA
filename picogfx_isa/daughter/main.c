/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/sync.h"
#include "hardware/pio.h"
#include "link.pio.h"
#include <stdio.h>
#include "pgfx_protocol.h"
#include "video.h"

static gfx_surface surface;
enum { SPI_RX=20,SPI_CS=21,SPI_SCK=18,SPI_TX=19,READY=22 };
enum { WAIT_IDLE, WAIT_CS, RX_FRAME, WAIT_RENDER };
enum { LINK_GOOD, SHORT_FRAME, CS_RELEASE_TIMEOUT };
enum { MB_FREE, MB_PENDING };
enum { PACKET_WORDS=GFX_BYTES/4, FRAME_TIMEOUT_US=200000, READY_LOW_US=1 };

/* Core 1 owns the wires. Two PIO state machines (common/link.pio) take a whole
 * packet and send the reply without the CPU; core 1 arms them between frames
 * and takes the words of longer frames (GFX_CHUNK) out as they come.
 * Core 0 owns rendering and USB; only the mailbox crosses cores.
 * READY stays high through CS-low, until the frame is consumed or aborted.
 * These aligned 32-bit diagnostic snapshots are observational only. */
static uint32_t frame[GFX_FRAME_WORDS]; /* belongs to core 0 while MB_PENDING */
static unsigned frame_words;
static gfx_packet mb_tx;
static volatile uint32_t mb_state=MB_FREE;
static volatile uint32_t link_state=WAIT_IDLE, link_frames, link_errors;
static volatile uint32_t link_last_bits, link_reason;
static volatile uint32_t last_header, last_crc, last_status, good_requests, bad_requests;
static uint32_t last_command;

static PIO lp;
static unsigned rx_sm,tx_sm,rx_off,tx_off;
static pio_sm_config rx_cfg,tx_cfg;

static void link_init(void) {
    const uint inputs[]={SPI_RX,SPI_CS,SPI_SCK};
    for(unsigned i=0;i<3;i++){
        gpio_init(inputs[i]);gpio_set_dir(inputs[i],GPIO_IN);
        if(inputs[i]==SPI_CS)gpio_pull_up(inputs[i]);
        else gpio_pull_down(inputs[i]);
    }
    gpio_init(READY);gpio_put(READY,0);gpio_set_dir(READY,GPIO_OUT);
    lp=pio1;
    rx_sm=pio_claim_unused_sm(lp,true);tx_sm=pio_claim_unused_sm(lp,true);
    rx_off=pio_add_program(lp,&link_slave_rx_program);
    tx_off=pio_add_program(lp,&link_slave_tx_program);
    rx_cfg=link_slave_rx_program_get_default_config(rx_off);
    sm_config_set_in_pins(&rx_cfg,SPI_RX);
    sm_config_set_in_shift(&rx_cfg,false,true,32);
    sm_config_set_fifo_join(&rx_cfg,PIO_FIFO_JOIN_RX);
    tx_cfg=link_slave_tx_program_get_default_config(tx_off);
    sm_config_set_out_pins(&tx_cfg,SPI_TX,1);
    sm_config_set_out_shift(&tx_cfg,false,true,32);
    sm_config_set_fifo_join(&tx_cfg,PIO_FIFO_JOIN_TX);
    pio_gpio_init(lp,SPI_TX);
    pio_sm_set_consecutive_pindirs(lp,tx_sm,SPI_TX,1,true);
}
/* Start both state machines afresh with an empty receive FIFO and the reply. */
static void link_arm(const gfx_packet *tx) {
    pio_sm_init(lp,rx_sm,rx_off,&rx_cfg);
    pio_sm_init(lp,tx_sm,tx_off,&tx_cfg);
    for(unsigned i=0;i<PACKET_WORDS;i++)pio_sm_put(lp,tx_sm,gfx_word(tx,i));
    pio_set_sm_mask_enabled(lp,(1u<<rx_sm)|(1u<<tx_sm),true);
}
static void link_take(void) {
    while(!pio_sm_is_rx_fifo_empty(lp,rx_sm)){
        uint32_t w=pio_sm_get(lp,rx_sm);
        if(frame_words<GFX_FRAME_WORDS)frame[frame_words]=w;
        frame_words++;
    }
}
static void link_worker(void) {
    gfx_packet tx;
    gfx_packet_make(&tx,GFX_RSP,GFX_OK,0,NULL,0);
    for(;;){
        link_state=WAIT_IDLE;
        while(!gpio_get(SPI_CS)||gpio_get(SPI_SCK))tight_loop_contents();
        link_arm(&tx);
        link_state=WAIT_CS;
        busy_wait_us_32(READY_LOW_US); /* also lets the first bit settle */
        gpio_put(READY,1);
        while(gpio_get(SPI_CS))tight_loop_contents();
        link_state=RX_FRAME;
        uint32_t t=time_us_32();
        bool released=true;
        frame_words=0;
        while(!gpio_get(SPI_CS)){
            link_take();
            if((uint32_t)(time_us_32()-t)>=FRAME_TIMEOUT_US){released=false;break;}
        }
        gpio_put(READY,0);
        link_take();
        pio_set_sm_mask_enabled(lp,(1u<<rx_sm)|(1u<<tx_sm),false);
        link_last_bits=frame_words*32;
        unsigned r=!released?CS_RELEASE_TIMEOUT:
                   frame_words<PACKET_WORDS||frame_words>GFX_FRAME_WORDS?SHORT_FRAME:LINK_GOOD;
        link_reason=r;
        if(r==LINK_GOOD){
            ++link_frames;
            link_state=WAIT_RENDER;
            __dmb();mb_state=MB_PENDING;
            while(mb_state!=MB_FREE)tight_loop_contents();
            __dmb();tx=mb_tx;
        } else {
            ++link_errors;
            gfx_packet_make(&tx,GFX_RSP,GFX_BAD_PACKET,frame_words?(uint8_t)(frame[0]>>8):0,NULL,0);
        }
    }
}

static const char *state_name(unsigned s) {
    switch(s){
        case WAIT_IDLE:return "WAIT_IDLE";
        case WAIT_CS:return "WAIT_CS";
        case RX_FRAME:return "RX_FRAME";
        case WAIT_RENDER:return "WAIT_RENDER";
        default:return "?";
    }
}
static const char *reason_name(unsigned r) {
    switch(r){
        case LINK_GOOD:return "OK";
        case SHORT_FRAME:return "FRAME_LENGTH";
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
    printf("PicoGFX v0.7 VGA DMA started; PIO link\n");
    multicore_launch_core1(link_worker);
    uint32_t last_log=time_us_32();
    for(;;){
        if(mb_state==MB_PENDING){
            __dmb();
            unsigned y0=0,y1=0;
            gfx_packet mb_rx;
            for(unsigned i=0;i<PACKET_WORDS;i++)gfx_put_word(&mb_rx,i,frame[i]);
            uint32_t h=(uint32_t)mb_rx.b[0]|((uint32_t)mb_rx.b[1]<<8)|
                       ((uint32_t)mb_rx.b[2]<<16)|((uint32_t)mb_rx.b[3]<<24);
            last_header=h;
            last_crc=(uint32_t)gfx_u16(mb_rx.b+30)|((uint32_t)gfx_crc(mb_rx.b,30)<<16);
            if(gfx_packet_valid(&mb_rx,GFX_REQ))++good_requests;
            else ++bad_requests;
            if(frame_words==PACKET_WORDS){
                gfx_execute(&surface,&mb_rx,&mb_tx);
                if(mb_tx.b[1]==GFX_OK)gfx_dirty_rows(&mb_rx,&y0,&y1);
            } else gfx_execute_chunk(&surface,frame,frame_words,&mb_tx,&y0,&y1);
            last_status=mb_tx.b[1];
            if(mb_rx.b[1]!=GFX_NOP)last_command=(uint32_t)mb_rx.b[1]|((uint32_t)mb_rx.b[2]<<8)|((uint32_t)mb_tx.b[1]<<16);
            gfx_video_refresh(&surface,y0,y1);
            __dmb();mb_state=MB_FREE;
        }
        uint32_t now=time_us_32();
        if((uint32_t)(now-last_log)>=1000000){
            last_log=now;
            uint32_t h=last_header,c=last_crc;
            printf("v0.7 VGA OK state=%s ready=%u cs=%u sck=%u mosi=%u miso=%u "
                   "frames=%lu ok=%lu bad=%lu framing=%lu last=%s/%lu "
                   "rx=%02x %02x %02x %02x crc=%04x calc=%04x status=%02lx cmd=%lu/%lu/%02lx\n",
                   state_name(link_state),(unsigned)gpio_get(READY),
                   (unsigned)gpio_get(SPI_CS),(unsigned)gpio_get(SPI_SCK),
                   (unsigned)gpio_get(SPI_RX),(unsigned)gpio_get(SPI_TX),
                   (unsigned long)link_frames,(unsigned long)good_requests,
                   (unsigned long)bad_requests,(unsigned long)link_errors,
                   reason_name(link_reason),(unsigned long)link_last_bits,
                   (unsigned)(h&255),(unsigned)((h>>8)&255),(unsigned)((h>>16)&255),
                   (unsigned)(h>>24),(unsigned)(c&65535),(unsigned)(c>>16),
                   (unsigned long)last_status,(unsigned long)(last_command&255),
                   (unsigned long)((last_command>>8)&255),(unsigned long)(last_command>>16));
        }
        tight_loop_contents();
    }
}
