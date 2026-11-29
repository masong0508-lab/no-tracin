/* Reproduce wall masking and swept AI collision using the production kernel. */
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "../src/rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
s32 isin(s32 a){return (s32)round(sin((a&1023)*6.283185307179586/1024)*16384);}
s32 icos(s32 a){return isin(a+256);}
int main(void){
    rd_scene_enabled=1;rd_practice=0;rd_traffic_begin(0,1);
    // Isolate one actual source car at known pose; both endpoints are beyond
    // the rear/front faces. A real swept collision must still stop the sphere.
    rd_traffic_active_count=1;RdTrafficState *s=rd_traffic_state;
    s->x=1000*256;s->y=100*256;s->z=1000*256;s->sn=0;s->cs=16384;
    const RdTrafficModel *m=rd_traffic_models+s->model-1;
    s32 radius=7*256,back=m->bounds[2]*128-radius,front=m->bounds[5]*128+radius;
    s32 y=s->y+(m->bounds[1]+m->bounds[4])*64;
    s32 prev[3]={s->x,y,s->z+back-20*256},pos[3]={s->x,y,s->z+front+20*256},n[3],pen=0;
    int sweep=rd_traffic_contact(0,pos,prev,radius,n,&pen);
    printf("through-car collision: hit=%d penetration=%d\n",sweep,pen);
    int failed=!sweep||pen!=pos[2]-s->z-back||n[2]!=-16384;
    // The source triangle centroid witnesses from the previous release.
    for(int i=0;i<rd_solid_maps[1].count;i++)if(i==593||i==599){
        const RdTri*t=rd_solid_maps[1].t+i;s32 p[3],pr[3],dr;
        for(int k=0;k<3;k++){p[k]=(t->p[k]+t->p[3+k]+t->p[6+k])*256/3+(t->n[k]*5>>6);pr[k]=(t->p[k]+t->p[3+k]+t->p[6+k])*256/3+(t->n[k]*12>>6);}
        pen=0;int hit=rd_contact_core(rd_solid_maps+1,rd_solid_aux[1],p,pr,radius,n,&pen,&dr);
        printf("wall %d: hit=%d penetration=%d\n",i,hit,pen);failed|=!(hit&&pen>0);
    }
    return failed;
}
