/* Production-code traffic, covering-face and source structure regression. */
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "../src/rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
s32 isin(s32 a){return (s32)round(sin((a&1023)*6.283185307179586/1024)*16384);}
s32 icos(s32 a){return isin(a+256);}
int main(void){
    rd_scene_enabled=1;rd_practice=0;rd_traffic_begin(0,1);assert(rd_traffic_active_count==12);
    int moved=0,branch_changes=0,max_step=0; s32 old[12][3];
    for(int i=0;i<12;i++){
        const RdTrafficSeed *t=rd_traffic_seeds+i;const RdTrafficState *s=rd_traffic_state+i;
        assert(s->route==t->initial_route && s->section==t->section && s->phase==t->reset_phase && s->counter==0);
        assert(s->model==t->model && s->direction==t->direction && s->lane==t->lane);
        for(int k=0;k<3;k++)old[i][k]=(&s->x)[k];
        for(int j=0;j<i;j++)assert(s->x!=rd_traffic_state[j].x||s->z!=rd_traffic_state[j].z);
    }
    for(int i=0;i<12000;i++){
        s32 prev[12][3];u8 routes[12];for(int j=0;j<12;j++){for(int k=0;k<3;k++)prev[j][k]=(&rd_traffic_state[j].x)[k];routes[j]=rd_traffic_state[j].route;}
        rd_traffic_step(0,0);
        for(int j=0;j<12;j++){
            const RdTrafficState *s=rd_traffic_state+j;assert(s->section<rd_traffic_routes[s->route].count&&s->phase<200&&s->model>=1&&s->model<=13);
            if(s->route!=routes[j])branch_changes++;
            for(int k=0;k<3;k++){int d=abs32((&s->x)[k]-prev[j][k])/256;if(d>max_step)max_step=d;}
        }
    }
    for(int i=0;i<12;i++){
        const RdTrafficState *s=rd_traffic_state+i;moved+=(s->x!=old[i][0]||s->z!=old[i][2]);
        s32 p[3]={s->x,s->y+3*256,s->z},n[3],pen=0;
        assert(rd_traffic_contact(0,p,p,7*256,n,&pen)&&pen>0);
        // At this same-position interior probe the world offset is vertical.
        // Project it into each model axis and compare distances to all six
        // expanded bounds, preserving side/end tie priority.
        s32 b[3][3];traffic_basis(s,b);
        const RdTrafficModel *model=rd_traffic_models+s->model-1;
        const int axes[]={0,2,1};int expected_axis=0,expected_sign=0;
        s32 expected_pen=0x7fffffff;
        for(int j=0;j<3;j++){
            int a=axes[j];s32 q=(3*256*b[a][1])>>14;
            for(int sign=-1;sign<=1;sign+=2){
                s32 bound=model->bounds[a+(sign>0?3:0)]*128+sign*7*256;
                s32 depth=sign*(bound-q);
                assert(depth>=0);
                if(depth<expected_pen){expected_pen=depth;expected_axis=a;expected_sign=sign;}
            }
        }
        assert(pen==expected_pen);
        for(int k=0;k<3;k++)assert(n[k]==expected_sign*b[expected_axis][k]);
    }
    assert(moved==12&&branch_changes>0);printf("PASS: 12 source reset poses and 144000 actor-ticks, %d branch transitions, maximum single-tick coordinate delta %d world units; 12 actor collision probes\n",branch_changes,max_step);
    for(int slot=1;slot<3;slot++){rd_traffic_begin(slot,1);assert(rd_traffic_active_count==1&&rd_traffic_chase);rd_traffic_begin(slot,0);assert(!rd_traffic_active_count);}
    rd_practice=1;rd_traffic_begin(0,1);assert(!rd_traffic_active_count);rd_practice=0;rd_scene_enabled=0;rd_traffic_begin(0,1);assert(!rd_traffic_active_count);rd_scene_enabled=1;
    int total=0,contact=0,wall=0,covered=0;
    for(int slot=0;slot<3;slot++){
        const RdMap *m=&rd_solid_maps[slot];const u16 *off=rd_cover_off[slot];const RdCoverRef *refs=rd_cover_ref[slot];
        int seen[640]={0};for(int i=0;i<rd_scene_counts[slot];i++)for(int j=off[i];j<off[i+1];j++){
            const RdCoverRef *ref=refs+j;assert(ref->triangle<rd_maps[slot].count&&ref->face<rd_scenes[slot][i].nf&&ref->face<rd_scenes[slot][i].far_nf);assert(!seen[ref->triangle]++);covered++;
        }
        for(int i=0;i<rd_maps[slot].count;i++)assert(seen[i]==rd_covered[slot][i]);
        for(int i=0;i<m->count;i++){
            const RdTri *t=m->t+i;s32 p[3],prev[3],n[3],pen,drive;
            for(int k=0;k<3;k++){p[k]=(t->p[k]+t->p[3+k]+t->p[6+k])*256/3+(t->n[k]*5>>6);prev[k]=(t->p[k]+t->p[3+k]+t->p[6+k])*256/3+(t->n[k]*12>>6);}
            total++;if(rd_contact_core(m,rd_solid_aux[slot],p,prev,7*256,n,&pen,&drive)&&pen>0){contact++;if(abs32(n[1])<8192)wall++;}else printf("Unresolved scene probe slot %d triangle %d centre %d,%d,%d cell %d\n",slot,i,p[0]/256,p[1]/256,p[2]/256,cell_of(p[0]>>8,p[2]>>8));
        }
    }
    assert(total==3258&&covered==176&&contact>3000&&wall>500);printf("PASS: %d/%d source-structure centroid sphere probes, %d lateral wall contacts; %d exact face-to-ribbon ownership references\n",contact,total,wall,covered);
    return 0;
}
