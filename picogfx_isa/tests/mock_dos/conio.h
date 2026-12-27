#pragma once
unsigned inp(unsigned port);
void outp(unsigned port,unsigned v);
void outpw(unsigned port,unsigned v);
void pg_outsd(unsigned port,const void *p,unsigned dwords);
unsigned pg_386(void);
