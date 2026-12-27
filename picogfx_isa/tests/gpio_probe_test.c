#include <assert.h>
#define MOCK_PROBE_TEST 1
#define main probe_firmware_main
#include "../common/gpio_probe.c"
#undef main
static bool dirs[32],levels[32],pulls[32],initialized[32];
void gpio_init(uint pin){assert(pin<32);initialized[pin]=true;}
void gpio_set_dir(uint pin,bool out){assert(initialized[pin]);dirs[pin]=out;}
void gpio_put(uint pin,bool value){assert(initialized[pin]);levels[pin]=value;}
void gpio_pull_up(uint pin){assert(initialized[pin]&&!dirs[pin]);pulls[pin]=true;}
void gpio_pull_down(uint pin){assert(initialized[pin]&&!dirs[pin]);pulls[pin]=false;}
bool gpio_get(uint pin){return dirs[pin]?levels[pin]:pulls[pin];}
uint32_t time_us_32(void){return 0;}
int main(void){
    probe_init();
#ifdef PGFX_PROBE_DAUGHTER
    const unsigned expected[]={19,22,20,18,21};
    const unsigned outputs=2;
#else
    const unsigned expected[]={16,17,18,24,28};
    const unsigned outputs=3;
#endif
    for(unsigned i=0;i<PIN_COUNT;i++){
        assert(pins[i].pin==expected[i]);
        assert(dirs[pins[i].pin]==(i<outputs));
    }
    for(unsigned phase=0;phase<PHASE_COUNT;phase++){
        set_phase(phase);
        for(unsigned i=0;i<PIN_COUNT;i++){
            assert(dirs[pins[i].pin]==(i<outputs));
            assert(gpio_get(pins[i].pin)==(phase==i+1));
        }
    }
    set_phase(0);
    for(unsigned i=0;i<PIN_COUNT;i++)assert(!gpio_get(pins[i].pin));
    unsigned count=0;
    for(unsigned i=0;i<32;i++)count+=initialized[i];
    assert(count==PIN_COUNT);
    printf("PASS: %s GPIO phases, pin directions and pull states\n",PROBE_BOARD);
    return 0;
}
