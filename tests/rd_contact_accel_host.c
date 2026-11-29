/* Compare the accelerated contact query against the retained scalar reference. */
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "../src/rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
static u32 rng=0x497b1a38;
static s32 rnd(s32 n){rng=rng*1664525u+1013904223u;return (s32)((rng>>8)%(u32)n);}
int main(void){
  unsigned inside_count=0,contact_count=0;
  for(s32 slot=0;slot<3;slot++){
    const RdMap *m=rd_maps+slot;
    for(s32 i=0;i<m->count;i++){
      const RdTri *t=m->t+i;const RdContactAux *a=rd_contact_aux[slot]+i;
      for(s32 n=0;n<48;n++){
        s32 q[3],p[3],prev[3];
        for(s32 k=0;k<3;k++){
          q[k]=((t->p[3+k]+t->p[6+k]-2*t->p[k])*16)/3+rnd(2001)-1000;
          p[k]=t->p[k]*256+q[k]*16;prev[k]=p[k]+rnd(12001)-6000;
        }
        assert(inside(t,q)==inside_precomputed(a,q));inside_count++;
        s32 x0=(p[0]>>8)-10,x1=(p[0]>>8)+10,z0=(p[2]>>8)-10,z1=(p[2]>>8)+10;
        assert(bounds_overlap(t,x0,z0,x1,z1)==bounds_overlap_precomputed(a,x0,z0,x1,z1));
        s32 n0[3]={0},n1[3]={0},d0=0,d1=0,side0=0,side1=0,r=(4+rnd(7))*256;
        s32 f0=rd_contact_map(m,p,prev,r,n0,&d0,&side0),f1=rd_contact(slot,p,prev,r,n1,&d1,&side1);
        assert(f0==f1&&d0==d1&&side0==side1);
        if(f0)assert(n0[0]==n1[0]&&n0[1]==n1[1]&&n0[2]==n1[2]);
        contact_count++;
      }
    }
  }
  printf("PASS: %u source edge/bounds comparisons; %u complete accelerated contact comparisons\n",inside_count,contact_count);
  return 0;
}
