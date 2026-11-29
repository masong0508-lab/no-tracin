#ifndef VRD32X_STUDY_H
#define VRD32X_STUDY_H
#include "gba.h"
// Read-only, locally generated 32X road study. Not original course meshes or
// authentic routes; no donor content exists in the public source tree.
// Select the native elevation layer nearest the actual player: Highland's
// original 68000 alternate overpass passes ABOVE its independent underpass.
// A source plane may exist on both levels at the same X/Z coordinate.
void vrd32x_study_set_height_reference(s32 world_height_q8);
s32 vrd32x_study_slot(void);  // -1 unless an optional 32X study is selected
s32 vrd32x_study_height(s32 slot, s32 x, s32 z);  // Q8
// Native road height in Q8, zero outside the road, using the caller's deck reference.
s32 vrd32x_study_height_at_reference(s32 slot,s32 x,s32 z,s32 ref_q8);
#ifdef WITH_VRD_SH2_SCENE
s32 vrd32x_road_height_near(s32 slot,s32 x,s32 z,s32 ref_q8); // -1 outside native road
void vrd32x_road_gradient_near(s32 slot,s32 x,s32 z,s32 ref_q8,s32 *gx,s32 *gz);
s32 vrd32x_visual_ground(s32 slot,s32 x,s32 z);
s32 vrd32x_study_height_near(s32 slot,s32 x,s32 z,s32 ref_q8);
#endif
s32 vrd32x_study_surface(s32 slot, s32 x, s32 z);
s32 vrd32x_study_ground_plane(s32 slot,s32 x,s32 z,s32 r,s32 *h,s32 *gx,s32 *gz);
void vrd32x_study_draw(s32 slot,s32 focus_x,s32 focus_z,s32 frame);
void vrd32x_study_map(volatile u16 *page,s32 slot,s32 x0,s32 y0,s32 w,s32 h,u8 color);
// Animated source-ordered main-road location only: NOT a Sega start/finish.
void vrd32x_study_map_marker(volatile u16 *page,s32 slot,s32 x0,s32 y0,s32 w,s32 h,s32 road_x,s32 road_z,u8 color);
#endif
