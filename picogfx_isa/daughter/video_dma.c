/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/sync.h"
#include "video.pio.h"
#include "frameplan.h"
#include "video_dma.h"

#define MAX_BLOCKS PGFX_DMA_BLOCKS
/* RP2350 DMA AL3: CTRL, WRITE_ADDR, TRANS_COUNT, READ_ADDR_TRIG.
 * Write the trigger last; the control channel's write ring is 16 bytes.
 * After the last pixel block, a third channel rewinds/restarts the control
 * channel, instead of requiring a CPU interrupt at frame wrap. */
typedef struct { uint32_t ctrl,write_addr,count,read_addr; } dma_block;
_Static_assert(sizeof(dma_block)==16,"DMA descriptor layout");
static dma_block blocks[MAX_BLOCKS] __attribute__((aligned(16)));
static uint32_t block_start;
static unsigned block_count,sm;
static int data_ch,control_ch,rewind_ch;
static dma_channel_config_t data_cfg;
static PIO vp;

void pgfx_video_dma_init(void){
    vp=pio0;
    sm=pio_claim_unused_sm(vp,true);
    unsigned off=pio_add_program(vp,&gfx_video_program);
    pio_sm_config c=gfx_video_program_get_default_config(off);
    sm_config_set_out_pins(&c,0,18);
    sm_config_set_out_shift(&c,true,true,32);
    sm_config_set_fifo_join(&c,PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&c,(float)clock_get_hz(clk_sys)/(float)VGA_PIXEL_HZ);
    for(unsigned i=0;i<18;i++){
        if(i==5)continue;
        pio_gpio_init(vp,i);
        gpio_set_slew_rate(i,GPIO_SLEW_RATE_FAST);
    }
    if(pio_sm_init(vp,sm,off,&c)!=0)panic("video PIO init");
    /* Initialize output levels, then directions, AFTER state machine init. */
    pio_sm_set_pins_with_mask(vp,sm,VGA_H|VGA_V,0x3ffffu&~(1u<<5));
    pio_sm_set_consecutive_pindirs(vp,sm,0,5,true);
    pio_sm_set_consecutive_pindirs(vp,sm,6,12,true);

    data_ch=dma_claim_unused_channel(true);
    control_ch=dma_claim_unused_channel(true);
    rewind_ch=dma_claim_unused_channel(true);
    data_cfg=dma_channel_get_default_config(data_ch);
    channel_config_set_transfer_data_size(&data_cfg,DMA_SIZE_32);
    channel_config_set_read_increment(&data_cfg,true);
    channel_config_set_write_increment(&data_cfg,false);
    channel_config_set_dreq(&data_cfg,pio_get_dreq(vp,sm,true));
    channel_config_set_high_priority(&data_cfg,true);
    channel_config_set_irq_quiet(&data_cfg,true);
    channel_config_set_chain_to(&data_cfg,control_ch);
    block_count=0;
}

void pgfx_video_dma_add(const uint32_t *words,unsigned count){
    if(!count||block_count>=MAX_BLOCKS)panic("video DMA schedule overflow");
    dma_block *b=&blocks[block_count++];
    b->ctrl=channel_config_get_ctrl_value(&data_cfg);
    b->write_addr=(uint32_t)(uintptr_t)&vp->txf[sm];
    b->count=dma_encode_transfer_count(count);
    b->read_addr=(uint32_t)(uintptr_t)words;
}

bool pgfx_video_dma_start(void){
    if(!block_count)return false;
    dma_channel_config_t last=data_cfg;
    channel_config_set_chain_to(&last,rewind_ch);
    blocks[block_count-1].ctrl=channel_config_get_ctrl_value(&last);
    block_start=(uint32_t)(uintptr_t)blocks;

    /* Default control/rewind configurations use permanent request DREQ_FORCE
     * and chain-to-self (no extra chain). Triggers are the AL3 writes. */
    dma_channel_config_t ctrl=dma_channel_get_default_config(control_ch);
    channel_config_set_transfer_data_size(&ctrl,DMA_SIZE_32);
    channel_config_set_read_increment(&ctrl,true);
    channel_config_set_write_increment(&ctrl,true);
    channel_config_set_ring(&ctrl,true,4);
    channel_config_set_high_priority(&ctrl,true);
    channel_config_set_irq_quiet(&ctrl,true);
    dma_channel_configure(control_ch,&ctrl,
        &dma_channel_hw_addr(data_ch)->al3_ctrl,blocks,
        dma_encode_transfer_count(4),false);

    dma_channel_config_t rewind=dma_channel_get_default_config(rewind_ch);
    channel_config_set_transfer_data_size(&rewind,DMA_SIZE_32);
    channel_config_set_read_increment(&rewind,false);
    channel_config_set_write_increment(&rewind,false);
    channel_config_set_high_priority(&rewind,true);
    channel_config_set_irq_quiet(&rewind,true);
    dma_channel_configure(rewind_ch,&rewind,
        &dma_channel_hw_addr(control_ch)->al3_read_addr_trig,&block_start,
        dma_encode_transfer_count(1),false);

    __dmb();
    dma_start_channel_mask(1u<<control_ch);
    /* PIO disabled until initial FIFO data is available. */
    absolute_time_t deadline=make_timeout_time_ms(100);
    while(pio_sm_is_tx_fifo_empty(vp,sm)){
        if(time_reached(deadline))return false;
        tight_loop_contents();
    }
    pio_sm_exec_wait_blocking(vp,sm,pio_encode_pull(false,true));
    pio_sm_set_enabled(vp,sm,true);
    return true;
}
