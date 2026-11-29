#include <assert.h>
#include <stdio.h>
#include "present_fps.h"
static void cadence(u32 interval,u32 start,u32 expected){
    FpsMeter m={0};fps_meter_reset(&m);
    fps_meter_record(&m,start);assert(!m.valid);
    u32 now=start;
    do{now+=interval;fps_meter_record(&m,now);}while((u32)(now-start)<FPS_CLOCK_HZ);
    assert(m.valid&&m.tenths==expected);
    fps_meter_reset(&m);assert(!m.valid);
    fps_meter_record(&m,now+120u*FPS_CLOCK_HZ);assert(!m.valid); // pause excluded
    u32 n=now+120u*FPS_CLOCK_HZ;
    for(u32 i=0;i<61;i++){n+=280896u;fps_meter_record(&m,n);}
    assert(m.valid&&m.tenths==597);
}
int main(void){
    cadence(280896,0,597); // native 59.7275 Hz
    cadence(561792,0xff000000u,299); // 32-bit wrap
    cadence(842688,123456,199);
    cadence(1404480,0,119); // deliberate 5-VBlank style
    FpsMeter m={0};fps_meter_record(&m,7);
    // alternating one and three VBlank intervals, exact average over 30 presents
    u32 n=7;for(u32 i=0;i<30;i++){n+=(i&1?3:1)*280896;fps_meter_record(&m,n);}assert(m.valid&&m.tenths==299);
    fps_meter_reset(&m);fps_meter_record(&m,7);fps_meter_record(&m,7+2*FPS_CLOCK_HZ);assert(m.valid&&m.tenths==5);
    puts("PASS hardware-clock presentation counter: native, half, third, fifth, alternating, stall, wrap and reset");return 0;
}
