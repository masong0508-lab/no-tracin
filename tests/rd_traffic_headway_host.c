/* Real source-model route following must yield before hitting a stopped car. */
#include <stdio.h>
#include <math.h>
#include <assert.h>
#include "../src/rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
s32 isin(s32 a){return (s32)round(sin((a&1023)*6.283185307179586/1024)*16384);}
s32 icos(s32 a){return isin(a+256);}
static void pair(void){
    rd_scene_enabled=1;rd_practice=0;rd_traffic_begin(0,1);rd_traffic_active_count=2;
    for(int i=0;i<2;i++){
        RdTrafficState s={0};s.route=0;s.section=0;s.phase=i?40:0;
        s.model=1;s.direction=1;s.lane=0;s.counter=i?0:20;s.limit=i?0:20;s.inc=1;
        rd_traffic_state[i]=s;rd_traffic_pose(rd_traffic_state+i);
    }
}
int main(void){
    pair();s32 start=rd_traffic_state[1].x-rd_traffic_state[0].x;
    assert(start>40*256);for(int i=0;i<3;i++)rd_traffic_step(0,0);
    s32 gap=rd_traffic_state[1].x-rd_traffic_state[0].x;
    printf("stopped leader separation: %d -> %d Q8 (minimum 40*256)\n",start,gap);
    int failed=gap<40*256;
    return failed;
}
