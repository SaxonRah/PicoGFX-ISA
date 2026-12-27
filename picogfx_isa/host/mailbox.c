/* SPDX-License-Identifier: GPL-2.0-or-later
 * What the PC sees at our ISA ports, and the work behind it.
 * Core 0 owns the ports and the staging, core 1 owns the link. mb_state says
 * whose turn it is; every hand-over has a data barrier. */
#include "pico/stdlib.h"
#include "hardware/sync.h"
#include "mailbox.h"
#include "fw_update.h"

enum { MB_IDLE=0, MB_PENDING=1, MB_REPLY=2, MB_BLOCK=3 };
static volatile uint32_t mb_state=MB_IDLE;
static gfx_packet mb_tx,mb_rx;
static uint8_t tx_count,rx_count,local_error;

/* The pixels of a GFX_BLOCK: core 0 fills one frame while core 1 sends the
 * other. A frame belongs to core 1 while its byte count is not 0. */
enum { HEAD=GFX_BYTES/4, SEND_TRIES=4, BLOCK_IDLE_MS=5000 };
static uint32_t frames[2][GFX_FRAME_WORDS];
static volatile uint32_t frame_bytes[2];
static volatile bool block_end,block_failed;
static uint32_t block_left;            /* bytes the PC still has to write */
static unsigned fill,fill_at,fill_size;

static void next_frame(void){
    fill_at=0;
    fill_size=block_left<GFX_CHUNK_BYTES?block_left:GFX_CHUNK_BYTES;
}
static void block_write(uint8_t v){
    if(mb_state!=MB_BLOCK || block_end || !fill_size || frame_bytes[fill]){local_error=1;return;}
    ((uint8_t *)(frames[fill]+HEAD))[fill_at^3]=v;
    if(++fill_at<fill_size)return;
    block_left-=fill_size;
    __dmb();frame_bytes[fill]=fill_size;
    fill^=1;
    next_frame();
}
void port_write(unsigned off,uint8_t v){
    uint32_t st=mb_state;
    if(off>=GFX_REG_BULK)block_write(v);
    else if(off==GFX_REG_DATA){
        if(st==MB_IDLE && tx_count<GFX_BYTES)mb_tx.b[tx_count++]=v;
        else local_error=1;
    } else if(off==GFX_REG_CONTROL){
        if(v==GFX_CTL_SUBMIT){
            if(st==MB_IDLE && tx_count==GFX_BYTES){tx_count=0;rx_count=0;local_error=0;__dmb();mb_state=MB_PENDING;}
            else local_error=1;
        } else if(v==GFX_CTL_RESET || v==GFX_CTL_ACK){
            if(st==MB_BLOCK){tx_count=rx_count=local_error=0;block_end=true;} /* busy until core 1 has seen it */
            else if(st!=MB_PENDING){tx_count=rx_count=local_error=0;__dmb();mb_state=MB_IDLE;}
            else local_error=1;
        }
    } else if(off==GFX_REG_SPEED){
        if((st==MB_IDLE || st==MB_REPLY) && v<GFX_LINK_SPEEDS)link_speed=v;
        else local_error=1;
    }
}
uint8_t port_read(unsigned off){
    uint32_t st=mb_state; __dmb();
    switch(off){
        case GFX_REG_ID:return GFX_ID;
        case GFX_REG_STATUS:return (st==MB_PENDING||st==MB_BLOCK?GFX_ST_BUSY:0)|(st==MB_REPLY?GFX_ST_REPLY:0)|
            (st==MB_BLOCK && !block_end && fill_size && !frame_bytes[fill]?GFX_ST_ROOM:0)|
            ((local_error || (st==MB_BLOCK && block_failed) || (st==MB_REPLY && mb_rx.b[1]!=GFX_OK))?GFX_ST_ERROR:0);
        case GFX_REG_DATA:return st==MB_REPLY && rx_count<GFX_BYTES?mb_rx.b[rx_count++]:0xff;
        case GFX_REG_COUNT:return st==MB_REPLY?GFX_BYTES-rx_count:tx_count;
        case GFX_REG_VERSION:return GFX_VERSION;
        case GFX_REG_SPEED:return (uint8_t)link_speed;
        default:return 0xff;
    }
}

static void put_head(uint32_t *frame,const gfx_packet *p){
    for(unsigned i=0;i<HEAD;i++)frame[i]=gfx_word(p,i);
}
/* False if the PC gave up on the block. Otherwise there is a reply: its status,
 * the CRC16 of all pixel bytes, and how many frames had to go twice. */
static bool run_block(void){
    uint8_t seq=mb_tx.b[2],status=GFX_OK,d[16]={0},reply[4];
    uint32_t total=gfx_block_bytes(mb_tx.b+4),at=0;
    uint16_t crc=0xffff;
    unsigned take=0,again=0;
    if(mb_tx.b[3]!=9 || !total){gfx_packet_make(&mb_rx,GFX_RSP,GFX_BAD_LENGTH,seq,NULL,0);return true;}
    memcpy(d,mb_tx.b+4,9);
    frame_bytes[0]=frame_bytes[1]=0;
    block_end=block_failed=false;block_left=total;fill=0;next_frame();
    __dmb();mb_state=MB_BLOCK;
    absolute_time_t t=make_timeout_time_ms(BLOCK_IDLE_MS);
    while(at<total){
        uint32_t n=frame_bytes[take],*w=frames[take];
        if(block_end || time_reached(t))return false;
        if(!n){tight_loop_contents();continue;}
        __dmb();
        for(unsigned i=0;i<n;i++)crc=gfx_crc_add(crc,gfx_word_byte(w+HEAD,i));
        /* After an error the rest is taken and dropped, so the PC can finish. */
        if(status==GFX_OK){
            unsigned words=HEAD+(n+3)/4;
            gfx_packet p,r;
            gfx_put32(d+10,at);gfx_put16(d+14,(uint16_t)n);
            w[words]=gfx_crc_word(w+HEAD,n);
            for(unsigned tries=0;;){
                gfx_packet_make(&p,GFX_REQ,GFX_CHUNK,(uint8_t)(seq+tries),d,sizeof d);
                put_head(w,&p);
                link_send(w,words+1,p.b[2],&r);
                status=r.b[1];
                if((status!=GFX_LINK_ERROR && status!=GFX_BAD_PACKET) || ++tries==SEND_TRIES)break;
                again++;
            }
            block_failed=status!=GFX_OK;
        }
        at+=n;
        __dmb();frame_bytes[take]=0;
        take^=1;
        t=make_timeout_time_ms(BLOCK_IDLE_MS);
    }
    gfx_put16(reply,crc);gfx_put16(reply+2,(uint16_t)again);
    gfx_packet_make(&mb_rx,GFX_RSP,status,seq,reply,sizeof reply);
    return true;
}
bool mailbox_work(void){
    bool restart=false,reply=true;
    if(mb_state!=MB_PENDING)return false;
    __dmb();
    uint8_t op=mb_tx.b[1];
    if(!gfx_packet_valid(&mb_tx,GFX_REQ))gfx_packet_make(&mb_rx,GFX_RSP,GFX_BAD_PACKET,mb_tx.b[2],NULL,0);
    else if(op>=GFX_HOST_INFO)restart=fw_command(&mb_tx,&mb_rx);
    else if(op==GFX_BLOCK)reply=run_block();
    else {
        uint32_t w[HEAD];
        put_head(w,&mb_tx);
        link_send(w,HEAD,mb_tx.b[2],&mb_rx);
    }
    __dmb();mb_state=reply?MB_REPLY:MB_IDLE;
    return restart;
}
void mailbox_wait_ack(void){
    absolute_time_t t=make_timeout_time_ms(2000);
    while(mb_state==MB_REPLY && !time_reached(t))tight_loop_contents();
}
