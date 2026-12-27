/* SPDX-License-Identifier: GPL-2.0-or-later */
/* STANDALONE board diagnostics only. Disconnect the harness and remove
 * PicoGUS from the ISA slot. No SPI, ISA or VGA peripheral initialization. */
#include "pico/stdlib.h"
#include <stdio.h>

typedef struct { uint pin; const char *name; bool output; } probe_pin;
#ifdef PGFX_PROBE_DAUGHTER
#define PROBE_BOARD "Pico Plus 2"
static const probe_pin pins[]={
    {19,"MISO/J8-16",true}, {22,"READY/J8-4",true},
    {20,"MOSI/J8-2",false}, {18,"SCK/J8-8",false}, {21,"CS/J8-12",false}
};
#else
#define PROBE_BOARD "PicoGUS"
static const probe_pin pins[]={
    {16,"MOSI/J8-2",true}, {17,"SCK/J8-8",true},
    {18,"CS/J8-12",true}, {24,"MISO/J8-16",false}, {28,"READY/J8-4",false}
};
#endif
enum { PIN_COUNT=sizeof(pins)/sizeof(pins[0]), PHASE_COUNT=PIN_COUNT+1,
       PHASE_US=15000000, LOG_US=1000000 };

static void probe_init(void){
    for(unsigned i=0;i<PIN_COUNT;i++){
        gpio_init(pins[i].pin);
        /* Load the output latch before enabling outputs. Inputs remain
         * inputs in every phase: only their weak internal pull changes. */
        gpio_put(pins[i].pin,0);
        if(pins[i].output)gpio_set_dir(pins[i].pin,GPIO_OUT);
        else {gpio_set_dir(pins[i].pin,GPIO_IN);gpio_pull_down(pins[i].pin);}
    }
}
static void set_phase(unsigned phase){
    for(unsigned i=0;i<PIN_COUNT;i++){
        bool high=phase==i+1;
        if(pins[i].output)gpio_put(pins[i].pin,high);
        else if(high)gpio_pull_up(pins[i].pin);
        else gpio_pull_down(pins[i].pin);
    }
}
static void print_state(unsigned phase,bool automatic,unsigned seconds){
    printf("GPIO probe %s phase=%u %s ",PROBE_BOARD,phase,automatic?"AUTO":"HOLD");
    if(automatic)printf("next=%us ",seconds);
    if(phase==0)printf("ALL LOW/PULL-DOWN");
    else printf("GP%u %s %s",pins[phase-1].pin,pins[phase-1].name,
                pins[phase-1].output?"DRIVE HIGH":"WEAK PULL-UP");
    printf(" | actual");
    for(unsigned i=0;i<PIN_COUNT;i++)
        printf(" GP%u=%u",pins[i].pin,(unsigned)gpio_get(pins[i].pin));
    printf(" | 0-5 hold, a auto, n next, ? help\n");
}
static void print_help(void){
    printf("Disconnected board only. 0 = all low/pulldown; 1-5 hold one phase; a = auto 15s; n = next and hold\n");
    for(unsigned i=0;i<PIN_COUNT;i++)
        printf("%u: GP%u %s (%s)\n",i+1,pins[i].pin,pins[i].name,pins[i].output?"output":"input pull-up only");
}
int main(void){
    stdio_init_all();
    probe_init();
    unsigned phase=0;
    bool automatic=true;
    set_phase(phase);
    uint32_t phase_start=time_us_32(),last_log=phase_start-LOG_US;
    for(;;){
        uint32_t now=time_us_32();
        bool changed=false;
        int ch=getchar_timeout_us(0);
        if(ch>='0'&&ch<'0'+PHASE_COUNT){
            phase=(unsigned)(ch-'0');automatic=false;changed=true;
        } else if(ch=='a'||ch=='A'){
            phase=0;automatic=true;changed=true;
        } else if(ch=='n'||ch=='N'){
            phase=(phase+1)%PHASE_COUNT;automatic=false;changed=true;
        } else if(ch=='?')print_help();
        if(automatic && !changed && (uint32_t)(now-phase_start)>=PHASE_US){
            phase=(phase+1)%PHASE_COUNT;changed=true;
        }
        if(changed){set_phase(phase);phase_start=now;last_log=now-LOG_US;}
        if((uint32_t)(now-last_log)>=LOG_US){
            last_log=now;
            unsigned elapsed=(uint32_t)(now-phase_start)/LOG_US;
            unsigned remain=elapsed<PHASE_US/LOG_US?PHASE_US/LOG_US-elapsed:0;
            print_state(phase,automatic,remain);
        }
        sleep_ms(10);
    }
}
