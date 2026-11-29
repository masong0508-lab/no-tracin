#ifndef PRESENT_FPS_H
#define PRESENT_FPS_H
#include "gba.h"
/* The GBA timer runs at the master CPU clock. Count actual page-flip
 * intervals, not physics steps, attempted draws, or VBlank interrupts. */
#define FPS_CLOCK_HZ 16777216u
typedef struct {u32 start,intervals;u16 tenths;u8 started,valid;} FpsMeter;
static inline void fps_meter_reset(FpsMeter *m){m->started=0;m->valid=0;m->intervals=0;}
static inline void fps_meter_record(FpsMeter *m,u32 now){
    if(!m->started){m->start=now;m->started=1;m->intervals=0;return;}
    u32 elapsed=now-m->start; /* safe across one 32-bit timer rollover */
    ++m->intervals;
    if(elapsed>=FPS_CLOCK_HZ){
        /* Scale by 1024 before dividing: sub-0.007% time quantization
         * and no 64-bit divide on ARM7. Physical refresh is <60 Hz. */
        u32 denom=elapsed>>10;
        if(m->intervals<=255){u32 result=(m->intervals*163840u+denom/2)/denom;m->tenths=(u16)result;m->valid=result<=600;}
        else m->valid=0;
        m->start=now;m->intervals=0;
    }else if(m->intervals>255){fps_meter_reset(m);}
}
#endif
