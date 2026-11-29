#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "rd_surface.c"
#include "racedrivin_road_precision.h"
u8 r_graphics_style=3; s32 r_far=20000;
static int full,paired,legacy,slot,wrong;
s32 isqrt(u32 v){return (s32)sqrt((double)v);}
s32 r_visible(s32 x,s32 z,s32 r){(void)x;(void)z;(void)r;return 1;}
s32 r_faces_free(void){return 10000;}
void r_ground(const Vec3*v,s32 n,u8 c){(void)v;(void)n;(void)c;}
void r_face(const Vec3*v,s32 n,u8 c,u32 f){(void)v;(void)n;(void)c;(void)f;legacy++;}
void r_rd_road_face(const Vec3*v,u16 mask,u8 c){(void)c;const RdTri*t=rd_maps[slot].t+full;
 for(int k=0;k<3;k++)if(v[k].x!=t->p[3*k]||v[k].y!=t->p[3*k+1]||v[k].z!=t->p[3*k+2])wrong++;
 if(mask!=rd_road_precision[slot][full])wrong++;full++;}
void r_rd_road_pair(const Vec3 *v,u16 mask,u8 first,u8 second){
 Vec3 next[]={v[0],v[2],v[3]};paired++;
 r_rd_road_face(v,mask&511,first);
 r_rd_road_face(next,(mask&7)|((mask>>3)&504),second);
}
int main(void){int count=0,passed=0;for(slot=0;slot<3;slot++){
 full=paired=legacy=wrong=0;r_graphics_style=3;rd_draw(slot,5000,5000);count+=rd_maps[slot].count;
 printf("map %d Remaster precision %d/%d, native pairs %d, legacy %d, mismatches %d\n",slot,full,rd_maps[slot].count,paired,legacy,wrong);
 if(full==rd_maps[slot].count && paired*2==full && !legacy && !wrong)passed+=full;
 full=paired=legacy=wrong=0;r_graphics_style=0;rd_draw(slot,5000,5000);assert(!full&&!paired&&legacy==rd_maps[slot].count);}
 printf("precision routing %d/%d\n",passed,count);return passed!=count;}
