#ifndef VR_CHEATS_H
#define VR_CHEATS_H
#include "gba.h"
#ifdef WITH_GENESIS_CHEATS
/* Session-only menu selections. Original Game Genie strings are labels for
 * bounded No Tracin' gameplay equivalents, never raw Genesis memory writes. */
enum { VC_EASY, VC_NORMAL, VC_HARD, VC_CP_EARLY, VC_CP_EXPERT,
       VC_RESPONSE, VC_LAPS, VC_CLOCK, VC_FINISH, VC_GROUPS };
typedef struct { const char *label; u8 value; } VrCheatChoice;
typedef struct { const char *name; const VrCheatChoice *choices; u8 count; } VrCheatGroup;
extern const VrCheatGroup vr_cheat_groups[VC_GROUPS];
extern u8 vr_cheat_selection[VC_GROUPS];
extern u8 vr_cheat_unlocked;
/* Effective values captured once per arcade race, not changed by menu edits. */
typedef struct { u8 start, checkpoint, response, laps, freeze, first; } VrCheatRun;
extern VrCheatRun vr_cheat_run;
void vr_cheat_begin(s32 track, s32 mode);
void vr_cheat_end(void);
void vr_cheat_reset(void);
s32 vr_cheat_select(s32 group, s32 choice);
s32 vr_cheat_unlock_step(s32 state, u16 pressed);
s32 vr_cheat_response(s32 base, s32 maximum);
static inline s32 vr_cheat_active(void) {
    return vr_cheat_run.start || vr_cheat_run.checkpoint || vr_cheat_run.response ||
           vr_cheat_run.laps || vr_cheat_run.freeze || vr_cheat_run.first;
}
static inline s32 vr_cheat_laps(s32 original){return vr_cheat_run.laps?vr_cheat_run.laps:original;}
static inline s32 vr_cheat_start(s32 original){return vr_cheat_run.start?vr_cheat_run.start*60:original;}
static inline s32 vr_cheat_tick(s32 clock){return clock>0&&!vr_cheat_run.freeze?clock-1:clock;}
static inline s32 vr_cheat_award(s32 clock,s32 original){
    if(vr_cheat_run.freeze)return clock;
    return clock+(vr_cheat_run.checkpoint?vr_cheat_run.checkpoint*60:original);
}
#else
#define vr_cheat_active() 0
#define vr_cheat_laps(v) (v)
#define vr_cheat_start(v) (v)
#define vr_cheat_tick(v) ((v)>0?(v)-1:(v))
#define vr_cheat_award(clock,v) ((clock)+(v))
#endif
#endif
