/* Source-backed lane placement, gate approach and exact group rejects. */
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "rd_surface.c"
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
static unsigned seed=17;
static unsigned rnd(void){seed=seed*1664525u+1013904223u;return seed;}
static int support(int slot,int x,int y,int z){
 const RdMap *m=&rd_maps[slot];int cell=cell_of(x,z),hits=0;assert(cell>=0);
 for(int j=m->offset[cell];j<m->offset[cell+1];j++){
  const RdTri *t=m->t+m->ids[j];if(t->n[1]<8192)continue;
  int q[3]={(x-t->p[0])*16,0,(z-t->p[2])*16};q[1]=-(q[0]*t->n[0]+q[2]*t->n[2])/t->n[1];
  if(inside(t,q)&&abs32(t->p[1]*256+q[1]*16-y)<3*256)hits++;
 }return hits;
}
int main(void){unsigned long long decisions=0,rejects=0,queries=0,old_count=0,new_count=0;
 for(int slot=0;slot<3;slot++){
  int x,y,z,h;rd_practice=0;rd_spawn(slot,&x,&y,&z,&h);
  const s32 *p=rd_playable_start_q8[slot];assert(x==(p[0]+128)/256&&z==(p[2]+128)/256&&y==p[1]&&h==p[3]);
  assert(support(slot,x,y,z));
  const s16 *g=rd_gate_line[slot];int gx=(g[0]+g[3])/2,gz=(g[2]+g[5])/2,gy=(g[1]+g[4]-2)*128;
  assert(rd_gate_contains(slot,gx*256,gy,gz*256));assert(!rd_gate_contains(slot,p[0],y,p[2]));
  printf("PASS map %d actual playable start=(%d,%d,%d) yaw=%d; supported by source road; gate remains separate\n",slot,x,y/256,z,h);
  if(slot<2){rd_practice=1;rd_spawn(slot,&x,&y,&z,&h);assert(x==rd_maps[slot].px&&z==rd_maps[slot].pz&&h==rd_maps[slot].ph);}
  const RdMap *m=rd_maps+slot;const RdBounds *b=rd_bounds[slot];
  for(int k=0;k<2000;k++){
   x=(int)(rnd()%18000)-800;z=(int)(rnd()%18000)-800;int reach=800+(rnd()%2001);queries++;
   for(int i=0;i<m->count;i++){
    int p=abs32(b[i].x-x)<=reach+b[i].radius&&abs32(b[i].z-z)<=reach+b[i].radius;
    int visible=rd_group_visible(slot,i,x,z,reach);assert(!p||visible);decisions++;rejects+=!visible;old_count++;new_count+=visible;
   }
  }
 }
 printf("PASS %llu exact conservative decisions (%llu rejected), %llu views; triangle candidate scans %llu -> %llu (group checks additional)\n",decisions,rejects,queries,old_count,new_count);return 0;
}
