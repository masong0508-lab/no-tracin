#ifndef RD_CLASSIC_H
#define RD_CLASSIC_H
#include "gba.h"
/* Supported, automatic, no-clutch drivetrain branch of the Genesis donor.
 * The GBA node/contact adapter owns actual positions, not this state. */
typedef struct { s32 demand, rpm, gear, steering; } RdClassicState;
/* Native numerical drivetrain branch: input/output speed in donor units,
 * including original automatic/manual gearbox, clutch and unsupported flags.
 * Manual gear selection and contact mapping are outside this arithmetic block. */
s32 rd_classic_native_step(RdClassicState *s,s32 kind,s32 actual,s32 gas,s32 brake,s32 supported,s32 pitch_sin,s32 yaw_difference,s32 drag_shift,s32 automatic,s32 clutch,s32 *turn_force);
void rd_classic_reset(RdClassicState *s,s32 actual);
s32 rd_classic_steer_raw(s32 raw,s32 left,s32 right);
s32 rd_classic_turn_step(s32 raw,s32 actual);
/* Physical wheel-lock adapter uses the same brake priority as the drivetrain. */
s32 rd_classic_contact_turn(s32 raw,s32 actual,s32 gas,s32 brake);
/* Symmetric digital contact control for the adapted Deluxe chassis only. */
s32 rd_classic_balanced_turn(s32 raw,s32 gas,s32 brake);
s32 rd_classic_native_turn(s32 raw,s32 actual,s32 gas,s32 automatic,s32 clutch,s32 assist,s32 bank,s32 turn_force);
s32 rd_classic_drivetrain(RdClassicState *s,s32 kind,s32 actual,s32 gas,s32 brake,s32 supported,s32 pitch_sin,s32 yaw_difference,s32 drag_shift);
s32 rd_classic_contact_step(RdClassicState *s,s32 kind,s32 actual,s32 gas,s32 brake,s32 supported,s32 pitch_sin,s32 yaw_difference);
void rd_classic_native_displacement(s32 speed,s32 pitch,s32 yaw,s32 out[3]);
/* True combined-slip circle for Newton, with conservative rounding. */
s32 rd_newton_limit(s32 *jt,s32 *jl,s32 lim);
#endif
