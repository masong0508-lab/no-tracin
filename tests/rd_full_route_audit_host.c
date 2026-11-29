#include <stdio.h>
#include <math.h>
#include <assert.h>
#include "render_host.c"
static Vec3 want[3];static int picked;
void hspan(volatile u16*p,s32 n,u32 pair){while(n-->0)*p++=(u16)pair;}
static void audit_face(const Vec3*v,s32 n,u8 color,u32 flags){int match=n==3;for(int j=0;match&&j<3;j++)match=v[j].x==want[j].x&&v[j].y==want[j].y&&v[j].z==want[j].z;int before=face_count;r_face(v,n,color,flags);if(match&&face_count>before)picked=1;}
#define r_face audit_face
#include "rd_surface.c"
#undef r_face
static u16 pixels[19202];
int main(void){r_init();rd_palette_active=1;int total=0,accepted=0,expected=0;
for(int slot=0;slot<3;slot++) {rd_current_slot=slot;rd_scene_enabled=1;rd_practice=0;rd_traffic_slot=-1;const RdMap*m=rd_maps+slot;int got=0,exp=0;
 for(int i=0;i<m->count;i++) {
  const RdTri*t=m->t+i;double x=0,y=0,z=0;for(int k=0;k<3;k++){want[k]=(Vec3){t->p[3*k],t->p[3*k+1],t->p[3*k+2]};x+=want[k].x/3.;y+=want[k].y/3.;z+=want[k].z/3.;}
  // Aim directly at source triangle centroid from its road-normal side.
  double nx=t->n[0]/16384.,ny=t->n[1]/16384.,nz=t->n[2]/16384.;
  Camera cam={(s32)round(x+nx*180),(s32)round(y+ny*180),(s32)round(z+nz*180),(s32)round(atan2(-nx,-nz)*1024/(2*M_PI)),(s32)round(atan2(ny,hypot(nx,nz))*1024/(2*M_PI)),0};
  r_graphics_style=3;r_dither_mode=1;r_far=1600;r_begin(pixels+1,&cam);int before=face_count;r_face(want,3,115,RF_SURFACE|RF_TWO_SIDED);if(face_count==before)continue;exp++;expected++;
  // Actual source scenery and terrain pipeline, including covered road faces.
  r_begin(pixels+1,&cam);picked=0;pixels[0]=0xabcd;pixels[19201]=0x4321;rd_draw(slot,(int)x,(int)z);int visible=picked||rd_cover_drawn[i];got+=visible;accepted+=visible;
  if(!visible&&exp-got<6)printf("map %d triangle %d not submitted (normal %d %d %d, remaining=%d)\n",slot,i,t->n[0],t->n[1],t->n[2],r_faces_free());
  r_flush();assert(pixels[0]==0xabcd&&pixels[19201]==0x4321);total++;
 }
 printf("map %d real renderer target faces accepted or replaced by source cover: %d/%d\n",slot,got,exp);
}
printf("real renderer audit %d/%d; %d bounded framebuffer draws\n",accepted,expected,total);return accepted!=expected;}
