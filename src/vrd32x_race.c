#include "vrd32x_race.h"
#include "vrd32x_race_data.h"
const VrdRaceGate *vrd32x_race_gate(s32 slot,s32 gate)
{
    if((u32)slot>=5 || (u32)gate>=3)return 0;
    return &native_race_gates[slot][gate];
}
static s32 ab(s32 a){return a<0?-a:a;}
s32 vrd32x_gate_cross(const VrdRaceGate *g,s32 x0,s32 y0,s32 z0,s32 x1,s32 y1,s32 z1,s32 *num,s32 *den)
{
    if(!g)return 0;
    // Reject teleports and remote coordinates before Q14 multiplication.
    // Coordinates in Q8; 128 world units/step exceeds legal road speeds.
    if(ab(x1-x0)>32768 || ab(y1-y0)>32768 || ab(z1-z0)>32768)return 0;
    x0-=g->x2*128; x1-=g->x2*128; z0-=g->z2*128; z1-=g->z2*128;
    if(ab(x0)>131072||ab(z0)>131072||ab(x1)>131072||ab(z1)>131072)return 0;
    // Reduce Q8 to Q4 before projection, retaining 1/16-unit precision;
    // bounded products fit signed 32-bit, no per-frame 64-bit divides.
    x0>>=4;x1>>=4;z0>>=4;z1>>=4;
    s32 a=(x0*g->nx+z0*g->nz)>>14, b=(x1*g->nx+z1*g->nz)>>14;
    if(a>=0||b<0||b<=a)return 0;
    s32 n=-a,d=b-a;
    s32 l0=(x0*g->nz-z0*g->nx)>>14,l1=(x1*g->nz-z1*g->nx)>>14;
    s32 lateral=l0+(l1-l0)*n/d;
    s32 yh=(y0>>4)+((y1>>4)-(y0>>4))*n/d;
    if(ab(lateral)>g->half_span*16 || ab(yh-g->y*16)>40*16)return 0;
    if(num)*num=n;if(den)*den=d;
    return 1;
}

#ifdef WITH_VRD_PIT_START
#include "vrd32x_study.h"
#include "world.h"
#include "vrd32x_pit_data.h"
#ifdef WITH_VRD_PIT_CREW
#include "vrd32x_pit_crew.h"
#endif
static s32 pit_validate(s32 slot,const s32 *p,s32 *x,s32 *z,s32 *y,s32 *heading)
{
    s32 h=vrd32x_road_height_near(slot,p[0],p[1],p[2]);
    if(h<0 || ab(h-p[2])>4*256)return 0;
    for(s32 dz=-20;dz<=20;dz+=20)for(s32 dx=-16;dx<=16;dx+=16){
        s32 sample=vrd32x_road_height_near(slot,p[0]+dx,p[1]+dz,h);
        if(sample<0 || ab(sample-h)>4*256 || vrd32x_study_surface(slot,p[0]+dx,p[1]+dz)!=SURF_ROAD)return 0;
    }
    *x=p[0];*z=p[1];*y=h;*heading=p[3];return 1;
}
s32 vrd32x_pit_pose(s32 slot,s32 *x,s32 *z,s32 *y,s32 *heading){
    if((u32)slot>=5)return 0;
#ifdef WITH_VRD_PIT_CREW
    const s32 *p=vrd32x_pit_exact_pose(slot);
    if(p && pit_validate(slot,p,x,z,y,heading))return 1;
#endif
    return pit_validate(slot,source_pit_poses[slot],x,z,y,heading);
}
#endif
