#ifndef VRD32X_RACE_H
#define VRD32X_RACE_H
#include "gba.h"
// Source geometry only; the scoring rules are No Tracin's own.
typedef struct {
    s16 x2,z2;       // exact half-unit location from the 68000 record
    s16 nx,nz;       // forward-facing source plane normal, Q14
    s16 y;           // calibrated road elevation at route/plane intersection
    u16 half_span;   // within the original posts, with a small clearance margin
    u16 d,relative_d;// ordered route distance and distance relative to start
} VrdRaceGate;
const VrdRaceGate *vrd32x_race_gate(s32 slot,s32 gate);
// Forward physical crossing, at road height and inside the source span.
// Outputs numerator/denominator of the crossing time within this step.
s32 vrd32x_gate_cross(const VrdRaceGate *g,s32 x0,s32 y0,s32 z0,s32 x1,s32 y1,s32 z1,s32 *num,s32 *den);
#ifdef WITH_VRD_PIT_START
s32 vrd32x_pit_pose(s32 slot,s32 *x,s32 *z,s32 *y,s32 *heading);
#endif
#endif
