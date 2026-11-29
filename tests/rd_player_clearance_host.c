/* Production traffic scheduler must leave room for the rendered/physical player. */
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "../src/rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
s32 isin(s32 a){return (s32)round(sin((a&1023)*6.283185307179586/1024)*16384);}
s32 icos(s32 a){return isin(a+256);}
static int counter(int kind,int lateral,int forward){
    rd_scene_enabled=1;rd_practice=0;rd_traffic_begin(0,1);rd_traffic_active_count=1;
    RdTrafficState *s=rd_traffic_state; s->model=1;s->route=0;s->section=0;s->phase=0;
    s->direction=1;s->lane=0;s->counter=20;s->limit=20;s->inc=1;
    s->x=1000*256;s->y=100*256;s->z=1000*256;s->sn=0;s->cs=16384;
    rd_vehicle_kind=kind;Car c={0};c.x=s->x+lateral*256;c.y=s->y;c.z=s->z+forward*256;c.heading=0;
    for(int k=0;k<3;k++)rd_traffic_step(0,&c);
    return s->counter;
}
int main(void){
    for(int i=0;i<4;i++){
        int center=counter(i,0,i<3?40:55),edge=counter(i,i<3?19:26,i<3?40:55),clear=counter(i,i<3?30:70,i<3?40:55);
        printf("model %d: center=%d edge=%d clear=%d\n",i,center,edge,clear);fflush(stdout);
        assert(center==0 && edge==0 && clear>0);
    }
    return 0;
}
