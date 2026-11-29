#ifndef VRD32X_AI_NATIVE_H
#define VRD32X_AI_NATIVE_H
#include "gba.h"
// Original 68000 A5D4..A602 speed adjustment. Operands are native signed
// words, not GBA world distances or Q8 speeds. Caller selects a threat.
static inline s32 vrd_native_speed_delta(s32 distance,s32 lateral,s32 self,s32 target){
    s32 delta=target-self;
    if(delta>=0||distance>480||distance<=64||lateral>48||lateral<-48||self<=100)return 0;
    return (s16)(u16)(delta*(1<<((480-distance)>>6)));
}
// Original A514..A558 normal Formula steering term, before heading
// reconciliation in A55C. Sign follows original source lateral convention.
static inline s32 vrd_native_steer_delta(s32 distance,s32 lateral,s32 self,s32 target){
    if(distance>=320||(distance>160&&self>target)||lateral>=64||lateral<=-64)return 0;
    s32 d=64-(lateral<0?-lateral:lateral);
    return (lateral<0?-d:d)*6;
}
// $A55C..A580: reconcile the target headings when both vehicles are
// close and converging. Preserve the 68000 signed-word subtraction,
// negation and arithmetic right shift, including 0x8000 wraparound.
static inline s32 vrd_native_heading_delta(s32 distance,s32 lateral,u16 self,u16 target){
    if(distance>=112)return 0;
    s32 delta=(s16)(u16)(target-self);
    s32 adjusted=lateral<0?delta:(s16)(u16)(-delta);
    if(adjusted<0||adjusted>=0x1800)return 0;
    return delta>>1;
}
// Original CD4C initializes A4/A6 counters 0/2, incrementing modulo 16.
static inline s32 vrd_native_link(s32 rival,s32 secondary){return (rival+2*secondary)&15;}
#endif
