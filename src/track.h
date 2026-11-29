// Race circuits in the style of Virtua Racing: Big Forest, Bay Bridge and
// Acropolis. While one is loaded the world queries (height, walls, surface)
// and drawing come from the circuit instead of Freedom City.
#ifndef TRACK_H
#define TRACK_H

#include "gba.h"
#include "tracks_dims.h"      // TRACK_HALF_W, TRACK_WORLD and the grids (from tools/mktracks.py)

#define TRACKS_PER_SET 3
enum { TRACK_SET_CUSTOM=0, TRACK_SET_ORIGINAL=1,
#ifdef WITH_VR_ORIGINAL_TRACKS
    TRACK_SET_VRD=2
#else
    TRACK_SET_VRD=1
#endif
};
#ifdef WITH_VR_ORIGINAL_TRACKS
#define TRACK_VRD_FIRST 6
#else
#define TRACK_VRD_FIRST 3
#endif
#define TRACK_VRD_COUNT 5
#ifdef WITH_RD_SOURCE
#define TRACK_RD_FIRST (TRACK_VRD_FIRST + TRACK_VRD_COUNT)
#define TRACK_RD_COUNT 3
#define TRACK_SET_RD (TRACK_SET_VRD+1)
#define TRACK_SET_COUNT (TRACK_SET_RD+1)
#define TRACK_COUNT (TRACK_RD_FIRST+TRACK_RD_COUNT)
#elif defined(WITH_VRD_32X_TRACKS)
#define TRACK_SET_COUNT (TRACK_SET_VRD + 1)
#define TRACK_COUNT (TRACK_VRD_FIRST + TRACK_VRD_COUNT)
#elif defined(WITH_VR_ORIGINAL_TRACKS)
#define TRACK_SET_COUNT 2
#define TRACK_COUNT 6
#else
#define TRACK_SET_COUNT 1
#define TRACK_COUNT 3
#endif
// Counts differ only for the new non-competitive 32X studies. Legacy
// custom/original record banks remain fixed at three entries per set.
static inline s32 track_set_count(s32 set)
{
#ifdef WITH_VRD_32X_TRACKS
    if (set == TRACK_SET_VRD) return TRACK_VRD_COUNT;
#endif
    (void)set;
    return TRACKS_PER_SET;
}

// One sample along the centreline; the road runs from this point to the next.
typedef struct {
    s16 x, z, y;              // position and road height
    s16 ux, uz;               // unit direction to the next point, Q14
    u16 len, dist;            // length to the next point, distance from the line
    u16 heading;              // 65536 per turn, 0 = +z (the car's convention)
    u16 radius;               // corner radius, 4000 = straight
    u8 flags, verge;          // TF_* and the grass width outside the road
} TrackPt;

enum { TF_KERB_L = 1, TF_KERB_R = 2, TF_BRIDGE = 4, TF_START = 8, TF_TUNNEL = 16 };

typedef struct { u8 type, rot, var, y2; s16 x, z; } Prop;   // y2 = ground height / 2

typedef struct {
    const char *name, *level;
    const TrackPt *pts;
    u16 count, lap;           // points, lap length in world units
    const u16 *cell_first;    // nearest-road grid, TRACK_GRID cells across
    const u8 *cell_count, *cell_list;
    const Prop *props;        // scenery, sorted into TRACK_PGRID x TRACK_PGRID cells
    const u16 *prop_first;
    const u8 *prop_count;
    u16 prop_total;
    const Prop *marks;        // landmarks, seen from afar
    u8 mark_count;
    const s16 *water;         // rectangles x0, z0, x1, z1
    u8 water_count;
    u8 laps, start_time, cp_time;   // race length, seconds on the clock
    u8 scene;                 // backdrop style (SCENE_*)
    const u16 *half_widths;    // optional width per segment; NULL uses TRACK_HALF_W
} TrackDef;

extern const TrackDef g_tracks[TRACK_COUNT];
extern const TrackDef *g_track;        // NULL in Freedom City
#ifdef WITH_VR_ORIGINAL_TRACKS
// Identifies the imported geometry revision, so its records cannot be
// mistaken for times from a different conversion of the source courses.
extern const u32 g_vr_original_pack_version;
#endif
const char *track_set_name(s32 set);
s32 track_half_width(s32 seg);

// Nearest point on the road. Returns 0 when (x, z) is nowhere near it.
typedef struct {
    s32 seg;        // point index
    s32 along;      // distance past that point
    s32 lat;        // signed distance from the centreline, + = right
    s32 dist;       // unsigned distance from the centreline
    s32 h;          // road height there, Q8
} TrackHit;
s32  track_find(s32 x, s32 z, TrackHit *hit);
// The four route fields match track_find(), but hit->h is zero instead of
// elevation. Use this for physics paths that need no height lookup.
s32  track_find_road(s32 x, s32 z, TrackHit *hit);
#ifdef WITH_VRD_SH2_SCENE
s32 track_find_source_road(s32 x,s32 z,s32 y,TrackHit *hit);
#endif
// Per-side source asphalt width for optional Genesis originals; the
// standard/custom tracks keep their existing conservative road width.
s32  track_native_half_width(s32 seg, s32 signed_lateral);

extern s16 track_pitch[];               // slope of each stretch (1024-unit angle)
void track_load(s32 index);            // -1 goes back to the city
s32  track_height(s32 x, s32 z);       // Q8
s32  track_surface(s32 x, s32 z);
void track_gradient(s32 x, s32 z, s32 *gx, s32 *gz);   // road slope, Q8 rise per unit
s32  track_ground_plane(s32 x, s32 z, s32 r, s32 *h0, s32 *gx, s32 *gz);   // see world_ground_plane
s32  track_height_near(s32 seg, s32 x, s32 z);    // track_height, searching only near seg
s32  track_collide(s32 x, s32 z, s32 radius, s32 *nx, s32 *nz);
void track_draw(s32 focus_x, s32 focus_z, s32 frame);
// A point `d` units along the lap (wrapping) and `lat` to the right of the
// centreline: world position, road height (Q8) and heading (65536 units).
void track_point_geometry(s32 d,s32 lat,s32 *x,s32 *z,s32 *y,s32 *heading,s32 *hint);
void track_point(s32 d, s32 lat, s32 *x, s32 *z, s32 *y, s32 *heading, s32 *hint);
// Draws the course outline into the back page (menus).
void track_map(volatile u16 *page, s32 index, s32 x0, s32 y0, s32 w, s32 h, u8 color, s32 dot_d, u8 dot_color);

#endif
