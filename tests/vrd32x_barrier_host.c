// Synthetic geometry regression for the production narrowphase. Owner-private
// generated map headers are required, but the cases below are independent.
#include <stdio.h>
#include <assert.h>
#define WITH_VRD_SH2_CAMERA
#define WITH_VRD_SH2_BARRIERS
#include "../src/vrd32x_sh2_scene.c"
#include "../src/sintab.h"
s32 isin(s32 a){return sintab[a&1023];}
s32 icos(s32 a){return sintab[(a+256)&1023];}
static int checks;
static unsigned rng=0x4f19a77bu;
static unsigned next_rand(void){rng=rng*1664525u+1013904223u;return rng;}
static void check_bounds(void){
    unsigned n=0,blocked=0;
    for(int slot=0;slot<5;slot++){
        // Probe near every indexed face (some duplicate references), including
        // 32-unit mask cell edges, rotation and both sides of each wall.
        unsigned count=wall_offsets[slot][4096];
        for(unsigned j=0;j<count;j++){
            u32 id=wall_refs[slot][j];int fi=sh2_groups[slot][id>>8].start+(id&255);
            const s16 *b=cam_bounds[slot][fi];
            for(int k=0;k<12;k++){
                int x=(b[2]+b[3])/2+(int)(next_rand()%161)-80,z=(b[4]+b[5])/2+(int)(next_rand()%161)-80;
                int y=(b[0]+b[1])/2-10+(int)(next_rand()%61)-30,h=next_rand()&65535;
                int ref=wall_overlap_full(slot,x,y,z,h),actual=vrd32x_sh2_barrier_overlap(slot,x,y,z,h);
                assert(ref==actual);blocked+=ref;n++;
            }
        }
        for(int i=0;i<10000;i++){
            int x=(int)(next_rand()%16640)-128,z=(int)(next_rand()%16640)-128,y=(int)(next_rand()%401)-40,h=next_rand()&65535;
            int ref=wall_overlap_full(slot,x,y,z,h),actual=vrd32x_sh2_barrier_overlap(slot,x,y,z,h);
            assert(ref==actual);blocked+=ref;n++;
        }
    }
    printf("Barrier broadphase equivalence: %u poses, %u overlaps, no differences\n",n,blocked);
}
static void plane_x(int x,int y0,int y1,int z0,int z1,int expected){
    const Sh2Vertex v[]={{x,y0,z0},{x,y1,z0},{x,y1,z1},{x,y0,z1}};
    const Sh2Face f={{0,1,2,3},4,0,0};
    assert(wall_hull_hit(v,&f,1000,100,1000,16384,0)==expected);checks++;
    const Sh2Face reverse={{3,2,1,0},4,0,0};
    assert(wall_hull_hit(v,&reverse,1000,100,1000,16384,0)==expected);checks++;
}
int main(void){
    for(int k=-90;k<=90;k++){
        plane_x(1000+k,95,125,990,1010,k>=-22&&k<=22);
        plane_x(1000+k,121,150,990,1010,0); // overhead clearance
        plane_x(1000+k,60,102,990,1010,0); // below underfloor
        plane_x(1000+k,95,125,1051,1070,0); // ahead of nose
    }
    const Sh2Vertex v[]={{1035,95,994},{1035,125,994},{1035,125,1006},{1035,95,1006}};
    const Sh2Face f={{0,1,2,3},4,0,0};
    assert(!wall_hull_hit(v,&f,1000,100,1000,16384,0));checks++;
    assert(wall_hull_hit(v,&f,1000,100,1000,0,16384));checks++;
    assert(wall_hull_hit(v,&f,1000,100,1000,0,-16384));checks++;
    printf("Production barrier narrowphase: %d assertions passed (sides, underfloor, overhead, nose, rotated hull, reversed winding)\n",checks);
    check_bounds();
}
