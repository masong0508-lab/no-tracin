/* One-slot pressure sweep across every source triangle centroid. */
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "rd_surface.c"
s32 r_far=1500;static s32 available,slot_now,fx,fz,chosen;
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
s32 r_visible(s32 x,s32 z,s32 r){(void)x;(void)z;(void)r;return 1;}
s32 r_faces_free(void){return available;}
void r_ground(const Vec3*v,s32 n,u8 c){(void)v;(void)n;(void)c;}
static s32 distance(s32 i){const s16 *b=rd_contact_aux[slot_now][i].bounds;
 return rd_max(rd_max(rd_max(b[0]-fx,fx-b[1]),rd_max(b[2]-fz,fz-b[3])),0);}
void r_face(const Vec3*v,s32 n,u8 c,u32 f){(void)c;(void)f;assert(n==3&&chosen==-1);const RdMap*m=rd_maps+slot_now;
 for(s32 i=0;i<m->count;i++){s32 k;const s16*p=m->t[i].p;for(k=0;k<3;k++)if(v[k].x!=p[3*k]||v[k].y!=p[3*k+1]||v[k].z!=p[3*k+2])break;if(k==3){chosen=i;break;}}
 assert(chosen>=0);available--;}
int main(void){s32 errors=0,total=0;for(slot_now=0;slot_now<3;slot_now++){
 const RdMap*m=rd_maps+slot_now;int miss=0,worst=0;
 for(s32 i=0;i<m->count;i++){const RdTri*t=m->t+i;fx=(t->p[0]+t->p[3]+t->p[6])/3;fz=(t->p[2]+t->p[5]+t->p[8])/3;available=64;chosen=-1;rd_draw(slot_now,fx,fz);assert(chosen>=0);
 int d=distance(chosen);if(d){miss++;if(d>worst)worst=d;}total++;}
 printf("map %d: %d/%d centroid views selected road touching the focus AABB; worst miss %d world units\n",slot_now,m->count-miss,m->count,worst);errors+=miss;
 }printf("%d/%d nearest-road pressure cases\n",total-errors,total);return errors!=0;}
