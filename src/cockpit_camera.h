#ifndef NT_COCKPIT_CAMERA_H
#define NT_COCKPIT_CAMERA_H
#include "car.h"
/* Match car_matrix: roll, pitch, yaw. The inverse view uses negative pitch,
 * then inverse roll. All angles are in the engine's 1024-turn units. */
static inline void cockpit_pose(Camera *cam,const Car *c,s32 up,s32 fwd,s32 shake_x,s32 shake_y){
    s32 h=c->heading>>6,p=c->pitch>>8,r=c->roll>>8;
    s32 x=(up*isin(r))>>14,y=(up*icos(r))>>14;
    s32 yy=(y*icos(p)+fwd*isin(p))>>14,z=(fwd*icos(p)-y*isin(p))>>14;
    cam->x=(c->x>>8)+((x*icos(h)+z*isin(h))>>14);
    cam->z=(c->z>>8)+((z*icos(h)-x*isin(h))>>14);
    cam->y=((c->y+c->bob+shake_y/2)>>8)+yy;
    cam->yaw=h;cam->pitch=-p+(shake_x>>9);cam->roll=r;
}
#endif
