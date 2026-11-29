/* Shared fixed-step timing. One normal tick is exactly one GBA video period.
 * Rendering and DMA audio never select the simulation interval. */
#ifndef SIM_CLOCK_H
#define SIM_CLOCK_H
#include "gba.h"
#define SIM_STEP_CYCLES 280896u
#define SIM_CATCHUP_LIMIT 10
static inline u32 sim_step_cycles(u32 speed, s32 slowmo) {
    u32 n = speed==1 ? SIM_STEP_CYCLES*10/13 : speed==2 ? SIM_STEP_CYCLES*4/3 : SIM_STEP_CYCLES;
    return slowmo ? n*3u : n;
}
/* Keep the remainder, discard only time in excess of the explicit overload
 * budget. Cap incoming elapsed before addition to avoid wrap on long stalls. */
static inline u32 sim_accumulate(u32 acc,u32 elapsed,u32 len) {
    u32 limit=SIM_CATCHUP_LIMIT*len;
    if(elapsed>limit) elapsed=limit+elapsed%len;
    return acc+elapsed;
}
static inline u32 sim_finish(u32 acc,u32 len,s32 steps) {
    return steps==SIM_CATCHUP_LIMIT && acc>=len ? acc%len : acc;
}
/* A presentation cap never changes simulation time or input polling. */
static inline u32 sim_render_period(s32 legacy,s32 rd){return legacy?SIM_STEP_CYCLES*(rd?12u:5u):0;}
static inline s32 sim_render_due(u32 now,u32 last,u32 period){return !period || now-last>=period;}
#endif
