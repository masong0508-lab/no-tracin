/* User report: post-intro coordinates and near-road survival under a full queue. */
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include "rd_surface.c"
s32 r_far=1500; static s32 free_faces, slot_now, fx, fz, near_count, submitted, apron;
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
s32 r_visible(s32 x,s32 z,s32 r){(void)x;(void)z;(void)r;return 1;}
s32 r_faces_free(void){return free_faces;}
void r_ground(const Vec3*v,s32 n,u8 c){(void)v;(void)n;if(c==rd_model_color(11))apron++;}
static int distance(int i){const RdBounds*b=rd_bounds[slot_now]+i;return rd_max(0,rd_max(abs32(b->x-fx),abs32(b->z-fz))-b->radius);}
void r_face(const Vec3*v,s32 n,u8 c,u32 f){(void)c;(void)f;assert(n==3);int i;
 for(i=0;i<rd_maps[slot_now].count;i++){const s16*p=rd_maps[slot_now].t[i].p;int k;for(k=0;k<3;k++)if(v[k].x!=p[k*3]||v[k].y!=p[k*3+1]||v[k].z!=p[k*3+2])break;if(k==3)break;}
 assert(i<rd_maps[slot_now].count);if(distance(i)<=300)near_count++;submitted++;free_faces--;}
int main(void){int errors=0;for(int slot=0;slot<3;slot++){
 slot_now=slot;int x,y,z,h;rd_practice=0;rd_spawn(slot,&x,&y,&z,&h);
 const s32 *p=rd_playable_start_q8[slot];int qx,qy,qz,qh;rd_spawn_q8(slot,&qx,&qy,&qz,&qh);
 errors+=qx!=p[0]||qy!=p[1]||qz!=p[2]||qh!=p[3];
 errors+=x!=(p[0]+128)/256||y!=p[1]||z!=(p[2]+128)/256||h!=p[3];
 printf("map %d post-intro spawn %d,%d,%d heading %d\n",slot,x,y/256,z,h);
 fx=x;fz=z;free_faces=640;apron=0;rd_draw(slot,fx,fz);printf("map %d synthetic starting apron submissions=%d\n",slot,apron);errors+=apron!=0;
 // Find a view where file order would exhaust a six-face budget before nearby road.
 int fixture=-1;
 for(int j=0;j<rd_maps[slot].count;j++){fx=rd_bounds[slot][j].x;fz=rd_bounds[slot][j].z;int total=0,near=0,first=0;
  for(int i=0;i<rd_maps[slot].count;i++){if(distance(i)>r_far+400)continue;if(total<6&&distance(i)<=300)first++;total++;near+=distance(i)<=300;}
  if(near>=6&&first<6){fixture=j;break;}}
 assert(fixture>=0);free_faces=69;submitted=near_count=0;rd_draw(slot,fx,fz);printf("map %d pressure fixture %d near faces %d/%d\n",slot,fixture,near_count,submitted);errors+=submitted!=6||near_count!=6;
 if(slot<2){rd_practice=1;rd_spawn(slot,&x,&y,&z,&h);errors+=x!=rd_maps[slot].px||z!=rd_maps[slot].pz||h!=rd_maps[slot].ph;}
 }return errors!=0;}
