/* SPDX-License-Identifier: GPL-2.0-or-later
 * Firmware update of the PicoGUS over the ISA bus. The new image is collected
 * in RAM and checked as a whole before the flash is touched. If the power goes
 * during the write (about a second), the card needs one flash over USB. */
#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "fw_update.h"

enum { FW_MAX=96*1024, FW_MIN=4*1024, VECTORS=0x100 };
/* In every image of this firmware; an image without it is refused. */
static const char marker[] __attribute__((used))="PicoGFX-ISA PicoGUS image";
static uint8_t image[FW_MAX] __attribute__((aligned(4)));
static uint32_t size,want,have;

static uint32_t crc32(const volatile uint8_t *p,uint32_t n){
    uint32_t c=0xffffffffu;
    while(n--){c^=*p++;for(unsigned i=0;i<8;i++)c=(c>>1)^((c&1)?0xedb88320u:0);}
    return ~c;
}
static uint32_t u32(const uint8_t *p){return gfx_u16(p)|((uint32_t)gfx_u16(p+2)<<16);}
static bool is_ours(void){
    uint32_t sp=u32(image+VECTORS),reset=u32(image+VECTORS+4);
    if(sp<SRAM_BASE||sp>SRAM_END||reset<XIP_BASE||reset>=XIP_BASE+size)return false;
    for(uint32_t i=0;i+sizeof marker<=size;i++)
        if(image[i]==marker[0]&&!memcmp(image+i,marker,sizeof marker))return true;
    return false;
}
static bool write_flash(void){
    uint32_t pages=(size+FLASH_PAGE_SIZE-1)&~(FLASH_PAGE_SIZE-1u);
    uint32_t sectors=(size+FLASH_SECTOR_SIZE-1)&~(FLASH_SECTOR_SIZE-1u);
    for(unsigned tries=0;tries<3;tries++){
        uint32_t irq=save_and_disable_interrupts();
        flash_range_erase(0,sectors);
        flash_range_program(0,image,pages);
        restore_interrupts(irq);
        if(crc32((const volatile uint8_t *)XIP_NOCACHE_NOALLOC_BASE,size)==want)return true;
    }
    return false; /* still running from RAM: the PC can try again */
}
bool fw_command(const gfx_packet *req,gfx_packet *rsp){
    const uint8_t *p=req->b+4;
    uint8_t len=req->b[3],status=GFX_OK,reply[4],n=0;
    bool restart=false;
    switch(req->b[1]){
        case GFX_HOST_INFO:
            gfx_put16(reply,GFX_HOST_BUILD);gfx_put16(reply+2,FW_MAX/1024);n=4;break;
        case GFX_FW_BEGIN:
            size=0;
            if(len!=8){status=GFX_BAD_LENGTH;break;}
            if(u32(p)<FW_MIN||u32(p)>FW_MAX){status=GFX_BAD_IMAGE;break;}
            size=u32(p);want=u32(p+4);have=0;
            memset(image,0xff,sizeof image);break;
        case GFX_FW_DATA:
            if(len<5){status=GFX_BAD_LENGTH;break;}
            /* In order. The last packet may come twice, if its reply was lost. */
            if(u32(p)>have||u32(p)+(len-4u)>size){status=GFX_BAD_COORD;break;}
            memcpy(image+u32(p),p+4,len-4u);
            if(u32(p)+(len-4u)>have)have=u32(p)+(len-4u);
            break;
        case GFX_FW_WRITE:
            if(len){status=GFX_BAD_LENGTH;break;}
            if(!size||have!=size||crc32(image,size)!=want||!is_ours()){status=GFX_BAD_IMAGE;break;}
            if(write_flash())restart=true;
            else status=GFX_FLASH_FAILED;
            break;
        default:status=GFX_BAD_OPCODE;
    }
    gfx_packet_make(rsp,GFX_RSP,status,req->b[2],reply,n);
    return restart;
}
void fw_restart(void){watchdog_reboot(0,0,0);for(;;)tight_loop_contents();}
