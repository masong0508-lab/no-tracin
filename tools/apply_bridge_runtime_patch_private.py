from pathlib import Path
base=Path('/mnt/data/no-tracin-work/src')
def patch(filename,replacements):
 p=base/filename; s=p.read_text()
 for before,after in replacements:
  if before not in s:raise ValueError(filename+': '+before[:100])
  s=s.replace(before,after)
 p.write_text(s);print('patched',filename)

patch('vrd32x_study.h',[(
's32 vrd32x_study_slot(void);',
'''// Select the native elevation layer nearest the actual player: Highland's
// original 68000 alternate overpass passes ABOVE its independent underpass.
// A source plane may exist on both levels at the same X/Z coordinate.
void vrd32x_study_set_height_reference(s32 world_height_q8);
s32 vrd32x_study_slot(void);''')])

patch('car.c',[(
'#include "tune.h"',
'''#include "tune.h"
#ifdef WITH_VRD_32X_TRACKS
#include "vrd32x_study.h"
#endif'''),(
'''void car_step(Car *c, u16 keys)
{
    c->hit = 0;''',
'''void car_step(Car *c, u16 keys)
{
#ifdef WITH_VRD_32X_TRACKS
    // Propagate the car's previous actual elevation into the source-based
    // Highland overpass/underpass selector. This avoids collapsing two
    // distinct native 68000 collision planes into one fictitious bridge.
    if (vrd32x_study_slot()>=0)
        vrd32x_study_set_height_reference(c->y);
#endif
    c->hit = 0;''')])

patch('vrd32x_study.c',[(
'''static s32 sample(s32 slot,s32 x,s32 z)
{''',
'''static s32 native_reference_height;
void vrd32x_study_set_height_reference(s32 world_height_q8)
{
    native_reference_height=world_height_q8;
}

static s32 normal_sample(s32 slot,s32 x,s32 z)
{'''),(
'''// Taking the nearest sample for each wheel can create stair steps on''',
'''// The supported US cartridge has a SECOND, native 68000 BSP road mode
// at normal mode 3: the elevated Highland bridge. Its geometry overlaps
// the lower circuit at identical (x,z), but the two source height planes
// differ significantly. Both are preserved in the PRIVATE generated ROM.
#ifdef VRD_HAS_NATIVE_OVERPASS
static s32 overpass_sample(s32 x,s32 z)
{
    if((u32)x>=16384 || (u32)z>=16384) return -1;
    u32 sx=(u32)x>>VRD_SAMPLE_SHIFT,sz=(u32)z>>VRD_SAMPLE_SHIFT;
    u32 tile=(sz>>VRD_TILE_SHIFT)*64+(sx>>VRD_TILE_SHIFT);
    u32 id=vrd_native_overpass_lookup[tile];
    if(!id)return -1;
    u16 h=vrd_native_overpass_heights[(id-1)*VRD_TILE_AREA+
        (sz&VRD_TILE_MASK)*VRD_TILE_SIZE+(sx&VRD_TILE_MASK)];
    return h==65535?-1:h;
}
#endif

static s32 sample(s32 slot,s32 x,s32 z)
{
    s32 lower=normal_sample(slot,x,z);
#ifdef VRD_HAS_NATIVE_OVERPASS
    if(slot==3){
        s32 upper=overpass_sample(x,z);
        if(upper<0) return lower;
        if(lower<0) return upper;
        // Native-source layer choice is based on true previous car height,
        // not arbitrary 2D route projection. Crossings cannot magically
        // raise an underpass driver to the overpass (or vice versa).
        s32 du=upper*256-native_reference_height;
        s32 dl=lower*256-native_reference_height;
        if(du<0)du=-du;
        if(dl<0)dl=-dl;
        return du<dl?upper:lower;
    }
#endif
    return lower;
}

// Taking the nearest sample for each wheel can create stair steps on'''),(
'''    // Render farther source sample cells at a coarse 64-unit graphics LOD.''',
'''#ifdef VRD_HAS_NATIVE_OVERPASS
    // In the lower Highland tunnel, keep the actual bridge visually above
    // the road. Even at a crossing the high source plane is never replaced
    // by the false 2D merge. Reserve only 24 of the same 180 road faces.
    if(slot==3){
        s32 start_x=(focus_x/64)*64-256,start_z=(focus_z/64)*64-256;
        for(s32 iz=0;iz<8 && exact_faces<24;iz++)
            for(s32 ix=0;ix<8 && exact_faces<24;ix++){
                s32 x=start_x+ix*64,z=start_z+iz*64;
                s32 top[4]={overpass_sample(x,z),
                            overpass_sample(x,z+64),
                            overpass_sample(x+64,z+64),
                            overpass_sample(x+64,z)};
                if(top[0]<0 || top[1]<0 || top[2]<0 || top[3]<0)
                    continue;
                s32 bottom=normal_sample(slot,x+32,z+32);
                if(bottom<0)continue; // bridge-only road rendered normally
                s32 up=(top[0]+top[1]+top[2]+top[3])/4;
                if(up<=bottom+12 ||
                   native_reference_height>(bottom+up)*128)
                    continue; // no separate upper pass needed from bridge
                if(!r_visible(x+32,z+32,68))continue;
                ground_quad(x,z,64,top[0],top[1],top[2],top[3],
                            COLOR(M_ASPHALT,(ix+iz)&1));
                exact_faces++;
            }
    }
#endif
    // Render farther source sample cells at a coarse 64-unit graphics LOD.''')])
