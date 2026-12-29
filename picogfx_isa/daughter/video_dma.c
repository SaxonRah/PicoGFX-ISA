/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/sync.h"
#include "video.pio.h"
#include "scanline.h"
#include "video_dma.h"
/* RP2350 DMA AL3: CTRL, WRITE_ADDR, TRANS_COUNT, READ_ADDR_TRIG.
 * Write the trigger last; the control channel's write ring is 16 bytes.
 * After the last line of a picture, a third channel restarts the control channel with the list that
 * list_start names then, instead of requiring a CPU interrupt at frame wrap. */
typedef struct { uint32_t ctrl,write_addr,count,read_addr; } dma_block;
_Static_assert(sizeof(dma_block)==16,"DMA descriptor layout");
static dma_block lists[2][VGA_VISIBLE+1] __attribute__((aligned(16))); /* the last one is not used: the end of one list is not the start of the other */
static uint32_t list_start;                /* of the picture for the next round */
static uint32_t sync_words[VGA_LINES],sync_start;
static unsigned colors_sm,sync_sm;
static int data_ch,control_ch,rewind_ch,sync_ch,again_ch;
static PIO vp;

static void pio_start(void){
    vp=pio0;
    colors_sm=pio_claim_unused_sm(vp,true);sync_sm=pio_claim_unused_sm(vp,true);
    const float divider=(float)clock_get_hz(clk_sys)/(float)VGA_PIXEL_HZ;
    unsigned off=pio_add_program(vp,&gfx_video_program);
    pio_sm_config c=gfx_video_program_get_default_config(off);
    sm_config_set_out_pins(&c,0,16);
    sm_config_set_in_shift(&c,false,false,32);
    sm_config_set_out_shift(&c,true,true,32);
    sm_config_set_fifo_join(&c,PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&c,divider);
    unsigned sync_off=pio_add_program(vp,&gfx_sync_program);
    pio_sm_config y=gfx_sync_program_get_default_config(sync_off);
    sm_config_set_out_pins(&y,16,2);
    sm_config_set_out_shift(&y,true,true,32);
    sm_config_set_fifo_join(&y,PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&y,divider);
    for(unsigned i=0;i<18;i++){
        if(i==5)continue;
        pio_gpio_init(vp,i);
        gpio_set_slew_rate(i,GPIO_SLEW_RATE_FAST);
    }
    if(pio_sm_init(vp,colors_sm,off,&c)!=0||pio_sm_init(vp,sync_sm,sync_off,&y)!=0)panic("video PIO init");
    /* Initialize output levels, then directions, AFTER state machine init. */
    pio_sm_set_pins_with_mask(vp,sync_sm,VGA_H|VGA_V,0x3ffffu&~(1u<<5));
    pio_sm_set_consecutive_pindirs(vp,colors_sm,0,5,true);
    pio_sm_set_consecutive_pindirs(vp,colors_sm,6,10,true);
    pio_sm_set_consecutive_pindirs(vp,sync_sm,16,2,true);
}
static dma_channel_config_t words_to_pio(int ch,unsigned sm,int then){
    dma_channel_config_t c=dma_channel_get_default_config(ch);
    channel_config_set_transfer_data_size(&c,DMA_SIZE_32);
    channel_config_set_read_increment(&c,true);
    channel_config_set_write_increment(&c,false);
    channel_config_set_dreq(&c,pio_get_dreq(vp,sm,true));
    channel_config_set_high_priority(&c,true);
    channel_config_set_irq_quiet(&c,true);
    channel_config_set_chain_to(&c,then);
    return c;
}
/* Writes the word at from to a register that starts a channel. Default configurations use permanent request DREQ_FORCE
 * and chain-to-self (no extra chain). */
static void restart(int ch,volatile void *to,const uint32_t *from){
    dma_channel_config_t c=dma_channel_get_default_config(ch);
    channel_config_set_transfer_data_size(&c,DMA_SIZE_32);
    channel_config_set_read_increment(&c,false);
    channel_config_set_write_increment(&c,false);
    channel_config_set_high_priority(&c,true);
    channel_config_set_irq_quiet(&c,true);
    dma_channel_configure(ch,&c,to,from,dma_encode_transfer_count(1),false);
}
bool pgfx_video_dma_start(const gfx_out *first,const gfx_out *second){
    pio_start();
    data_ch=dma_claim_unused_channel(true);control_ch=dma_claim_unused_channel(true);rewind_ch=dma_claim_unused_channel(true);
    sync_ch=dma_claim_unused_channel(true);again_ch=dma_claim_unused_channel(true);
    const dma_channel_config_t line=words_to_pio(data_ch,colors_sm,control_ch),last=words_to_pio(data_ch,colors_sm,rewind_ch);
    for(unsigned k=0;k<2;k++)for(unsigned y=0;y<VGA_VISIBLE;y++){
        dma_block *b=&lists[k][y];
        b->ctrl=channel_config_get_ctrl_value(y+1<VGA_VISIBLE?&line:&last);
        b->write_addr=(uint32_t)(uintptr_t)&vp->txf[colors_sm];
        b->count=dma_encode_transfer_count(PGFX_W/2);
        b->read_addr=(uint32_t)(uintptr_t)((k?second:first)+y/2*PGFX_W);
    }
    for(unsigned y=0;y<VGA_LINES;y++)sync_words[y]=gfx_vga_sync(y);
    list_start=(uint32_t)(uintptr_t)lists[0];sync_start=(uint32_t)(uintptr_t)sync_words;

    dma_channel_config_t ctrl=dma_channel_get_default_config(control_ch);
    channel_config_set_transfer_data_size(&ctrl,DMA_SIZE_32);
    channel_config_set_read_increment(&ctrl,true);
    channel_config_set_write_increment(&ctrl,true);
    channel_config_set_ring(&ctrl,true,4);
    channel_config_set_high_priority(&ctrl,true);
    channel_config_set_irq_quiet(&ctrl,true);
    dma_channel_configure(control_ch,&ctrl,
        &dma_channel_hw_addr(data_ch)->al3_ctrl,lists[0],
        dma_encode_transfer_count(4),false);
    restart(rewind_ch,&dma_channel_hw_addr(control_ch)->al3_read_addr_trig,&list_start);
    dma_channel_config_t sync=words_to_pio(sync_ch,sync_sm,again_ch);
    dma_channel_configure(sync_ch,&sync,&vp->txf[sync_sm],sync_words,dma_encode_transfer_count(VGA_LINES),false);
    restart(again_ch,&dma_channel_hw_addr(sync_ch)->al3_read_addr_trig,&sync_start);

    __dmb();
    dma_start_channel_mask(1u<<control_ch|1u<<sync_ch);
    /* PIO disabled until initial FIFO data is available. */
    absolute_time_t deadline=make_timeout_time_ms(100);
    while(!pio_sm_is_tx_fifo_full(vp,colors_sm)||!pio_sm_is_tx_fifo_full(vp,sync_sm)){
        if(time_reached(deadline))return false;
        tight_loop_contents();
    }
    pio_interrupt_clear(vp,4);
    pio_enable_sm_mask_in_sync(vp,1u<<colors_sm|1u<<sync_sm);
    return true;
}
void pgfx_video_dma_show(unsigned picture){
    *(volatile uint32_t *)&list_start=(uint32_t)(uintptr_t)lists[picture];
    __dmb();
}
/* The list of a round is taken when the last row of the round before is on its way to the monitor: in memory it is not needed any more. */
unsigned pgfx_video_dma_from(void){
    return dma_channel_hw_addr(control_ch)->read_addr>=(uint32_t)(uintptr_t)lists[1];
}
unsigned pgfx_video_dma_line(void){ /* 8 more wait in the FIFO, and the DMA is at the one after them */
    unsigned n=(dma_channel_hw_addr(sync_ch)->read_addr-(uint32_t)(uintptr_t)sync_words)/4;
    return (n+VGA_LINES-9)%VGA_LINES;
}
