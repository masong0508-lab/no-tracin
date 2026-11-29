#include <assert.h>
#include <stdio.h>
#include "render.c"
void hspan(volatile u16 *p,s32 count,u32 value){while(count--)*p++=(u16)value;}
int main(void){
 r_init();rd_palette_active=1; r_far=400;face_count=0;
 for(int i=0;i<BUCKETS;i++)heads[i]=-1;
 const Vec3 road[]={{-20,-12,90},{-100,-12,1150},{100,-12,1150}};
 assert(queue_cam_face(road,3,115,RF_TWO_SIDED|RF_SURFACE,-1)>=0);
 assert(face_count==1);
 const Vec3 away[]={{-20,-12,450},{-100,-12,1150},{100,-12,1150}};
 assert(queue_cam_face(away,3,115,RF_TWO_SIDED|RF_SURFACE,-1)<0);
 assert(queue_cam_face(road,3,115,RF_TWO_SIDED,-1)<0);
 puts("PASS: short-range source road retained, wholly distant road and ordinary distant face rejected");
}
