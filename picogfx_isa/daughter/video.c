/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/clocks.h"
#include "video.pio.h"
#include "scanline.h"
#include "video.h"
/* Dedicated core. No framebuffer in external PSRAM yet: deterministic SRAM reads. */
static PIO vp;
static uint sm,off;
static int ch[2];
static uint32_t buf[2][VGA_WORDS] __attribute__((aligned(16)));
static unsigned next_line;
static gfx_surface *surface;
static volatile bool missed;
static void arm(unsigned i){
    dma_channel_set_read_addr(ch[i],buf[i],false);
    dma_channel_set_trans_count(ch[i],VGA_WORDS,false);
}
static void fill(unsigned i,unsigned y){gfx_scanline(buf[i],surface,y);}
static void __isr __time_critical_func(video_irq)(void){
    unsigned both=(1u<<ch[0])|(1u<<ch[1]);
    uint32_t pending=dma_hw->ints0 & both;
    dma_hw->ints0=pending;
    if(pending==both){missed=true;return;} /* core 1 will restart on a stall */
    for(unsigned i=0;i<2;i++) if(pending&(1u<<ch[i])){
        fill(i,next_line); if(++next_line==VGA_LINES)next_line=0;
        arm(i);
        if(!dma_channel_is_busy(ch[i^1]))missed=true;
    }
}
static void restart_video(void){
    irq_set_enabled(DMA_IRQ_0,false);
    pio_sm_set_enabled(vp,sm,false);
    dma_channel_abort(ch[0]);dma_channel_abort(ch[1]);
    dma_hw->ints0=(1u<<ch[0])|(1u<<ch[1]);
    pio_sm_clear_fifos(vp,sm);pio_sm_restart(vp,sm);
    pio_sm_exec(vp,sm,pio_encode_jmp(off));
    fill(0,0);fill(1,1);next_line=2;arm(0);arm(1);
    missed=false;
    irq_set_enabled(DMA_IRQ_0,true);
    dma_start_channel_mask(1u<<ch[0]);pio_sm_set_enabled(vp,sm,true);
}
void gfx_video_start(gfx_surface *s){
    surface=s;
    vp=pio0;sm=pio_claim_unused_sm(vp,true);off=pio_add_program(vp,&gfx_video_program);
    pio_sm_config c=gfx_video_program_get_default_config(off);
    /* PIM553: GP0–4 red, GP6–10 green, GP11–15 blue, GP16/17 sync. GP5 remains input. */
    sm_config_set_out_pins(&c,0,18);
    sm_config_set_out_shift(&c,true,true,32);
    sm_config_set_fifo_join(&c,PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&c,(float)clock_get_hz(clk_sys)/(float)VGA_PIXEL_HZ);
    for(unsigned i=0;i<18;i++){if(i==5)continue;pio_gpio_init(vp,i);gpio_set_slew_rate(i,GPIO_SLEW_RATE_FAST);}
    pio_sm_set_consecutive_pindirs(vp,sm,0,5,true);
    pio_sm_set_consecutive_pindirs(vp,sm,6,12,true);
    pio_sm_init(vp,sm,off,&c);
    ch[0]=dma_claim_unused_channel(true);ch[1]=dma_claim_unused_channel(true);
    for(unsigned i=0;i<2;i++){
        dma_channel_config dc=dma_channel_get_default_config(ch[i]);
        channel_config_set_transfer_data_size(&dc,DMA_SIZE_32);
        channel_config_set_read_increment(&dc,true);
        channel_config_set_write_increment(&dc,false);
        channel_config_set_dreq(&dc,pio_get_dreq(vp,sm,true));
        channel_config_set_chain_to(&dc,ch[i^1]);
        channel_config_set_high_priority(&dc,true);
        dma_channel_configure(ch[i],&dc,&vp->txf[sm],buf[i],VGA_WORDS,false);
        dma_channel_set_irq0_enabled(ch[i],true);
    }
    irq_set_exclusive_handler(DMA_IRQ_0,video_irq);
    restart_video();
    for(;;){
        if(missed)restart_video();
        tight_loop_contents();
    }
}
