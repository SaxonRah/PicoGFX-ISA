/* SPDX-License-Identifier: GPL-2.0-or-later
 * Pictures of the 3D go to the monitor in daughter/video.c, while that shows the one before: no round may show parts of
 * two, none may be skipped, and the next one is drawn while one waits. A monitor of its own here, that takes the list of a
 * round when the last row of the round before is on its way, and a clock that moves when something is drawn or waited for. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "pico/stdlib.h"
#define tight_loop_contents() pass(0.5)
static void pass(double us);
#include "../daughter/video.c"
static double clock_now;
static unsigned next_list,from,row_at,seen,rounds,shown_at[60000];
static const double LINE=31.778;
static unsigned line_at(double t){return (unsigned)(t/LINE)%525;}
static void pass(double us){                /* the monitor reads on */
    for(double end=clock_now+us;clock_now<end;){
        double step=end-clock_now<2?end-clock_now:2;
        unsigned was=line_at(clock_now),is=line_at(clock_now+step);
        clock_now+=step;
        if(is==was)continue;
        if(is<480){
            const unsigned p=pictures[from][is/2*PGFX_W];
            if(!is){assert(p==seen||p==(unsigned)(uint16_t)(seen+1));if(p!=seen)shown_at[p]=(unsigned)clock_now;seen=p;rounds++;}
            assert(p==seen&&pictures[from][is/2*PGFX_W+PGFX_W-1]==seen);
            row_at=is;
        }else if(is==480)from=next_list;
    }
}
uint32_t time_us_32(void){return (uint32_t)clock_now;}
bool pgfx_video_dma_start(const gfx_out *a,const gfx_out *b){return a!=b;}
void pgfx_video_dma_show(unsigned p){next_list=p;}
unsigned pgfx_video_dma_from(void){return from;}
unsigned pgfx_video_dma_line(void){return line_at(clock_now);}
int main(void){
    static gfx_surface s;
    unsigned n=50000,late=0,hard=0;uint32_t last=0;
    srand(1);
    assert(gfx_video_start(&s)&&gfx_video_newest()==pictures[0]);
    for(unsigned k=1;k<=n;k++){
        const int even=k%4000>=2000;        /* 15 ms on average, now and then 30: a picture that is waiting makes up for it */
        pass(even?(k%8?12800:30000)+rand()%400:rand()%40000);
        gfx_out *to=gfx_video_back();
        const double each=rand()%2?6:2.5;
        for(unsigned y=0;y<PGFX_H;y++){for(unsigned x=0;x<PGFX_W;x++)to[y*PGFX_W+x]=(gfx_out)k;pass(each);}
        const uint32_t t=gfx_video_flip();
        assert(gfx_video_newest()==to);
        if(even&&k%4000>2010){hard++;late+=t-last>20000;}
        last=t;
        static uint32_t said[60000];said[k]=t;
        if(k>2&&shown_at[k-2])assert(abs((int)(shown_at[k-2]-said[k-2]))<120);
    }
    assert(late*100<hard*3);
    printf("PASS: %u pictures in %u rounds of the monitor, none torn or skipped, %u of %u late if one in 8 takes 30 ms and the others 13\n",n,rounds,late,hard);
    return 0;
}
