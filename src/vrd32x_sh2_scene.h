#ifndef VRD32X_SH2_SCENE_H
#define VRD32X_SH2_SCENE_H
#include "gba.h"
// Only the owner-private original display-mesh build defines this macro.
void vrd32x_sh2_draw(s32 slot, s32 focus_x, s32 focus_z);
const u16 *vrd32x_sh2_colors(s32 slot, s32 *count);
void vrd32x_sh2_set_tick(u32 tick);
typedef struct { s16 x,y,z; } Sh2Vertex;
#define R_SOURCE_MAX_VERTICES 280
// GBA-only policy bit: preserve map polygons intersecting the high-quality draw radius.
#define R_SOURCE_WORLD_FACE 0x100u
#define R_SOURCE_AIR_SURFACE 0x200u
extern Vec3 r_source_cache[R_SOURCE_MAX_VERTICES];
// One shared indexed mesh. The vehicle transform can emit outcodes directly
// instead of rereading every transformed vertex in a second pass.
typedef struct {s16 x,y;u32 info;} SourceProjected;
extern SourceProjected r_source_projected[R_SOURCE_MAX_VERTICES];
void r_source_begin_prepared(const Vec3 *cv);
static inline __attribute__((always_inline)) u32 r_source_outcode(s32 x,s32 y,s32 z){
    s32 bound=r_frustum_bound_depth(z);
    s32 x5=x*5,z4=bound*4,y15=y*15,z8=bound*8;
    return ((u32)z<<10)|0x3e0u|(x5>z4)|((-x5>z4)<<1)|((y15>z8)<<2)|((-y15>z8)<<3)|((z<24)<<4);
}
void r_source_vertices_cam(const Sh2Vertex *v, Vec3 *cv, s32 count);
void r_source_face_cam(const Vec3 *cv, s32 n, u8 color, u32 header);
void r_source_static_prepare(const Sh2Vertex *v,Vec3 *cv,s32 count);
void r_source_prepare(const Vec3 *cv,s32 count);
#ifdef WITH_RD_SCALE_PRECISION
void r_rd_placed_prepare(const Sh2Vertex *v,const u8 *bits,Vec3 *cv,s32 count,s32 floor_shift);
#endif
#ifdef WITH_AIRBORNE_PREVIEW
void r_source_q4_prepare(const Vec3 *v,Vec3 *cv,s32 count);
#endif
s32 r_source_line_cam(const Vec3 *a,const Vec3 *b,u8 color);
u8 *r_source_indexed_face(const u16 *ids,s32 n,u8 color,u32 header);
#ifdef WITH_VRD_SH2_CAMERA
// Clear fraction of a bounded world-space segment (Q10; 1024 = clear).
// Static original display geometry, two-sided; no moving scenery collision.
s32 vrd32x_sh2_camera_fraction(s32 slot,const Vec3 *from,const Vec3 *to);
#endif
#ifdef WITH_VRD_SH2_BARRIERS
s32 vrd32x_sh2_barrier_overlap(s32 slot,s32 x,s32 y,s32 z,s32 heading);
#endif
#endif
