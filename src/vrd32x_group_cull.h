#ifndef VRD32X_GROUP_CULL_H
#define VRD32X_GROUP_CULL_H
/* Exact original frustum, depth-first; hoisted camera coefficients.
 * Camera-space side is computed only after depth succeeds. */
static inline __attribute__((always_inline)) s32 vrd32x_group_visible(s32 dx,s32 dz,s32 radius,s32 far,s32 cc,s32 cs){
    s32 depth=(dx*cs+dz*cc)>>14;
    if(depth < -radius || depth > far+radius)return 0;
    s32 side=(dx*cc-dz*cs)>>14;
    if(side<0)side=-side;
    return side*5 < depth*4+radius*7;
}
// A vertical cylinder around the complete source mesh (including its
// animation union), transformed with the actual camera pitch. Rounding
// slack includes the source-coordinate and camera Q14 quantization.
static inline __attribute__((always_inline)) s32 vrd32x_group_visible_pitched(s32 dx,s32 dy,s32 dz,s32 radius,s32 half_y,s32 far,s32 cc,s32 cs,s32 pc,s32 ps){
    s32 r=radius+4,h=half_y+4;
    s32 depth=(dx*cs+dz*cc)>>14;
    s32 c=pc<0?-pc:pc,s=ps<0?-ps:ps;
    s32 z=(depth*pc-dy*ps)>>14;
    s32 zr=((r*c+h*s+16383)>>14)+4,zmax=z+zr;
    if(zmax<24 || z-zr>far)return 0;
    s32 side=(dx*cc-dz*cs)>>14;if(side<0)side=-side;
    if((side-r)*5>zmax*4)return 0;
    s32 y=(dy*pc+depth*ps)>>14;if(y<0)y=-y;
    s32 yr=((h*c+r*s+16383)>>14)+4;
    return (y-yr)*15<=zmax*8;
}
/* A square enclosing every rolled 240x160 viewport. The exact projected
 * polygon test removes any extra candidates, but never loses an edge. */
static inline s32 vrd32x_group_visible_banked(s32 dx,s32 dy,s32 dz,s32 radius,s32 half_y,s32 far,s32 cc,s32 cs,s32 pc,s32 ps){
    s32 r=radius+4,h=half_y+4;
    s32 depth=(dx*cs+dz*cc)>>14,c=pc<0?-pc:pc,s=ps<0?-ps:ps;
    s32 z=(depth*pc-dy*ps)>>14,zr=((r*c+h*s+16383)>>14)+4,zmax=z+zr;
    if(zmax<24 || z-zr>far)return 0;
    s32 side=(dx*cc-dz*cs)>>14;if(side<0)side=-side;
    s32 y=(dy*pc+depth*ps)>>14;if(y<0)y=-y;
    s32 yr=((h*c+r*s+16383)>>14)+4;
    return side-r<=zmax && y-yr<=zmax;
}
#endif
