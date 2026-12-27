/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PICOGFX_MAILBOX_H
#define PICOGFX_MAILBOX_H
#include <stdbool.h>
#include "pgfx_protocol.h"
#include "port.h"
/* Core 0: one access to our ISA ports, offset 0-15. */
void port_write(unsigned off,uint8_t v);
uint8_t port_read(unsigned off);
/* Core 1: does the work that is waiting, if any. True: a new firmware is in
 * flash; restart after the PC has taken the reply. */
bool mailbox_work(void);
void mailbox_wait_ack(void);
/* From the link: sends a frame to the daughter and gets its reply. The status
 * is GFX_LINK_ERROR if there was none. */
void link_send(const uint32_t *frame,unsigned words,uint8_t seq,gfx_packet *rsp);
extern volatile uint32_t link_speed;
#endif
