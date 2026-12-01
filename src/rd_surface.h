#ifndef RD_SURFACE_H
#define RD_SURFACE_H
#include "gba.h"
#include "car.h"
#ifdef WITH_RD_SOURCE
extern s32 rd_current_slot;
static inline s32 rd_slot(void){return rd_current_slot;}
extern u8 rd_practice;
#ifdef WITH_RD_MODELS
extern u8 rd_scene_enabled,rd_vehicle_kind;
const char *rd_vehicle_name(void);
// Q8 uniformly scaled source coordinates and precomputed chassis binding.
typedef struct {s16 p[3],offset[3];u16 weight;u8 a,b;s8 wheel;u8 rim;} RdSkinVertex;
extern u8 rd_traffic_active_count,rd_traffic_chase;
void rd_traffic_begin(s32 slot,s32 arcade);
void rd_traffic_step(s32 slot,const Car *player);
void rd_traffic_draw(s32 slot);
void rd_traffic_draw_after_world(s32 slot);
#ifdef WITH_RD_PITCH_CULL
s32 rd_camera_fraction(s32 slot,const Vec3 *from,const Vec3 *to);
#endif
#ifdef WITH_PRESENTATION
#define RD_REPLAY_ACTORS 4
typedef struct {s16 x,y,z,yaw,pitch,bank;u8 model,id;} RdReplayActor;
u8 rd_replay_signal(void);
void rd_replay_set_signal(s32 model);
void rd_replay_capture(const Car *c,RdReplayActor *out);
void rd_replay_draw(const RdReplayActor *actors);
#endif
void rd_player_draw(const Car *c,const s32 *matrix);
#ifdef WITH_RD_SCALE_PRECISION
// Convert legacy 5/4 player-model coordinates into the half-scale road world.
// Signed nearest-integer rounding, symmetric around zero.
static inline s32 rd_native_player_scale(s32 value){return value<0?-((-value*2+2)/5):(value*2+2)/5;}
#ifdef WITH_RD_NATIVE_SKIN_OFFSETS
// Return the ROM-resident exact offsets only for the original model and
// its actual calibrated hub pivots; all other callers keep the old path.
const s16 (*rd_native_skin_offsets_for(const RdSkinVertex *v,s32 count,s32 kind,
                                      const s32 delta[4][3]))[3];
#endif
s32 rd_wheel_phase_coeff(s32 wheel);
// Q8 offset from the stock physical hub to the model tread pivot; return radius.
s32 rd_wheel_geometry(s32 kind,s32 wheel,s32 offset[3]);
#endif
void sb_rd_project(const Car *c,const RdSkinVertex *v,s32 count,const s16 pivot[4][3]);
#endif
s32 rd_ground_height(s32 slot,s32 x,s32 z);
s32 rd_gate_contains(s32 slot,s32 x,s32 y,s32 z);
void rd_spawn(s32 slot,s32 *x,s32 *y,s32 *z,s32 *heading);
void rd_spawn_q8(s32 slot,s32 *x,s32 *y,s32 *z,s32 *heading);
// Sphere sweep from previous to current position, all Q8. Contact normal Q14,
// penetration Q8. Both faces can collide; only the road's driving side grips.
s32 rd_contact(s32 slot,const s32 *pos,const s32 *prev,s32 radius,s32 *n,s32 *pen,s32 *driving);
s32 rd_world_contact(s32 slot,const s32 *pos,const s32 *prev,s32 radius,s32 *n,s32 *pen,s32 *driving);
void rd_draw(s32 slot,s32 x,s32 z);
void rd_map(s32 slot,volatile u16 *page,s32 x0,s32 y0,s32 w,s32 h,u8 color,u8 dot_color);
#else
#define rd_slot() (-1)
#endif
#endif
