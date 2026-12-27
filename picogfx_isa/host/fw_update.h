/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PICOGFX_FW_UPDATE_H
#define PICOGFX_FW_UPDATE_H
#include <stdbool.h>
#include "pgfx_protocol.h"
/* Answers the packets that stay in the PicoGUS (opcodes GFX_HOST_INFO up). It
 * runs on core 1 while core 0 goes on serving the ISA bus from RAM. True: the
 * new firmware is in flash; restart once the PC has taken the reply. */
bool fw_command(const gfx_packet *req,gfx_packet *rsp);
void fw_restart(void);
#endif
