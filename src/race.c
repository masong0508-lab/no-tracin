// Circuit racing: the grid, CPU rivals that follow the racing line, laps,
// checkpoints and the arcade clock, the race HUD and the results.
#include "race.h"
#include "vr_cheats.h"
#include "track.h"
#include "rd_surface.h"
#include "world.h"
#ifdef WITH_VRD_32X_TRACKS
#include "vrd32x_study.h"
#endif
#ifdef WITH_VRD_SH2_SCENE
#include "vrd32x_race.h"
#endif
#include "game.h"
#include "hud.h"
#include "menu.h"
#include "sound.h"
#include "softbody.h"
#ifdef WITH_VRD_RACE_GARAGE
#include "vrd32x_vehicle.h"
#endif
#ifdef WITH_VRD_SH2_AI
typedef struct {s16 x,z,modifier;} VrdAiPt;
#include "vrd32x_ai_data.h"
#include "vrd32x_ai_native.h"
#include "vrd32x_route_cache.h"
typedef struct {s16 x,z,y;u16 heading;} VrdGridPose;
#include "vrd32x_grid_data.h"
#endif

Race g_race;
// Race credit and road projection paired with the car's safe respawn pose.
static s32 safe_progress, safe_d;
// Consecutive observed Q8 poses resolve crossing time at the physical line.
static s32 previous_x, previous_z;
#ifdef WITH_VRD_SH2_SCENE
static s32 previous_y;
static s32 source_origin, source_next_gate, source_lap_live, source_paid_mask, source_stranded_steps, source_edge_steps;
static inline __attribute__((always_inline)) s32 source_racing(void)
{
    return g_race.track>=TRACK_VRD_FIRST && g_race.track<TRACK_VRD_FIRST+TRACK_VRD_COUNT && g_race.mode==RACE_ARCADE;
}
static inline __attribute__((always_inline)) s32 source_slot(void){return g_race.track-TRACK_VRD_FIRST;}
static s32 source_distance(s32 d){d-=source_origin;if(d<0)d+=g_track->lap;if(d>=g_track->lap)d-=g_track->lap;return d;}
// Ordered physical gates provide exact route anchors. A small projection
// discontinuity at a crossing/overpass must not invalidate a legal lap.
// Bound the correction by BOTH integrated travel and the current 3D road
// projection. Larger jumps and remote branches cannot obtain race credit.
#define SOURCE_GATE_DRIFT 512
#define SOURCE_GATE_LOCAL 256
static s32 source_gate_local(s32 d,s32 gate){
    s32 delta=d-gate,lap=g_track->lap;
    if(delta>lap/2)delta-=lap;else if(delta<-lap/2)delta+=lap;
    return delta>=-SOURCE_GATE_LOCAL && delta<=SOURCE_GATE_LOCAL;
}

// Native gate-to-gate distances drive the adapted arcade clock. Budget at
// six world units per 60 Hz tick plus recovery margin, rather than the old
// staging placeholder of 180 seconds and 90 seconds for every checkpoint.
static s32 source_section_time(s32 from_gate)
{
    const s32 a=vrd32x_race_gate(source_slot(),from_gate)->relative_d;
    const s32 b=from_gate==2?g_track->lap:vrd32x_race_gate(source_slot(),from_gate+1)->relative_d;
    return ((b-a+359)/360+10)*60;
}
#else
static inline __attribute__((always_inline)) s32 source_racing(void){return 0;}
#endif
static void race_point(s32 d,s32 lat,s32 *x,s32 *z,s32 *y,s32 *h,s32 *hint)
{
#ifdef WITH_VRD_SH2_SCENE
    if(source_racing())d+=source_origin;
#endif
    track_point(d,lat,x,z,y,h,hint);
}

typedef struct {
    s32 s, v;                 // progress (Q8) and speed (Q8 per step)
    s32 lat, lat_target;      // lateral offset from the centreline
    s32 skill;                // Q8 share of the racing line's speed
    s32 hint, timer, color, cap;
#ifdef WITH_VRD_SH2_AI
    s32 pace_segment, pace_cap;
#endif
    s32 x, y, z, heading, pitch, roll;   // pose for drawing and collisions
} Rival;

// Where the rivals sit across the road (offsets from the centreline).
// Imported courses can be narrower: every lane fits the narrowest segment.
static s32 race_half_width = TRACK_HALF_W;
static inline s32 lane_limit(void)
{
    return race_half_width > 30 ? race_half_width - 30 : 0;
}
static inline s32 lane_offset(s32 desired)
{
    s32 limit = lane_limit();
    return desired < limit ? desired : limit;
}
#define GRID_LAT   lane_offset(race_half_width * 9 / 20) // the two columns of the grid
#define PASS_LAT   lane_offset(race_half_width / 2 + 8)  // pulling out to pass
#define WANDER_LAT lane_offset(race_half_width / 2 - 4)  // drifting about the road
#define MAX_LAT    lane_limit()                         // shoved toward the edge
#define GRID_GAP   96                         // between grid slots, staggered left and right

// Preserve seven rivals on the custom/legacy tracks; the original 32X
// courses use all fifteen original entity assignments.
#ifdef WITH_VRD_SH2_AI
#define MAX_RIVALS 15
#else
#define MAX_RIVALS RIVALS
#endif
static Rival rivals[MAX_RIVALS] EWRAM_BSS;
static inline __attribute__((always_inline)) s32 rival_count(void) {
#ifdef WITH_VRD_SH2_AI
    if (source_racing()) return MAX_RIVALS;
#endif
    return RIVALS;
}
#ifdef WITH_VRD_SH2_AI
static u16 source_lane_limits[256] EWRAM_BSS;
// Exact original source positions when all 16 records can be mapped onto
// the same main-lap collision layer; no blind pit-lane or branch projection.
static s32 iabs(s32 v);
static s32 source_absolute_grid,source_grid_pending,source_partial_lap;
static s16 source_grid_d[16],source_grid_lat[16];
static s16 source_grid_dx[15] EWRAM_BSS,source_grid_dz[15] EWRAM_BSS;
static VrdGridPose source_grid_pose(s32 slot,s32 entity){
    VrdGridPose p=source_grid_absolute[slot][entity];
#ifdef WITH_VRD_RACE_GARAGE
    // Stationary bank 2: only player Z differs by 16 native units.
    if(g_vrd_race_vehicle==2 && entity==0)p.z-=8;
#endif
    return p;
}
static s32 source_grid_support(s32 slot,const VrdGridPose *p,s32 *height,TrackHit *hit){
    if(p->y<0)return 0;
    *height=vrd32x_road_height_near(slot,p->x,p->z,p->y*256);
    return *height>=0 && iabs((*height>>8)-p->y)<=4 &&
        vrd32x_study_surface(slot,p->x,p->z)==SURF_ROAD &&
        track_find_source_road(p->x,p->z,*height>>8,hit);
}
static void source_grid_prepare(void){
    source_absolute_grid=source_grid_pending=source_partial_lap=0;
    // Use the original stationary bank, including Big Forest. Highland's
    // exact soft-body grid still needs additional contact validation.
    if(!source_racing())return;
    for(s32 i=0;i<16;i++){
        VrdGridPose pose=source_grid_pose(source_slot(),i);const VrdGridPose *p=&pose;TrackHit hit;s32 h;
        if(!source_grid_support(source_slot(),p,&h,&hit))return;
        s32 d=source_distance(g_track->pts[hit.seg].dist+hit.along);
        if(d>g_track->lap-256)d-=g_track->lap;
        // The exact BSP coverage above is authoritative: the main-route
        // estimated width can be narrower than the original starting area.
        // Allow a bounded verge of 48 units, not arbitrary off-route poses.
        // Sand Park's player is just before the physical start gantry.
        if(d<-64 || d>4096 || (source_slot()!=0 && hit.dist>track_half_width(hit.seg)+48))return;
        source_grid_d[i]=d;source_grid_lat[i]=hit.lat;
        for(s32 j=0;j<i;j++){
            VrdGridPose q=source_grid_pose(source_slot(),j);s32 dx=p->x-q.x,dz=p->z-q.z;
            if(dx*dx+dz*dz<54*54)return;
        }
    }
    // Entity zero is the player, behind the entire CPU field.
    for(s32 i=1;i<16;i++)if(source_grid_d[i]<=source_grid_d[0])return;
    source_absolute_grid=1;
    // A grid before the gantry must earn the first crossing normally.
    source_grid_pending=source_partial_lap=(source_grid_d[0]>=0);
}
#endif
static u16 line_speed[256] EWRAM_BSS;       // CPU target speed at each point, Q8 per step
static u32 rng = 777;
static s32 rnd(s32 n) { rng = rng * 1103515245 + 12345; return (rng >> 16) % n; }
static s32 iabs(s32 v) { return v < 0 ? -v : v; }

static char *put(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *put_num(char *p, s32 v)
{
    char tmp[12];
    s32 i = 0;
    if (v < 0) { *p++ = '-'; v = -v; }
    do { tmp[i++] = '0' + v % 10; v /= 10; } while (v);
    while (i) *p++ = tmp[--i];
    *p = 0;
    return p;
}
// Physics steps in the arcade style: 1'02"35
static char *put_race_time(char *p, s32 steps)
{
    s32 secs = steps / 60, hund = (steps % 60) * 100 / 60;
    p = put_num(p, secs / 60);
    *p++ = '\'';
    *p++ = '0' + (secs % 60) / 10;
    *p++ = '0' + secs % 10;
    *p++ = '"';
    *p++ = '0' + hund / 10;
    *p++ = '0' + hund % 10;
    *p = 0;
    return p;
}

// ---------------------------------------------------------------- records

#define REC_MAGIC 0x3256544E      // "NTV2": the courses grew, older records don't count
// Keep each bank in the original three-course layout. Installing or removing
// the optional ROM courses must not resize or overwrite existing custom times.
typedef struct { s32 best_lap[TRACKS_PER_SET], best_race[TRACKS_PER_SET]; } RaceRecords;
// Do not load an unused imported-course SRAM bank in the standard-only ROM.
// Extra road-study courses keep separate unsaved transient state.
#ifdef WITH_VR_ORIGINAL_TRACKS
#define SAVED_RECORD_BANKS 2
#else
#define SAVED_RECORD_BANKS 1
#endif
static RaceRecords recs[SAVED_RECORD_BANKS];  // unchanged on-disk record layout
#ifdef WITH_VRD_32X_TRACKS
static RaceRecords study_recs;  // legacy road studies never save times
#ifdef WITH_VRD_SH2_SCENE
// Separate checksummed bank: five source courses, adapted No Tracin' rules.
typedef struct {s32 best_lap[5],best_race[5];} SourceRecords;
static SourceRecords source_recs EWRAM_BSS;
#ifdef WITH_VRD_RACE_GARAGE
static SourceRecords alt_recs[2] EWRAM_BSS; // cold records; preserve exception-stack headroom
#define ALT_RECORD_AT(k) (0x7DC0u+64u*(k))
#define ALT_RECORD_MAGIC(k) (0x31524353u+(k))
static SourceRecords *class_records(void){return g_vrd_race_vehicle>0 && g_vrd_race_vehicle<3?&alt_recs[g_vrd_race_vehicle-1]:&source_recs;}
#else
static SourceRecords *class_records(void){return &source_recs;}
#endif
#define SOURCE_RECORD_MAGIC 0x32584753u
#define SOURCE_RECORD_AT 0x7CC0u
#define SOURCE_RECORD_OLD_MAGIC 0x31584753u
#define SOURCE_RECORD_OLD_AT 0x7C80u
#endif
#endif

static u32 records_magic(s32 set)
{
#ifdef WITH_VR_ORIGINAL_TRACKS
    if (set == TRACK_SET_ORIGINAL) return 0x31524F56 ^ g_vr_original_pack_version;
#else
    (void)set;
#endif
    return REC_MAGIC;
}

static u32 records_address(s32 set)
{
    return set == TRACK_SET_CUSTOM ? RACE_SAVE_AT : ORIGINAL_RACE_SAVE_AT;
}

static void race_records_save(s32 track)
{
    if (track < 0 || track >= TRACK_COUNT) return;
#ifdef WITH_VRD_32X_TRACKS
    if (track >= TRACK_VRD_FIRST) {
#ifdef WITH_VRD_SH2_SCENE
#ifdef WITH_VRD_RACE_GARAGE
        if(g_vrd_race_vehicle>0 && g_vrd_race_vehicle<3){
            u32 k=g_vrd_race_vehicle-1;save_blob(ALT_RECORD_MAGIC(k),ALT_RECORD_AT(k),&alt_recs[k],sizeof(alt_recs[k]));
        }else
#endif
        save_blob(SOURCE_RECORD_MAGIC,SOURCE_RECORD_AT,&source_recs,sizeof(source_recs));
#endif
        return;
    }
#endif
    s32 set = track / TRACKS_PER_SET;
    save_blob(records_magic(set), records_address(set), &recs[set], sizeof(recs[set]));
}

void race_records_load(void)
{
#ifdef WITH_VRD_SH2_SCENE
    if(!load_blob(SOURCE_RECORD_MAGIC,SOURCE_RECORD_AT,&source_recs,sizeof(source_recs))){
        if(!load_blob(SOURCE_RECORD_OLD_MAGIC,SOURCE_RECORD_OLD_AT,&source_recs,sizeof(source_recs)))
            for(s32 i=0;i<5;i++)source_recs.best_lap[i]=source_recs.best_race[i]=0;
        // Absolute grid races start at a different point on the course.
        // Old full-lap records are still comparable; old total times are not.
        for(s32 i=1;i<=2;i++)source_recs.best_race[i]=0;
    }
#ifdef WITH_VRD_RACE_GARAGE
    for(u32 k=0;k<2;k++)if(!load_blob(ALT_RECORD_MAGIC(k),ALT_RECORD_AT(k),&alt_recs[k],sizeof(alt_recs[k])))
        for(s32 i=0;i<5;i++)alt_recs[k].best_lap[i]=alt_recs[k].best_race[i]=0;
#endif
#endif
    for (s32 set = 0; set < SAVED_RECORD_BANKS; set++) {
        if (!load_blob(records_magic(set), records_address(set), &recs[set], sizeof(recs[set])))
            for (s32 i = 0; i < TRACKS_PER_SET; i++)
                recs[set].best_lap[i] = recs[set].best_race[i] = 0;
    }
}

s32 race_best_lap(s32 track)
{
#ifdef WITH_VRD_32X_TRACKS
    if(track>=TRACK_VRD_FIRST) {
#ifdef WITH_VRD_SH2_SCENE
        return track<TRACK_VRD_FIRST+TRACK_VRD_COUNT?class_records()->best_lap[track-TRACK_VRD_FIRST]:0;
#else
        return 0;
#endif
    }
#endif
    return track >= 0 && track < TRACK_COUNT ? recs[track / TRACKS_PER_SET].best_lap[track % TRACKS_PER_SET] : 0;
}
s32 race_best_time(s32 track)
{
#ifdef WITH_VRD_32X_TRACKS
    if(track>=TRACK_VRD_FIRST) {
#ifdef WITH_VRD_SH2_SCENE
        return track<TRACK_VRD_FIRST+TRACK_VRD_COUNT?class_records()->best_race[track-TRACK_VRD_FIRST]:0;
#else
        return 0;
#endif
    }
#endif
    return track >= 0 && track < TRACK_COUNT ? recs[track / TRACKS_PER_SET].best_race[track % TRACKS_PER_SET] : 0;
}

// ---------------------------------------------------------------- setup

static void grid_slot(s32 slot, s32 *d, s32 *lat)
{
    // Two staggered rows, retaining compact occupied grid
    // length with twice the cars. Same-lane spacing is 128 units.
    s32 gap=GRID_GAP;
#ifdef WITH_VRD_SH2_AI
    if(source_racing() && source_absolute_grid){
        s32 entity=slot==15?0:slot+1;*d=source_grid_d[entity];*lat=source_grid_lat[entity];return;
    }
    if(source_racing() && source_slot()!=3){
        // The native staging records are anchored after the original
        // gantry and contain phase-specific heights. Preserve their relative
        // row order, course-specific separation and column side. Anchor
        // the player at the verified pre-gate spawn; some leaders sit
        // beyond the gate. This is a GBA staging adaptation, NOT the
        // exact original phase. Clamp the columns to local road support.
        const s16 (*grid)[2]=source_grid[source_slot()];
        s32 native_gap=grid[2][0]-grid[1][0];
        s32 gap=native_gap<96?96:native_gap;
        // Imported Formula model is deliberately larger than native scale;
        // preserve exact relative row ratios but prevent same-lane overlap.
        *d=-(90+15*64)+(grid[15][0]-grid[slot][0])*gap/native_gap;
        s32 wanted=source_grid[source_slot()][slot][1];
        // Use source column separation when the local road supports it.
        s32 x,z,y,h,hint=0;
        race_point(*d,0,&x,&z,&y,&h,&hint);
        s32 lim=track_half_width(hint)-30;
        if(lim<0)lim=0;
        *lat=wanted<0?-(lim<-wanted?lim:-wanted):(lim<wanted?lim:wanted);
        if(slot==15)*lat=GRID_LAT;
        return;
    }
    if(source_racing())gap=64; // Highland fallback: exact bridge approach remains verified
#endif
    *d = -(90 + slot * gap);
    *lat = (slot & 1) ? GRID_LAT : -GRID_LAT;
}

// Corner speeds from the radius (what the tyres hold), then braking zones
// worked backward from each corner.
static void build_line_speed(void)
{
    const TrackDef *t = g_track;
    const s32 top = 3000, brake = 22;
    for (s32 i = 0; i < t->count; i++) {
        s32 v = isqrt(32 * 256 * t->pts[i].radius);
        line_speed[i] = v > top ? top : v;
    }
    for (s32 pass = 0; pass < 2; pass++)
        for (s32 i = t->count - 1; i >= 0; i--) {
            s32 j = i + 1 == t->count ? 0 : i + 1;
            s32 vj = line_speed[j];
            s32 lim = isqrt(vj * vj + 2 * brake * 256 * t->pts[i].len);
            if (lim < line_speed[i]) line_speed[i] = lim;
        }
}

#ifdef WITH_VRD_SH2_AI
// Native line positions are aligned to the original ordered road records.
// Resolve by current distance, not the potentially stale far-car render hint.
static IWRAM_CODE s32 source_ai_segment(const Rival *r,s32 *along)
{
    s32 d=(r->s>>8)+source_origin;
#ifdef WITH_VRD_SH2_ROUTE_CACHE
    const VrdFastPose *row=vrd_fast_pose(source_slot(),d);
    if(along){while(d<0)d+=g_track->lap;while(d>=g_track->lap)d-=g_track->lap;*along=d-g_track->pts[row->seg].dist;}
    return row->seg;
#else
    while(d<0)d+=g_track->lap;while(d>=g_track->lap)d-=g_track->lap;
    s32 seg=r->hint;
    if((u32)seg>=g_track->count)seg=0;
    const TrackPt *q=&g_track->pts[seg];
    if(d<q->dist || d>=q->dist+q->len){
        s32 lo=0,hi=g_track->count;
        while(lo+1<hi){s32 mid=(lo+hi)>>1;if(g_track->pts[mid].dist<=d)lo=mid;else hi=mid;}
        seg=lo;
    }
    if(along)*along=d-g_track->pts[seg].dist;
    return seg;
#endif
}
static s32 source_lane_limit_calc(s32 seg)
{
    // The globally narrowest part of a course is not the width of its
    // straightaways. Follow source lanes on wider sections. A 30-unit
    // footprint margin and the next segment limit protect the edge.
    s32 width=track_half_width(seg);
    s32 next=track_half_width(seg+1==g_track->count?0:seg+1);
    if(next<width)width=next;
    return width>30?width-30:0;
}
static inline __attribute__((always_inline)) s32 source_lane_limit(s32 seg){return source_lane_limits[seg];}
static void source_ai_prepare(void){
    for(s32 j=0;j<g_track->count;j++)source_lane_limits[j]=source_lane_limit_calc(j);
}
static s32 source_ai_lane(Rival *r)
{
#ifdef WITH_VRD_SH2_ROUTE_CACHE
    return vrd_fast_pose(source_slot(),(r->s>>8)+source_origin)->lane[r->color&3];
#else
    s32 f=0,seg=source_ai_segment(r,&f);
    const TrackPt *p=&g_track->pts[seg];
    const VrdAiPt *a=&ai_paths[source_slot()][r->color&3][seg];
    if(f<0)f=0;if(f>p->len)f=p->len;
    s32 x=a->x+(a[1].x-a->x)*f/p->len;
    s32 z=a->z+(a[1].z-a->z)*f/p->len;
    s32 lat=((x-p->x)*p->uz-(z-p->z)*p->ux)>>14;
    s32 lim=source_lane_limit(seg);
    if(lat>lim)lat=lim;if(lat<-lim)lat=-lim;
    return lat;
#endif
}
#endif
static s32 rival_lane_limit(Rival *r)
{
#ifdef WITH_VRD_SH2_AI
    if(source_racing())return source_lane_limit(source_ai_segment(r,0));
#endif
    (void)r;return MAX_LAT;
}
static IWRAM_CODE void rival_pose_mode(Rival *r,s32 fit_tilt)
{
#ifdef WITH_VRD_SH2_AI
    if(source_racing()){
#ifdef WITH_VRD_SH2_ROUTE_CACHE
        const VrdFastPose *row=vrd_fast_pose(source_slot(),(r->s>>8)+source_origin);
        vrd_fast_apply(row,r->lat,&r->x,&r->z,&r->y,&r->heading,&r->hint);
#else
        track_point_geometry((r->s>>8)+source_origin,r->lat,&r->x,&r->z,&r->y,&r->heading,&r->hint);
#endif
        // The same-layer collision road, not a scenery roof, is the
        // authority even for original wider lane positions. Tighten an
        // invalid interpolated lane toward the main route deterministically.
#ifdef WITH_VRD_SH2_ROUTE_CACHE
        s32 ref=row->ref;
#else
        s32 f=0,seg=source_ai_segment(r,&f);
        const TrackPt *p=&g_track->pts[seg],*q=&g_track->pts[(seg+1)%g_track->count];
        s32 ref=p->y*256+(q->y-p->y)*f*256/p->len;
#endif
        s32 actual=vrd32x_road_height_near(source_slot(),r->x,r->z,ref);
        while((actual<0 || iabs(actual-ref)>(24<<8)) && r->lat){
            r->lat/=2;
#ifdef WITH_VRD_SH2_ROUTE_CACHE
            vrd_fast_apply(row,r->lat,&r->x,&r->z,&r->y,&r->heading,&r->hint);
#else
            track_point_geometry((r->s>>8)+source_origin,r->lat,&r->x,&r->z,&r->y,&r->heading,&r->hint);
#endif
            actual=vrd32x_road_height_near(source_slot(),r->x,r->z,ref);
        }
        if(actual>=0 && iabs(actual-ref)<=(24<<8))r->y=actual;
        else r->y=vrd32x_study_height_near(source_slot(),r->x,r->z,r->y);
    }else
#endif
    race_point(r->s >> 8, r->lat, &r->x, &r->z, &r->y, &r->heading, &r->hint);
    if(!fit_tilt)return;
    r->pitch = track_pitch[r->hint];
    r->roll = 0;
#if defined(WITH_VR_ORIGINAL_TRACKS) || defined(WITH_VRD_SH2_SCENE)
    if (g_track && g_track >= g_tracks + TRACKS_PER_SET) {
        // Original roads can bank across the lane as well as climb along it.
        // Fit the plane beneath all four wheels: a tiny centre derivative
        // can cross a native height-cell boundary and misrepresent the bank.
        s32 s = isin(r->heading >> 6), c = icos(r->heading >> 6);
        s32 rx = (17 * c) >> 14, rz = (-17 * s) >> 14;
        s32 fx = (30 * s) >> 14, fz = (30 * c) >> 14;
        s32 heights[4];
        for (s32 i = 0; i < 4; i++) {
            s32 right = i & 1 ? 1 : -1, front = i & 2 ? -1 : 1;
            s32 wx=r->x+right*rx+front*fx,wz=r->z+right*rz+front*fz;
#ifdef WITH_VRD_SH2_SCENE
            if(vrd32x_study_slot()>=0){
                heights[i]=vrd32x_road_height_near(vrd32x_study_slot(),wx,wz,r->y);
                // A wheel outside the road, or on the other Highland
                // layer, must not tilt the entire rival into a cliff.
                if(heights[i]<0 || iabs(heights[i]-r->y)>(18<<8))return;
            }else
#endif
            heights[i]=track_height(wx,wz);
        }
        s32 rise_r = heights[1] + heights[3] - heights[0] - heights[2];
        s32 rise_f = heights[0] + heights[1] - heights[2] - heights[3];
        s32 area = 4 * (rx * fz - rz * fx);
        // Use the actual integer sample positions, so coordinate rounding
        // cannot introduce a false slope on a planar stretch.
        s32 gx = (rise_r * fz - rise_f * rz) / area;
        s32 gz = (rise_f * rx - rise_r * fx) / area;
        if (gx >= -512 && gx <= 512 && gz >= -512 && gz <= 512) {
            s32 along = (gx * s + gz * c) >> 14;
            s32 across = (gx * c - gz * s) >> 14;
            // Keep the actual center height, not a corner average across
            // a crest, on the 32X source roads.
#ifdef WITH_VRD_SH2_SCENE
            if(vrd32x_study_slot()<0)
#endif
            r->y = (heights[0] + heights[1] + heights[2] + heights[3]) / 4;
            r->pitch = iatan2(along, 256);
            // car_matrix rolls before pitching: the longitudinal slope must
            // be included here to keep both body axes on the road plane.
            r->roll = iatan2(-across, isqrt(256 * 256 + along * along));
        }
    }
#endif
}

static void rival_pose(Rival *r){rival_pose_mode(r,1);}

void race_begin(s32 track, s32 mode, Car *player)
{
    Race *g = &g_race;
    u8 *p = (u8 *)g;
    for (u32 i = 0; i < sizeof(*g); i++) p[i] = 0;
    const TrackDef *t = g_track;
    g->mode = mode;
    g->track = track;
#ifdef WITH_VRD_NATIVE_SCALE
    // Geometry scale is a property of the source course, not the solver.
    vrd32x_set_native_scale(1);
#endif
#ifdef WITH_RD_SOURCE
    if(rd_slot()>=0){
        #ifdef WITH_RD_MODELS
        rd_traffic_begin(rd_slot(),mode==RACE_ARCADE);
#endif
        g->mode=RACE_FREE;g->laps=9999;g->position=1;
        car_rd_reset(player);
        g->last_d=rd_gate_contains(rd_slot(),player->x,player->y,player->z);
        return;
    }
#endif
#ifdef WITH_VRD_SH2_SCENE
    source_origin=source_racing()?vrd32x_race_gate(source_slot(),0)->d:0;
    source_next_gate=source_lap_live=source_paid_mask=source_stranded_steps=source_edge_steps=0;
#endif
    #ifdef WITH_VRD_SH2_AI
    source_absolute_grid=source_grid_pending=source_partial_lap=0;
    #endif
    if (mode == RACE_ARCADE) {
        race_half_width = track_half_width(0);
        for (s32 i = 1; i < t->count; i++) {
            s32 width = track_half_width(i);
            if (width < race_half_width) race_half_width = width;
        }
        build_line_speed();
#ifdef WITH_VRD_SH2_AI
        if(source_racing())source_ai_prepare();
        source_grid_prepare();
#endif
    }
    g->laps = mode == RACE_ARCADE ? t->laps : 9999;     // free run goes on until you quit
    g->time_left = t->start_time * 60;
#ifdef WITH_VRD_SH2_SCENE
    if(source_racing())g->time_left=source_section_time(0)+15*60;
#endif
    if(mode==RACE_ARCADE){g->laps=vr_cheat_laps(g->laps);g->time_left=vr_cheat_start(g->time_left);}
    rng = 777 + track * 31;

    s32 d, lat, x, z, y, h, hint = 0;
    s32 slot = mode == RACE_ARCADE ? rival_count() : 0;
    grid_slot(slot, &d, &lat);
    if (mode != RACE_ARCADE) lat = 0;
    race_point(d, lat, &x, &z, &y, &h, &hint);
#ifdef WITH_VRD_SH2_AI
    s32 exact_player=0;
    if(source_absolute_grid || (mode==RACE_FREE && track>=TRACK_VRD_FIRST && track<TRACK_VRD_FIRST+TRACK_VRD_COUNT)){
        s32 ss=track-TRACK_VRD_FIRST;
        VrdGridPose p=source_grid_pose(ss,0);TrackHit hit;s32 sy;
        if(source_grid_support(ss,&p,&sy,&hit)){
            x=p.x;z=p.z;h=p.heading;y=sy;hint=hit.seg;exact_player=1;
            if(mode==RACE_FREE)d=g_track->pts[hint].dist+hit.along;
        }
    }
#endif
#ifdef WITH_VRD_PIT_START
    if(mode==RACE_FREE && track>=TRACK_VRD_FIRST && track<TRACK_VRD_FIRST+TRACK_VRD_COUNT && g_opt[OPT_VR_START]){
        s32 px,pz,py,ph;
        if(vrd32x_pit_pose(track-TRACK_VRD_FIRST,&px,&pz,&py,&ph)){
            TrackHit hit;x=px;z=pz;y=py;h=ph;exact_player=1;
            if(track_find_source_road(x,z,y>>8,&hit)){hint=hit.seg;d=t->pts[hint].dist+hit.along;}
        }
    }
#endif
#ifdef WITH_VRD_32X_TRACKS
    if (track>=TRACK_VRD_FIRST)
        vrd32x_study_set_height_reference(y);
#endif
    car_reset(player, x, z, h);
#ifdef WITH_VRD_SH2_AI
    if(exact_player)player->y=player->safe_y=y;
#endif
    g->progress = d;
    g->last_d = d<0 ? d+t->lap : d;
    g->hint = hint;
    g->position = slot + 1;
    safe_progress = g->progress;
    safe_d = g->last_d;
    previous_x = player->x;
    previous_z = player->z;
#ifdef WITH_VRD_SH2_SCENE
    previous_y=player->y;
#endif

    // Free Run has no opponents; avoid unnecessary pose/terrain work.
    if (mode != RACE_ARCADE) return;
    for (s32 i = 0; i < rival_count(); i++) {
        Rival *r = &rivals[i];
        grid_slot(i, &d, &lat);
        r->s = d * 256;
        r->v = 0;
        r->lat = r->lat_target = lat;
        // The front of the grid is quicker; it spreads the field out.
        r->skill = 244 - i * 6 + (track % TRACKS_PER_SET) * 2 + rnd(4);
#ifdef WITH_VRD_SH2_AI
        // Relative Sega entity speeds, from the original A7E2 loader.
        // Normalize to the proven GBA acceleration/braking envelope.
        if(source_racing())r->skill=(244*source_ai_base_speed[i]+source_ai_base_speed[0]/2)/source_ai_base_speed[0];
#endif
        r->hint = 0;
        r->timer = 60 + rnd(120);
        r->color = i;
        r->cap = 0x7FFF;
#ifdef WITH_VRD_SH2_AI
        r->pace_segment=-1;r->pace_cap=0;
#endif
#ifdef WITH_VRD_SH2_AI
        if(source_absolute_grid && source_slot()==0){
            s32 lim=rival_lane_limit(r);
            if(r->lat>lim)r->lat=lim;if(r->lat<-lim)r->lat=-lim;
            r->lat_target=r->lat;
        }
#endif
        rival_pose(r);
#ifdef WITH_VRD_SH2_AI
        if(source_absolute_grid){
            VrdGridPose p=source_grid_pose(source_slot(),i+1);
            source_grid_dx[i]=p.x-r->x;source_grid_dz[i]=p.z-r->z;
            r->x=p.x;r->z=p.z;r->heading=p.heading;r->y=vrd32x_road_height_near(source_slot(),p.x,p.z,p.y*256);
        }else source_grid_dx[i]=source_grid_dz[i]=0;
#endif
    }
}

void race_on_respawn(Car *player)
{
    if (!player || !g_track) return;
#ifdef WITH_RD_SOURCE
    if(rd_slot()>=0){g_race.last_d=rd_gate_contains(rd_slot(),player->x,player->y,player->z);return;}
#endif
    // A known respawn returns to previously earned distance. Keep earned
    // laps/checkpoints and all clocks; repeating the road earns no bonus.
    g_race.progress = safe_progress;
    g_race.last_d = safe_d;
    g_race.wrong_way = g_race.wrong_steps = 0;
    previous_x = player->x;
    previous_z = player->z;
#ifdef WITH_VRD_SH2_SCENE
    previous_y=player->y;
    source_stranded_steps=source_edge_steps=0;
#endif
}

// ---------------------------------------------------------------- per step

// Physical traffic repeats each lap; standings and rubber banding do not.
// Most gaps are already local, so only lap-separated cars need a division.
static inline __attribute__((always_inline)) s32 traffic_gap(s32 gap)
{
    s32 lap = g_track->lap, half = lap / 2;
    if(gap>half){
        if(gap<=lap+half)return gap-lap;
        gap%=lap;
        if(gap>half)gap-=lap;
    }else if(gap<-half){
        if(gap>=-lap-half)return gap+lap;
        gap%=lap;
        if(gap<-half)gap+=lap;
    }
    return gap;
}

static IWRAM_CODE void rivals_step(Car *player, s32 started, s32 road_d, s32 plat)
{
    // Free Run has neither opponents nor drafting. Skip its unused speed
    // square root entirely on the per-physics-step path.
    if (g_race.mode != RACE_ARCADE) {
        g_race.slipstream = 0;
        return;
    }
    // Grid poses are initialized by race_begin and remain stationary until green.
    if(!started && source_racing()){g_race.slipstream=0;return;}
    const s32 count=rival_count(),source=source_racing();
    const TrackDef *t = g_track;
    s32 px = player->x >> 8, pz = player->z >> 8;
    s32 pspeed = car_speed(player);
    s32 tow = 0;
    for (s32 i = 0; i < count; i++) {
        Rival *r = &rivals[i];
        if (started) {
            s32 seg = r->hint + 1 >= t->count ? 0 : r->hint + 1;
#ifdef WITH_VRD_SH2_AI
            if(source){seg=source_ai_segment(r,0)+1;if(seg==t->count)seg=0;}
#endif
            s32 target = (line_speed[seg] * r->skill) >> 8;
#ifdef WITH_VRD_SH2_AI
            if(source){
                // A470: base + ASR8(signed route term * C280 factor).
                // A1A2 selects the Formula/single-player/course row; CD4C
                // assigns the original factor index to each of 15 rivals.
                // Translate the source speed into GBA units, retaining the
                // local corner cap and collision-avoidance safety envelope.
                if(r->pace_segment!=seg){
                    s32 mod=ai_paths[source_slot()][r->color&3][seg].modifier;
                    s32 factor=source_ai_speed_factors[source_slot()][source_ai_factor_index[i]];
                    s32 native=source_ai_base_speed[i]+((mod*factor)>>8);
                    r->pace_cap=3000*native/source_ai_base_speed[0];
                    r->pace_segment=seg;
                }
                if(target>r->pace_cap)target=r->pace_cap;
                if(r->timer<=0)r->lat_target=source_ai_lane(r);
            }
#endif
            // Rubber band: ease off well ahead of the player, push when behind.
            // (The gaps are about time: on the big courses the cars go only a
            // little faster, so the distances grow less than the courses did.)
            s32 gap = (r->s >> 8) - g_race.progress;
            if (g_race.state == RS_RACING
#ifdef WITH_VRD_SH2_AI
                && !source
#endif
            ) {
                if (gap > 2400) target = (target * 184) >> 8;
                else if (gap > 650) target = (target * 212) >> 8;
                else if (gap < -2000) target = (target * 272) >> 8;
            }
            // Don't drive into the car ahead in the same lane: slow, then pull out.
            // (Checked every fourth step; the cap it sets holds in between.)
            if (((g_race.total_steps + i) & 3) == 0) r->cap = 0x7FFF;
#ifdef WITH_VRD_SH2_AI
            if(source){
                // Use an actual nearest same-lane threat. The original
                // A5DE routine considers traffic up to 480 native units;
                // our half-scale world uses 240. Unlike the previous loop,
                // a farther rival cannot overwrite the nearer pass choice.
                if(((g_race.total_steps+i)&3)==0){
                    s32 near=241,olat=0,ov=0;
                    for(s32 k=-1;k<count;k++){
                        if(k==i)continue;
                        s32 other_d=k<0?road_d:(rivals[k].s>>8);
                        s32 other_lat=k<0?plat:rivals[k].lat;
                        s32 ahead=traffic_gap(other_d-(r->s>>8));
                        if(ahead<=0||ahead>=near||iabs(other_lat-r->lat)>56)continue;
                        near=ahead;olat=other_lat;ov=k<0?pspeed:rivals[k].v;
                    }
                    if(near<=240){
                        // Gradual catch-up rather than holding every nearby
                        // opponent at a slower car's exact speed.
                        r->cap=ov+(near-82)*8;
                        s32 lim=rival_lane_limit(r);
                        s32 left=-lim,right=lim;
                        s32 pass=iabs(left-olat)>iabs(right-olat)?left:right;
                        if(iabs(pass-olat)>=56){
                            // Avoid crossing into another car already in the
                            // adjacent lane, including lapped traffic.
                            s32 open=1;
                            for(s32 k=-1;k<count;k++){
                                if(k==i)continue;
                                s32 od=k<0?road_d:(rivals[k].s>>8);
                                s32 ol=k<0?plat:rivals[k].lat;
                                if(iabs(traffic_gap(od-(r->s>>8)))<84 && iabs(ol-pass)<54){open=0;break;}
                            }
                            if(open){r->lat_target=pass;r->timer=20;}
                        }
                    }
                    // The donor's CD4C target links and A514/A5D4 avoidance
                    // rules supplement the full-field safety envelope. Use
                    // real X/Z Manhattan distance, original half-scale
                    // conversion, same-layer guard, and signed native speeds.
                    if(!car_softbody){
                    s32 best_penalty=0,best_steer=0;
                    for(s32 link=0;link<2;link++){
                        s32 id=vrd_native_link(i,link),k=id-1;
                        s32 od=k<0?road_d:rivals[k].s>>8;
                        s32 ahead=traffic_gap(od-(r->s>>8));
                        if(ahead<=0||ahead>240)continue;
                        s32 ox=k<0?px:rivals[k].x,oz=k<0?pz:rivals[k].z,oy=k<0?player->y:rivals[k].y;
                        if(iabs(oy-r->y)>(20<<8))continue;
                        s32 lat=k<0?plat:rivals[k].lat,ov=k<0?pspeed:rivals[k].v;
                        s32 dist=2*(iabs(ox-r->x)+iabs(oz-r->z)),lateral=2*(r->lat-lat);
                        s32 self_native=(r->v*source_ai_base_speed[0])/3000,other_native=(ov*source_ai_base_speed[0])/3000;
                        s32 delta=vrd_native_speed_delta(dist,lateral,self_native,other_native);
                        if(delta<best_penalty)best_penalty=delta;
                        delta=vrd_native_steer_delta(dist,lateral,self_native,other_native);
                        // $A55C reconciles very close converging headings.
                        // GBA uses pose heading as a proxy for the native
                        // target-heading field; translate the sum through
                        // the existing lateral lane controller.
                        u16 self_heading=(u16)(r->heading+delta);
                        u16 other_heading=(u16)(k<0?player->heading:rivals[k].heading);
                        delta+=vrd_native_heading_delta(dist,lateral,self_heading,other_heading);
                        if(iabs(delta)>iabs(best_steer))best_steer=delta;
                    }
                    if(best_penalty<0){
                        s32 cap=target+best_penalty*3000/source_ai_base_speed[0];
                        // Prevent a translated native speed word from
                        // parking a whole field on the narrower GBA grid.
                        if(cap<target/2)cap=target/2;
                        if(cap<r->cap)r->cap=cap;
                    }
                    if(best_steer && r->timer<=8){
                        s32 lat=r->lat_target+best_steer*160/10430,lim=rival_lane_limit(r);
                        if(lat>lim)lat=lim;if(lat<-lim)lat=-lim;
                        r->lat_target=lat;
                    }
                    } // Soft Body retains its previously validated traffic response.
                }
            }else
#endif
            for (s32 k = -1; k < count && ((g_race.total_steps + i) & 3) == 0; k++) {
                if (k == i) continue;
                s32 os, olat, ov;
                if (k < 0) { os = road_d * 256; olat = plat; ov = pspeed; }
                else { os = rivals[k].s; olat = rivals[k].lat; ov = rivals[k].v; }
                s32 ahead = traffic_gap((os - r->s) >> 8);
                if (ahead <= 0 || ahead > 150 || iabs(olat - r->lat) > 56) continue;
                if (ov - 16 < r->cap) r->cap = ov - 16;
                if (r->timer > 20) r->timer = 20;
                r->lat_target = olat > 0 ? -PASS_LAT : PASS_LAT;
            }
            if (target > r->cap) target = r->cap;
            s32 dv = target - r->v;
            r->v += dv > 13 ? 13 : dv < -30 ? -30 : dv;
            if (r->v < 0) r->v = 0;
            r->s += r->v;
            if (--r->timer <= 0) {
                r->timer = 90 + rnd(200);
#ifdef WITH_VRD_SH2_AI
                if(source){
                    r->lat_target=source_ai_lane(r);
                    r->timer=8;
                }else
#endif
                    r->lat_target = rnd(2 * WANDER_LAT + 1) - WANDER_LAT;
            }
            if (r->lat < r->lat_target) r->lat++;
            else if (r->lat > r->lat_target) r->lat--;
#ifdef WITH_VRD_SH2_AI
            if(source){
                s32 lim=rival_lane_limit(r);
                if(r->lat>lim)r->lat=lim;if(r->lat<-lim)r->lat=-lim;
            }
#endif
        }
        // Cars well away from the player only need their pose now and then.
        s32 lead = traffic_gap((r->s >> 8) - road_d);
        s32 far = iabs(lead) > (source ? 1200 : r_far) + 300; // simulation independent of 32X view preset
        if (!far || ((g_race.total_steps + i) & 3) == 0 || !started){
            rival_pose_mode(r,!source || ((g_race.total_steps+i)&3)==0);
#ifdef WITH_VRD_SH2_AI
            if(source && source_absolute_grid && source_slot()==0){
                s32 travel=(r->s>>8)-source_grid_d[i+1];
                if(travel<0)travel=0;
                if(travel<1024){
                    s32 weight=1024-travel;
                    s32 gx=r->x+((source_grid_dx[i]*weight)>>10),gz=r->z+((source_grid_dz[i]*weight)>>10);
                    s32 gy=vrd32x_road_height_near(source_slot(),gx,gz,r->y);
                    if(gy>=0 && iabs(gy-r->y)<=(24<<8) && vrd32x_study_surface(source_slot(),gx,gz)==SURF_ROAD){
                        r->x=gx;r->z=gz;r->y=gy;
                    }
                }
            }
#endif
        }
        if (far) continue;

        // Slipstream: tucked in close behind a car at speed, the air drag drops.
        if (lead > 60 && lead < 450 && iabs(r->lat - plat) < 36 && pspeed > 1200) tow = 1;

        // Contact with the player.
        s32 dx = px - r->x, dz = pz - r->z;
        if (iabs(dx) > 70 || iabs(dz) > 70 || iabs((player->y - r->y) >> 8) > 40) continue;
        s32 native_contact=0;
#ifdef WITH_VRD_NATIVE_SCALE
        native_contact=source && vrd32x_native_scale();
#endif
        if (sb_valid(player)) {
            // Soft-body: retain node-local contact and deformation. For source
            // cars, gate the approximation by the native hull and derive
            // each of the three moving spheres from that hull.
            s32 fx = isin(r->heading >> 6), fz = icos(r->heading >> 6);
            s32 rvx = (r->v * fx) >> 14, rvz = (r->v * fz) >> 14;
            s32 hit = 0, shx = 0, shz = 0;
            s32 radius=22,spacing=28,hub_y=12,center_z=0;
#ifdef WITH_VRD_NATIVE_SCALE
            if(native_contact){
                s32 nx,nz,n,height;
                const s16 (*hull)[2]=vrd32x_race_hull(&n,&height);
                if(iabs(player->y-r->y)>=height*256 || !vrd32x_native_contact_q8(player->x-r->x*256,player->z-r->z*256,player->heading,r->heading,&nx,&nz))continue;
                s32 half=0,zlo=32767,zhi=-32768;
                for(s32 k=0;k<n;k++){if(iabs(hull[k][0])>half)half=iabs(hull[k][0]);if(hull[k][1]<zlo)zlo=hull[k][1];if(hull[k][1]>zhi)zhi=hull[k][1];}
                radius=half;center_z=(zlo+zhi)/2;spacing=(zhi-zlo)/2-radius;if(spacing<0)spacing=0;hub_y=height/2;
            }
#endif
            for (s32 k = -1; k <= 1; k++) {
                s32 h = sb_push(r->x + ((fx * (center_z+spacing*k)) >> 14), (r->y >> 8) + hub_y, r->z + ((fz * (center_z+spacing*k)) >> 14),
                                radius, rvx, rvz, &shx, &shz);
                if (h > hit) hit = h;
            }
            if (!hit) continue;
            if (hit > player->hit) player->hit = hit;
            if (hit > 120) sound_play(SFX_SCRAPE);
            s32 shove = 6;
            r->lat += r->lat > plat ? shove : -shove;
            s32 lim=rival_lane_limit(r);
            if (r->lat > lim) r->lat = lim; else if (r->lat < -lim) r->lat = -lim;
            r->lat_target = r->lat;
            if (lead < 0) r->v = (r->v * 15) >> 4;
            else r->v += 40;
            continue;
        }
        if(player->mode==CAR_CRASH)continue;
        s32 nx,nz,pen;
        s32 new_x=player->x,new_z=player->z,new_vx=player->vx,new_vz=player->vz;
#ifdef WITH_VRD_NATIVE_SCALE
        if(native_contact){
            s32 sides,height;vrd32x_race_hull(&sides,&height);
            if(iabs(player->y-r->y)>=height*256)continue;
            s32 qpen=vrd32x_native_contact_q8(player->x-r->x*256,player->z-r->z*256,player->heading,r->heading,&nx,&nz);
            if(!qpen)continue;
            new_x+=(qpen*nx)>>14;new_z+=(qpen*nz)>>14;
            pen=(qpen+255)>>8;
        }else
#endif
        {
            s32 dist=isqrt(dx*dx+dz*dz);
            if(dist>=54)continue;
            if(!dist){dx=1;dist=1;}
            nx=(dx*16384)/dist;nz=(dz*16384)/dist;pen=54-dist;
            new_x+=(pen*nx)>>6;new_z+=(pen*nz)>>6;
        }
        s32 rvx = (r->v * isin(r->heading >> 6)) >> 14, rvz = (r->v * icos(r->heading >> 6)) >> 14;
        s32 rel = ((player->vx - rvx) * nx + (player->vz - rvz) * nz) >> 14;
        if (rel < 0) {
            new_vx -= (rel * 3 / 2 * nx) >> 14;
            new_vz -= (rel * 3 / 2 * nz) >> 14;
            player->hit = -rel;
            if (-rel > 120) sound_play(SFX_SCRAPE);
        }
        player->x=new_x;player->z=new_z;player->vx=new_vx;player->vz=new_vz;
        // A side hit shoves the rival across the road.
        s32 shove = pen > 8 ? 8 : pen;
        r->lat += r->lat > plat ? shove : -shove;
        s32 lim=rival_lane_limit(r);
        if (r->lat > lim) r->lat = lim; else if (r->lat < -lim) r->lat = -lim;
        r->lat_target = r->lat;
        // Whoever was behind loses a little speed.
        if (lead < 0) r->v = (r->v * 15) >> 4;
        else r->v += 40;
    }
    if (tow && player->mode == CAR_GROUND) {
        s32 vx = player->vx >> 10, vz = player->vz >> 10;
        if (sb_valid(player)) sb_add_velocity(player, vx, vz);
        else { player->vx += vx; player->vz += vz; }
    }
    g_race.slipstream = tow;
}

void race_step(Car *player, s32 started)
{
#ifdef WITH_RD_SOURCE
    if(rd_slot()>=0){if(started){g_race.total_steps++;
        // Native rectangular trigger; the counter is a free-drive diagnostic,
        // not a claim to implement the donor's challenge/scoring state machine.
        s32 inside_gate=rd_gate_contains(rd_slot(),player->x,player->y,player->z);
        if(!rd_practice && inside_gate && !g_race.last_d){g_race.cp_given++;g_race.lap_steps=g_race.total_steps;}
        g_race.last_d=inside_gate;
#ifdef WITH_RD_MODELS
        rd_traffic_step(rd_slot(),player);
#endif
        }
        if(player->x<32*256||player->z<32*256||player->x>(TRACK_WORLD-32)*256||player->z>(TRACK_WORLD-32)*256||player->y< -100*256){
            car_rd_reset(player);
            g_race.last_d=rd_gate_contains(rd_slot(),player->x,player->y,player->z);
        }return;
    }
#endif
    Race *g = &g_race;
    const TrackDef *t = g_track;
#ifdef WITH_VRD_32X_TRACKS
    RaceRecords *records = g->track>=TRACK_VRD_FIRST ? &study_recs : &recs[g->track / TRACKS_PER_SET];
#else
    RaceRecords *records = &recs[g->track / TRACKS_PER_SET];
#endif
    s32 record_index = g->track % TRACKS_PER_SET;
    s32 *best_lap=&records->best_lap[record_index], *best_race=&records->best_race[record_index];
    const s32 source=source_racing();
#ifdef WITH_VRD_SH2_SCENE
    if(source){SourceRecords *r=class_records();best_lap=&r->best_lap[source_slot()];best_race=&r->best_race[source_slot()];}
    s32 y_before=previous_y, finish_num=0, finish_den=0;
    previous_y=player->y;
#endif
    s32 player_before = g->progress, rival_before[MAX_RIVALS];
    s32 x_before = previous_x, z_before = previous_z;
    previous_x = player->x;
    previous_z = player->z;
    if (g->mode == RACE_ARCADE && g->state == RS_RACING)
        for (s32 i = 0; i < rival_count(); i++) rival_before[i] = rivals[i].s;
    TrackHit hit;
    s32 x = player->x >> 8, z = player->z >> 8;
    s32 found;
#ifdef WITH_VRD_SH2_SCENE
    if(source){
        vrd32x_study_set_height_reference(player->y);
        found=track_find_source_road(x,z,player->y>>8,&hit);
        if(found){
#ifdef WITH_VRD_SH2_AI
            s32 d=source_distance(g_track->pts[hit.seg].dist+hit.along);
            s32 grid_zone=source_absolute_grid && source_slot()==0 && d>=source_grid_d[0]-256 && d<=source_grid_d[1]+256;
#else
            s32 grid_zone=0;
#endif
            if((!grid_zone && hit.dist>track_half_width(hit.seg)+20) || track_surface(x,z)!=SURF_ROAD)found=0;
        }
    }else
#endif
    found = track_find_road(x, z, &hit);
#ifdef WITH_VR_ORIGINAL_TRACKS
    // Unlike the 32X staging loops, the three Genesis courses have original
    // collision-category data AND original main-road nodes. Source asphalt
    // pit branches can be far beyond the main route's half-width. They are
    // legal drivable map areas, but *not* evidence of earned main-lap miles.
    // Do not project their motion onto an unrelated racing segment and award
    // phantom checkpoints, or show WRONG WAY using that segment's direction.
    s32 original_branch = g->track >= TRACKS_PER_SET &&
        g->track < TRACKS_PER_SET * 2 &&
        (!found || hit.dist > track_native_half_width(hit.seg, hit.lat) + 16) &&
        track_surface(x, z) == SURF_ROAD;
    if (original_branch) found = 0;
#endif
#ifdef WITH_VRD_SH2_SCENE
    // An off-course car can get stranded on unsupported display scenery.
    // Recovery is an arcade rule, not a fictional source collision barrier.
    // Keep the clock and earned checkpoint mask; never score a teleport.
    if(g->track>=TRACK_VRD_FIRST && started && g->state==RS_RACING && player->mode!=CAR_CRASH){
        // The original meshes may end in empty space, e.g. beside the high
        // Bay Bridge deck. The coarse world-height fallback is zero there,
        // not drivable land. Keep a short grace period for real jumps but
        // do not let a fallen car drive indefinitely under the visible map.
        s32 unsupported=track_surface(x,z)!=SURF_ROAD && vrd32x_visual_ground(source_slot(),x,z)<0;
        s32 stalled=car_softbody && player->throttle && car_speed(player)<100 && source_lap_live;
        // Allow steering/braking before reorienting a car stalled at the edge.
        // The recovery earns no race distance and refunds no time.
        s32 edge_stall=source && player->throttle && player->road_blocked && car_speed(player)<220;
        if(edge_stall)source_edge_steps++;else if(source_edge_steps>0)source_edge_steps--;
        s32 edge_recover=source_edge_steps>=60;
        if(unsupported || (source && !found && car_speed(player)<300) || stalled)source_stranded_steps++;
        else source_stranded_steps=0;
        s32 fell=unsupported && source_stranded_steps>=12 && player->y<player->safe_y-(64<<8);
        if(fell || edge_recover || source_stranded_steps>=120){
            // A stalled damaged or bottomed-out soft-body vehicle must not
            // be placed back in the same wedged heading. Recover to the
            // centre of its previously earned projection, not ahead of it.
            if(source && (stalled || edge_recover) && !unsupported){
                s32 sx,sz,sy,sh,hint=g->hint;
                race_point(safe_d,0,&sx,&sz,&sy,&sh,&hint);
                if(track_surface(sx,sz)==SURF_ROAD){
                    player->safe_x=sx;player->safe_z=sz;player->safe_y=sy;player->safe_heading=sh;
                }
            }
            car_respawn(player);
            game_message("RECOVERED","RETURNED TO ROAD",PAL_CYAN,100);
            // Free Drive has no clock/credit. Arcade charges the recovery
            // tick and never refunds time or pays a skipped checkpoint.
            if(!source){g->total_steps++;return;}
            if(g->time_left>1){g->time_left=vr_cheat_tick(g->time_left);g->total_steps++;if(source_lap_live)g->lap_steps++;return;}
            // With one tick remaining, continue to normal timeout handling.
            x=player->x>>8;z=player->z>>8;found=0;
        }
    }
#endif
    // Ignored projection jumps can offset credit from the actual location.
    // Traffic uses the current projection, or the last one if off the road.
    s32 d = found ? t->pts[hit.seg].dist + hit.along : g->last_d;
#ifdef WITH_VRD_SH2_SCENE
    if(source && found)d=source_distance(d);
#endif
#ifdef WITH_VRD_SH2_SCENE
    s32 before_rival_x=player->x,before_rival_y=player->y,before_rival_z=player->z,before_rival_mode=player->mode;
#endif
    rivals_step(player, started, d, found ? hit.lat : 0);
#ifdef WITH_VRD_SH2_SCENE
    // Rival contact may push the player sideways after car_step.
    if(source && (player->x!=before_rival_x || player->z!=before_rival_z))
        car_source_boundary(player,before_rival_x,before_rival_y,before_rival_z,before_rival_mode);
#endif
#ifdef WITH_VRD_32X_TRACKS
    if (g->track >= TRACK_VRD_FIRST && !source) {
        // Free Drive has no verified starting grid, lap direction or finish.
        // The skeleton is a spawn/camera aid only: NEVER award fictional
        // checkpoints, lap records or WRONG WAY penalties from that path.
        if (found) {
            s32 delta = d - g->last_d;
            if (delta > t->lap / 2) delta -= t->lap;
            if (delta < -t->lap / 2) delta += t->lap;
            if (iabs(delta) < 200) g->progress += delta;
            g->last_d = d;
            g->hint = hit.seg;
        }
        g->wrong_way = g->wrong_steps = g->slipstream = 0;
        if (started) {
            g->total_steps++;
            // Save the actual car pose on any verified drivable BSP road,
            // including side branches far away from the skeleton. Rejoining
            // the imaginary staging centreline used to reset exploration.
            if (!(g->total_steps & 15) && player->mode == CAR_GROUND &&
                track_surface(x, z) == SURF_ROAD) {
                player->safe_x = x;
                player->safe_z = z;
                player->safe_heading = player->heading;
                player->safe_y = player->y;
                safe_progress = g->progress;
                safe_d = g->last_d;
            }
        }
        return;
    }
#endif
    if (found) {
        s32 delta = d - g->last_d;
        if (delta > t->lap / 2) delta -= t->lap;
        if (delta < -t->lap / 2) delta += t->lap;
        if (iabs(delta) < 200) g->progress += delta;   // reject unrelated projection jumps
        g->last_d = d;
        g->hint = hit.seg;
        // Respawn on the centreline here after a wreck.
        if (player->mode == CAR_GROUND && hit.dist < track_half_width(hit.seg) && (g->total_steps & 15) == 0 && (!source_racing() || !car_softbody || car_speed(player)>200)) {
            s32 sx, sz, sy, sh, sint = hit.seg;
            s32 safe=1;
            if(source){ // keep the genuine car pose and bridge elevation
                sx=x;sz=z;sy=player->y;sh=player->heading;
                safe=track_surface(x-16,z)==SURF_ROAD && track_surface(x+16,z)==SURF_ROAD &&
                     track_surface(x,z-16)==SURF_ROAD && track_surface(x,z+16)==SURF_ROAD;
            }else race_point(d, 0, &sx, &sz, &sy, &sh, &sint);
            if(safe){
                player->safe_x = sx;
                player->safe_z = sz;
                player->safe_heading = sh;
                if(source)player->safe_y=sy;
                safe_progress = g->progress;
                safe_d = d;
            }
        }
        // Wrong way follows motion, including reverse gear, within a
        // roughly 120-degree backward cone relative to the road tangent.
        const TrackPt *p = &t->pts[hit.seg];
        s32 speed = car_speed(player);
        s32 along = (player->vx * p->ux + player->vz * p->uz) >> 14;
        if (speed > 300 && along * 2 < -speed && player->mode == CAR_GROUND) g->wrong_steps++;
        else g->wrong_steps = 0;
        g->wrong_way = g->wrong_steps > 45;
    } else {
        // Without a segment there is no meaningful course direction.
        // Clear the warning and the pending streak before road reacquisition.
        g->wrong_steps = 0;
        g->wrong_way = 0;
    }
#ifdef WITH_VR_ORIGINAL_TRACKS
    // Preserve the real point reached in a native side road for recovery.
    // All five footprint probes must remain on source asphalt so a cliff,
    // pit wall or unsupported edge cannot become a respawn position.
    if (original_branch && started && !(g->total_steps & 15) &&
        player->mode == CAR_GROUND &&
        track_surface(x-16, z) == SURF_ROAD &&
        track_surface(x+16, z) == SURF_ROAD &&
        track_surface(x, z-16) == SURF_ROAD &&
        track_surface(x, z+16) == SURF_ROAD) {
        player->safe_x = x;
        player->safe_z = z;
        player->safe_heading = player->heading;
        safe_progress = g->progress;
        safe_d = g->last_d;
    }
#endif
    if (!started) return;

    s32 racing = g->state == RS_RACING;
    if (racing) {
#ifdef WITH_VRD_SH2_AI
        // These original grids lie just beyond the timing gantry. Start
        // the first circuit at green, not after another uncounted lap.
        if(source && source_grid_pending){
            source_grid_pending=0;VrdGridPose p=source_grid_pose(source_slot(),0);
            if(iabs(x-p.x)<128&&iabs(z-p.z)<128&&iabs(d-source_grid_d[0])<128){source_lap_live=1;source_next_gate=1;}
            else source_partial_lap=0;
        }
#endif
#ifdef WITH_VRD_SH2_SCENE
        if(!source || source_lap_live)g->lap_steps++;
#else
        g->lap_steps++;
#endif
        g->total_steps++;
        if (g->extend_flash > 0) g->extend_flash--;
        if (g->mode == RACE_ARCADE) {
            g->time_left=vr_cheat_tick(g->time_left);
            if (
#ifdef WITH_GENESIS_CHEATS
                !vr_cheat_run.freeze &&
#endif
                g->time_left > 0 && g->time_left <= 600 && g->time_left % 60 == 0) sound_play(SFX_BEEP);
        }
        s32 lap_due=0;
#ifdef WITH_VRD_SH2_SCENE
        if(source && found && player->mode!=CAR_CRASH){
            const s32 base=g->lap*t->lap;
            const VrdRaceGate *start=vrd32x_race_gate(source_slot(),0);
            s32 at_start=vrd32x_gate_cross(start,x_before,y_before,z_before,
                    previous_x,previous_y,previous_z,&finish_num,&finish_den);
            if(at_start){
                if(source_lap_live && source_next_gate==0 &&
                   iabs(g->progress-base-t->lap)<=SOURCE_GATE_DRIFT &&
                   source_gate_local(d,0)){
                    // Physical finish after both physical checkpoints. Snap
                    // integral route progress to the source line; crossing
                    // fraction below determines exact finishing order.
                    lap_due=1;g->progress=base+t->lap;
                    source_next_gate=1;source_paid_mask=0;
                }else if(!source_lap_live || g->progress>base+512 || source_next_gate==0){
                    // Start or restart an invalid/missed-checkpoint lap.
                    // Do not pay the same time extension twice on a retry.
                    source_lap_live=1;source_next_gate=1;
                    g->progress=base;g->lap_steps=0;
#ifdef WITH_VRD_SH2_AI
                    source_partial_lap=0;
#endif
                    if(g->total_steps>60)game_message("START LINE","PASS BOTH CHECKPOINTS",PAL_CYAN,100);
                }
            }else if(source_lap_live && source_next_gate>0){
                const VrdRaceGate *cp=vrd32x_race_gate(source_slot(),source_next_gate);
                if(iabs(g->progress-base-cp->relative_d)<=SOURCE_GATE_DRIFT &&
                   source_gate_local(d,cp->relative_d) &&
                   vrd32x_gate_cross(cp,x_before,y_before,z_before,previous_x,previous_y,previous_z,0,0)){
                    // Remove small projection drift at the authenticated
                    // gate, rather than accumulating it until the finish.
                    // Preserve the post-crossing position for the next tick.
                    g->progress=base+d;
                    if(safe_d==d && (player->safe_x==x && player->safe_z==z))safe_progress=g->progress;
                    s32 n=source_next_gate;
                    source_next_gate=(n==2)?0:2;
                    if(!(source_paid_mask&(1<<n))){
                        source_paid_mask|=1<<n;
                        g->cp_given++;
                        g->time_left=vr_cheat_award(g->time_left,source_section_time(n));g->extend_flash=120;
                        game_message(n==1?"CHECKPOINT 1":"CHECKPOINT 2","EXTENDED TIME",PAL_GREEN,120);
                        sound_play(SFX_CHECKPOINT);
                    }
                }
            }
        }
#endif
        // Legacy custom/Genesis routes keep their existing half-lap rule.
        if (!source && g->progress >= g->lap * t->lap + t->lap / 2 && g->cp_given <= g->lap && g->lap < g->laps) {
            g->cp_given = g->lap + 1;
            if (g->mode == RACE_ARCADE) {
                g->time_left=vr_cheat_award(g->time_left,t->cp_time*60);
                g->extend_flash = 120;
                game_message("CHECKPOINT", "EXTENDED TIME", PAL_GREEN, 120);
                sound_play(SFX_CHECKPOINT);
            }
        }
        // Lap line.
        if (lap_due || (!source && g->progress >= (g->lap + 1) * t->lap)) {
            if (g->lap < MAX_LAPS) g->lap_times[g->lap] = g->lap_steps;
            s32 complete=1;
#ifdef WITH_VRD_SH2_AI
            if(source && source_partial_lap && !g->lap){complete=0;source_partial_lap=0;}
#endif
            if (complete && (!g->best_lap || g->lap_steps < g->best_lap)) g->best_lap = g->lap_steps;
            char a[24], b[24];
            s32 record = !vr_cheat_active() && complete && (!*best_lap || g->lap_steps < *best_lap);
            put_race_time(put(b, record ? "BEST LAP " : "LAP "), g->lap_steps);
            if (record) {
                *best_lap = g->lap_steps;
                g->new_best_lap = 1;
            }
            g->lap++;
            g->lap_steps = 0;
            if (g->lap >= g->laps) {
                g->state = RS_GOAL;
                g->end_timer = 0;
                if (!vr_cheat_active() && g->mode == RACE_ARCADE &&
                    (!*best_race || g->total_steps < *best_race)) {
                    *best_race = g->total_steps;
                    g->new_best_race = 1;
                }
                game_message("GOAL!", b, PAL_YELLOW, 600);
                sound_play(SFX_BEST);
            } else {
                if (g->mode == RACE_ARCADE) {
#ifdef WITH_VRD_SH2_SCENE
                    if(source)g->time_left=vr_cheat_award(g->time_left,source_section_time(0));else
#endif
                    g->time_left=vr_cheat_award(g->time_left,t->cp_time*60);
                    g->extend_flash = 120;
                }
                if (g->lap == g->laps - 1 && g->mode == RACE_ARCADE) put(a, "FINAL LAP");
                else put_num(put(a, "LAP "), g->lap + 1);
                game_message(a, b, record ? PAL_GREEN : PAL_WHITE, 150);
                sound_play(record ? SFX_BEST : SFX_LAP);
            }
            if (!vr_cheat_active() && (record || g->state == RS_GOAL))
                race_records_save(g->track);
        }
        // A checkpoint or lap reached on the last clock tick still counts.
        // Resolve those crossings first, then end only an unfinished race
        // whose clock remains empty after any earned time extension.
        if (g->mode == RACE_ARCADE && g->state == RS_RACING && g->time_left == 0) {
            g->state = RS_TIMEOVER;
            g->end_timer = 0;
            game_message("TIME OVER", "", PAL_RED, 600);
            sound_play(SFX_FAIL);
        }
    } else {
        g->end_timer++;
    }

    // Running order.
    s32 pos = 1;
    for (s32 i = 0; i < rival_count() && g->mode == RACE_ARCADE; i++)
        if ((rivals[i].s >> 8) > g->progress) pos++;
    // At the flag, classify by crossing time, not distance driven after it.
    if (racing && g->state == RS_GOAL && g->mode == RACE_ARCADE) {
        s32 goal = g->laps * t->lap, goal_q8 = goal * 256;
        long long player_need = goal - player_before;
        long long player_move = g->progress - player_before;
        // Credit is integral and can jump at a route's closing seam. Use
        // the actual Q8 movement across the start point's perpendicular
        // plane when available, retaining all dot-product precision.
        // The credit rules above still decide whether this lap is earned.
#ifdef WITH_VRD_SH2_SCENE
        if(source){player_need=finish_num;player_move=finish_den;}else
#endif
        {
        const TrackPt *line = &t->pts[0];
        s32 lx = line->x * 256, lz = line->z * 256;
        long long side_before = (long long)(x_before - lx) * line->ux +
                                (long long)(z_before - lz) * line->uz;
        long long side_after = (long long)(previous_x - lx) * line->ux +
                               (long long)(previous_z - lz) * line->uz;
        if (side_before <= 0 && side_after >= 0 && side_after > side_before) {
            player_need = -side_before;
            player_move = side_after - side_before;
        }
        }
        pos = 1;
        for (s32 i = 0; i < rival_count(); i++) {
            s32 before = rival_before[i], after = rivals[i].s;
            if (before >= goal_q8) pos++;
            else if (after >= goal_q8 && player_need > 0 && player_move > 0) {
                // Compare fractions of this step without division. Exact
                // ties favor the player, as with the strict running order.
                if ((long long)(goal_q8 - before) * player_move <
                    (long long)player_need * (after - before)) pos++;
            }
        }
    }
    // Include movement on the goal tick, then freeze the finishing place.
#ifdef WITH_GENESIS_CHEATS
    if(racing && g->state==RS_GOAL && g->mode==RACE_ARCADE && vr_cheat_run.first)pos=1;
#endif
    if (racing) g->position = pos;
}

s32 race_done(void)
{
    return g_race.state != RS_RACING && g_race.end_timer > 240;
}

// ---------------------------------------------------------------- drawing

void race_draw_rivals(void)
{
#ifdef WITH_RD_MODELS
    if(rd_slot()>=0){rd_traffic_draw(rd_slot());return;}
#endif
    if (g_race.mode != RACE_ARCADE) return;
    // Only the nearest gets the detailed car; the rest are simple shapes.
    s32 depth[MAX_RIVALS], near0 = -1;
    for (s32 i = 0; i < rival_count(); i++) {
        const Rival *r = &rivals[i];
        s32 side;
        depth[i] = r_depth(r->x, r->z, &side);
        if (iabs(side)*5 >= depth[i]*4+60*7)depth[i]=-1;
        if (depth[i] < 0 || depth[i] > r_far) { depth[i] = -1; continue; }
        if (near0 < 0 || depth[i] < depth[near0]) near0 = i;
    }
#ifdef WITH_VRD_SH2_AI
    if(source_racing()){
        // Closest first. Limit the number of 30-face middle models so
        // 15 rivals cannot consume the scene's 640-face display list.
        // Remaining visible cars still use the actual source far model.
        s32 detailed=0;
        for(s32 j=0;j<rival_count();j++){
            s32 best=-1;
            for(s32 i=0;i<rival_count();i++)if(depth[i]>=0 && (best<0 || depth[i]<depth[best]))best=i;
            if(best<0)break;
            const Rival *r=&rivals[best];s32 d=depth[best];depth[best]=-1;
            // Sega's original far LOD was selected beyond roughly 700
            // native horizontal units (350 at this GBA map scale). Use
            // player-relative distance, not chase-camera depth, so zoom
            // changes do not select a different race vehicle model.
            s32 relative=iabs(r->x-(previous_x>>8))+iabs(r->z-(previous_z>>8));
            if(g_opt[OPT_RENDER_RANGE]==5){
                // Explicit performance mode: preserve all AI physics, use distant source meshes sooner.
                if(relative<=65 && detailed==0 && r_faces_free()>460){detailed++;d=-1;}
                else if(relative<=130 && detailed<1 && r_faces_free()>380){detailed++;d=0;}
                else d=901;
            }else if(g_opt[OPT_RENDER_RANGE]>=3){
                if(relative<=85 && detailed==0 && r_faces_free()>460){detailed++;d=-1;}
                else if(relative<=235 && detailed<2 && r_faces_free()>380){detailed++;d=0;}
                else d=901;
            }else if(relative<=165 && detailed==0 && r_faces_free()>460){detailed++;d=-1;}
            else if(relative<=350 && detailed<4 && r_faces_free()>380){detailed++;d=0;}
            else d=901;
#if defined(WITH_VRD_SH2_VEHICLES) && defined(WITH_VRD_NATIVE_SCALE)
            car_draw_native_rival(r->x,r->y,r->z,r->heading,r->pitch,r->roll,r->color,d);
#else
            car_draw_rival(r->x,r->y>>8,r->z,r->heading,r->pitch,r->roll,r->color,d);
#endif
        }
        return;
    }
#endif
    for (s32 i = 0; i < rival_count(); i++) {
        if (depth[i] < 0) continue;
        const Rival *r = &rivals[i];
        s32 d = i == near0 ? depth[i] : depth[i] < 320 ? 320 : depth[i];
        car_draw_rival(r->x, r->y >> 8, r->z, r->heading, r->pitch, r->roll, r->color, d);
    }
}

static const char *ordinal(s32 pos){
    // 11th/12th/13th are exceptions even with the full 16-car field.
    if(pos%100>=11 && pos%100<=13)return "TH";
    switch(pos%10){case 1:return "ST";case 2:return "ND";case 3:return "RD";default:return "TH";}
}

void race_hud(const Car *car, s32 frame)
{
    const Race *g = &g_race;
    char buf[24], *p;
#ifdef WITH_VRD_32X_TRACKS
    s32 study = g->track>=TRACK_VRD_FIRST && !source_racing();
#else
    s32 study = 0;
#endif
    if(study){
        hud_text(6,3,rd_slot()>=0?"RACE DRIVIN ROADS":"32X SOURCE DRIVE",0,PAL_YELLOW);
        hud_text_right(236,3,"FREE DRIVE",0,PAL_CYAN);
        #ifdef WITH_RD_MODELS
        if(rd_slot()>=0 && rd_traffic_active_count){p=put_num(buf,rd_traffic_active_count);put(p,rd_traffic_chase?" PACE CAR":" TRAFFIC");hud_text_right(236,13,buf,0,PAL_WHITE);}
        else
#endif
        hud_text_right(236,13,"NO LAP RESULTS",0,PAL_WHITE);
#ifdef WITH_RD_SOURCE
        if(rd_slot()>=0 && !rd_practice){
            p=put(buf,"GATE VISITS ");put_num(p,g->cp_given);hud_text_right(236,23,buf,0,PAL_CYAN);
            if(g->cp_given){p=put(buf,"LAST ");put_race_time(p,g->lap_steps);hud_text_right(236,33,buf,0,PAL_WHITE);}
        }
#endif
    }else if (g->mode == RACE_ARCADE) {
        hud_text_centered(3, "TIME", 0, PAL_YELLOW);
        s32 secs = (g->time_left + 59) / 60;
#ifdef WITH_GENESIS_CHEATS
        if(vr_cheat_run.freeze)put(buf,"INF");else
#endif
        put_num(buf, secs);
        s32 pal = g->extend_flash ? PAL_GREEN : secs <= 10 && (frame & 32) ? PAL_RED : PAL_WHITE;
        hud_text_huge(16, buf, pal);
        hud_text(6, 3, "POS", 0, PAL_CYAN);
        p = put_num(buf, g->position);
        put(p, ordinal(g->position));
        hud_text(6, 12, buf, 1, PAL_CYAN);
        p = put(buf, "/");
        put_num(p, rival_count() + 1);
        hud_text(6, 29, buf, 0, PAL_CYAN);
        if (g->slipstream && (frame & 8)) hud_text(6, 40, "SLIPSTREAM", 0, PAL_GREEN);
    } else {
        hud_text(6, 3, "FREE RUN", 0, PAL_YELLOW);
    }
    if (!study) {
#ifdef WITH_VRD_SH2_SCENE
    if(source_racing() && g->state==RS_RACING){
        const char *next=!source_lap_live?"START LINE":source_next_gate==1?"NEXT: CP 1":source_next_gate==2?"NEXT: CP 2":"NEXT: FINISH";
        hud_text_right(236,33,next,0,PAL_CYAN);
    }
#endif
    s32 lap = g->lap + 1 > g->laps ? g->laps : g->lap + 1;
    p = put(buf, "LAP ");
    p = put_num(p, lap);
    if (g->mode == RACE_ARCADE) { p = put(p, "/"); put_num(p, g->laps); }
    hud_text_right(236, 3, buf, 0, PAL_YELLOW);
    put_race_time(buf, g->state == RS_RACING ? g->lap_steps : g->lap_times[g->lap ? g->lap - 1 : 0]);
    hud_text_right(236, 13, buf, 0, PAL_WHITE);
    s32 best = g->best_lap ? g->best_lap : race_best_lap(g->track);
    if (best) {
        p = put(buf, "BEST ");
        put_race_time(p, best);
        hud_text_right(236, 23, buf, 0, PAL_CYAN);
    }
    }

#ifdef WITH_GENESIS_CHEATS
    if(vr_cheat_active())hud_text_right(236,43,"CHEAT RUN",0,PAL_YELLOW);
#endif
    // Speed and revs, bottom right.
    s32 mph = (car_speed(car) * 67) / 2560;
    put_num(buf, g_opt[OPT_UNITS] ? mph * 16 / 10 : mph);
    hud_text_right(212, 140, buf, 1, PAL_YELLOW);
    hud_text(216, 146, g_opt[OPT_UNITS] ? "KMH" : "MPH", 0, PAL_YELLOW);
    hud_tach(160, 130, car->rpm);
    if (!study && g->wrong_way && (frame & 16)) hud_text_centered(98, "WRONG WAY", 1, PAL_RED);
}

// ---------------------------------------------------------------- results

void race_results(void)
{
    const Race *g = &g_race;
    static char left[12][16] EWRAM_BSS, right[12][16] EWRAM_BSS;
    const char *lp[12], *rp[12];
    u8 hi[12];
    s32 n = 0;
    for (s32 i = 0; i < 12; i++) { lp[i] = left[i]; rp[i] = right[i]; hi[i] = 0; }
    put(left[n], "COURSE");
    put(right[n++], g_tracks[g->track].name);
#if defined(WITH_VR_ORIGINAL_TRACKS) || defined(WITH_VRD_SH2_SCENE)
    put(left[n], "COURSE SET");
    put(right[n++], source_racing()?"32X ARCADE":track_set_name(g->track / TRACKS_PER_SET));
#endif
#ifdef WITH_VRD_RACE_GARAGE
    if(source_racing()){put(left[n],"VEHICLE");put(right[n++],vrd32x_race_vehicle_name());}
#endif
    if (g->mode == RACE_ARCADE) {
        put(left[n], "POSITION");
        if (g->state == RS_GOAL) { char *p = put_num(right[n], g->position); put(p, ordinal(g->position)); }
        else put(right[n], "--");
        hi[n++] = g->state == RS_GOAL && g->position == 1;
        put(left[n], "TOTAL TIME");
        if (g->state == RS_GOAL) put_race_time(right[n], g->total_steps);
        else put(right[n], "--");
        hi[n++] = g->new_best_race;
    }
    for (s32 i = 0; i < g->lap && i < MAX_LAPS && n < 10; i++) {
        put_num(put(left[n], "LAP "), i + 1);
        put_race_time(right[n], g->lap_times[i]);
        hi[n++] = g->lap_times[i] == g->best_lap;
    }
    put(left[n], "COURSE RECORD");
    if (race_best_lap(g->track)) put_race_time(right[n], race_best_lap(g->track));
    else put(right[n], "--");
    hi[n++] = g->new_best_lap;
    const char *title = g->state == RS_GOAL ? (g->mode == RACE_ARCADE && g->position == 1 ? "WINNER!" : "GOAL") :
                        g->state == RS_TIMEOVER ? "GAME OVER" : "RESULTS";
    menu_freeze();
    menu_table(title, lp, rp, hi, n, vr_cheat_active()?"CHEAT RUN - NO RECORDS":"A CONTINUE");
}
