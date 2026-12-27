#ifndef MOCK_PICO_STDLIB_H
#define MOCK_PICO_STDLIB_H
#include <stdint.h>
#include <stdbool.h>
typedef unsigned uint;
typedef uint32_t absolute_time_t;
enum {GPIO_IN=0,GPIO_OUT=1};
uint32_t time_us_32(void);
bool gpio_get(uint pin);
void gpio_put(uint pin,bool value);
#ifdef MOCK_PROBE_TEST
void gpio_init(uint pin);
void gpio_set_dir(uint pin,bool out);
void gpio_pull_up(uint pin);
void gpio_pull_down(uint pin);
#else
static inline void gpio_init(uint pin){(void)pin;}
static inline void gpio_set_dir(uint pin,bool out){(void)pin;(void)out;}
static inline void gpio_pull_up(uint pin){(void)pin;}
static inline void gpio_pull_down(uint pin){(void)pin;}
#endif
static inline int getchar_timeout_us(uint32_t us){(void)us;return -1;}
static inline void tight_loop_contents(void){}
static inline void stdio_init_all(void){}
static inline void busy_wait_us_32(uint32_t us){(void)us;}
static inline void sleep_ms(uint32_t ms){(void)ms;}
static inline absolute_time_t make_timeout_time_ms(uint32_t ms){return time_us_32()+ms*1000;}
static inline bool time_reached(absolute_time_t t){return (int32_t)(time_us_32()-t)>=0;}
#endif
