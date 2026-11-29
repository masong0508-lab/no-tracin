#ifndef NT_AIRBORNE_GEOMETRY_H
#define NT_AIRBORNE_GEOMETRY_H
#include <stdint.h>
/* Original coordinate units, Q8. Axes and material flags are kept as-is. */
typedef struct { int32_t x,y,z; } AirVertex;
typedef struct {
    uint32_t first, flags;
    int32_t box[4], anchor_z;
    int64_t sx, sy; /* Q16 dz/dx, dz/dy; anchored to first quantized vertex */
    uint16_t count, has_height;
} AirFace;
typedef struct {
    const AirVertex *vertices;
    const AirFace *faces;
    const uint16_t *indices, *offsets;
    const int32_t *cuts;
    uint16_t face_count, strip_count;
} AirBank;
typedef struct { uint16_t face; int32_t z; uint32_t flags; } AirHit;
/* Return total hits, writing at most capacity. Distinct overlapping surfaces
 * are retained. No hit is labeled drivable, no source unit scale is assumed. */
uint32_t air_height_query(const AirBank *bank, int32_t x, int32_t y,
                          AirHit *hits, uint32_t capacity);
/* Derived source-strip Y index. Result order, cap behavior, flags and heights
 * exactly match the original query; it only rejects impossible Y bounds. */
typedef struct {
    const uint16_t *indices, *offsets;
    int32_t ymin;
    uint16_t rows, shift;
} AirYIndex;
#define AIR_NATIVE_SCALE 32
#define AIR_NO_SUPPORT INT32_MIN
/* Floored Q16 crossing time and original face ID. Native X/Y and depth
 * describe one supported, representable pose on that face. */
typedef struct { uint32_t time; int32_t depth; uint16_t face; int32_t x,y; } AirContact;
/* Pure face predicate, shared by the indexed sweep and synthetic tests.
 * Moves must be bounded to +/- 2^20 native Q8 per axis. */
int air_face_contact(const AirVertex *v,const AirFace *f,AirVertex a,AirVertex b,
                     int allow_start,AirContact *out);
#ifdef WITH_AIRBORNE_PREVIEW
/* Select the highest or nearest supported world-Q8 surface directly.
 * Does not truncate overlapping hits. World Y is negative source Z / 32. */
int32_t air_support_height(unsigned bank,int32_t x,int32_t y,int32_t lo,
                           int32_t hi,int32_t ref,int highest);
/* Both horizontal endpoints and the result use the native-32 world grid. */
int air_sweep_contact(unsigned bank,AirVertex a,AirVertex b,int allow_start,AirContact *out);
uint32_t air_height_query_fast(unsigned bank,int32_t x,int32_t y,AirHit *hits,uint32_t capacity);
#endif
#endif
