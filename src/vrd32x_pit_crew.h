#ifndef VRD32X_PIT_CREW_H
#define VRD32X_PIT_CREW_H
#include "gba.h"
#define VRD_PIT_COLORS 21
#define VRD_PIT_SOURCE_STEPS 120
#ifdef WITH_VRD_PIT_CREW
const s32 *vrd32x_pit_exact_pose(s32 slot);
void vrd32x_pit_palette(s32 slot,u16 saved[VRD_PIT_COLORS]);
void vrd32x_pit_palette_restore(const u16 saved[VRD_PIT_COLORS]);
void vrd32x_pit_crew_draw(s32 kind,s32 x,s32 y,s32 z,u32 source_step);
#endif
#endif
