// Actual source-derived class hulls / wheel accumulator and wall broadphase.
// All donor headers remain local. Hardware writes and rasterization are unused.
#include <assert.h>
#include <stdio.h>
#include "vrd32x_sh2_scene.c"
#include "sintab.h"
s32 isin(s32 a){return sintab[a&1023];}
s32 icos(s32 a){return sintab[(a+256)&1023];}
static u32 rng=0x215e209du;
static u32 next(void){rng=rng*1664525u+1013904223u;return rng;}
int main(void){
    int counts[]={8,15,10},heights[]={20,22,18};
    for(int kind=0;kind<3;kind++){
        g_vrd_race_vehicle=kind;s32 n,h;
        const s16 (*p)[2]=vrd32x_race_hull(&n,&h);
        assert(n==counts[kind]&&h==heights[kind]);
        for(int i=0;i<n;i++){
            const s16 *a=p[i],*b=p[(i+1)%n],*c=p[(i+2)%n];
            assert((b[0]-a[0])*(c[1]-b[1])-(b[1]-a[1])*(c[0]-b[0])>0);
            assert(a[0]*a[0]+a[1]*a[1]<63*63);
        }
        for(int v=-32767;v<=32767;v+=131){
            u32 initial=next(),changed=vrd32x_wheels_advance(initial,kind,v);
            assert(vrd32x_wheels_advance(changed,kind,-v)==initial);
            assert(vrd32x_wheels_advance(initial,kind,0)==initial);
        }
        u32 phase=vrd32x_wheels_advance(0,kind,4096);
        assert((phase&65535)!=(phase>>16));
        const Sh2Vertex plane[]={{1000,119,995},{1000,119,1005},{1000,125,1005},{1000,125,995}};
        const Sh2Face f={{0,1,2,3},4,0,0};
        assert(wall_hull_hit_for(plane,&f,1000,100,1000,16384,0,p,n,h)==(kind!=2));
        unsigned probes=0,hits=0;
        for(int slot=0;slot<5;slot++){
            for(unsigned j=0;j<wall_offsets[slot][4096];j++){
                u32 id=wall_refs[slot][j];s32 fi=sh2_groups[slot][id>>8].start+(id&255);
                const s16 *b=cam_bounds[slot][fi];
                for(int i=0;i<5;i++){
                    int x=(b[2]+b[3])/2+(int)(next()%161)-80,z=(b[4]+b[5])/2+(int)(next()%161)-80;
                    int y=(b[0]+b[1])/2-10+(int)(next()%61)-30,heading=next()&65535;
                    int ref=wall_overlap_full(slot,x,y,z,heading),fast=vrd32x_sh2_barrier_overlap(slot,x,y,z,heading);
                    assert(ref==fast);hits+=ref;probes++;
                }
            }
        }
        assert(hits>0);printf("PASS class %d: %u actual barrier poses, %u contacts, exact fast/full parity and reversible independent axles\n",kind,probes,hits);
    }
}
