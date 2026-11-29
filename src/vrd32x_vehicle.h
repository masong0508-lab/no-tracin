#ifndef VRD32X_VEHICLE_H
#define VRD32X_VEHICLE_H
#include "gba.h"
// Source-only car geometry, optional owner-private renderer.
void vrd32x_vehicle_palette(s32 slot,u16 paint);
void vrd32x_vehicle_paint(u16 paint);
void vrd32x_vehicle_draw(s32 slot,s32 x,s32 y,s32 z,const s32 *m,s32 rival,s32 depth);
// Q8 world translation for native-scale models; legacy entry remains in integer units.
void vrd32x_vehicle_draw_animated_q8(s32 slot,s32 x,s32 y,s32 z,const s32 *m,s32 rival,s32 depth,s32 steer,s32 phase);
void vrd32x_vehicle_draw_animated(s32 slot,s32 x,s32 y,s32 z,const s32 *m,s32 rival,s32 depth,s32 steer,s32 phase);
#ifdef WITH_VRD_RACE_GARAGE
extern u8 g_vrd_race_vehicle;
const char *vrd32x_race_vehicle_name(void);
const s8 *vrd32x_race_footprint(void);
const s16 (*vrd32x_race_hull(s32 *n,s32 *height))[2];
u32 vrd32x_wheels_advance(u32 phase,s32 kind,s32 forward);
#ifdef WITH_VRD_NATIVE_SCALE
void vrd32x_set_native_scale(s32 enabled);
s32 vrd32x_native_scale(void);
// Body AABB and four wheel centres/radii in world Q8 from the native model.
void vrd32x_native_rig(s32 kind,s32 bounds[2][3],s32 hubs[4][4]);
u32 vrd32x_race_wheels_advance(u32 phase,s32 kind,s32 forward);
s32 vrd32x_native_contact(s32 dx,s32 dz,s32 ah,s32 bh,s32 *nx,s32 *nz);
s32 vrd32x_native_contact_q8(s32 dx,s32 dz,s32 ah,s32 bh,s32 *nx,s32 *nz);
#endif
#endif
#ifdef WITH_VRD_STUNT_GARAGE
enum { STUNT_ORIGINAL, STUNT_FORMULA, STUNT_STOCK, STUNT_PROTOTYPE, STUNT_VEHICLE_COUNT };
extern u8 g_stunt_vehicle;
extern u8 stunt_fog1[48];
void vrd32x_stunt_palette(s32 kind);
void vrd32x_stunt_draw(s32 kind,s32 x,s32 y,s32 z,const s32 *m,s32 steer,s32 phase);
void r_stunt_vehicle_palette(s32 kind);
#endif
#endif
