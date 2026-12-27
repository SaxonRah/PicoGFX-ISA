/* Native test of the actual daughter SPI receiver with a scripted mode-0
 * bus. This checks logic, not RP2350 timing, interrupts, or voltages. */
#include <assert.h>
#define main daughter_firmware_main
#include "../daughter/main.c"
#undef main
enum { GOOD, SHORT, NO_CLOCK, STUCK_HIGH, EXTRA, STUCK_CS };
static unsigned scenario, tick, captured, tx_bit;
static gfx_packet master,slave,observed;
enum { FIRST_RISE=40, HALF_PERIOD=40, PERIOD=80, TOTAL_BITS=GFX_BYTES*8 };
static unsigned end_tick(void){return FIRST_RISE+(TOTAL_BITS-1)*PERIOD+HALF_PERIOD+30;}
static bool selected(void){
    if(scenario==SHORT)return tick<FIRST_RISE+13*PERIOD-10;
    if(scenario==STUCK_CS||scenario==EXTRA||scenario==NO_CLOCK||scenario==STUCK_HIGH)return true;
    return tick<end_tick();
}
static bool clock_high(void){
    if(tick<FIRST_RISE||scenario==NO_CLOCK)return false;
    if(scenario==STUCK_HIGH)return true;
    unsigned d=tick-FIRST_RISE;
    if(d/PERIOD>=TOTAL_BITS+(scenario==EXTRA))return false;
    return d%PERIOD<HALF_PERIOD;
}
static void step(void){
    ++tick;
    if(tick>=FIRST_RISE && (tick-FIRST_RISE)%PERIOD==0 &&
       selected() && clock_high() && captured<TOTAL_BITS){
        observed.b[captured/8]=(uint8_t)((observed.b[captured/8]<<1)|tx_bit);
        ++captured;
    }
}
bool gpio_get(uint pin){
    step();
    if(pin==SPI_CS)return !selected();
    if(pin==SPI_SCK)return clock_high();
    if(pin==SPI_RX){
        unsigned k=tick<FIRST_RISE?0:(tick-FIRST_RISE)/PERIOD;
        return k<TOTAL_BITS && (master.b[k/8]&(0x80u>>(k%8)));
    }
    return false;
}
void gpio_put(uint pin,bool value){if(pin==SPI_TX)tx_bit=value;step();}
uint32_t time_us_32(void){step();return tick;}
void gfx_draw_pattern(gfx_surface *s){(void)s;}
bool gfx_video_start(const gfx_surface *s){(void)s;return true;}
void gfx_video_refresh(const gfx_surface *s){(void)s;}
void gfx_execute(gfx_surface *s,const gfx_packet *req,gfx_packet *rsp){(void)s;(void)req;(void)rsp;}
static unsigned simulate(unsigned test,gfx_packet *rx){
    scenario=test;tick=captured=tx_bit=0;memset(&observed,0,sizeof observed);
    return receive_frame(&slave,rx);
}
int main(void){
    uint8_t data[]={0x12,0x34,0xa5,0x5a};
    gfx_packet rx;
    gfx_packet_make(&master,GFX_REQ,GFX_RECT,123,data,sizeof data);
    gfx_packet_make(&slave,GFX_RSP,GFX_OK,122,data,sizeof data);
    assert(simulate(GOOD,&rx)==LINK_GOOD);
    assert(link_bits==TOTAL_BITS && captured==TOTAL_BITS);
    assert(!memcmp(&rx,&master,sizeof rx));
    assert(!memcmp(&observed,&slave,sizeof slave));
    assert(simulate(SHORT,&rx)==EARLY_CS && link_bits==13);
    assert(simulate(NO_CLOCK,&rx)==CLOCK_RISE_TIMEOUT && link_bits==0);
    assert(simulate(STUCK_HIGH,&rx)==CLOCK_FALL_TIMEOUT && link_bits==1);
    assert(simulate(EXTRA,&rx)==EXTRA_CLOCK && link_bits==TOTAL_BITS);
    assert(simulate(STUCK_CS,&rx)==CS_RELEASE_TIMEOUT && link_bits==TOTAL_BITS);
    assert(simulate(GOOD,&rx)==LINK_GOOD && !memcmp(&rx,&master,sizeof rx));
    puts("PASS: software SPI full-duplex 32 bytes, short CS, missing/stuck clock, extra clock, stuck CS, recovery");
    return 0;
}
