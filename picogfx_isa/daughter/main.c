/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/sync.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/psram.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/structs/qmi.h"
#include "hardware/structs/xip_ctrl.h"
#include "link.pio.h"
#include <stdio.h>
#include "turns.h"
#include "video.h"
#include "pgfx_tri.h"

static gfx_surface surface __attribute__((aligned(8))); /* 3D uses it as words */
static gfx_screen screen;
static gfx_3d space;
enum { SPI_RX=20,SPI_CS=21,SPI_SCK=18,SPI_TX=19,READY=22 };
enum { WAIT_IDLE, WAIT_CS, RX_FRAME, WAIT_RENDER };
enum { LINK_GOOD, SHORT_FRAME, CS_RELEASE_TIMEOUT };
enum { PACKET_WORDS=GFX_BYTES/4, FRAME_TIMEOUT_US=200000, READY_LOW_US=1 };

/* Core 1 owns the wires. Two PIO state machines (common/link.pio) take a whole
 * packet and send the reply without the CPU, a DMA channel puts the words into
 * memory, and an interrupt takes READY back when CS goes high. So core 1 only
 * arms them between frames and draws a few rows of a triangle meanwhile.
 * Core 0 owns rendering and USB; only turns.c crosses cores.
 * READY stays high through CS-low, until the frame is consumed or aborted.
 * These aligned 32-bit diagnostic snapshots are observational only. */
static uint32_t *frame; /* turns_frame */
static unsigned frame_words;
static volatile uint32_t link_state=WAIT_IDLE, link_frames, link_errors;
static volatile uint32_t link_last_bits, link_reason;
static volatile uint32_t last_header, last_crc, last_status, good_requests, bad_requests;
static uint32_t last_command;

static PIO lp;
static unsigned rx_sm,tx_sm,rx_off,tx_off;
static pio_sm_config rx_cfg,tx_cfg;
static int rx_dma;static dma_channel_config_t rx_words;
static volatile bool over; /* CS went high after READY */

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
    /* They look at the wires as often as at 150 MHz, so that a slow edge does not count twice. */
    if(PGFX_CARD_MHZ>=300){sm_config_set_clkdiv_int_frac(&rx_cfg,PGFX_CARD_MHZ/150,0);sm_config_set_clkdiv_int_frac(&tx_cfg,PGFX_CARD_MHZ/150,0);}
    rx_dma=dma_claim_unused_channel(true);
    rx_words=dma_channel_get_default_config(rx_dma);
    channel_config_set_read_increment(&rx_words,false);channel_config_set_write_increment(&rx_words,true);
    channel_config_set_dreq(&rx_words,pio_get_dreq(lp,rx_sm,false));
    pio_gpio_init(lp,SPI_TX);
    pio_sm_set_consecutive_pindirs(lp,tx_sm,SPI_TX,1,true);
}
/* Start both state machines afresh with an empty receive FIFO and the reply. */
static void link_arm(const gfx_packet *tx) {
    dma_channel_abort(rx_dma);
    pio_sm_init(lp,rx_sm,rx_off,&rx_cfg);
    pio_sm_init(lp,tx_sm,tx_off,&tx_cfg);
    for(unsigned i=0;i<PACKET_WORDS;i++)pio_sm_put(lp,tx_sm,gfx_word(tx,i));
    dma_channel_configure(rx_dma,&rx_words,frame,&lp->rxf[rx_sm],GFX_FRAME_WORDS,true);
    pio_set_sm_mask_enabled(lp,(1u<<rx_sm)|(1u<<tx_sm),true);
}
/* Core 1. In RAM, as the PicoGUS waits for READY to go low. */
static void PGFX_FAST(link_over)(void){
    io_bank0_hw->intr[SPI_CS/8]=(uint32_t)GPIO_IRQ_EDGE_RISE<<4*(SPI_CS%8);
    gpio_put(READY,0);
    over=true;
}
/* One frame, from READY on. */
static bool link_receive(void) {
    over=false;
    gpio_acknowledge_irq(SPI_CS,GPIO_IRQ_EDGE_RISE);
    gpio_set_irq_enabled(SPI_CS,GPIO_IRQ_EDGE_RISE,true);
    gpio_put(READY,1);
    uint32_t t=0;
    bool began=false,released=true;
    while(!over){
        if(!began&&!gpio_get(SPI_CS)){began=true;t=time_us_32();link_state=RX_FRAME;}
        if(began&&(uint32_t)(time_us_32()-t)>=FRAME_TIMEOUT_US){released=false;break;}
        if(!turns_help())tight_loop_contents();
    }
    gpio_set_irq_enabled(SPI_CS,GPIO_IRQ_EDGE_RISE,false);
    gpio_put(READY,0);
    busy_wait_us_32(1); /* the DMA has the last word long before that */
    frame_words=GFX_FRAME_WORDS-(dma_channel_hw_addr(rx_dma)->transfer_count&DMA_CH0_TRANS_COUNT_COUNT_BITS);
    if(!pio_sm_is_rx_fifo_empty(lp,rx_sm))frame_words=GFX_FRAME_WORDS+1; /* too long */
    return released;
}
static void link_worker(void) {
    static gfx_packet tx; /* the stack of this core is small */
    gfx_packet_make(&tx,GFX_RSP,GFX_OK,0,NULL,0);
    irq_set_exclusive_handler(IO_IRQ_BANK0,link_over);
    irq_set_enabled(IO_IRQ_BANK0,true);
    for(;;){
        link_state=WAIT_IDLE;
        frame=turns_frame();
        while(!gpio_get(SPI_CS)||gpio_get(SPI_SCK))tight_loop_contents();
        link_arm(&tx);
        link_state=WAIT_CS;
        busy_wait_us_32(READY_LOW_US); /* also lets the first bit settle */
        bool released=link_receive();
        pio_set_sm_mask_enabled(lp,(1u<<rx_sm)|(1u<<tx_sm),false);
        link_last_bits=frame_words*32;
        unsigned r=!released?CS_RELEASE_TIMEOUT:
                   frame_words<PACKET_WORDS||frame_words>GFX_FRAME_WORDS?SHORT_FRAME:LINK_GOOD;
        link_reason=r;
        if(r==LINK_GOOD){
            ++link_frames;
            link_state=WAIT_RENDER;
            turns_take(frame_words,&tx);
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
/* For triangles of the PC (pgfx_tri.h): shows the picture they were drawn to, and gives the other one. */
static gfx_out *swap(int show){
    if(show)gfx_video_flip();
    return gfx_video_back();
}
/* What core 1 has received, if there is something. */
static void serve(void){
    unsigned y0,y1;
    gfx_packet mb_rx,mb_tx;
    if(!turns_work(&surface,&screen,&space,gfx_video_newest(),&mb_rx,&mb_tx,&y0,&y1))return;
    uint32_t h=(uint32_t)mb_rx.b[0]|((uint32_t)mb_rx.b[1]<<8)|
               ((uint32_t)mb_rx.b[2]<<16)|((uint32_t)mb_rx.b[3]<<24);
    last_header=h;
    last_crc=(uint32_t)gfx_u16(mb_rx.b+30)|((uint32_t)gfx_crc(mb_rx.b,30)<<16);
    if(gfx_packet_valid(&mb_rx,GFX_REQ))++good_requests;
    else ++bad_requests;
    last_status=mb_tx.b[1];
    if(mb_rx.b[1]!=GFX_NOP)last_command=(uint32_t)mb_rx.b[1]|((uint32_t)mb_rx.b[2]<<8)|((uint32_t)mb_tx.b[1]<<16);
    gfx_video_refresh(&surface,y0,y1);
    turns_done(&mb_tx);
}
/* 64-bit division, only for the log. The one of the compiler's library would take 766 bytes of the fast memory. */
uint64_t __udivmoddi4(uint64_t n,uint64_t d,uint64_t *rest);
uint64_t __attribute__((used)) __udivmoddi4(uint64_t n,uint64_t d,uint64_t *rest){
    uint64_t q=0,r=0;
    for(unsigned i=64;i--;){
        r=r<<1|(n>>i&1);
        if(r>=d){r-=d;q|=1ull<<i;}
    }
    if(rest)*rest=r;
    return q;
}
#if PGFX_CARD_MHZ>150
/* Flash and PSRAM hang on the same clock. Each gets its own share of it: at most 133 MHz for both, and the flash less,
 * as nearly everything that comes from it stays in the cache. The delay until their answer is read is half of their
 * clock, one more above 100 MHz, as in the SDK. All of it is also right for the slower clock before. In RAM, as the
 * flash must not be read meanwhile. */
enum { FLASH_PART=(PGFX_CARD_MHZ+89)/90, PSRAM_PART=(PGFX_CARD_MHZ+132)/133,
       PSRAM_LATE=PSRAM_PART+(PGFX_CARD_MHZ>100*PSRAM_PART), PSRAM_REST=(18*PGFX_CARD_MHZ+999)/1000-(PSRAM_PART+1)/2,
       PSRAM_LONGEST=8*PGFX_CARD_MHZ/64 };
_Static_assert(PSRAM_REST>=0&&PSRAM_REST<32&&PSRAM_LONGEST<64&&PSRAM_LATE<8,"PSRAM timing");
static void __attribute__((noinline)) PGFX_FAST(memory_timing)(void){
    const uint32_t irq=save_and_disable_interrupts();
    __dsb();
    (void)*(volatile uint32_t *)XIP_NOCACHE_NOALLOC_BASE; /* what was on its way is there */
    hw_write_masked(&qmi_hw->m[0].timing,
        (uint32_t)FLASH_PART<<QMI_M0_TIMING_CLKDIV_LSB|(uint32_t)FLASH_PART<<QMI_M0_TIMING_RXDELAY_LSB|4u<<QMI_M0_TIMING_MIN_DESELECT_LSB,
        QMI_M0_TIMING_CLKDIV_BITS|QMI_M0_TIMING_RXDELAY_BITS|QMI_M0_TIMING_MIN_DESELECT_BITS);
    hw_write_masked(&qmi_hw->m[1].timing,
        (uint32_t)PSRAM_PART<<QMI_M1_TIMING_CLKDIV_LSB|(uint32_t)PSRAM_LATE<<QMI_M1_TIMING_RXDELAY_LSB|
        (uint32_t)PSRAM_REST<<QMI_M1_TIMING_MIN_DESELECT_LSB|(uint32_t)PSRAM_LONGEST<<QMI_M1_TIMING_MAX_SELECT_LSB,
        QMI_M1_TIMING_CLKDIV_BITS|QMI_M1_TIMING_RXDELAY_BITS|QMI_M1_TIMING_MIN_DESELECT_BITS|QMI_M1_TIMING_MAX_SELECT_BITS);
    (void)qmi_hw->m[1].timing;
    (void)*(volatile uint32_t *)XIP_NOCACHE_NOALLOC_BASE;
    __dsb();
    restore_interrupts(irq);
}
static void fast_clock(void){
    vreg_set_voltage(VREG_VOLTAGE_1_25); /* 1.10 V would do for about 310 MHz */
    busy_wait_us_32(2000);
    memory_timing();
    set_sys_clock_khz(PGFX_CARD_MHZ*1000,true);
}
#else
static void fast_clock(void){}
#endif
int main(void){
    fast_clock(); /* before anything that depends on it: USB, video, the link */
    stdio_init_all();
    gpio_init(25);gpio_set_dir(25,GPIO_OUT);gpio_put(25,0);
    if(psram_is_available()){space.large=(uint8_t *)(XIP_BASE+0x01000000);space.large_size=psram_get_size();} /* the SDK has set it up */
    link_init();
    gfx_draw_pattern(&surface);
    if(!gfx_video_start(&surface)){
        while(true){printf("PicoGFX video DMA initial FIFO timeout\n");sleep_ms(1000);}
    }
    gpio_put(25,1);
    printf("PicoGFX v0.32 VGA DMA started; PIO link; %lu MHz\n",(unsigned long)(clock_get_hz(clk_sys)/1000000));
    space.swap=swap;
    turns_start(&surface,&screen,&space);
    multicore_launch_core1(link_worker);
    uint32_t last_log=time_us_32();
    for(;;){
        serve();
        /* The next camera has to wait until this picture is in the memory of the monitor. */
        if(space.wanted){
            static uint32_t shown;
            uint32_t t=time_us_32();
            g3d_draw(&space,&screen,&surface);
            space.draw_us=time_us_32()-t;
            t=time_us_32();
            if(space.on&&space.ready){
                if(space.live){g3d_show(&space,&screen,&surface,gfx_video_newest(),0);t=time_us_32();}
                else{ /* while that waits for the monitor, the next one can be drawn */
                    gfx_out *back=gfx_video_back();
                    g3d_show(&space,&screen,&surface,back,0);t=gfx_video_flip();
                }
            }
            space.frame_us=t-shown;shown=t;
            space.frames++;
        }
        uint32_t now=time_us_32();
        if((uint32_t)(now-last_log)>=1000000){
            last_log=now;
            uint32_t h=last_header,c=last_crc;
            printf("v0.32 VGA OK state=%s ready=%u cs=%u sck=%u mosi=%u miso=%u "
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
