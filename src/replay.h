#ifndef NT_REPLAY_H
#define NT_REPLAY_H
#include "car.h"
#ifdef WITH_PRESENTATION
#include "rd_surface.h"
#endif
#ifdef WITH_PRESENTATION
/* A bounded, RAM-only replay log. Circuit and Airborne modes borrow the
 * Stunt City lap scratch buffer, never the best ghost or saved records. */
typedef struct {
    s32 x,y,z;
    s16 vx,vy,vz,pitch,roll,steer,bob;
    u16 heading,rpm,keys;
    u32 wheel;
    u8 mode,gear,signal,reserved;
} ReplayPose;
typedef struct {ReplayPose p;
#ifdef WITH_RD_MODELS
    RdReplayActor actors[RD_REPLAY_ACTORS];
#endif
} ReplayRoadFrame;
u32 replay_car_stride(void);
void replay_begin(u32 stride);
void replay_begin_session(u32 stride);
u32 replay_time(s32 index);
s32 replay_index_at(u32 time);
void replay_push(const void *frame);
s32 replay_count(void);
s32 replay_read(s32 i,void *frame);
void replay_record_car(const Car *c,u16 keys);
void replay_restore_car(const ReplayPose *p,Car *c);
/* Controls for a non-destructive viewer; time uses recorded ticks, not the
 * renderer's frame rate. 30 samples/s, playback half/normal/fast. */
typedef struct {s32 pos,view,speed,paused;u32 clock;u16 prev;u8 frac,hold_end;u32 time,adjust_clock;s16 azimuth,elevation,zoom;u8 sub,modifier;} ReplayCursor;
s32 replay_mix(s32 a,s32 b,u32 frac);
s32 replay_angle(s32 a,s32 b,u32 frac,u32 period);
s32 replay_contiguous(s32 ax,s32 ay,s32 az,s32 bx,s32 by,s32 bz);
void replay_interpolate(ReplayRoadFrame *a,const ReplayRoadFrame *b,u32 frac);
void replay_interpolate_timed(ReplayRoadFrame *a,const ReplayRoadFrame *b,u32 frac,u32 span);
void replay_cursor_init(ReplayCursor *c,s32 start,s32 view,u32 now,u16 keys);
s32 replay_cursor_step(ReplayCursor *c,u32 now,u16 keys);
void replay_hud(const ReplayCursor *c,const char *label,s32 speed,s32 controls);
#endif
#endif
