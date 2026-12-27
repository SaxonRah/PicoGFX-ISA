/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/spi.h"
#include "pgfx_protocol.h"
#include "video.h"
static gfx_surface surface;
static void video_core(void){gfx_video_start(&surface);}
enum { SPI_RX=20,SPI_CS=21,SPI_SCK=18,SPI_TX=19,READY=22 };
int main(void){
    /* Do not enable USB stdio here; scanout is independent of USB/host. */
    gpio_init(READY); gpio_put(READY,0); gpio_set_dir(READY,GPIO_OUT);
    gfx_draw_pattern(&surface);
    multicore_launch_core1(video_core);
    spi_init(spi0,1000*1000);
    spi_set_format(spi0,8,SPI_CPOL_0,SPI_CPHA_0,SPI_MSB_FIRST);
    spi_set_slave(spi0,true);
    gpio_set_function(SPI_RX,GPIO_FUNC_SPI);gpio_set_function(SPI_CS,GPIO_FUNC_SPI);
    gpio_pull_up(SPI_CS);
    gpio_set_function(SPI_SCK,GPIO_FUNC_SPI);gpio_set_function(SPI_TX,GPIO_FUNC_SPI);
    gfx_packet tx,rx; gfx_packet_make(&tx,GFX_RSP,GFX_OK,0,NULL,0);
    for(;;){
        gpio_put(READY,1);
        /* Host holds off for 20 us after READY and transacts a fixed 32 bytes.
         * Reply describes preceding transfer, never the in-progress request. */
        int n=spi_write_read_blocking(spi0,tx.b,rx.b,GFX_BYTES);
        gpio_put(READY,0);
        if(n==GFX_BYTES)gfx_execute(&surface,&rx,&tx);
        else gfx_packet_make(&tx,GFX_RSP,GFX_BAD_PACKET,0,NULL,0);
        /* Long enough for host core to observe a low, even for NOP. */
        busy_wait_us_32(120);
    }
}
