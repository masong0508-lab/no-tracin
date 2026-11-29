#ifndef VRD32X_TIMING_H
#define VRD32X_TIMING_H
// NTSC donor pre-race/race states 0,4,8 require three display intervals.
// The SH2 can defer the final swap if busy; 20 Hz is the nominal cadence.
// Do not change the GBA 60 Hz simulation or its render scheduling.
#define VRD_SOURCE_TICKS_PER_STEP 3u
static inline u32 vrd_source_step(u32 ticks){return ticks/VRD_SOURCE_TICKS_PER_STEP;}
static inline u32 vrd_source_gate_frame(u32 step){return (step/2u)%6u;}
#endif
