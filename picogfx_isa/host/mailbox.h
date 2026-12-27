/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PICOGFX_MAILBOX_H
#define PICOGFX_MAILBOX_H
#include <stdbool.h>
#include "pgfx_protocol.h"
#include "port.h"
/* Core 0: one access to our ISA ports, offset 0-15. */
void port_write(unsigned off,uint8_t v);
uint8_t port_read(unsigned off);
/* A byte of a block. The bytes of a 32-bit write are about 1 us (200 clocks)
 * apart and one that comes too early is lost, so this has to stay short. */
extern uint8_t *bulk_to;
extern uint32_t bulk_at,bulk_left;
void bulk_edge(uint8_t v,bool full); /* first byte of a frame, or after its last */
static inline void bulk_write(uint8_t v){
    uint32_t left=bulk_left;
    if(!left){bulk_edge(v,false);return;}
    uint32_t at=bulk_at;
    bulk_to[at^3]=v;
    bulk_at=at+1;
    bulk_left=left-1;
    if(left==1)bulk_edge(0,true);
}
/* Core 1: does the work that is waiting, if any. True: a new firmware is in
 * flash; restart after the PC has taken the reply. */
bool mailbox_work(void);
void mailbox_wait_ack(void);
/* From the link: sends a frame to the daughter and gets its reply. The status
 * is GFX_LINK_ERROR if there was none. */
void link_send(const uint32_t *frame,unsigned words,uint8_t seq,gfx_packet *rsp);
/* For the text on the monitor when the PC has stopped. */
typedef struct{uint32_t state,tx,rx,left,frame,error;} mailbox_view;
void mailbox_state(mailbox_view *v);
bool mailbox_watched(void);
/* From main.c, on core 1: called over and over while there is nothing to do;
 */
void bus_watch(void);
extern volatile uint32_t link_speed;
#endif
