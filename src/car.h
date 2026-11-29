// Car physics for No Tracin'. One step = 1/60 s; positions and speeds are Q8.
#ifndef CAR_H
#define CAR_H

#include "gba.h"

enum { CAR_GROUND, CAR_AIR, CAR_LOOP, CAR_CRASH };
enum { EV_NONE, EV_JUMP, EV_LOOP, EV_CRASH, EV_SPLASH, EV_BIG_LANDING, EV_FELL };

typedef struct {
    s32 x, y, z;           // position, Q8 world units
    s32 vx, vy, vz;        // velocity, Q8 units per step
    s32 heading;           // 65536 per turn, 0 = +z, increasing turns right
    s32 steer;             // front wheel angle, 1024 units per turn
    s32 pitch, roll;       // body angles, Q8 of 1024-unit angles (nose up / right side down)
    s32 pitch_v, roll_v;
    s32 bob, bob_v;        // suspension travel, Q8 units
    s32 mode, timer;
    s32 loop_s, loop_v;    // distance and speed along the loop, Q8
    s32 air_steps, launch_x, launch_z;
    s32 spin_p, spin_r, spin_h;
    s32 safe_x, safe_z, safe_heading, safe_timer;
    // Q8 native road level at last supported recovery pose. Needed at the
    // 32X Highland overpass where two original surfaces share the same X/Z.
    // Runtime-only: Car is not part of the SRAM save format.
    s32 safe_y;
    s32 skid, crash_kind;
    s32 event, event_a, event_b;
    s32 rpm, gear, shift_timer;  // automatic gearbox (gear 0 = reverse)
    s32 hit;                // wall impact speed this step, 0 if none
    s32 landed;             // landing impact this step, 0 if none
    s32 spin;               // rear wheels spinning on a hard launch
    s32 throttle;           // gas held this step
    s32 boost;              // nitro firing (set by the game before car_step)
    s32 air_pv, air_rv, air_hv;          // trick spin rates in the air
    s32 trick_p, trick_r, trick_h;       // rotation done this jump: flips, rolls, spins
    s32 event_c, event_d, event_e;       // tricks landed: flips, rolls, spins
    s32 fly_v;              // airspeed with the fly cheat
    s32 yaw_v;              // yaw rate, so the body takes a moment to turn in
    s32 load;               // tyre load, 256 = resting (light over crests)
#ifdef WITH_VRD_SH2_SCENE
    s32 road_blocked;        // native-road boundary contact this step
    s32 wheel_phase;         // render-only; packed front/rear Q6 in race garage (same save size)
#endif
} Car;

// Playable handling profiles. HARD/RACE STYLE are independent original-code
// recreations, NOT extracted Atari Hard Drivin'/Race Drivin' routines.
enum {
    CAR_PHYS_SOFT_BODY, CAR_PHYS_ARCADE,
    CAR_PHYS_HARD_STYLE, CAR_PHYS_RACE_STYLE,
    CAR_PHYS_COUNT
};
extern s32 car_physics_profile;

// Vertical motion/stunt dynamics independent of steering or tyre handling.
// NEWTON is a new GBA-native model, not copied from Atari cartridge code.
enum { CAR_MOTION_ORIGINAL, CAR_MOTION_NEWTON,
#ifdef WITH_RD_CLASSIC
       CAR_MOTION_RD_CLASSIC,
#endif
       CAR_MOTION_COUNT };
extern s32 car_motion_profile;

// Tunables the options menu changes.
extern s32 car_g, car_grip, car_power, car_crashes;
extern s32 cheat_fly, cheat_hop, cheat_glitch;

void car_reset(Car *c, s32 x, s32 z, s32 heading);
#ifdef WITH_RD_SOURCE
void car_rd_reset(Car *c);
#endif
void car_respawn(Car *c);
void car_step(Car *c, u16 keys);
#ifdef WITH_VRD_SH2_SCENE
s32 car_source_boundary(Car *c,s32 oldx,s32 oldy,s32 oldz,s32 oldmode);
#endif
void car_draw(const Car *c, s32 ghost);
// Same Euler convention as the renderer. Inline so host-only physics
// harnesses can reconstruct the car without linking renderer functions.
static inline void car_pose_axes(const Car *c,s32 *m) {
    s32 ch=icos(c->heading>>6),sh=isin(c->heading>>6),cp=icos(c->pitch>>8),sp=isin(c->pitch>>8),cr=icos(c->roll>>8),sr=isin(c->roll>>8);
    for(s32 a=0;a<3;a++) {
        s32 x=a==0?16384:0,y=a==1?16384:0,z=a==2?16384:0,t;
        t=(x*cr+y*sr)>>14;y=(y*cr-x*sr)>>14;x=t;
        t=(y*cp+z*sp)>>14;z=(z*cp-y*sp)>>14;y=t;
        t=(x*ch+z*sh)>>14;z=(z*ch-x*sh)>>14;x=t;
        m[3*a]=x;m[3*a+1]=y;m[3*a+2]=z;
    }
}
#ifdef WITH_VRD_STUNT_GARAGE
void car_garage_preview(s32 kind,s32 heading);
#endif
// A CPU rival at (x, y, z) facing `heading` (65536 units), with pitch and roll
// in 1024-unit angles; `depth` picks the detail.
#if defined(WITH_VRD_SH2_VEHICLES) && defined(WITH_VRD_NATIVE_SCALE)
// Native opponents carry a fractional road height (Q8), X/Z remain integer.
void car_draw_native_rival(s32 x,s32 y,s32 z,s32 heading,s32 pitch,s32 roll,s32 color,s32 depth);
#endif
void car_draw_rival(s32 x, s32 y, s32 z, s32 heading, s32 pitch, s32 roll, s32 color, s32 depth);
s32  car_speed(const Car *c);   // Q8 units per step, always positive

#endif
