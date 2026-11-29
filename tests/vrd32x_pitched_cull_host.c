/* Validate actual donor scenery against the camera-space bounding volume.
 * No geometry substitutes. Test original groups at multiple camera tilts,
 * including every gantry animation pose. Moving props use sphere bounds. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "vrd32x_sh2_scene.c"
#include "sintab.h"
static unsigned rng=0xa93b753u;
static unsigned rand32(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static int rnd(int lo,int hi){return lo+(int)(rand32()%(unsigned)(hi-lo+1));}
static int check_face(const Sh2Vertex *base,const Sh2Face *f,s32 cx,s32 cy,s32 cz,s32 cc,s32 cs,s32 pc,s32 ps,s32 far){
    u32 common=31;int nearest=INT32_MAX;
    for(int i=0;i<f->n;i++){
        const Sh2Vertex *p=base+f->index[i];
        int dx=p->x-cx,dy=p->y-cy,dz=p->z-cz,z1=(dx*cs+dz*cc)>>14;
        int x=(dx*cc-dz*cs)>>14,y=(dy*pc+z1*ps)>>14,z=(z1*pc-dy*ps)>>14;
        common&=r_source_outcode(x,y,z)&31;if(z<nearest)nearest=z;
    }
    return !common && nearest<=far;
}
int main(void){
    unsigned total=0,old_miss=0,new_miss=0,old_keep=0,new_keep=0;
    for(int slot=0;slot<5;slot++){
        const Sh2Group *gs=sh2_groups[slot];const Sh2Face *fs=sh2_faces[slot];const Sh2Vertex *vs=sh2_vertices[slot];
        for(int k=0;k<500;k++){
            const Sh2Group *anchor=&gs[rand32()%sh2_group_counts[slot]];
            int yaw=rnd(0,1023),pitch=rnd(-128,240),cc=icos(yaw),cs=isin(yaw),pc=icos(pitch),ps=isin(pitch);
            int cx=anchor->x+rnd(-1000,1000),cz=anchor->z+rnd(-1000,1000),cy=rnd(20,650),far=rnd(400,2400);
            for(int i=0;i<sh2_group_counts[slot];i++){
                const Sh2Group *g=gs+i;if(g->anim==255||g->motion)continue;
                int old=vrd32x_group_visible(g->x-cx,g->z-cz,g->radius,far,cc,cs);
#ifdef WITH_VRD_PITCH_CULL
                int newvis=vrd32x_group_visible_pitched(g->x-cx,sh2_vertical[slot][i].y-cy,g->z-cz,g->radius,sh2_vertical[slot][i].half,far,cc,cs,pc,ps);
#else
                int newvis=old;
#endif
                total++;old_keep+=old;new_keep+=newvis;
                if(old&&newvis)continue;
                int visible=0;
                for(int a=0;a<(g->anim?6:1)&&!visible;a++){
                    const Sh2Group *q=g->anim?gs+sh2_anim[slot][g->anim-1][a]:g;
                    for(int j=0;j<q->count&&!visible;j++)visible=check_face(vs+q->vertex_start,fs+q->start+j,cx,cy,cz,cc,cs,pc,ps,far);
                }
                old_miss+=!old&&visible;new_miss+=!newvis&&visible;
            }
        }
    }
    printf("%u camera/group tests; old rejected %u potentially visible groups, revised rejected %u; old accepted %u, revised %u\n",total,old_miss,new_miss,old_keep,new_keep);fflush(stdout);
    assert(old_miss>0);assert(new_miss==0);
}
