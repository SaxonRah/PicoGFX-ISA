/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/clocks.h"
#include "scanline.h"
#include "sync_test.pio.h"

int main(void){
    stdio_init_all();
    gpio_init(25);gpio_set_dir(25,GPIO_OUT);gpio_put(25,1);
    /* Black RGB, GP5 reserved; link pins remain inputs. */
    for(unsigned p=0;p<16;p++){
        if(p==5)continue;
        gpio_init(p);gpio_put(p,0);gpio_set_dir(p,GPIO_OUT);
    }
    PIO pio=pio0;
    unsigned h=pio_claim_unused_sm(pio,true),v=pio_claim_unused_sm(pio,true);
    unsigned ho=pio_add_program(pio,&pgfx_hsync_program);
    unsigned vo=pio_add_program(pio,&pgfx_vsync_program);
    pio_sm_config hc=pgfx_hsync_program_get_default_config(ho);
    pio_sm_config vc=pgfx_vsync_program_get_default_config(vo);
    sm_config_set_set_pins(&hc,16,1);
    sm_config_set_set_pins(&vc,17,1);
    sm_config_set_clkdiv(&hc,(float)clock_get_hz(clk_sys)/(float)VGA_PIXEL_HZ);
    sm_config_set_clkdiv(&vc,1.0f);
    pio_gpio_init(pio,16);pio_gpio_init(pio,17);
    if(pio_sm_init(pio,h,ho,&hc)!=0||pio_sm_init(pio,v,vo,&vc)!=0)
        panic("sync PIO init");
    pio_sm_set_pins_with_mask(pio,h,VGA_H,VGA_H);
    pio_sm_set_pins_with_mask(pio,v,VGA_V,VGA_V);
    pio_sm_set_consecutive_pindirs(pio,h,16,1,true);
    pio_sm_set_consecutive_pindirs(pio,v,17,1,true);
    pio_sm_put_blocking(pio,v,522);
    pio_sm_exec_wait_blocking(pio,v,pio_encode_pull(false,true));
    pio_enable_sm_mask_in_sync(pio,(1u<<h)|(1u<<v));
    unsigned n=0;
    while(true){
        gpio_put(25,n&1u);
        printf("PicoGFX VGA SYNC TEST alive %u clk_sys=%lu HSYNC=GP16 VSYNC=GP17 nominal 31.469 kHz / 59.94 Hz\n",
            n++,(unsigned long)clock_get_hz(clk_sys));
        sleep_ms(1000);
    }
}
