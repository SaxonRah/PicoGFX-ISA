/* SPDX-License-Identifier: GPL-2.0-or-later
 * The camera's way through PGROOM.DAT, for tools/pgroom.c and the tests. */
#ifndef PGFX_TOUR_H
#define PGFX_TOUR_H
#include <math.h>
#define TOUR_SECONDS 20.0
#define TOUR_RING 6      /* objects of the scene that move */
#define TOUR_CRATE 7
#define TOUR_TURN 6.283185307179586
static long tour_pos(double v){return (long)floor(v*65536+0.5);}
static unsigned short tour_angle(double turns){return (unsigned short)(long)floor((turns-floor(turns))*65535.0);}
/* t: seconds. Position, then yaw and pitch. */
static void tour_camera(double t,long *pos,unsigned short *yaw,unsigned short *pitch){
    double a=t/TOUR_SECONDS*TOUR_TURN,r=4.3+0.7*sin(3*a),h=1.7+0.5*sin(2*a);
    pos[0]=tour_pos(r*sin(a));pos[1]=tour_pos(h);pos[2]=tour_pos(r*cos(a));
    *yaw=tour_angle(a/TOUR_TURN+0.5+0.09*sin(2*a+1));
    *pitch=tour_angle(-0.02+0.03*sin(a));
}
static void tour_ring(double t,long *pos,unsigned short *yaw,unsigned short *pitch){
    pos[0]=pos[2]=0;pos[1]=tour_pos(1.7);*yaw=tour_angle(t*0.13);*pitch=tour_angle(t*0.09);
}
static void tour_crate(double t,long *pos,unsigned short *yaw,unsigned short *pitch){
    double a=t*0.8;
    pos[0]=tour_pos(3.2*sin(a));pos[1]=tour_pos(1.7+0.3*sin(2*a));pos[2]=tour_pos(3.2*sin(a)*cos(a*0.31));
    *yaw=tour_angle(t*0.21);*pitch=tour_angle(t*0.17);
}
#endif
