/* Real collision kernel: a moving AI car must not pass through a stopped car. */
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "../src/rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
s32 isin(s32 a){return (s32)round(sin((a&1023)*6.283185307179586/1024)*16384);}
s32 icos(s32 a){return isin(a+256);}
#ifndef RD_TRAFFIC_RELATIVE_AVAILABLE
static s32 rd_traffic_delta[12][3];
static void rd_traffic_invalidate(void){}
static s32 rd_traffic_contact_cached(s32 slot,const s32 *p,const s32 *pr,s32 radius,s32*n,s32*pen){return rd_traffic_contact(slot,p,pr,radius,n,pen);}
#endif
static u32 rng=0x14b45bff;
static s32 rnd(s32 n){rng=rng*1664525u+1013904223u;return (rng>>8)%(u32)n;}
int main(void){
    rd_scene_enabled=1;rd_practice=0;rd_traffic_begin(0,1);rd_traffic_active_count=1;
    RdTrafficState*s=rd_traffic_state; s->x=1040*256;s->y=100*256;s->z=1000*256;s->sn=0;s->cs=16384;
    const RdTrafficModel*m=rd_traffic_models+s->model-1;
    rd_traffic_delta[0][0]=80*256;rd_traffic_delta[0][1]=rd_traffic_delta[0][2]=0;rd_traffic_invalidate();
    s32 p[3]={1000*256,s->y+(m->bounds[1]+m->bounds[4])*64,s->z},n[3],pen=0;
    int hit=rd_traffic_contact_cached(0,p,p,7*256,n,&pen);
    printf("moving car across stationary player: hit=%d, penetration=%d\n",hit,pen);
    int failure=!(hit&&pen>0&&n[0]==16384&&n[1]==0&&n[2]==0);
    p[1]+=100*256;pen=0;assert(!rd_traffic_contact_cached(0,p,p,7*256,n,&pen));
    p[1]-=100*256;p[2]+=100*256;pen=0;assert(!rd_traffic_contact_cached(0,p,p,7*256,n,&pen));
    rd_traffic_begin(0,1);unsigned queries=0;
    for(int tick=0;tick<90;tick++){
        rd_traffic_step(0,0);
        for(int i=0;i<12;i++)for(int j=0;j<40;j++){
            s32 q[3],pr[3],n0[3]={0},n1[3]={0},d0=0,d1=0;
            s32 range=j%3?60*256:300*256;
            for(int k=0;k<3;k++){q[k]=(&rd_traffic_state[i].x)[k]+rnd(range*2+1)-range;pr[k]=q[k]+rnd(range+1)-range/2;}
            s32 r=(4+rnd(7))*256;
            int h0=rd_traffic_contact(0,q,pr,r,n0,&d0),h1=rd_traffic_contact_cached(0,q,pr,r,n1,&d1);
            assert(h0==h1&&d0==d1);if(h0)for(int k=0;k<3;k++)assert(n0[k]==n1[k]);queries++;
        }
    }
    printf("%u equivalent cached/full traffic queries\n",queries);return failure;
}
