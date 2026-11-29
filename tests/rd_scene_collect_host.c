/* Source scene traversal regression. Stub the final GPU queue, recording
 * every submitted primitive in order and charging the real visibility calls.
 * Wide views intentionally include every eligible instance, making duplicate
 * culling across road-cover and decorative passes observable. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "rd_surface.c"
s32 r_far=20000,cam_x,cam_y,cam_z;
u8 r_graphics_style=3,r_dither_mode;
Vec3 r_source_cache[R_SOURCE_MAX_VERTICES];
SourceProjected r_source_projected[R_SOURCE_MAX_VERTICES];
static unsigned calls,primitives,transforms;
static uint64_t hash;
static void mix(s32 v){hash^=(uint32_t)v;hash*=UINT64_C(1099511628211);}
static void vertex(const Vec3*v){mix(v->x);mix(v->y);mix(v->z);}
s32 r_visible(s32 x,s32 z,s32 radius){(void)x;(void)z;(void)radius;calls++;return 1;}
s32 r_faces_free(void){return 640;}
void r_xform(s32 x,s32 y,s32 z,Vec3*out){*out=(Vec3){x,y,z};}
void r_source_static_prepare(const Sh2Vertex*v,Vec3*cv,s32 n){transforms+=n;for(int i=0;i<n;i++)cv[i]=(Vec3){v[i].x,v[i].y,v[i].z};}
void r_ground_cam(const Vec3*v,s32 n,u8 color){primitives++;mix(1);mix(color);mix(n);for(int i=0;i<n;i++)vertex(v+i);}
void r_ground(const Vec3*v,s32 n,u8 color){r_ground_cam(v,n,color);}
void r_face(const Vec3*v,s32 n,u8 color,u32 flags){primitives++;mix(2);mix(color);mix(n);mix(flags);for(int i=0;i<n;i++)vertex(v+i);}
u8 *r_source_indexed_face(const u16*ids,s32 n,u8 color,u32 header){static u8 dummy;primitives++;mix(3);mix(n);mix(color);mix(header);for(int i=0;i<n;i++)vertex(r_source_cache+ids[i]);return &dummy;}
s32 r_source_line_cam(const Vec3*a,const Vec3*b,u8 color){primitives++;mix(4);mix(color);vertex(a);vertex(b);return 1;}
int main(void){
 static const uint64_t expected_trace[]={UINT64_C(0x254b34f4f292ad99),UINT64_C(0xb2363222038b2af2),UINT64_C(0x57f7915e8e684a03)};
 int errors=0;
 for(int slot=0;slot<3;slot++){
   calls=primitives=transforms=0;hash=UINT64_C(14695981039346656037);rd_scene_enabled=1;rd_practice=0;rd_traffic_slot=-1;
   rd_draw(slot,8192,8192);
   unsigned eligible=0, fallback=0;
   for(int i=0;i<rd_scene_counts[slot];i++){
      const RdSceneInstance*o=rd_scenes[slot]+i;
      if(rd_scene_flags[slot][i]&8)continue;
      if(o->model>=48&&o->model<=50&&o->model!=48)continue;
      eligible++;
   }
   for(int i=0;i<rd_maps[slot].count;i++)fallback+=!rd_cover_drawn[i];
   printf("slot %d visibility %u expected %u primitives %u transforms %u trace %016llx\n",slot,calls,eligible+fallback,primitives,transforms,(unsigned long long)hash);
   if(calls!=eligible+fallback || hash!=expected_trace[slot])errors++;
 }
 return errors!=0;
}
