/* Original counter cadence versus GBA per-tick simulation. */
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include "rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
s32 isin(s32 a){return (s32)round(sin((a&1023)*6.283185307179586/1024)*16384);}
s32 icos(s32 a){return isin(a+256);}
int main(void){
    rd_scene_enabled=1;rd_practice=0;
    for(int slot=0;slot<3;slot++){
        rd_traffic_begin(slot,1);rd_traffic_active_count=1;
        RdTrafficState *s=rd_traffic_state;
        s->section=0;s->phase=0;s->direction=1;s->lane=1;s->route=slot?slot+1:0;s->counter=24;s->limit=24;s->inc=0;
        rd_traffic_pose(s);
        s32 x=s->x,z=s->z;int moved=0;for(int i=0;i<12;i++){
            s32 px=s->x,pz=s->z;rd_traffic_step(slot,0);moved+=s->x!=px||s->z!=pz;
        }
        printf("map %d phase after 12 ticks: %d; moved on %d ticks; delta %d,%d Q8\n",slot,s->phase,moved,s->x-x,s->z-z);fflush(stdout);
        assert(s->phase==24 && moved==4);
    }
    return 0;
}
