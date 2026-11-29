#ifndef VRD32X_ROUTE_CACHE_H
#define VRD32X_ROUTE_CACHE_H
#include "track.h"
#ifdef WITH_VRD_SH2_ROUTE_CACHE
// Derived, immutable cache of the existing route calculation. Every value
// is checked against the uncached implementation in the owner host suite.
typedef struct {s16 x,z,rx,rz;u16 heading,seg;s32 y,ref;s16 lane[4];} VrdFastPose;
extern const VrdFastPose *const vrd_fast_routes[5];
static inline __attribute__((always_inline)) const VrdFastPose *vrd_fast_pose(s32 slot,s32 d){
    const s32 lap=g_track->lap;
    while(d<0)d+=lap;while(d>=lap)d-=lap;
    return &vrd_fast_routes[slot][d];
}
static inline __attribute__((always_inline)) void vrd_fast_apply(const VrdFastPose *p,s32 lat,s32 *x,s32 *z,s32 *y,s32 *h,s32 *hint){
    *x=p->x+((p->rx*lat)>>14);*z=p->z+((p->rz*lat)>>14);*y=p->y;*h=p->heading;
    if(hint)*hint=p->seg;
}
#endif
#endif
