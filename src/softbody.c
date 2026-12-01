// Soft-body car physics, after BeamNG.drive.
//
// The body is 18 point masses (nodes): a lower ring along the sills, an
// upper ring along the beltline, the four roof corners and the two tips of
// the rear wing. Springs (beams) join every pair of frame nodes closer than
// 50 units, about 80 in all, and each step they are pulled back toward their
// rest lengths a few times over (Verlet integration with position-based
// constraints). A beam squeezed or stretched past its yield point takes a
// permanent set, so a wall at speed crumples the nose for good, and the
// wing's mounts snap clean off.
//
// The wheels are four heavier hubs, each held under its corner by a slider
// that lets it move up and down within the suspension travel, pushed down by
// a damped spring. The tyres grip with a friction circle: each wheel's load
// (from its spring) limits how hard it can corner, brake and drive combined,
// so weight transfer, wheelspin, power oversteer and lift-off slides come out
// of the simulation rather than being scripted. Tyre and suspension forces
// act on the body as a whole (a rigid impulse, so the car isn't torn apart
// by its own tyres); walls, the ground and other cars push on single nodes,
// and that is what bends the frame. A hard enough knock tears a wheel off.
//
// Units: positions Q8 world units (20 units = 1 m), velocities Q8 units per
// step (1/60 s), axes Q14, angular velocity Q16 radians per step. Every
// node weighs 1 except the hubs (3).
#include "softbody.h"
#include "world.h"
#include "track.h"
#include "rd_surface.h"
#ifdef WITH_RD_CLASSIC
#include "rd_classic.h"
static RdClassicState rd_classic_state EWRAM_BSS;
static s32 classic_active;
static u32 rd_classic_steps EWRAM_BSS;
#endif
#ifdef WITH_RD_MODELS
#include "vrd32x_sh2_scene.h"
#endif
#ifdef WITH_RD_SOURCE
static s32 rd_active=-1;
static s32 rd_gravity;
// Explicit player option, scoped to the two native stunt courses.
s32 rd_loop_aid;
#include "rd_loop_aid_bounds.h"
static inline s32 rd_loop_zone(const Car *c){
    if((u32)rd_active>=2)return 0;
    const s16 *b=rd_loop_aid_bounds[rd_active];
    s32 x=c->x>>8,y=c->y>>8,z=c->z>>8;
    if(x<b[0] || x>b[1] || y<b[2] || y>b[3] || z<b[4] || z>b[5])return 0;
    // Individual native road sections, with a margin for steering and
    // brief airborne travel. A large map-wide box grants thrust in empty space.
    for(s32 i=rd_loop_aid_offsets[rd_active];i<rd_loop_aid_offsets[rd_active+1];i++){
        const s16 *p=rd_loop_aid_sections[i];
        if(x>=p[0] && x<=p[1] && y>=p[2] && y<=p[3] && z>=p[4] && z<=p[5])return 1;
    }
    return 0;
}
static s16 rd_hub_normal[4][3] EWRAM_BSS;
#endif
#include "game.h"
#include "hud.h"
#include "sound.h"
#include "tune.h"
#ifdef WITH_VRD_SH2_SCENE
#include "vrd32x_study.h"
#ifdef WITH_VRD_NATIVE_SCALE
#include "vrd32x_vehicle.h"
#endif
#endif

s32 car_softbody = 1;

#define NF       16                 // frame nodes
#define NB       18                 // ... plus the wing tips
#define NN       22                 // ... plus the four hubs
#define HUB0     NB
#define MAXBEAMS 96
#define ITER     3                  // constraint passes per step
#define STIFF    200                // beam stiffness per pass, of 256
#define HUB_M    3
#define TOTAL_M  (NB + 4 * HUB_M)
#define INV_M    (65536 / TOTAL_M)
#define WHEEL_R  7
#define DROOP    (5 << 8)           // suspension travel below the design height
#define BUMP     (4 << 8)           // ... and above it
#define C_DAMP   ((420 * tn.damp) >> 8)  // Q8: about half of critical
#define K_ROLL   tn.roll            // anti-roll bars, Q8 of the spring rate (128)
#define SUSP_MAX (7 * HUB_M << 15)  // most k + 2c the step holds, Q16 (stock 376000, Jupiter 464000)
#define NODE_R   (1 << 8)
#ifdef WITH_RD_SOURCE
#define G        (rd_active>=0 ? rd_gravity : car_g)
#else
#define G        car_g
#endif
#define BRAKE    tn.brake           // 31
#define REV_ACC  10
#define REV_MAX  (-1024)
#define A0       tn.a0              // 16
#define CRASH_WALL tn.crash_wall    // 1700
#define CRUSH    560                // most speed a knock takes off the car in one step: past it, the frame crumples
#define MAXC     24
#define VMAX     6000               // fastest any node moves, Q8 per step

// The car at rest, in its own units: x right, y up, z forward, origin on the
// ground under the middle of the car.
static const s8 rest[NN][3] = {
    { -20, 5, 40 },  { 20, 5, 40 },   { -20, 5, 0 },   { 20, 5, 0 },     // 0-5 sills
    { -20, 5, -42 }, { 20, 5, -42 },
    { -19, 11, 42 }, { 19, 11, 42 },  { -20, 17, 4 },  { 20, 17, 4 },    // 6-11 beltline
    { -20, 17, -42 }, { 20, 17, -42 },
    { -15, 29, -2 }, { 15, 29, -2 },  { 15, 29, -18 }, { -15, 29, -18 }, // 12-15 roof
    { -20, 26, -41 }, { 20, 26, -41 },                                   // 16-17 wing tips
    { -17, 7, 30 },  { 17, 7, 30 },   { -17, 7, -30 }, { 17, 7, -30 },   // 18-21 hubs
};
// Wing mounts (these can snap).
static const u8 wing_beams[][2] = {
    { 16, 10 }, { 16, 11 }, { 16, 15 }, { 16, 17 }, { 17, 11 }, { 17, 10 }, { 17, 14 },
};

typedef struct { s32 x, y, z, px, py, pz; } Node;
typedef struct {
    u8 a, b, alive, snaps;
    s32 r, r0;          // rest length now and as built, Q6
    s32 r2;             // r squared, Q12
    s32 inv2r;          // (1 << 20) / 2r
    s32 kr;             // stiffness / r, scaled for a half share at each end
    s32 yield, snap;    // strains (as lengths, Q6) where it bends and breaks
} Beam;

static Node nd[NN];
EWRAM_BSS static Beam bm[MAXBEAMS];
static s32 nbeams;
static s32 ax_r[3], ax_u[3], ax_f[3];   // body axes, Q14
static s32 cen[3];                      // centroid of the frame nodes, Q8
static s32 hub_loc[4][3];               // where each hub sits, relative to cen, Q8
static s32 inv_i[3];                    // inverse inertia about R, U, F: Q24 per unit^2
static s32 accv[3], accw[3];            // rigid impulse gathered this step: Q16, Q20
static u8  hub_on[4];
static s32 hub_s[4];                    // spring compression last step, Q8
static s32 hub_load[4];
static s32 toe[4];                      // bent steering, 1024 units per turn
static s32 hub_spin[4];
#ifdef WITH_RD_SCALE_PRECISION
static s32 rd_spin_remainder[4];
#if defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS)
static s32 rd_rig_kind=-1;
static s32 rd_hub_delta[4][3],rd_hub_radius[4];
static s32 rd_steer_wheelbase=60*256;
static s32 requested_rd_rig(void){return rd_slot()>=0&&rd_vehicle_kind<3?rd_vehicle_kind:-1;}
#endif
#endif
#ifdef WITH_VRD_NATIVE_SCALE
static s32 vrd_rig_kind=-1;
static s32 vrd_rig_bounds[2][3],vrd_rig_hubs[4][4];
static s32 requested_vrd_rig(void){return vrd32x_study_slot()>=0 && vrd32x_native_scale()?(g_vrd_race_vehicle<3?g_vrd_race_vehicle:0):-1;}
#endif
static s32 dmg;                         // permanent set taken by the beams, Q6
static s32 wheels_off, wing_off;
static s32 air, launch_x, launch_z, upside_steps, water_steps, crash_cool;
static s32 prev_r[3], prev_u[3], prev_f[3];
static s32 safe_timer, hub_land;
static s32 stress;                      // steps left to solve the frame carefully after a knock
static s32 hub_gh[4];                   // ground under each hub this step
static s32 stop_t[4], stop_l[4];        // impulse per unit of tyre slip, sideways and along (Q8)
static s32 gp_ok, gp_x, gp_z, gp_h, gp_gx, gp_gz;   // the ground round the car as a plane
static s32 gp_seg = -1;                             // on a circuit: the stretch the car is on
static s32 step_n;
#ifdef WITH_VRD_SH2_SCENE
static s32 source_ground_slot=-1,source_ground_ref;
#endif

#define GP_R 46

// Ground height (Q8) at (x, z) in world units: from the plane when the car
// sits on one, which saves most of the world queries.
static s32 ground(s32 x, s32 z)
{
#ifdef WITH_RD_SOURCE
    if(rd_active>=0)return rd_ground_height(rd_active,x,z);
#endif
#ifdef WITH_VRD_SH2_SCENE
    if(source_ground_slot>=0){
        // Wheel contacts at the edge must not sample the display mesh's
        // roof/terrain height or a different overpass layer. Use only
        // the car's native road and extend its local edge under a wheel
        // whose center falls just outside the supported road samples.
        s32 h=vrd32x_road_height_near(source_ground_slot,x,z,source_ground_ref);
        if(h<0 || h-source_ground_ref>(24<<8) || h-source_ground_ref<-(24<<8))return source_ground_ref;
        return h;
    }
#endif
    if (gp_seg >= 0) return track_height_near(gp_seg, x, z);
    s32 dx = x - gp_x, dz = z - gp_z;
    if (gp_ok && dx < GP_R && dx > -GP_R && dz < GP_R && dz > -GP_R)
        return gp_h + gp_gx * dx + gp_gz * dz;
    return world_height(x, z);
}
static const Car *owner;                // the car the frame belongs to (0: none built)
static s32 parked;                      // the arcade model had the car for a while
static s32 cl_rest[3];                  // centroid of the frame at rest, car units Q8
static s32 out_x, out_z;                // where we last put it

static s32 iabs(s32 v) { return v < 0 ? -v : v; }
// RD player, frame, suspension, and roads share the native half-scale.
// Keep the custom frame and its calibration unchanged.
static inline s32 rest_q8(s32 i,s32 k){
#ifdef WITH_VRD_NATIVE_SCALE
    if(vrd_rig_kind>=0){
        if(i>=HUB0)return vrd_rig_hubs[i-HUB0][k];
        // Keep the source anchor and dimensions. The deformable cage remains
        // an approximation, inset by its collision-node radius.
        static const s8 lo[3]={-20,5,-42},hi[3]={20,29,42};
        s32 a=vrd_rig_bounds[0][k]+96,b=vrd_rig_bounds[1][k]-96;
        return a+(b-a)*(rest[i][k]-lo[k])/(hi[k]-lo[k]);
    }
#endif
    s32 v=rest[i][k]*256;
#if defined(WITH_RD_SCALE_PRECISION) && defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS)
    if(rd_rig_kind>=0){if(i>=HUB0)v+=rd_hub_delta[i-HUB0][k];v=rd_native_player_scale(v);}
#endif
    return v;
}
static inline s32 rig_scale(s32 v){
#ifdef WITH_VRD_NATIVE_SCALE
    if(vrd_rig_kind>=0)return v*3/8;
#endif
#if defined(WITH_RD_SCALE_PRECISION) && defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS)
    if(rd_rig_kind>=0)return rd_native_player_scale(v);
#endif
    return v;
}
static inline s32 wheel_radius_q8(s32 w){
#ifdef WITH_VRD_NATIVE_SCALE
    if(vrd_rig_kind>=0)return vrd_rig_hubs[w][3];
#endif
#if defined(WITH_RD_SCALE_PRECISION) && defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS)
    if(rd_rig_kind>=0)return rig_scale(rd_hub_radius[w]);
#endif
    (void)w;return WHEEL_R*256;
}
// Rounded shift: plain >> rounds toward minus infinity, and summed over many
// small impulses that bias would push the car steadily one way.
#define RS(v, n) (((v) + (1 << ((n) - 1))) >> (n))

void sb_invalidate(void) { owner = 0; }
void sb_park(void) { parked = 1;
#ifdef WITH_RD_CLASSIC
    classic_active=0;
#endif
}
s32 sb_valid(const Car *c) {
#ifdef WITH_VRD_NATIVE_SCALE
    if(vrd_rig_kind!=requested_vrd_rig())return 0;
#endif
#if defined(WITH_RD_SCALE_PRECISION) && defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS)
    if(rd_rig_kind!=requested_rd_rig())return 0;
#endif
    return owner == c && !parked;
}

// Only synchronize when ownership really changes. The public velocity
// during a normal soft-body step remains its integration sample, so
// gameplay controllers do not unexpectedly change their feedback timing.
void sb_handoff_velocity(Car *c)
{
    if(!sb_valid(c))return;
    s32 v[3]={0,0,0};
    for(s32 i=0;i<NF;i++)for(s32 k=0;k<3;k++)
        v[k]+=(&nd[i].x)[k]-(&nd[i].px)[k];
    c->vx=v[0]>>4;c->vy=v[1]>>4;c->vz=v[2]>>4;
}

s32 sb_damage(void) { s32 d = dmg / 160; return d > 100 ? 100 : d; }
s32 sb_wheels_off(void) { return wheels_off; }

static s32 attached(s32 i)
{
    if (i < NF) return 1;
    if (i < NB) return !wing_off;
    return hub_on[i - HUB0];
}

void sb_add_velocity(Car *c, s32 vx, s32 vz)
{
    if (!c || owner != c) return;
    c->vx += vx;
    c->vz += vz;
    // Verlet velocity lives in the previous positions. A shared addition
    // preserves the current shape and angular motion, including dents.
    for (s32 i = 0; i < NN; i++) {
        if (!attached(i)) continue;
        nd[i].px -= vx;
        nd[i].pz -= vz;
    }
}

#ifdef WITH_VRD_SH2_SCENE
void sb_road_correct(Car *c,s32 x,s32 y,s32 z,s32 vx,s32 vy,s32 vz)
{
    if(owner!=c)return;
    s32 dx=x-c->x,dy=y-c->y,dz=z-c->z;
    s32 dvx=vx-c->vx,dvy=vy-c->vy,dvz=vz-c->vz;
    for(s32 i=0;i<NN;i++)if(attached(i)){
        nd[i].x+=dx;nd[i].px+=dx-dvx;
        nd[i].y+=dy;nd[i].py+=dy-dvy;
        nd[i].z+=dz;nd[i].pz+=dz-dvz;
    }
    cen[0]+=dx;cen[1]+=dy;cen[2]+=dz;
    out_x+=dx;out_z+=dz;
    gp_ok=0;gp_seg=-1;
}
#endif

static void beam_set(Beam *b, s32 r)
{
    b->r = r;
    b->r2 = r * r;
    b->inv2r = (1 << 20) / (2 * r);
    b->kr = (STIFF << 11) / r;
    b->yield = r / 12;
    b->snap = (r * 3) >> 3;
}

static void add_beam(s32 a, s32 b, s32 snaps)
{
    if (nbeams >= MAXBEAMS) return;
    s32 dx = rest[a][0] - rest[b][0], dy = rest[a][1] - rest[b][1], dz = rest[a][2] - rest[b][2];
    Beam *m = &bm[nbeams++];
    m->a = a; m->b = b; m->alive = 1; m->snaps = snaps;
    m->r0 = rig_scale(isqrt((dx * dx + dy * dy + dz * dz) << 12));
#ifdef WITH_VRD_NATIVE_SCALE
    if(vrd_rig_kind>=0){
        s32 x=(rest_q8(a,0)-rest_q8(b,0))/4,y=(rest_q8(a,1)-rest_q8(b,1))/4,z=(rest_q8(a,2)-rest_q8(b,2))/4;
        m->r0=isqrt((u32)(x*x+y*y+z*z));
    }
#endif
    beam_set(m, m->r0);
}

// Q8 vector in, Q14 unit vector out.
static void normalize(s32 *v)
{
    u32 l2 = (u32)(v[0] * v[0]) + (u32)(v[1] * v[1]) + (u32)(v[2] * v[2]);
    s32 l = isqrt(l2);
    if (!l) { v[0] = 0; v[1] = 0; v[2] = 16384; return; }
    for (s32 k = 0; k < 3; k++) v[k] = (v[k] * 16384) / l;
}

static inline s32 dot14(const s32 *a, const s32 *b)
{
    return RS(a[0] * b[0] + a[1] * b[1] + a[2] * b[2], 14);
}

static s32 corr[3][3];                  // the frame's own axes at rest, in car axes

#if defined(WITH_VRD_NATIVE_SCALE) && defined(WITH_VRD_MIRROR_FRAME)
// Experimental nearest-even fixed point rounding. Unlike floor or
// half-away-from-zero, it also preserves reflection about an integer
// coordinate on ties: rounding a value shifted by an even integer
// commutes with the shift. All callers use bits >= 2.
static inline s32 frame_even32(s32 value, unsigned bits)
{
    u32 magnitude = value < 0 ? 0u - (u32)value : (u32)value;
    u32 q = magnitude >> bits;
    u32 rem = magnitude & ((1u << bits) - 1u), half = 1u << (bits - 1);
    q += rem > half || (rem == half && (q & 1u));
    return value < 0 ? -(s32)q : (s32)q;
}

// Keep all calculations local until the entire frame is valid. The
// original frame routine remains the fallback for degenerate or very
// damaged geometry. The experiment is deliberately not a recovery fix.
static int frame_deluxe_mirror(void)
{
    static const u8 front[4] = {0,1,6,7}, back[4] = {4,5,10,11};
    s32 sum[3] = {0,0,0}, f[3] = {0,0,0}, r[3] = {0,0,0};
    const s32 anchor[3] = {nd[0].x,nd[0].y,nd[0].z};
    for (s32 i = 0; i < NF; ++i) {
        const s32 p[3] = {nd[i].x,nd[i].y,nd[i].z};
        for (s32 k = 0; k < 3; ++k) {
            // 16 positions of magnitude 2^26 fit the signed sum.
            // Compare before subtracting; no overflow on extreme input.
            if (p[k] < -(1 << 26) || p[k] > (1 << 26) ||
                anchor[k] < p[k] - 16384 || anchor[k] > p[k] + 16384)
                return 0;
            sum[k] += p[k];
        }
    }
    for (s32 j = 0; j < 3; ++j)
        for (s32 k = 0; k < 3; ++k)
            if (corr[j][k] < -16384 || corr[j][k] > 16384) return 0;
    for (s32 i = 0; i < 4; ++i) {
        const Node *a = &nd[front[i]], *b = &nd[back[i]];
        f[0] += a->x-b->x; f[1] += a->y-b->y; f[2] += a->z-b->z;
    }
    for (s32 i = 0; i < 12; i += 2) {
        const Node *a = &nd[i+1], *b = &nd[i];
        r[0] += a->x-b->x; r[1] += a->y-b->y; r[2] += a->z-b->z;
    }
    for (s32 k = 0; k < 3; ++k) {
        f[k] = frame_even32(f[k],2);
        r[k] = frame_even32(r[k],3);
    }
    // Pair differences are bounded by 32768. The initial forward
    // vector has magnitude <=32768 per component; right <=24576.
    // All three squared terms fit u32 and each product fits s32.
    if (!(f[0] || f[1] || f[2])) return 0;
    normalize(f);
    s32 d = frame_even32(r[0]*f[0]+r[1]*f[1]+r[2]*f[2],14);
    for (s32 k = 0; k < 3; ++k) {
        r[k] -= frame_even32(f[k]*d,14);
        if (r[k] < -32768 || r[k] > 32768) return 0;
    }
    if (!(r[0] || r[1] || r[2])) return 0;
    normalize(r);
    s32 u[3] = {frame_even32(f[1]*r[2]-f[2]*r[1],14),
                frame_even32(f[2]*r[0]-f[0]*r[2],14),
                frame_even32(f[0]*r[1]-f[1]*r[0],14)};
    s32 result[3][3];
    // f/r components are bounded by 16384, u by 32768, and corr
    // by 16384. The three-term calibration sum fits signed 32 bits.
    for (s32 j = 0; j < 3; ++j)
        for (s32 k = 0; k < 3; ++k) {
            result[j][k] = frame_even32(corr[0][j]*r[k]+corr[1][j]*u[k]+corr[2][j]*f[k],14);
            if (result[j][k] < -32768 || result[j][k] > 32768) return 0;
        }
    for (s32 k = 0; k < 3; ++k) {
        cen[k] = frame_even32(sum[k],4);
        ax_r[k]=result[0][k]; ax_u[k]=result[1][k]; ax_f[k]=result[2][k];
    }
    return 1;
}
#endif

// Body axes and centroid from where the frame nodes are now.
static void frame(void)
{
#if defined(WITH_VRD_NATIVE_SCALE) && defined(WITH_VRD_MIRROR_FRAME)
    // requested_vrd_rig is set during reset; other chassis keep their
    // original frame calibration and arithmetic, even in this build.
    if (vrd_rig_kind >= 0 && frame_deluxe_mirror()) return;
#endif
    static const u8 front[4] = { 0, 1, 6, 7 }, back[4] = { 4, 5, 10, 11 };
    s32 s[3] = { 0, 0, 0 }, f[3] = { 0, 0, 0 }, r[3] = { 0, 0, 0 };
    for (s32 i = 0; i < NF; i++) { s[0] += nd[i].x; s[1] += nd[i].y; s[2] += nd[i].z; }
    for (s32 k = 0; k < 3; k++) cen[k] = s[k] >> 4;
    for (s32 i = 0; i < 4; i++) {
        const s32 *a = &nd[front[i]].x, *b = &nd[back[i]].x;
        for (s32 k = 0; k < 3; k++) f[k] += a[k] - b[k];
    }
    for (s32 i = 0; i < 12; i += 2) {
        const s32 *a = &nd[i + 1].x, *b = &nd[i].x;      // right side minus left
        for (s32 k = 0; k < 3; k++) r[k] += a[k] - b[k];
    }
    for (s32 k = 0; k < 3; k++) { f[k] >>= 2; r[k] >>= 3; }
    normalize(f);
    s32 d = (r[0] * f[0] + r[1] * f[1] + r[2] * f[2]) >> 14;
    for (s32 k = 0; k < 3; k++) r[k] -= (f[k] * d) >> 14;
    normalize(r);
    s32 u[3] = { (f[1] * r[2] - f[2] * r[1]) >> 14,
                 (f[2] * r[0] - f[0] * r[2]) >> 14,
                 (f[0] * r[1] - f[1] * r[0]) >> 14 };
    // The nodes' axes lean a little (the nose is lower than the tail), so
    // turn them back to the car's own.
    for (s32 k = 0; k < 3; k++) {
        ax_r[k] = (corr[0][0] * r[k] + corr[1][0] * u[k] + corr[2][0] * f[k]) >> 14;
        ax_u[k] = (corr[0][1] * r[k] + corr[1][1] * u[k] + corr[2][1] * f[k]) >> 14;
        ax_f[k] = (corr[0][2] * r[k] + corr[1][2] * u[k] + corr[2][2] * f[k]) >> 14;
    }
}

static void to_local(const s32 *p, s32 *l)
{
    s32 d[3] = { p[0] - cen[0], p[1] - cen[1], p[2] - cen[2] };
    l[0] = dot14(d, ax_r);
    l[1] = dot14(d, ax_u);
    l[2] = dot14(d, ax_f);
}

// ---------------------------------------------------------------- rigid impulses

// The source-scale RD chassis is only about 37 world units long. Keep
// its fractional moment arms in Q8 rather than snapping to whole units.
// Wide products are needed for Q8 cross products and the inertia multiply.
static inline s32 precise_rig(void){
#ifdef WITH_VRD_NATIVE_SCALE
    if(vrd_rig_kind>=0)return 1;
#endif
#if defined(WITH_RD_SCALE_PRECISION) && defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS)
    return rd_rig_kind>=0;
#else
    return 0;
#endif
}
static inline s32 precise_dot14(const s32 *a,const s32 *b){
    return (s32)RS((long long)a[0]*b[0]+(long long)a[1]*b[1]+(long long)a[2]*b[2],14);
}
// An impulse j (Q8 velocity x mass) at world point p, gathered into a change
// of the whole body's motion.
static void impulse(const s32 *j, const s32 *p)
{
    for (s32 k = 0; k < 3; k++) accv[k] += RS(j[k] * INV_M, 8);
    if(precise_rig()){
        s32 r[3]={p[0]-cen[0],p[1]-cen[1],p[2]-cen[2]};
        s32 t[3]={
            (s32)RS((long long)r[1]*j[2]-(long long)r[2]*j[1],12),
            (s32)RS((long long)r[2]*j[0]-(long long)r[0]*j[2],12),
            (s32)RS((long long)r[0]*j[1]-(long long)r[1]*j[0],12)};
        s32 w[3]={
            (s32)RS((long long)precise_dot14(t,ax_r)*inv_i[0],8),
            (s32)RS((long long)precise_dot14(t,ax_u)*inv_i[1],8),
            (s32)RS((long long)precise_dot14(t,ax_f)*inv_i[2],8)};
        for(s32 k=0;k<3;k++)accw[k]+=(s32)RS((long long)ax_r[k]*w[0]+(long long)ax_u[k]*w[1]+(long long)ax_f[k]*w[2],14);
        return;
    }
    s32 r[3] = { RS(p[0] - cen[0], 8), RS(p[1] - cen[1], 8), RS(p[2] - cen[2], 8) };
    s32 t[3] = { RS(r[1] * j[2] - r[2] * j[1], 4),
                 RS(r[2] * j[0] - r[0] * j[2], 4),
                 RS(r[0] * j[1] - r[1] * j[0], 4) };
    s32 w0 = RS(dot14(t, ax_r) * inv_i[0], 8);
    s32 w1 = RS(dot14(t, ax_u) * inv_i[1], 8);
    s32 w2 = RS(dot14(t, ax_f) * inv_i[2], 8);
    for (s32 k = 0; k < 3; k++)
        accw[k] += RS((long long)ax_r[k] * w0 + (long long)ax_u[k] * w1 + (long long)ax_f[k] * w2, 14);
}

// Velocity change the gathered impulses give point p (units from cen).
static void acc_at(const s32 *r, s32 *dv)
{
    dv[0] = RS(accv[0] + RS(accw[1] * r[2] - accw[2] * r[1], 4), 8);
    dv[1] = RS(accv[1] + RS(accw[2] * r[0] - accw[0] * r[2], 4), 8);
    dv[2] = RS(accv[2] + RS(accw[0] * r[1] - accw[1] * r[0], 4), 8);
}


// Velocity change at the actual point, retaining subunit lever arms on RD.
static inline void point_acceleration(const s32 *p,s32 *dv){
    s32 r[3]={p[0]-cen[0],p[1]-cen[1],p[2]-cen[2]};
    if(precise_rig()){
        for(s32 k=0;k<3;k++){
            s32 a=(k+1)%3,b=(k+2)%3;
            long long cross=(long long)accw[a]*r[b]-(long long)accw[b]*r[a];
            dv[k]=(s32)RS((long long)accv[k]+RS(cross,12),8);
        }
    }else{
        for(s32 k=0;k<3;k++)r[k]>>=8;
        acc_at(r,dv);
    }
}

// How easily the body moves along unit direction d when pushed at p (Q16).
static s32 inv_mass(const s32 *p, const s32 *d)
{
    if(precise_rig()){
        s32 r[3]={p[0]-cen[0],p[1]-cen[1],p[2]-cen[2]};
        s32 c[3]={
            (s32)RS((long long)r[1]*d[2]-(long long)r[2]*d[1],14),
            (s32)RS((long long)r[2]*d[0]-(long long)r[0]*d[2],14),
            (s32)RS((long long)r[0]*d[1]-(long long)r[1]*d[0],14)};
        s32 c0=precise_dot14(c,ax_r),c1=precise_dot14(c,ax_u),c2=precise_dot14(c,ax_f);
        return INV_M+(s32)RS((long long)c0*c0*inv_i[0]+(long long)c1*c1*inv_i[1]+(long long)c2*c2*inv_i[2],24);
    }
    s32 r[3] = { (p[0] - cen[0]) >> 8, (p[1] - cen[1]) >> 8, (p[2] - cen[2]) >> 8 };
    s32 c[3] = { (r[1] * d[2] - r[2] * d[1]) >> 14,
                 (r[2] * d[0] - r[0] * d[2]) >> 14,
                 (r[0] * d[1] - r[1] * d[0]) >> 14 };
    s32 c0 = dot14(c, ax_r), c1 = dot14(c, ax_u), c2 = dot14(c, ax_f);
    return INV_M + ((c0 * c0 * inv_i[0] + c1 * c1 * inv_i[1] + c2 * c2 * inv_i[2]) >> 8);
}

static void apply_rigid(void)
{
    for (s32 i = 0; i < NN; i++) {
        if (!attached(i)) continue;
        Node *n = &nd[i];
        s32 dv[3];
        point_acceleration(&n->x,dv);
        if (i >= HUB0) {
            // Hubs follow the body sideways and fore and aft, but its heave
            // is the springs' business: unsprung weight stays on the road.
            s32 up = dot14(dv, ax_u);
            for (s32 k = 0; k < 3; k++) dv[k] -= (ax_u[k] * up) >> 14;
        }
        n->x += dv[0]; n->y += dv[1]; n->z += dv[2];
    }
    for (s32 k = 0; k < 3; k++) { accv[k] = 0; accw[k] = 0; }
}

// ---------------------------------------------------------------- building

#if defined(WITH_VR_ORIGINAL_TRACKS) || defined(WITH_VRD_SH2_SCENE)
// A fresh car on an imported bank must start with its frame parallel to the
// road. A horizontal frame puts the uphill wheels inside the road and the
// first suspension correction can overturn it. This only sets a grounded
// spawn/teleport pose; ordinary simulation continues to choose its own axes.
static s32 original_spawn_axes(const Car *c, s32 *right, s32 *up, s32 *forward)
{
    if (!g_track || c->mode != CAR_GROUND) return 0;
#ifdef WITH_VRD_SH2_SCENE
    if(vrd32x_study_slot()<0){
#ifdef WITH_VR_ORIGINAL_TRACKS
        if(g_track<g_tracks+TRACKS_PER_SET)return 0;
#else
        return 0;
#endif
    }
#else
    if(g_track<g_tracks+TRACKS_PER_SET)return 0;
#endif
    s32 gx, gz;
#ifdef WITH_VRD_SH2_SCENE
    // Sample the same height layer as the spawn, rather than the nearest
    // centreline (which can refer to the lower Highland road).
    s32 slot=vrd32x_study_slot();
    if(slot>=0){
        s32 x=c->x>>8,z=c->z>>8,ref=c->y;
        vrd32x_road_gradient_near(slot,x,z,ref,&gx,&gz);
    }else
#endif
    track_gradient(c->x >> 8, c->z >> 8, &gx, &gz);
    // Discontinuous terrain at a wall is not a road plane to stand on.
    if ((!gx && !gz) || gx < -512 || gx > 512 || gz < -512 || gz > 512) return 0;
    s32 s = isin(c->heading >> 6), co = icos(c->heading >> 6);
    up[0] = -gx; up[1] = 256; up[2] = -gz;
    normalize(up);
    // Preserve the intended horizontal heading while following the grade.
    forward[0] = s >> 6;
    forward[1] = (gx * s + gz * co) >> 14;
    forward[2] = co >> 6;
    normalize(forward);
    right[0] = (up[1] * forward[2] - up[2] * forward[1]) >> 14;
    right[1] = (up[2] * forward[0] - up[0] * forward[2]) >> 14;
    right[2] = (up[0] * forward[1] - up[1] * forward[0]) >> 14;
    normalize(right);
    forward[0] = (right[1] * up[2] - right[2] * up[1]) >> 14;
    forward[1] = (right[2] * up[0] - right[0] * up[2]) >> 14;
    forward[2] = (right[0] * up[1] - right[1] * up[0]) >> 14;
    normalize(forward);
    return 1;
}

static void spawn_angles(Car *c)
{
    s32 horizontal = isqrt((u32)(ax_f[0] * ax_f[0]) + (u32)(ax_f[2] * ax_f[2]));
    c->pitch = iatan2(ax_f[1], horizontal) * 256;
    c->roll = iatan2(-ax_r[1], ax_u[1]) * 256;
}
#endif

void sb_reset(Car *c)
{
#ifdef WITH_VRD_NATIVE_SCALE
    vrd_rig_kind=requested_vrd_rig();
    if(vrd_rig_kind>=0)vrd32x_native_rig(vrd_rig_kind,vrd_rig_bounds,vrd_rig_hubs);
#endif
#if defined(WITH_RD_SCALE_PRECISION) && defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS)
    rd_rig_kind=requested_rd_rig();
    if(rd_rig_kind>=0){
        for(s32 w=0;w<4;w++)rd_hub_radius[w]=rd_wheel_geometry(rd_rig_kind,w,rd_hub_delta[w]);
        rd_steer_wheelbase=((rest_q8(HUB0,2)+rest_q8(HUB0+1,2))-(rest_q8(HUB0+2,2)+rest_q8(HUB0+3,2)))/2;
    }else rd_steer_wheelbase=60*256;
#endif
#ifdef WITH_RD_CLASSIC
    classic_active=0;
#endif
    // The frame's axes at rest, measured in car axes.
    for (s32 i = 0; i < NF; i++) { nd[i].x = rest_q8(i,0); nd[i].y = rest_q8(i,1); nd[i].z = rest_q8(i,2); }
    for (s32 j = 0; j < 3; j++)
        for (s32 k = 0; k < 3; k++) corr[j][k] = j == k ? 16384 : 0;
    frame();
    for (s32 k = 0; k < 3; k++) { corr[0][k] = ax_r[k]; corr[1][k] = ax_u[k]; corr[2][k] = ax_f[k]; }

    s32 h = c->heading >> 6;
    s32 s = isin(h), co = icos(h);
    ax_f[0] = s;  ax_f[1] = 0;     ax_f[2] = co;
    ax_r[0] = co; ax_r[1] = 0;     ax_r[2] = -s;
    ax_u[0] = 0;  ax_u[1] = 16384; ax_u[2] = 0;
#if defined(WITH_VR_ORIGINAL_TRACKS) || defined(WITH_VRD_SH2_SCENE)
    s32 aligned = original_spawn_axes(c, ax_r, ax_u, ax_f);
#endif
    s32 tumbling=c->mode==CAR_AIR;
    s32 pose[9],last_pose[9];
    if(tumbling){
        Car prior=*c;prior.pitch-=c->air_pv;prior.roll-=c->air_rv;prior.heading-=c->air_hv;
        car_pose_axes(c,pose);car_pose_axes(&prior,last_pose);
        for(s32 k=0;k<3;k++){ax_r[k]=pose[k];ax_u[k]=pose[k+3];ax_f[k]=pose[k+6];}
    }
    for (s32 i = 0; i < NN; i++) {
        s32 lx = rest_q8(i,0), ly = rest_q8(i,1), lz = rest_q8(i,2);
        Node *n = &nd[i];
#if defined(WITH_VR_ORIGINAL_TRACKS) || defined(WITH_VRD_SH2_SCENE)
        if (aligned) {
            n->x = c->x + ((ax_r[0] * lx + ax_u[0] * ly + ax_f[0] * lz) >> 14);
            n->y = c->y + ((ax_r[1] * lx + ax_u[1] * ly + ax_f[1] * lz) >> 14);
            n->z = c->z + ((ax_r[2] * lx + ax_u[2] * ly + ax_f[2] * lz) >> 14);
        } else
#endif
        {
        n->x = c->x + ((ax_r[0] * lx + ax_f[0] * lz) >> 14);
        n->y = c->y + ly;
        n->z = c->z + ((ax_r[2] * lx + ax_f[2] * lz) >> 14);
        }
        if(tumbling){
            // First frame of any airborne car: preserve pose and spin.
            s32 l[3]={lx,ly,lz};
            for(s32 k=0;k<3;k++){
                s32 at=(&c->x)[k]+((pose[k]*l[0]+pose[3+k]*l[1]+pose[6+k]*l[2])>>14);
                s32 prev=(&c->x)[k]+((last_pose[k]*l[0]+last_pose[3+k]*l[1]+last_pose[6+k]*l[2])>>14);
                (&n->x)[k]=at;(&n->px)[k]=prev-(&c->vx)[k];
            }
        } else {
            n->px = n->x - c->vx;
            n->py = n->y - c->vy;
            n->pz = n->z - c->vz;
        }
    }
    nbeams = 0;
    for (s32 a = 0; a < NF; a++)
        for (s32 b = a + 1; b < NF; b++) {
            s32 dx = rest[a][0] - rest[b][0], dy = rest[a][1] - rest[b][1], dz = rest[a][2] - rest[b][2];
            if (dx * dx + dy * dy + dz * dz <= 50 * 50) add_beam(a, b, 0);
        }
    for (u32 i = 0; i < sizeof(wing_beams) / 2; i++) add_beam(wing_beams[i][0], wing_beams[i][1], 1);

    // Centroid of the frame, the hubs' places relative to it, and the
    // inertia of the whole car about it.
    s32 *cl = cl_rest;
    cl[0] = cl[1] = cl[2] = 0;
    for (s32 i = 0; i < NF; i++)
        for (s32 k = 0; k < 3; k++) cl[k] += rest_q8(i,k);
    for (s32 k = 0; k < 3; k++) cl[k] >>= 4;
    for (s32 w = 0; w < 4; w++)
        for (s32 k = 0; k < 3; k++) hub_loc[w][k] = rest_q8(HUB0+w,k) - cl[k];
    s32 ix = 0, iy = 0, iz = 0;

    s32 inertia_shift=0;
#ifdef WITH_VRD_NATIVE_SCALE
    if(vrd_rig_kind>=0)inertia_shift=4;
#endif
#if defined(WITH_RD_SCALE_PRECISION) && defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS)
    // Fractional hubs affect the yaw inertia and leverage; the Q4 rest
    // lengths are sufficient here and all squared sums fit in s32.
    if(rd_rig_kind>=0)inertia_shift=4;
#endif
    for (s32 i = 0; i < NN; i++) {
        s32 m = i >= HUB0 ? HUB_M : 1;
        s32 x = rest[i][0] - (cl[0] >> 8), y = rest[i][1] - (cl[1] >> 8), z = rest[i][2] - (cl[2] >> 8);
        if(inertia_shift){x=(rest_q8(i,0)-cl[0]+8)>>4;y=(rest_q8(i,1)-cl[1]+8)>>4;z=(rest_q8(i,2)-cl[2]+8)>>4;}
        ix += m * (y * y + z * z);
        iy += m * (x * x + z * z);
        iz += m * (x * x + y * y);
    }
    if(inertia_shift){ix=(ix+128)>>8;iy=(iy+128)>>8;iz=(iz+128)>>8;}
    inv_i[0] = (1 << 24) / ix;
    inv_i[1] = (1 << 24) / iy;
    inv_i[2] = (1 << 24) / iz;
    // How hard each tyre must push to stop its contact patch sliding, from
    // where it sits (the body's turning makes the corners lighter).
    for (s32 w = 0; w < 4; w++) {
        s32 rx = hub_loc[w][0] >> 8, ry = hub_loc[w][1] >> 8, rz = hub_loc[w][2] >> 8;
        if(inertia_shift){rx=(hub_loc[w][0]+8)>>4;ry=(hub_loc[w][1]+8)>>4;rz=(hub_loc[w][2]+8)>>4;}
        s32 lever_shift=8+2*inertia_shift;
        s32 wt = INV_M + ((rz * rz * inv_i[1] + ry * ry * inv_i[2]) >> lever_shift);
        s32 wl = INV_M + ((ry * ry * inv_i[0] + rx * rx * inv_i[1]) >> lever_shift);
        stop_t[w] = (1 << 24) / wt;
        stop_l[w] = (1 << 24) / wl;
    }
    for (s32 w = 0; w < 4; w++) { hub_on[w] = 1; hub_s[w] = rig_scale(DROOP); toe[w] = 0; hub_spin[w] = 0; hub_load[w] = 0;
#ifdef WITH_RD_SCALE_PRECISION
        rd_spin_remainder[w]=0;
#endif
    }
    for (s32 k = 0; k < 3; k++) { accv[k] = 0; accw[k] = 0; }
    dmg = 0;
    wheels_off = 0;
    wing_off = 0;
    air = tumbling;
    upside_steps = 0;
    water_steps = 0;
    crash_cool = 0;
    // These are per-frame/vehicle counters, not global game state. A
    // newly spawned car must get identical suspension scheduling and
    // damage stress regardless of which course was driven previously.
    step_n = 0;
    stress = 0;
    safe_timer = 0;
    hub_land = 0;
    launch_x = (tumbling ? c->launch_x : c->x) >> 8;
    launch_z = (tumbling ? c->launch_z : c->z) >> 8;
    frame();
#if defined(WITH_VR_ORIGINAL_TRACKS) || defined(WITH_VRD_SH2_SCENE)
    if (aligned) spawn_angles(c);
#endif
    for (s32 k = 0; k < 3; k++) { prev_r[k] = ax_r[k]; prev_u[k] = ax_u[k]; prev_f[k] = ax_f[k]; }
    owner = c;
    parked = 0;
    gp_ok = 0;
    gp_seg = -1;
    out_x = c->x;
    out_z = c->z;
}

// Puts the frame, bent as it is, where the car now is (after the loop ride,
// say), moving at the car's velocity. Loose parts stay where they fell.
static void place(Car *c)
{
    s32 h = c->heading >> 6, s = isin(h), co = icos(h);
    s32 nr[3] = { co, 0, -s }, nu[3] = { 0, 16384, 0 }, nf[3] = { s, 0, co };
#if defined(WITH_VR_ORIGINAL_TRACKS) || defined(WITH_VRD_SH2_SCENE)
    s32 aligned = original_spawn_axes(c, nr, nu, nf);
#endif
    s32 tumbling=c->mode==CAR_AIR;
    s32 pose[9],last_pose[9];
    if(tumbling){
        Car prior=*c;prior.pitch-=c->air_pv;prior.roll-=c->air_rv;prior.heading-=c->air_hv;
        car_pose_axes(c,pose);car_pose_axes(&prior,last_pose);
        for(s32 k=0;k<3;k++){nr[k]=pose[k];nu[k]=pose[k+3];nf[k]=pose[k+6];}
    }
    s32 org[3];
    for (s32 k = 0; k < 3; k++)
        org[k] = (&c->x)[k] + ((nr[k] * cl_rest[0] + nu[k] * cl_rest[1] + nf[k] * cl_rest[2]) >> 14);
    for (s32 i = 0; i < NN; i++) {
        if (!attached(i)) continue;
        Node *n = &nd[i];
        s32 l[3];
        to_local(&n->x, l);
        n->x = org[0] + ((nr[0] * l[0] + nu[0] * l[1] + nf[0] * l[2]) >> 14);
        n->y = org[1] + ((nr[1] * l[0] + nu[1] * l[1] + nf[1] * l[2]) >> 14);
        n->z = org[2] + ((nr[2] * l[0] + nu[2] * l[1] + nf[2] * l[2]) >> 14);
        if(tumbling){
            // The existing bent local shape is reoriented, not repaired.
            // Transfer angular velocity into each node's Verlet history.
            for(s32 k=0;k<3;k++){
                s32 spin=((pose[k]-last_pose[k])*l[0]+(pose[3+k]-last_pose[3+k])*l[1]+(pose[6+k]-last_pose[6+k])*l[2])>>14;
                (&n->px)[k]=(&n->x)[k]-(&c->vx)[k]-spin;
            }
        } else {
            n->px = n->x - c->vx;
            n->py = n->y - c->vy;
            n->pz = n->z - c->vz;
        }
    }
    frame();
#if defined(WITH_VR_ORIGINAL_TRACKS) || defined(WITH_VRD_SH2_SCENE)
    if (aligned) spawn_angles(c);
#endif
    for (s32 k = 0; k < 3; k++) { prev_r[k] = ax_r[k]; prev_u[k] = ax_u[k]; prev_f[k] = ax_f[k]; }
    air = tumbling;
    if(tumbling){launch_x=c->launch_x>>8;launch_z=c->launch_z>>8;}
    gp_ok=0;gp_seg=-1;out_x=c->x;out_z=c->z;
    parked = 0;
}

// ---------------------------------------------------------------- the frame

// Pulls every beam toward its rest length; on the last pass, beams pushed
// past their yield point take a set, and the wing's mounts can snap. A
// quiet pass (passes 0) only trues the frame up: it moves the nodes'
// previous places too, so it adds no motion (run every few steps, a
// correction that turned into speed would overshoot).
IWRAM_CODE static void solve(s32 passes)
{
    s32 quiet = !passes;
    if (quiet) passes = 1;
    for (s32 it = 0; it < passes; it++) {
        s32 last = passes > 1 && it == passes - 1;
        for (s32 k = 0; k < nbeams; k++) {
            Beam *b = &bm[k];
            if (!b->alive) continue;
            Node *p = &nd[b->a], *q = &nd[b->b];
            s32 dx = q->x - p->x, dy = q->y - p->y, dz = q->z - p->z;
            s32 ex = dx >> 2, ey = dy >> 2, ez = dz >> 2;     // Q6
            if (ex > 16000 || ex < -16000 || ey > 16000 || ey < -16000 || ez > 16000 || ez < -16000) {
                if (b->snaps) b->alive = 0;
                continue;
            }
            s32 l2 = ex * ex + ey * ey + ez * ez;
            s32 diff = (s32)(((long long)(l2 - b->r2) * b->inv2r) >> 20);
            if (diff > (b->r >> 2) || diff < -(b->r >> 2)) diff = isqrt(l2) - b->r;
            if (last) {
                s32 ad = diff < 0 ? -diff : diff, yl = (b->yield * tn.strength) >> 8;
                if (ad > yl) {
                    if (b->snaps && ad > ((b->snap * tn.strength) >> 8)) { b->alive = 0; continue; }
                    s32 give = ((ad - yl) * tn.crumple) >> 9;
                    if (give > ad - yl) give = ad - yl;
                    s32 nr = b->r + (diff > 0 ? give : -give);
                    if (nr < (b->r0 * 9) >> 4) nr = (b->r0 * 9) >> 4;
                    if (nr > (b->r0 * 3) >> 1) nr = (b->r0 * 3) >> 1;
                    dmg += iabs(nr - b->r);
                    beam_set(b, nr);
                    diff += diff > 0 ? -give : give;
                }
            }
            s32 f = (diff * b->kr) >> 8;
            s32 cx = (dx * f) >> 12, cy = (dy * f) >> 12, cz = (dz * f) >> 12;
            p->x += cx; p->y += cy; p->z += cz;
            q->x -= cx; q->y -= cy; q->z -= cz;
            if (quiet) {
                p->px += cx; p->py += cy; p->pz += cz;
                q->px -= cx; q->py -= cy; q->pz -= cz;
            }
        }
    }
}

// ---------------------------------------------------------------- the world

// A node against the ground: returns how fast it hit (Q8).
// A sampled source road grade is not a vertical kerb. Permit bounded
// penetration recovery on the same collision surface, never across a
// large discontinuity (e.g. a different Highland deck or a cliff).
static s32 source_grade_contact(Node *n,s32 gh,s32 radius)
{
#ifdef WITH_VRD_SH2_SCENE
    if(vrd32x_study_slot()>=0 && track_surface(n->x>>8,n->z>>8)==SURF_ROAD &&
       track_surface(n->px>>8,n->pz>>8)==SURF_ROAD && gh-n->y<=(32<<8)){
        s32 old=ground(n->px>>8,n->pz>>8)+radius;
        if(iabs(gh-old)<=(6<<8))return 1;
    }
#else
    (void)n;(void)gh;(void)radius;
#endif
    return 0;
}
#ifdef WITH_RD_SOURCE
// Resolve the road surface against a free 3D point mass, including underside
// collisions. The tyre only grips the driving side when the hub faces it.
static s32 rd_node(Node *n,s32 radius,s32 bounce,s32 *normal,s32 *touch){
    s32 pen,side;
    *touch=0;
    if(!rd_world_contact(rd_active,&n->x,&n->px,radius,normal,&pen,&side))return 0;
    s32 *p=&n->x,*prev=&n->px; s32 v[3]={p[0]-prev[0],p[1]-prev[1],p[2]-prev[2]};
    s32 vn=dot14(v,normal),impact=vn<0?-vn:0;
    for(s32 k=0;k<3;k++){
        s32 corr=(normal[k]*pen)>>14;p[k]+=corr;prev[k]+=corr;
        if(vn<0)prev[k]+=(normal[k]*(vn+(bounce?vn/3:0)))>>14;
    }
    // The source collision query includes a speculative one-unit halo.
    // On the source-scale chassis a nonpenetrating, separating tyre must
    // not receive a sustained road load from that halo.
    *touch=side && dot14(normal,ax_u)>4096 &&
        (!precise_rig() || pen>0 || vn<=0);
    return impact;
}
#endif
static s32 ground_node(Node *n, s32 radius, s32 bounce)
{
#ifdef WITH_RD_SOURCE
    if(rd_active>=0){s32 normal[3],touch;return rd_node(n,radius,bounce,normal,&touch);}
#endif
    s32 gh = ground(n->x >> 8, n->z >> 8) + radius;
    if (n->y >= gh) return 0;
    if (gh - n->y > (12 << 8) && !source_grade_contact(n,gh,radius)) {        // the face of a step or a ramp: a wall
        n->x = n->px;
        n->z = n->pz;
        return 0;
    }
    s32 vy = n->py - n->y;              // speed it was falling at
    n->y = gh;
    n->py = gh + (bounce && vy > 0 ? vy / 3 : 0);
    n->px += (n->x - n->px) >> 3;       // scraping along the ground
    n->pz += (n->z - n->pz) >> 3;
    return vy;
}

// A node against walls: returns how fast it hit (Q8).
static s32 wall_node(Node *n, s32 radius)
{
    s32 nx, nz;
    s32 pen = world_collide(n->x >> 8, n->z >> 8, radius, &nx, &nz);
    if (pen <= 0) return 0;
    s32 vx = n->x - n->px, vz = n->z - n->pz;
    s32 vn = (vx * nx + vz * nz) >> 14;
    n->x += (pen * nx) >> 6;
    n->z += (pen * nz) >> 6;
    if (vn < 0) {
        vx -= (nx * vn) >> 14;
        vz -= (nz * vn) >> 14;
    }
    vx -= vx >> 3;
    vz -= vz >> 3;
    n->px = n->x - vx;
    n->pz = n->z - vz;
    return vn < 0 ? -vn : 0;
}

static s32 mean_vx(void) { s32 v = 0; for (s32 i = 0; i < NF; i++) v += nd[i].x - nd[i].px; return v >> 4; }
static s32 mean_vz(void) { s32 v = 0; for (s32 i = 0; i < NF; i++) v += nd[i].z - nd[i].pz; return v >> 4; }

// Contacts with the world this step: node, how deep (Q8) and which way out.
static u8  cn_i[MAXC] EWRAM_BSS;
static s32 cn_pen[MAXC] EWRAM_BSS, cn_n[MAXC][3] EWRAM_BSS;
static s32 ncon;
static s32 surf_vx, surf_vz;            // the thing hit is moving (another car)

static void add_contact(s32 i, s32 pen, s32 nx, s32 ny, s32 nz)
{
    if (ncon >= MAXC) return;
    cn_i[ncon] = i;
    cn_pen[ncon] = pen;
    cn_n[ncon][0] = nx; cn_n[ncon][1] = ny; cn_n[ncon][2] = nz;
    ncon++;
}

// The whole car takes each knock as an impulse where it lands (with a little
// bounce and some friction), up to what the crumple zones can bear
// in a step; then the nodes are put back outside the world, and whatever the
// impulse couldn't stop in time is a dent. Returns the hardest hit (Q8).
static s32 resolve_contacts(void)
{
    s32 hit = 0, budget = (CRUSH * TOTAL_M * tn.crush) >> 8;
    for (s32 c = 0; c < ncon; c++) {
        Node *n = &nd[cn_i[c]];
        const s32 *nv = cn_n[c];
        s32 dv[3];
        point_acceleration(&n->x,dv);
        s32 v[3] = { n->x - n->px + dv[0] - surf_vx, n->y - n->py + dv[1], n->z - n->pz + dv[2] - surf_vz };
        s32 vn = dot14(v, nv);
        if (vn >= 0) continue;
        if (vn < -VMAX) vn = -VMAX;
        if (-vn > hit) hit = -vn;
        s32 w = inv_mass(&n->x, nv);
        s32 jn = (nv[1] ? -vn * 5 : (-vn * tn.sb_bounce) / 100) << 14;
        jn /= w;                                        // stop it, and bounce back a quarter
        if (jn > budget) jn = budget;
        budget -= jn;
        // Scraping along the surface.
        s32 t[3] = { v[0] - ((nv[0] * vn) >> 14), v[1] - ((nv[1] * vn) >> 14), v[2] - ((nv[2] * vn) >> 14) };
        s32 tl = isqrt((u32)(t[0] * t[0]) + (u32)(t[1] * t[1]) + (u32)(t[2] * t[2]));
        s32 jt = 0;
        if (tl > 0) {
            jt = (tl << 16) / w;
            s32 most = (jn * (nv[1] ? 128 : 24)) >> 8;     // the body scrapes on the ground; walls are slick
            if (jt > most) jt = most;
            jt = (jt << 8) / tl;                        // per unit of slide, Q8
        }
        s32 j[3];
        for (s32 k = 0; k < 3; k++) j[k] = ((nv[k] * jn) >> 14) - ((t[k] * jt) >> 8);
        impulse(j, &n->x);
    }
    // How far the impulses alone carry each node back out.
    for (s32 c = 0; c < ncon; c++) {
        Node *n = &nd[cn_i[c]];
        s32 dv[3];
        point_acceleration(&n->x,dv);
        cn_pen[c] -= dot14(dv, cn_n[c]);
    }
    apply_rigid();
    for (s32 c = 0; c < ncon; c++) {
        Node *n = &nd[cn_i[c]];
        const s32 *nv = cn_n[c];
        s32 pen = cn_pen[c];
        if (pen <= 0) continue;
        if (pen > (3 << 8)) pen = 3 << 8;               // a deep step in the world comes out over a few steps
        s32 *x = &n->x, *px = &n->px;
        for (s32 k = 0; k < 3; k++) { s32 m = (nv[k] * pen) >> 14; x[k] += m; px[k] += m; }
        // The node itself stops going in.
        s32 v[3] = { x[0] - px[0] - surf_vx, x[1] - px[1], x[2] - px[2] - surf_vz };
        s32 vn = dot14(v, nv);
        if (vn < 0) for (s32 k = 0; k < 3; k++) px[k] += (nv[k] * vn) >> 14;
    }
    return hit;
}

s32 sb_push(s32 x, s32 y, s32 z, s32 radius, s32 vx, s32 vz, s32 *push_x, s32 *push_z)
{
    // The ball is a moving wall: the nodes inside it become contacts, and
    // the car takes the knock the same way it takes one from a barrier.
    ncon = 0;
    s32 r = radius + 1;
    for (s32 i = 0; i < NN; i++) {
        if (!attached(i)) continue;
        Node *n = &nd[i];
        s32 dx = (n->x >> 8) - x, dz = (n->z >> 8) - z, dy = (n->y >> 8) - y;
        if (dy > radius || dy < -radius) continue;
        if (dx > r || dx < -r || dz > r || dz < -r) continue;
        s32 d2 = dx * dx + dz * dz;
        if (d2 >= r * r) continue;
        s32 d = isqrt(d2);
        if (!d) { dx = 1; d = 1; }
        add_contact(i, (r - d) << 8, (dx * 16384) / d, 0, (dz * 16384) / d);
    }
    if (!ncon) return 0;
    s32 v0x = mean_vx(), v0z = mean_vz();
    surf_vx = vx; surf_vz = vz;
    s32 hit = resolve_contacts();
    surf_vx = surf_vz = 0;
    if (hit > 64) stress = 5;
    // What the car gave the ball is what it lost itself.
    *push_x -= mean_vx() - v0x;
    *push_z -= mean_vz() - v0z;
    return hit;
}

// The body's outline for loose objects: they meet these edges, not just the
// nodes (a cone would slip between the front corners otherwise).
static const u8 hull[][2] = {
    { 0, 1 }, { 1, 3 }, { 3, 5 }, { 5, 4 }, { 4, 2 }, { 2, 0 },          // sills
    { 6, 7 }, { 7, 9 }, { 9, 11 }, { 11, 10 }, { 10, 8 }, { 8, 6 },      // beltline
    { 0, 6 }, { 1, 7 }, { 4, 10 }, { 5, 11 },                            // corners
    { 12, 13 }, { 13, 14 }, { 14, 15 }, { 15, 12 },                      // roof
};

#define HULL_EDGES (sizeof(hull) / 2)
static s16 ebox[HULL_EDGES][6] EWRAM_BSS;
static s32 hit_pending, ebox_ok;

// Beams into nodes a and b that a blow has squashed past their yield take
// that set for good.
static void set_dent(s32 a, s32 b)
{
    for (s32 k = 0; k < nbeams; k++) {
        Beam *m = &bm[k];
        if (!m->alive || (m->a != a && m->b != a && m->a != b && m->b != b)) continue;
        const Node *p = &nd[m->a], *q = &nd[m->b];
        s32 ex = (q->x - p->x) >> 2, ey = (q->y - p->y) >> 2, ez = (q->z - p->z) >> 2;   // Q6
        if (iabs(ex) > 16000 || iabs(ey) > 16000 || iabs(ez) > 16000) continue;
        s32 l = isqrt((u32)(ex * ex + ey * ey + ez * ez));
        s32 yl = (m->yield * tn.strength) >> 8;
        if (l >= m->r - yl) continue;
        s32 nr = l + yl;
        if (nr < (m->r0 * 9) >> 4) nr = (m->r0 * 9) >> 4;
        dmg += m->r - nr;
        beam_set(m, nr);
    }
}

// The body takes up the knocks from this step's sb_hit_prop calls.
void sb_hit_done(void)
{
    if (hit_pending) apply_rigid();
    hit_pending = 0;
    ebox_ok = 0;
}

s32 sb_hit_prop(s32 *pos, s32 *vel, s32 radius, s32 half_h, s32 mass)
{
    if (!owner) return 0;
    s32 R = radius << 8;
    for (s32 k = 0; k < 3; k++)
        if (iabs(pos[k] - cen[k]) > R + (56 << 8)) return 0;
    // The deepest touch: an edge of the body, or a wheel.
    s32 best = 0, bn[3] = { 0, 0, 0 }, bc[3] = { 0, 0, 0 }, ba = -1, bb = -1, bt = 0;
    u32 best_l2 = (u32)((R >> 4) * (R >> 4));
    if (!ebox_ok) {
        // Each hull edge's box in whole units, worked out once a step.
        for (u32 e = 0; e < HULL_EDGES; e++) {
            const Node *P = &nd[hull[e][0]], *Q = &nd[hull[e][1]];
            for (s32 k = 0; k < 3; k++) {
                s32 a = (&P->x)[k] >> 8, c = (&Q->x)[k] >> 8;
                ebox[e][k * 2] = a < c ? a : c;
                ebox[e][k * 2 + 1] = a < c ? c : a;
            }
        }
        ebox_ok = 1;
    }
    s32 lo[3], hi[3];
    // The object is an upright capsule: a ball of radius R swept up and
    // down `band` from its centre, so its sides push straight out.
    s32 band = (half_h << 8) - (R >> 1);
    if (band < 0) band = 0;
    for (s32 k = 0; k < 3; k++) { lo[k] = (pos[k] >> 8) - radius - 1; hi[k] = (pos[k] >> 8) + radius + 1; }
    lo[1] -= band >> 8; hi[1] += band >> 8;
    for (u32 e = 0; e < HULL_EDGES; e++) {
        // Skip edges whose box (grown by the radius) misses the centre.
        const s16 *b = ebox[e];
        if (b[1] < lo[0] || b[0] > hi[0] || b[5] < lo[2] || b[4] > hi[2] || b[3] < lo[1] || b[2] > hi[1]) continue;
        const Node *P = &nd[hull[e][0]], *Q = &nd[hull[e][1]];
        s32 dx = (Q->x - P->x) >> 4, dy = (Q->y - P->y) >> 4, dz = (Q->z - P->z) >> 4;      // Q4
        s32 qx = (pos[0] - P->x) >> 4, qy = (pos[1] - P->y) >> 4, qz = (pos[2] - P->z) >> 4;
        s32 dd = (dx * dx + dy * dy + dz * dz) >> 8;
        s32 t = dd ? ((qx * dx + qy * dy + qz * dz) >> 8) * 256 / dd : 0;                   // Q8 along the edge
        if (t < 0) t = 0; else if (t > 256) t = 256;
        s32 c[3] = { P->x + ((Q->x - P->x) >> 8) * t, P->y + ((Q->y - P->y) >> 8) * t, P->z + ((Q->z - P->z) >> 8) * t };
        s32 ay = c[1] < pos[1] - band ? pos[1] - band : c[1] > pos[1] + band ? pos[1] + band : c[1];
        s32 ex = (pos[0] - c[0]) >> 4, ey = (ay - c[1]) >> 4, ez = (pos[2] - c[2]) >> 4;
        if (iabs(ex) > R >> 4 || iabs(ey) > R >> 4 || iabs(ez) > R >> 4) continue;
        u32 l2 = ex * ex + ey * ey + ez * ez;                                                 // Q8
        if (l2 >= best_l2) continue;
        best_l2 = l2; ba = hull[e][0]; bb = hull[e][1]; bt = t;
        bn[0] = ex; bn[1] = ey; bn[2] = ez;
        for (s32 k = 0; k < 3; k++) bc[k] = c[k];
    }
    if (ba >= 0) {
        // Only the closest edge needs its distance and normal worked out.
        s32 l = isqrt(best_l2);                                                              // Q4
        best = R - (l << 4);
        if (l) { s32 inv = (1 << 24) / l; for (s32 k = 0; k < 3; k++) bn[k] = (bn[k] * inv) >> 10; }
        else   { bn[0] = 0; bn[1] = 16384; bn[2] = 0; }
    }
    for (s32 w = 0; w < 4; w++) {
        if (!hub_on[w]) continue;
        const Node *h = &nd[HUB0 + w];
        s32 ay = h->y < pos[1] - band ? pos[1] - band : h->y > pos[1] + band ? pos[1] + band : h->y;
        s32 ex = (pos[0] - h->x) >> 4, ey = (ay - h->y) >> 4, ez = (pos[2] - h->z) >> 4;
        s32 wheel_r=wheel_radius_q8(w);
        s32 reach = (R + wheel_r) >> 4;
        if (iabs(ex) > reach || iabs(ey) > reach || iabs(ez) > reach) continue;
        s32 l = isqrt((u32)(ex * ex + ey * ey + ez * ez));
        s32 pen = (reach - l) << 4;
        if (pen <= best || !l) continue;
        best = pen; ba = bb = HUB0 + w; bt = 0;
        bn[0] = (ex * 16384) / l; bn[1] = (ey * 16384) / l; bn[2] = (ez * 16384) / l;
        for (s32 k = 0; k < 3; k++) bc[k] = (&h->x)[k] + ((bn[k] * wheel_r) >> 14);
    }
    if (ba < 0) return 0;

    // How fast the body there closes on the object.
    const Node *A = &nd[ba], *B = &nd[bb];
    s32 vc[3] = { ((A->x - A->px) * (256 - bt) + (B->x - B->px) * bt) >> 8,
                  ((A->y - A->py) * (256 - bt) + (B->y - B->py) * bt) >> 8,
                  ((A->z - A->pz) * (256 - bt) + (B->z - B->pz) * bt) >> 8 };
    s32 rel[3] = { vc[0] - vel[0], vc[1] - vel[1], vc[2] - vel[2] };
    s32 vn = dot14(rel, bn);
    s32 J = 0;
    if (vn > 0) {
        if (vn > VMAX) vn = VMAX;
        // A heavier car is harder to push (its inverse mass shrinks).
        s32 w = (inv_mass(bc, bn) * tn.inv_weight) >> 8, wp = 65536 / mass;
        J = (((vn * (400 + tn.prop_bounce)) / 100) << 14) / (w + wp);   // a lively bounce
        for (s32 k = 0; k < 3; k++) vel[k] += (bn[k] * (J / mass)) >> 14;
        // It's dragged along a little by the body sliding past.
        s32 vt[3];
        for (s32 k = 0; k < 3; k++) vt[k] = rel[k] - ((bn[k] * vn) >> 14);
        for (s32 k = 0; k < 3; k++) vel[k] += vt[k] >> 2;
        s32 Jc = (J * tn.inv_weight) >> 8;
        s32 j[3] = { -((bn[0] * Jc) >> 14), -((bn[1] * Jc) >> 14), -((bn[2] * Jc) >> 14) };
        impulse(j, bc);
        hit_pending = 1;
        if (J > 40 * TOTAL_M) stress = 5;
    }
    // Apart again: the object takes most of the move, the car the rest (a
    // heavy one leaves a dent there).
    s32 dent = (best * mass) / (mass + ((TOTAL_M * tn.weight) >> 8));
    for (s32 k = 0; k < 3; k++) pos[k] += (bn[k] * ((best - dent) >> 8)) >> 6;
    // A hard hit on something heavy crumples the body there.
    s32 crush = J / TOTAL_M - 200;
    if (crush > 0) {
        crush = (crush * mass * tn.crumple) >> 10;
        dent += crush > (10 << 8) ? 10 << 8 : crush;
    }
    s32 crumple = crush > 0 && dent > 64;
    if (dent > 64) {
        Node *a = &nd[ba], *b = &nd[bb];
        for (s32 k = 0; k < 3; k++) {
            s32 m = (bn[k] * (dent >> 8)) >> 6;
            s32 ma = (m * (256 - bt)) >> 8, mb = (m * bt) >> 8;
            (&a->x)[k] -= ma; (&a->px)[k] -= ma;
            if (b != a) { (&b->x)[k] -= mb; (&b->px)[k] -= mb; }
        }
        if (crumple && ba < NF) set_dent(ba, bb);
        stress = 5;
    }
    return J ? J : 1;
}

// ---------------------------------------------------------------- wheels

static s32 engine_force(s32 v)
{
    if (v < tn.v0 || v <= 0) return A0;     // v0 = car_power / A0
    return car_power / v;
}

static s32 hub_height_contact(Node *h, s32 gh, s32 radius)
{
    if (h->y < gh) {
        if (gh - h->y > radius + rig_scale(5 << 8) && !source_grade_contact(h,gh,radius)) {
            h->x = h->px;            // a kerb or step too tall to roll up
            h->z = h->pz;
            return 0;
        }
        if (h->py - h->y > hub_land) hub_land = h->py - h->y;
        h->y = gh;
        if (h->py > gh) h->py = gh;
        return 1;
    }
    return h->y < gh + rig_scale(1 << 8);
}

// Hubs: ground, the slider that keeps each under its corner, and the spring.
// Returns how many tyres are on the ground.
static s32 suspension(void)
{
    s32 contacts = 0;
    // Preloaded springs hold the car at its design height, and twice as
    // stiff as a plain spring that sagged there would be.
    s32 load0 = TOTAL_M * G / 4;
    const s32 droop=rig_scale(DROOP),bump=rig_scale(BUMP),rubber=rig_scale(3<<7);
    s32 k_spring = ((((load0 * 2) << 16) / droop) * tn.spring) >> 8;
    s32 c_damp = C_DAMP, k_roll = K_ROLL;
    // Stiff springs, hard dampers and heavy gravity together (the physics
    // lab) can outrun the step and shake the hubs off the road. The step
    // holds while the stiffest the spring gets (on the bump rubber, with the
    // anti-roll bar twisted both ways) plus twice the damping, per unit of
    // hub, stays under 4; keep it under 3.5. No preset gets near at 100%.
    s32 need = ((k_spring * (5 * 256 + 2 * k_roll)) >> 8) + 512 * c_damp;
    if (need > SUSP_MAX) {
        s32 r = (SUSP_MAX << 8) / need;
        k_spring = (k_spring * r) >> 8;
        c_damp = (c_damp * r) >> 8;
    }
#if defined(WITH_RD_SOURCE) || defined(WITH_VRD_NATIVE_SCALE)
#ifdef WITH_RD_SOURCE
    const s32 native_rd = rd_active>=0 && precise_rig();
#else
    const s32 native_rd = 0;
#endif
#ifdef WITH_VRD_NATIVE_SCALE
    const s32 native_vrd = vrd_rig_kind>=0
#ifdef WITH_RD_SOURCE
        && rd_active<0
#endif
        ;
#else
    const s32 native_vrd = 0;
#endif
    // Both sides of a native axle must use this tick's compression. Keep
    // hub_s as each damper's independent previous-tick compression.
    const s32 synchronous = native_rd || native_vrd;
    s32 axle_bar[2]={0,0}, native_touch[4]={0,0,0,0}, native_local[4][3];
    if(synchronous){
        s32 compression[4]={0,0,0,0},valid[4]={0,0,0,0};
        for(s32 w=0;w<4;w++){
            if(!hub_on[w])continue;
            Node *h=&nd[HUB0+w];
            s32 radius=wheel_radius_q8(w);
#ifdef WITH_RD_SOURCE
            if(native_rd){
                s32 normal[3]={0,16384,0};
                s32 impact=rd_node(h,radius,0,normal,&native_touch[w]);
                if(impact>hub_land)hub_land=impact;
                for(s32 k=0;k<3;k++)rd_hub_normal[w][k]=normal[k];
            }
#endif
#ifdef WITH_VRD_NATIVE_SCALE
            if(native_vrd){
                s32 gh=ground(h->x>>8,h->z>>8)+radius;
                hub_gh[w]=gh;
                native_touch[w]=hub_height_contact(h,gh,radius);
            }
#endif
            s32 *l=native_local[w];to_local(&h->x,l);s32 *t=hub_loc[w];
            s32 side=iabs(t[0]-l[0])+iabs(t[2]-l[2]);
            s32 mount=tn.strength<64?64:tn.strength;
            if(side>rig_scale(15*mount))continue;
            s32 c=l[1]-t[1]+droop;
            compression[w]=c<0?0:c>droop+bump?droop+bump:c;
            valid[w]=1;
        }
        for(s32 a=0;a<2;a++)if(valid[2*a]&&valid[2*a+1]){
            s32 diff=compression[2*a]-compression[2*a+1];
            // One force per axle, applied in opposite directions. The
            // common rounding cannot introduce a net axle heave force.
            s32 force=((iabs(diff)*k_spring)>>16)*k_roll>>8;
            axle_bar[a]=diff<0?-force:force;
        }
    }
#endif
    for (s32 w = 0; w < 4; w++) {
        Node *h = &nd[HUB0 + w];
        hub_load[w] = 0;
        if (!hub_on[w]) continue;
        s32 *hp = &h->x;
        s32 touch = 0;
#if defined(WITH_RD_SOURCE) || defined(WITH_VRD_NATIVE_SCALE)
        if(synchronous)touch=native_touch[w];
        if(!native_vrd)
#endif
        {
            s32 radius=wheel_radius_q8(w), gh;
#if defined(WITH_RD_SOURCE) && defined(WITH_RD_CLASSIC)
            // On RD the sphere contact is authoritative; the old height-only
            // sample is ignored by every RD chassis-contact branch.
            if(rd_active>=0)gh=0;
            else
#endif
            gh = ground(h->x >> 8, h->z >> 8) + radius;
            hub_gh[w] = gh;
#ifdef WITH_RD_SOURCE
            if(rd_active>=0){
                if(!native_rd){
                    s32 normal[3]={0,16384,0};
                    s32 impact=rd_node(h,radius,0,normal,&touch);
                    if(impact>hub_land)hub_land=impact;
                    for(s32 k=0;k<3;k++)rd_hub_normal[w][k]=normal[k];
                }
            }
            else
#endif
            touch=hub_height_contact(h,gh,radius);
        }

        s32 local[3], *l=local;
#if defined(WITH_RD_SOURCE) || defined(WITH_VRD_NATIVE_SCALE)
        // The prepass resolved this hub, and no other wheel changes its
        // coordinates or the body frame before this wheel is processed.
        if(synchronous)l=native_local[w];
        else
#endif
        to_local(hp, l);
        s32 *t = hub_loc[w];
        s32 d0 = t[0] - l[0], d2 = t[2] - l[2], d1 = 0;
        if (l[1] < t[1] - droop) d1 = t[1] - droop - l[1];
        else if (l[1] > t[1] + bump) d1 = t[1] + bump - l[1];
        // A big sideways knock bends the corner; a bigger one tears it off.
        s32 side = iabs(d0) + iabs(d2);
        s32 mount = tn.strength < 64 ? 64 : tn.strength;   // how much the corner can take, Q8
        if (side > rig_scale(15 * mount)) {
            hub_on[w] = 0;
            wheels_off++;
            game_message("WHEEL OFF!", "", PAL_RED, 120);
            sound_play(SFX_CRASH);
            continue;
        }
        if (side > rig_scale(4 * mount)) {
            t[0] -= d0 >> 2;
            t[2] -= d2 >> 2;
            toe[w] += (d0 > 0 ? -1 : 1) * (side >> 9);
            if (toe[w] > 24) toe[w] = 24;
            if (toe[w] < -24) toe[w] = -24;
            dmg += side >> 2;
        }
        // The slider holds the hub under its corner, and the spring pushes
        // it down and the body up; both act on the body as one impulse.
        s32 s = l[1] + d1 - (t[1] - droop);
        s32 f = load0 + (((s - droop) * k_spring) >> 16) + (((s - hub_s[w]) * c_damp) >> 8);
#if defined(WITH_RD_SOURCE) || defined(WITH_VRD_NATIVE_SCALE)
        if(synchronous)f+=(w&1)?-axle_bar[w>>1]:axle_bar[w>>1];
        else
#endif
        if (hub_on[w ^ 1]) f += (((s - hub_s[w ^ 1]) * k_spring) >> 16) * k_roll >> 8;   // legacy anti-roll bar
        if (s > droop + bump - rubber) f += ((s - (droop + bump - rubber)) * k_spring) >> 14;   // bump rubber
        if (s <= 0) f = 0;                                                    // hanging free
        hub_s[w] = s;
        if (f < 0) f = 0;
        s32 j[3];
#ifdef WITH_RD_SOURCE
        s32 before[3]={hp[0],hp[1],hp[2]};
#endif
        for (s32 k = 0; k < 3; k++) {
            s32 m = RS(RS(ax_r[k] * d0 + ax_u[k] * d1 + ax_f[k] * d2, 14) * 7, 3);
            s32 up = RS(ax_u[k] * f, 14);
            hp[k] += m - ((up * (65536 / HUB_M)) >> 16);
            j[k] = up - m * HUB_M;
        }
        impulse(j, hp);
        if (touch) {
            hub_load[w] = f + HUB_M * G;
#ifdef WITH_RD_SOURCE
            if(rd_active>=0){
                s32 norm[3]={rd_hub_normal[w][0],rd_hub_normal[w][1],rd_hub_normal[w][2]};
                // Normal component of spring force and unsprung gravity;
                // the tyre cannot pull toward a ceiling or generate grip in air.
                // The slider and spring must not immediately push a
                // supported hub through the very plane just resolved.
                // Preserve tangent displacement; a motion away from the
                // surface is never clamped. The reaction includes the
                // actual slider impulse, not only the spring preload.
                s32 change[3]={hp[0]-before[0],hp[1]-before[1],hp[2]-before[2]};
                s32 inward=dot14(change,norm);
                if(inward<0)for(s32 k=0;k<3;k++)hp[k]-=RS(norm[k]*inward,14);
                s32 load=dot14(j,norm)+RS(HUB_M*G*norm[1],14);
                hub_load[w]=load>0?load:0;
            }
#endif
            contacts++;
        }
    }
    return contacts;
}

// Rare high-load tyre impulses need a wider magnitude. This is the same
// integer square root as isqrt(), extended to the wide intermediate only.
static s32 tyre_sqrt_wide(unsigned long long v)
{
    unsigned long long r = 0, bit = 1ull << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return (s32)r;
}

static s32 limit_tyre_force_wide(s32 *jt, s32 *jl, s32 lim)
{
    long long t = *jt, l = *jl;
    unsigned long long square = t * t + l * l;
    if (square <= (unsigned long long)lim * lim) return 0;
    s32 mag = square <= 0xffffffffu ? isqrt((u32)square) : tyre_sqrt_wide(square);
    s32 k = ((long long)lim * 7) >> 3;
    *jt = t * k / mag;
    *jl = l * k / mag;
    return 1;
}

// Keep the normal tyre path's exact 32-bit rounding and division. The lab
// can make the grip limit and slip impulses too large to square in s32.
static inline s32 limit_tyre_force(s32 *jt, s32 *jl, s32 lim)
{
    s32 t = *jt, l = *jl;
    if (lim > 32767 || iabs(t) > 32767 || iabs(l) > 32767)
        return limit_tyre_force_wide(jt, jl, lim);
    s32 square = t * t + l * l;
    if (square <= lim * lim) return 0;
    s32 mag = isqrt(square), k = (lim * 7) >> 3;
    *jt = t * k / mag;
    *jl = l * k / mag;
    return 1;
}

// Round opposing lateral slip by magnitude on the native Deluxe rig.
// A floor shift otherwise applies a larger impulse to positive slip than
// to its mirrored negative slip, even at exactly equal wheel loads.
static inline s32 tyre_lateral_stop(s32 slip,s32 scale){
    s32 product=slip*scale;
#ifdef WITH_VRD_NATIVE_SCALE
    if(vrd_rig_kind>=0)
        return product<0?((-product+128)>>8):-((product+128)>>8);
#endif
    return -product>>8;
}

// Tyre forces: drive, brakes and cornering grip, limited by each wheel's
// load (a friction circle). Impulses update the velocity of later contacts.
static void tyres(Car *c, u16 keys, s32 vlong, const s32 *mv)
{
    s32 gas = keys & KEY_A, brk = keys & KEY_B, hand = keys & KEY_L;
    // On native RD chassis the brake has priority, just as in the source
    // drivetrain. The other modes use the same contact/command semantics.
    // Gravity changes the wheel load, not the tyre material's coefficient.
    // Use the stock gravity reference (35 Q8), even at zero gravity.
    s32 gravity_ref = car_g > 0 ? car_g : 1;
#ifdef WITH_RD_SOURCE
    if(rd_active>=0 && precise_rig()){
        if(brk)gas=0;
        gravity_ref=35;
    }
#endif
    s32 mu = (car_grip << 8) / gravity_ref;
    // Handling remains effective when a full 3D chassis is mandatory.
    if(car_physics_profile==CAR_PHYS_HARD_STYLE)mu=mu*3/4;
    else if(car_physics_profile==CAR_PHYS_RACE_STYLE)mu=mu*5/4;
    s32 power = 256 - (sb_damage() * 3) / 2;      // a crushed nose loses power
    s32 drive = gas ? (engine_force(vlong < 0 ? 0 : vlong) * TOTAL_M * power) >> 9 : 0;
#ifdef WITH_RD_CLASSIC
    s32 classic=car_motion_profile==CAR_MOTION_RD_CLASSIC;
    s32 newton=car_motion_profile==CAR_MOTION_NEWTON;
    s32 classic_force=0, driven=0, supported=0, classic_reverse=0;
    if(classic){
        for(s32 w=0;w<4;w++)if(hub_on[w] && hub_load[w]>0){supported++;if(w>=2)driven++;}
        s32 kind=0;
#ifdef WITH_RD_MODELS
        if(rd_slot()>=0 && rd_vehicle_kind<3)kind=rd_vehicle_kind;
#endif
        // The donor's speed-demand delta is converted to a physical impulse.
        // Lateral movement, gravity, and collisions still come from the nodes.
        s32 reverse=brk && !gas && vlong<64 && rd_classic_state.demand<64;classic_reverse=reverse;
        s32 yaw_diff=vlong>64?iatan2(dot14(mv,ax_r),vlong)*1440/1024:0;
        // The donor grade term is a kinematic speed-demand correction.
        // Its relationship to the physical chassis is not yet fully
        // calibrated. Keep the verified stock-gravity behavior, but never
        // introduce grade resistance/assistance with gravity switched off.
        s32 pitch_for_drive=(precise_rig() && !G)?0:ax_f[1];
        s32 dv=rd_classic_contact_step(&rd_classic_state,kind,vlong,!!gas,!!brk,supported,pitch_for_drive,yaw_diff);
        if(reverse){dv=vlong>REV_MAX?-10:0;rd_classic_state.demand=vlong;}
        classic_force=dv*TOTAL_M;
        c->rpm=rd_classic_state.rpm;c->gear=reverse?0:rd_classic_state.gear;
        rd_classic_steps++;
    }
    // Cache only identical tangent bases inside this step; no stale normals
    // across suspension changes. Front and rear pairs frequently share one.
    s32 cached_delta=0,cached_normal[3],cached_fw[3],cached_rw[3],cache_valid=0;
#endif
    c->skid = 0;
    c->spin = 0;
    // The first tyre on each axle sees uncorrected slip, the second sees
    // its partner's impulse. Share that first solve equally between sides.
    const s32 first_side = step_n & 1;
    for (s32 contact = 0; contact < 4; contact++) {
        s32 w = contact ^ first_side;
        if (!hub_on[w] || !hub_load[w]) continue;
        Node *h = &nd[HUB0 + w];
        // The wheel's heading and its contact patch.
        s32 fw[3], rw[3], p[3], v[3], dv[3];
        s32 delta = toe[w] + (w < 2 ? c->steer : 0);
#if defined(WITH_RD_CLASSIC) && defined(WITH_RD_SOURCE)
        s32 reuse=newton && rd_active>=0 && cache_valid && delta==cached_delta &&
            rd_hub_normal[w][0]==cached_normal[0] && rd_hub_normal[w][1]==cached_normal[1] && rd_hub_normal[w][2]==cached_normal[2];
        if(reuse){for(s32 k=0;k<3;k++){fw[k]=cached_fw[k];rw[k]=cached_rw[k];}}
        else {
#endif
        if (delta) {
            s32 cs = icos(delta), sn = isin(delta);
            for (s32 k = 0; k < 3; k++) {
                fw[k] = RS(ax_f[k] * cs + ax_r[k] * sn, 14);
                rw[k] = RS(ax_r[k] * cs - ax_f[k] * sn, 14);
            }
        } else {
            for (s32 k = 0; k < 3; k++) { fw[k] = ax_f[k]; rw[k] = ax_r[k]; }
        }
#ifdef WITH_RD_SOURCE
        if(rd_active>=0){
            // Slip and drive must be evaluated in the contact plane, not in
            // the tilted chassis plane. Rebuild a normalized tangent basis.
            s32 norm[3]={rd_hub_normal[w][0],rd_hub_normal[w][1],rd_hub_normal[w][2]};
            s32 vn=dot14(fw,norm);
            for(s32 k=0;k<3;k++)fw[k]-=RS(norm[k]*vn,14);
            if(iabs(fw[0])+iabs(fw[1])+iabs(fw[2])<2048)continue;
            normalize(fw);
            rw[0]=RS(norm[1]*fw[2]-norm[2]*fw[1],14);
            rw[1]=RS(norm[2]*fw[0]-norm[0]*fw[2],14);
            rw[2]=RS(norm[0]*fw[1]-norm[1]*fw[0],14);
            normalize(rw);
#ifdef WITH_RD_CLASSIC
            if(newton){cached_delta=delta;cache_valid=1;for(s32 k=0;k<3;k++){cached_normal[k]=norm[k];cached_fw[k]=fw[k];cached_rw[k]=rw[k];}}
#endif
        }
#endif
#if defined(WITH_RD_CLASSIC) && defined(WITH_RD_SOURCE)
        }
#endif
        // The tyre's forces act at the hub, as if the suspension's roll
        // centre sat at axle height: the car leans less and doesn't trip
        // over its own grip.
        for (s32 k = 0; k < 3; k++) {
            p[k] = (&h->x)[k];
        }
        point_acceleration(p,dv);
        v[0] = h->x - h->px + dv[0];
        v[1] = h->y - h->py + dv[1];
        v[2] = h->z - h->pz + dv[2];
        s32 vl = dot14(v, fw), vt = dot14(v, rw);
        if (vl > 16000) vl = 16000; else if (vl < -16000) vl = -16000;
        if (vt > 16000) vt = 16000; else if (vt < -16000) vt = -16000;

        s32 lim = (mu * hub_load[w]) >> 8;
        if (hand && w >= 2) lim = (lim * tn.hand_lim) >> 8;
        s32 L = lim * 4;
        s32 jt = tyre_lateral_stop(vt,stop_t[w]), jl;               // what it takes to stop sliding sideways
        if (hand && w >= 2) {
            jl = -(vl * stop_l[w]) >> 8;                    // locked
#ifdef WITH_RD_CLASSIC
        } else if(classic){
            // Rear drive; braking distributes the signed speed response over
            // loaded wheels. No wheel load means no traction.
            if(classic_force>0 || (classic_force<0 && (classic_reverse || (vlong<0 && brk))))
                jl=w>=2 && driven?classic_force/driven:0;
            else jl=supported?classic_force/supported:0;
#endif
        } else if ((brk && vl > 64) || (gas && vl < -64)) {
            jl = -(vl * stop_l[w]) >> 8;
            s32 cap = BRAKE * TOTAL_M / 4;
            if (jl > cap) jl = cap;
            if (jl < -cap) jl = -cap;
        } else if (gas && w >= 2) {
            jl = drive;
        } else if (brk && w >= 2) {
            jl = vl > REV_MAX ? -(REV_ACC * TOTAL_M) / 2 : 0;
        } else {
            jl = -(vl * stop_l[w]) >> 8;                    // rolling to a stop
            s32 cap = TOTAL_M / 2;
            if (jl > cap) jl = cap;
            if (jl < -cap) jl = -cap;
        }
        if (jt > L) jt = L;
        if (jt < -L) jt = -L;
        if (jl > L) jl = L;
        if (jl < -L) jl = -L;
        // The friction circle: drive, brakes and cornering share the grip.
#ifdef WITH_RD_CLASSIC
        s32 slipping=newton?rd_newton_limit(&jt,&jl,lim):limit_tyre_force(&jt,&jl,lim);
        if(slipping){
#else
        if (limit_tyre_force(&jt, &jl, lim)) {
#endif
            if (iabs(vt) > 200) c->skid = 1;
            if (gas && w >= 2 && vlong < 900) c->spin = 1;
        }
        s32 j[3];
        for (s32 k = 0; k < 3; k++) j[k] = RS(rw[k] * jt + fw[k] * jl, 14);
#ifdef WITH_RD_SOURCE
        if(rd_active>=0){s32 norm[3]={rd_hub_normal[w][0],rd_hub_normal[w][1],rd_hub_normal[w][2]};s32 vn=dot14(j,norm);
            for(s32 k=0;k<3;k++)j[k]-=(norm[k]*vn)>>14;
        }
#endif
        impulse(j, p);
#ifdef WITH_RD_SCALE_PRECISION
        if(rd_active>=0 && rd_vehicle_kind<3){
            s32 advance=vl*rd_wheel_phase_coeff(w)+rd_spin_remainder[w];
            rd_spin_remainder[w]=advance&4095;
            hub_spin[w]=(hub_spin[w]+(advance>>12))&4095;
        }else
#endif
        hub_spin[w] += vl >> 4;
    }
}

// ---------------------------------------------------------------- stepping

static void integrate(void)
{
    s32 g = G, dl = tn.drag_lin;
    const s32 symmetric = precise_rig();
    for (s32 i = 0; i < NN; i++) {
        Node *n = &nd[i];
        s32 vx = n->x - n->px, vy = n->y - n->py, vz = n->z - n->pz;
        // Nothing on the car outruns this (and a bad knock can't fling it off the map).
        if (vx > VMAX) vx = VMAX; else if (vx < -VMAX) vx = -VMAX;
        if (vy > VMAX) vy = VMAX; else if (vy < -VMAX) vy = -VMAX;
        if (vz > VMAX) vz = VMAX; else if (vz < -VMAX) vz = -VMAX;
        n->px = n->x; n->py = n->y; n->pz = n->z;
        if (symmetric) {
            // Signed, nearest-magnitude rounding. An arithmetic shift of
            // a negative fraction otherwise removes an extra Q8 unit.
            s32 dx=(iabs(vx)*dl+65536)>>17;
            s32 dy=(iabs(vy)*dl+65536)>>17;
            s32 dz=(iabs(vz)*dl+65536)>>17;
            n->x += vx - (vx<0?-dx:dx);
            n->y += vy - (vy<0?-dy:dy) - g;
            n->z += vz - (vz<0?-dz:dz);
        } else {
            n->x += vx - ((vx * dl) >> 17);
            n->y += vy - ((vy * dl) >> 17) - g;
            n->z += vz - ((vz * dl) >> 17);
        }
    }
}

// Stands the car (bent as it is) back on its wheels where it lies.
static void recover(Car *c)
{
    s32 h = c->heading >> 6, s = isin(h), co = icos(h);
    s32 nr[3] = { co, 0, -s }, nu[3] = { 0, 16384, 0 }, nf[3] = { s, 0, co };
    s32 org[3] = { cen[0], world_height(cen[0] >> 8, cen[2] >> 8) + (16 << 8), cen[2] };
    for (s32 i = 0; i < NN; i++) {
        if (!attached(i)) continue;
        Node *n = &nd[i];
        s32 l[3];
        to_local(&n->x, l);
        n->x = org[0] + ((nr[0] * l[0] + nu[0] * l[1] + nf[0] * l[2]) >> 14);
        n->y = org[1] + ((nr[1] * l[0] + nu[1] * l[1] + nf[1] * l[2]) >> 14);
        n->z = org[2] + ((nr[2] * l[0] + nu[2] * l[1] + nf[2] * l[2]) >> 14);
        n->px = n->x; n->py = n->y; n->pz = n->z;
    }
    upside_steps = 0;
    frame();
}

#if defined(WITH_VRD_NATIVE_SCALE) && defined(WITH_VRD_BALANCED_SETTLE)
// Experimental Deluxe-only settling. Do not enable in a release until the
// complete private cartridge/handling matrix is verified. Round magnitudes
// to nearest (half away from zero), not negative fractions toward -infinity.
// Caller bounds below keep all inputs far from signed 64-bit extrema.
static inline s32 settle_odd_round(long long value, unsigned bits)
{
    long long mag = value < 0 ? -value : value;
    s32 q = (s32)((mag + (1LL << (bits - 1))) >> bits);
    return value < 0 ? -q : q;
}

/* The narrow callers prove that the magnitude plus its rounding bias
 * fits in signed 32 bits. Use unsigned magnitude to avoid signed negation
 * assumptions. The wide path below retains the original envelope. */
static inline s32 settle_odd_round32(s32 value, unsigned bits)
{
    u32 mag = value < 0 ? 0u - (u32)value : (u32)value;
    s32 q = (s32)((mag + (1u << (bits - 1))) >> bits);
    return value < 0 ? -q : q;
}

#ifdef WITH_VRD_SETTLE_CONSERVE_FRAME
static inline void settle_add_velocity(Node *n, s32 axis, s32 amount)
{
    if (axis == 0) n->px -= amount;
    else if (axis == 1) n->py -= amount;
    else n->pz -= amount;
}

/* Settling is an internal damping operation. Restore the pre-settle sum
 * of the sixteen equal-mass frame velocities, without moving positions
 * or changing the contact impulses that produced those velocities.
 * This does not assert conservation of angular momentum or energy.
 * Residuals are spread over paired nodes. The resettable step counter
 * rotates the starting pair and alternates the side of a lone quantum.
 * A complete 16-phase cycle distributes each remainder equally. */
static void settle_restore_frame_sum(const s32 residual[3], s32 last)
{
    const u32 phase = (u32)step_n & 15u;
    for (s32 axis = 0; axis < 3; ++axis) {
        if (!residual[axis]) continue;
        const s32 uniform = residual[axis] / NF;
        const s32 rem = residual[axis] % NF;
        const s32 sign = rem < 0 ? -1 : 1;
        const s32 count = rem < 0 ? -rem : rem;
        if (uniform)
            for (s32 i = 0; i < NF; ++i)
                settle_add_velocity(&nd[i], axis, uniform);
        for (s32 i = 0; i < count / 2; ++i) {
            u32 pair = ((phase >> 1) + 3u * (u32)i) & 7u;
            settle_add_velocity(&nd[pair * 2], axis, sign);
            settle_add_velocity(&nd[pair * 2 + 1], axis, sign);
        }
        if (count & 1) {
            u32 pair = ((phase >> 1) + 3u * (u32)(count / 2)) & 7u;
            // Roof pair 14/15 is in reversed left/right order.
            u32 side = (phase & 1u) ^ (pair == 7);
            settle_add_velocity(&nd[pair * 2 + side], axis, sign);
        }
        // Attached wing tips follow the mean translation correction,
        // but are not part of the sixteen-node centroid calculation.
        s32 wing = uniform + (count >= NF / 2 ? sign : 0);
        if (wing)
            for (s32 i = NF; i < last; ++i)
                settle_add_velocity(&nd[i], axis, wing);
    }
}
#endif

static int settle_deluxe_balanced(s32 full)
{
    const s32 *a[3] = { prev_r, prev_u, prev_f };
    const s32 *b[3] = { ax_r, ax_u, ax_f };
    const s32 last = wing_off ? NF : NB;
    // Validate the entire attached frame before writing any history.
    // This also keeps the new wide products and final narrowing bounded.
    // Fall back to the established solver outside the candidate envelope.
    s32 narrow_axes = 1;
    for (s32 j = 0; j < 3; ++j)
        for (s32 k = 0; k < 3; ++k) {
            if (a[j][k] < -32768 || a[j][k] > 32768 ||
                b[j][k] < -32768 || b[j][k] > 32768)
                return 0;
            if (a[j][k] < -16384 || a[j][k] > 16384 ||
                b[j][k] < -16384 || b[j][k] > 16384)
                narrow_axes = 0;
        }
    s32 mv[3] = {0, 0, 0};
    for (s32 i = 0; i < last; ++i) {
        const Node *n = &nd[i];
        const s32 p[3] = {n->x, n->y, n->z};
        const s32 old[3] = {n->px, n->py, n->pz};
        for (s32 k = 0; k < 3; ++k) {
            // Compare before subtracting: once p is bounded, p +/- 32768
            // is representable even if cen or old contains an extreme value.
            if (p[k] < -(1 << 29) || p[k] > (1 << 29))
                return 0;
            if (cen[k] < p[k] - 32768 || cen[k] > p[k] + 32768 ||
                old[k] < p[k] - 32768 || old[k] > p[k] + 32768)
                return 0;
            if (i < NF) mv[k] += p[k] - old[k];
        }
    }
#ifdef WITH_VRD_SETTLE_CONSERVE_FRAME
    // |sum before| <= 16*32768; |sum after| <= 16*819200.
    // Their difference, the uniform correction and histories fit s32.
    s32 residual[3] = {mv[0], mv[1], mv[2]};
#endif
    s32 w[3], narrow_rotation = 1;
    for (s32 k = 0; k < 3; ++k) {
        s32 j1 = k == 2 ? 0 : k + 1, j2 = k == 0 ? 2 : k - 1;
        // At normal Q14 axis bounds, six products of 16384 squared
        // plus the rounding bias fit in signed 32 bits.
        if (narrow_axes) {
            s32 sum = 0;
            for (s32 j = 0; j < 3; ++j)
                sum += a[j][j1] * b[j][j2] - a[j][j2] * b[j][j1];
            w[k] = settle_odd_round32(sum, 15);
        } else {
            long long sum = 0;
            for (s32 j = 0; j < 3; ++j)
                sum += (long long)a[j][j1] * b[j][j2] -
                       (long long)a[j][j2] * b[j][j1];
            w[k] = settle_odd_round(sum, 15);
        }
        mv[k] = settle_odd_round32(mv[k], 4);
        if (w[k] < -32767 || w[k] > 32767) narrow_rotation = 0;
    }
    // For |w| <= 32767, |r| <= 32768, twice the product plus
    // the rounding bias fits signed 32 bits. Otherwise retain the
    // exact wide path. All targets remain bounded by 819200 Q8.
    for (s32 i = 0; i < last; ++i) {
        Node *n = &nd[i];
        s32 r[3] = {n->x - cen[0], n->y - cen[1], n->z - cen[2]};
        s32 v[3] = {n->x - n->px, n->y - n->py, n->z - n->pz};
        for (s32 k = 0; k < 3; ++k) {
            s32 j1 = k == 2 ? 0 : k + 1, j2 = k == 0 ? 2 : k - 1;
            s32 rotation;
            if (narrow_rotation)
                rotation = settle_odd_round32(w[j1] * r[j2] - w[j2] * r[j1], 14);
            else
                rotation = settle_odd_round((long long)w[j1] * r[j2] -
                                            (long long)w[j2] * r[j1], 14);
            s32 want = mv[k] + rotation;
            if (full) v[k] = want;
            else {
                // A signed quarter step, with a one-quantum minimum,
                // cannot overshoot or get stuck on a small residual.
                s32 delta = want - v[k], step = delta / 4;
                if (!step && delta) step = (delta > 0) - (delta < 0);
                v[k] += step;
            }
        }
#ifdef WITH_VRD_SETTLE_CONSERVE_FRAME
        if (i < NF)
            for (s32 k = 0; k < 3; ++k) residual[k] -= v[k];
#endif
        n->px = n->x - v[0]; n->py = n->y - v[1]; n->pz = n->z - v[2];
    }
#ifdef WITH_VRD_SETTLE_CONSERVE_FRAME
    settle_restore_frame_sum(residual, last);
#endif
    return 1;
}
#endif

// Damps the frame's shaking: each node's motion is drawn toward moving with
// the car as one piece (all the way when nothing is pushing on it, a
// quarter of the way while it takes a knock). Without this the frame
// would ring like a bell after every bump.
static void settle(s32 full)
{
#if defined(WITH_VRD_NATIVE_SCALE) && defined(WITH_VRD_BALANCED_SETTLE)
    if (vrd_rig_kind >= 0
#ifdef WITH_RD_SOURCE
        && rd_active < 0
#endif
        && settle_deluxe_balanced(full))
        return;
#endif
    // The car's turn this step, from how its axes moved (Q14 radians).
    s32 w[3] = { 0, 0, 0 };
    const s32 *a[3] = { prev_r, prev_u, prev_f }, *b[3] = { ax_r, ax_u, ax_f };
    for (s32 j = 0; j < 3; j++) {
        w[0] += (a[j][1] * b[j][2] - a[j][2] * b[j][1]) >> 15;
        w[1] += (a[j][2] * b[j][0] - a[j][0] * b[j][2]) >> 15;
        w[2] += (a[j][0] * b[j][1] - a[j][1] * b[j][0]) >> 15;
    }
    s32 mv[3] = { 0, 0, 0 };
    for (s32 i = 0; i < NF; i++) { mv[0] += nd[i].x - nd[i].px; mv[1] += nd[i].y - nd[i].py; mv[2] += nd[i].z - nd[i].pz; }
    for (s32 k = 0; k < 3; k++) mv[k] >>= 4;
    s32 last = wing_off ? NF : NB;
    for (s32 i = 0; i < last; i++) {
        Node *n = &nd[i];
        s32 r[3] = { n->x - cen[0], n->y - cen[1], n->z - cen[2] };
        s32 want[3] = { mv[0] + ((w[1] * r[2] - w[2] * r[1]) >> 14),
                        mv[1] + ((w[2] * r[0] - w[0] * r[2]) >> 14),
                        mv[2] + ((w[0] * r[1] - w[1] * r[0]) >> 14) };
        s32 *x = &n->x, *px = &n->px;
        for (s32 k = 0; k < 3; k++) {
            s32 v = x[k] - px[k];
            v = full ? want[k] : v + ((want[k] - v) >> 2);
            px[k] = x[k] - v;
        }
    }
}

// Air control, from the physics lab past 100% (the stock soft body has
// none): up/down pitch, L + left/right roll, B + left/right spin and plain
// left/right a touch of yaw, each steering the body's turn rate toward the
// arcade model's trick rates (1.5 times them at 300%).
static void air_control(u16 keys)
{
    s32 lr = (keys & KEY_RIGHT) ? 1 : (keys & KEY_LEFT) ? -1 : 0;
    s32 ud = (keys & KEY_DOWN) ? 1 : (keys & KEY_UP) ? -1 : 0;
    if (!lr && !ud) return;
    s32 roll_in = (keys & KEY_L) ? lr : 0, spin_in = (keys & KEY_B) ? lr : 0;
    s32 yaw_in = roll_in || spin_in ? 0 : lr;
    // The body's turn last step, Q14 radians (as in settle()).
    s32 w[3] = { 0, 0, 0 };
    const s32 *a[3] = { prev_r, prev_u, prev_f }, *b[3] = { ax_r, ax_u, ax_f };
    for (s32 j = 0; j < 3; j++) {
        w[0] += (a[j][1] * b[j][2] - a[j][2] * b[j][1]) >> 15;
        w[1] += (a[j][2] * b[j][0] - a[j][0] * b[j][2]) >> 15;
        w[2] += (a[j][0] * b[j][1] - a[j][1] * b[j][0]) >> 15;
    }
    // Wanted rates, Q14 radians per step: nose up about -R, right side down
    // about -F, turning right about +U.
    s32 dp = 0, dr = 0, dh = 0;
    if (ud) dp = (((ud * 1885 * tn.sb_air) >> 8) + dot14(w, ax_r)) / 6;
    if (roll_in) dr = (((roll_in * 2042 * tn.sb_air) >> 8) + dot14(w, ax_f)) / 6;
    if (spin_in || yaw_in) dh = ((((spin_in * 452 + yaw_in * 63) * tn.sb_air) >> 8) - dot14(w, ax_u)) / 6;
    for (s32 k = 0; k < 3; k++)
        accw[k] += (ax_u[k] * dh - ax_r[k] * dp - ax_f[k] * dr) >> 8;   // Q14 x Q14 >> 8: Q20
}

// Rotation since last step (Q8 of 1024-unit turns) from how the axes moved.
static s32 turned(const s32 *a_now, const s32 *b_prev)
{
    return (dot14(a_now, b_prev) * 2607) >> 10;
}

void sb_step(Car *c, u16 keys)
{
#ifdef WITH_RD_SOURCE
    rd_active=rd_slot();
    // The native GBA stunt preset uses 2.5g (35 Q8 at 20 units/m, 60 Hz).
    // Imported real-world roads use the same units with 1g nominal gravity.
    // Retain the selected gravity ratio and lab settings; no loop-only force.
    rd_gravity=(car_g*2+2)/5;if(car_g>0 && rd_gravity<1)rd_gravity=1;
#endif
#ifdef WITH_VRD_SH2_SCENE
    source_ground_slot=vrd32x_study_slot();
    if(source_ground_slot>=0){
        source_ground_ref=vrd32x_road_height_near(source_ground_slot,c->x>>8,c->z>>8,c->y);
        if(source_ground_ref<0)source_ground_ref=c->safe_y;
    }
#endif
    // A fresh car, or one moved by something else (respawn, a loaded game).
    ebox_ok = 0;
    if (owner != c
#if defined(WITH_RD_SCALE_PRECISION) && defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS)
        || rd_rig_kind!=requested_rd_rig()
#endif
#ifdef WITH_VRD_NATIVE_SCALE
        || vrd_rig_kind!=requested_vrd_rig()
#endif
    ) sb_reset(c);
    else if (parked || iabs(c->x - out_x) > (32 << 8) || iabs(c->z - out_z) > (32 << 8)) place(c);
    s32 old_pitch=c->pitch,old_roll=c->roll,old_heading=c->heading;
    integrate();
    frame();
    // The ground round the car, every other step (it reaches far enough
    // to cover the step in between).
    if (!(++step_n & 1) || !gp_ok) {
        gp_x = cen[0] >> 8;
        gp_z = cen[2] >> 8;
        gp_seg = -1;
#if defined(WITH_RD_CLASSIC) && defined(WITH_RD_SOURCE)
        if(rd_active>=0)gp_ok=1;
        else
#endif
        if (g_track) {
            // On a circuit the road bends and climbs: heights come from the
            // stretch under the car and its neighbours.
            TrackHit th;
            if (track_find_road(gp_x, gp_z, &th)) gp_seg = th.seg;
            gp_ok = 1;
        } else {
            gp_ok = world_ground_plane(gp_x, gp_z, GP_R + 16, &gp_h, &gp_gx, &gp_gz);
        }
    }

    // Mean motion of the frame (for speed, drag and the gearbox).
    s32 mv[3] = { 0, 0, 0 };
    for (s32 i = 0; i < NF; i++) {
        mv[0] += nd[i].x - nd[i].px;
        mv[1] += nd[i].y - nd[i].py;
        mv[2] += nd[i].z - nd[i].pz;
    }
    for (s32 k = 0; k < 3; k++) mv[k] >>= 4;
    s32 vlong = dot14(mv, ax_f);

    // Steering: less lock at speed.
#ifdef WITH_RD_CLASSIC
    if(car_motion_profile==CAR_MOTION_RD_CLASSIC){
        if(!classic_active){rd_classic_reset(&rd_classic_state,vlong);classic_active=1;}
        rd_classic_state.steering=rd_classic_steer_raw(rd_classic_state.steering,!!(keys&KEY_LEFT),!!(keys&KEY_RIGHT));
        // Convert the source yaw step to a wheel angle; the chassis decides
        // the actual yaw, so a spinning or airborne car is not steered by rail.
        s32 sp=iabs(vlong);if(sp<1142)sp=1142;
        // Evaluate the original upright yaw request at a minimum rolling
        // speed for wheel lock. The actual body still turns only through
        // tyre contact, not by writing source yaw directly.
        s32 raw=rd_classic_contact_turn(rd_classic_state.steering,vlong,!!(keys&KEY_A),!!(keys&KEY_B));
#ifdef WITH_VRD_NATIVE_SCALE
        if(vrd_rig_kind>=0)
            raw=rd_classic_balanced_turn(rd_classic_state.steering,!!(keys&KEY_A),!!(keys&KEY_B));
#endif
        // tan(delta) = wheelbase * yawRadians / travel, with Q8 speed.
        s32 lateral=raw*67;
#if defined(WITH_RD_SCALE_PRECISION) && defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS)
        if(rd_rig_kind>=0)lateral=lateral*rd_steer_wheelbase/(60*256);
#endif
        if(car_physics_profile==CAR_PHYS_HARD_STYLE)lateral=lateral*3/4;
        else if(car_physics_profile==CAR_PHYS_RACE_STYLE)lateral=lateral*5/4;
        else if(car_physics_profile==CAR_PHYS_ARCADE)lateral=lateral*9/8;
        s32 angle=iatan2(lateral,sp);if(angle>100)angle=100;if(angle< -100)angle=-100;
        c->steer=angle;
    }else{
        classic_active=0;
#endif
    s32 sp = iabs(vlong);
    if (sp > 3584) sp = 3584;
    s32 lock = ((60 - (sp * 44) / 3584) * tn.steer) >> 8;
    s32 rate=tn.steer_rate;
    if(car_physics_profile==CAR_PHYS_HARD_STYLE){lock=((50-sp*38/3584)*tn.steer)>>8;rate=rate*2/3;}
    else if(car_physics_profile==CAR_PHYS_RACE_STYLE){lock=((68-sp*44/3584)*tn.steer)>>8;rate=rate*4/3;}
    else if(car_physics_profile==CAR_PHYS_ARCADE)rate=rate*9/8+1;
    if(rate<1)rate=1;
    s32 target = (keys & KEY_LEFT) ? -lock : (keys & KEY_RIGHT) ? lock : 0;
    if (c->steer < target)      c->steer = c->steer + rate > target ? target : c->steer + rate;
    else if (c->steer > target) c->steer = c->steer - rate < target ? target : c->steer - rate;

#ifdef WITH_RD_CLASSIC
    }
#endif
    hub_land = 0;
    s32 contacts = suspension();
    tyres(c, keys, vlong,mv);

    // Air drag, nitro, and the hop cheat.
    s32 speed = isqrt((u32)(mv[0] * mv[0]) + (u32)(mv[1] * mv[1]) + (u32)(mv[2] * mv[2]));
    for (s32 k = 0; k < 3; k++) accv[k] -= (RS(mv[k] * speed, 13) * tn.drag) >> 8;
    if (c->boost) for (s32 k = 0; k < 3; k++) accv[k] += RS(ax_f[k] * tn.nitro, 6);
#ifdef WITH_RD_SOURCE
    // Opt-in/disableable stunt power aid: bounded forward thrust, not a
    // track-following constraint. Includes brief airborne thrust (like nitro).
    // No steering, pose, road normals, gravity or velocities are overwritten.
    if(rd_loop_aid && (keys&KEY_A) && !(keys&KEY_B) && !c->boost && vlong>=0 && rd_loop_zone(c)){
        s32 assist=(2100-vlong)/8;
        if(assist>48)assist=48;
        if(assist>0)for(s32 k=0;k<3;k++)accv[k]+=RS(ax_f[k]*assist,6);
    }
#endif
    if (tn.downforce && contacts) {
        // Downforce (or lift) with the square of the speed, on the sprung body.
        s32 v4 = speed >> 4, a = (v4 * v4 * tn.downforce) >> 16;
        a = a > 512 ? 512 : a < -512 ? -512 : a;
        for (s32 k = 0; k < 3; k++) accv[k] -= (ax_u[k] * (G * a)) >> 14;
    }
    if (tn.sb_air && !contacts) air_control(keys);
    if (cheat_hop && (keys & (KEY_L | KEY_R)) == (KEY_L | KEY_R) && contacts) accv[1] += 900 << 8;
    apply_rigid();


    // Walls and the ground push on single nodes: this is what bends the car.
    // Only nodes that might touch are tested: the world queries are dear.
    s32 hit = 0, land = hub_land, tilted = ax_u[1] < 12000;
    s32 nx, nz, gmax = -(1 << 30), lost = wheels_off;
    for (s32 w = 0; w < 4; w++) if (hub_gh[w] > gmax) gmax = hub_gh[w];
    gmax -= rig_scale((WHEEL_R - 3) << 8);
    s32 reach = 48 + (speed >> 8);
    s32 near_wall;
#if defined(WITH_RD_CLASSIC) && defined(WITH_RD_SOURCE)
    // RD nodes use their actual triangle surfaces below, never this wall result.
    if(rd_active>=0)near_wall=0;
    else
#endif
    near_wall = world_collide(cen[0] >> 8, cen[2] >> 8, reach, &nx, &nz) > 0;
    ncon = 0;
    for (s32 i = 0; i < NN; i++) {
        Node *n = &nd[i];
#ifdef WITH_RD_SOURCE
        if(rd_active>=0){if(i<NB && (i<NF || !wing_off)){
            s32 normal[3],pen,side;
            if(rd_world_contact(rd_active,&n->x,&n->px,rig_scale(NODE_R),normal,&pen,&side)&&pen>0)add_contact(i,pen,normal[0],normal[1],normal[2]);
        }continue;}
#endif
        if (i >= NB) {
            // Hubs only meet walls here (the suspension has the ground).
            if (!near_wall || !hub_on[i - HUB0]) continue;
        } else {
            if (i >= NF && (wing_off || !tilted)) continue;
            if ((i < 6 && (lost || n->y < gmax)) || tilted) {
                s32 gh = ground(n->x >> 8, n->z >> 8) + rig_scale(NODE_R);
                if (n->y < gh) {
                    if (gh - n->y > rig_scale(12 << 8) && !source_grade_contact(n,gh,rig_scale(NODE_R))) {
                        // The face of a step or a ramp: back the way it came.
                        s32 vx = n->x - n->px, vz = n->z - n->pz;
                        s32 l = isqrt((u32)(vx * vx) + (u32)(vz * vz));
                        if (l > 0) add_contact(i, l, -(vx * 16384) / l, 0, -(vz * 16384) / l);
                    } else {
                        add_contact(i, gh - n->y, 0, 16384, 0);
                    }
                }
            }
            if (!near_wall || (i >= 8 && !tilted)) continue;
        }
        // Only the side facing the wall.
        s32 side = (((n->x - cen[0]) >> 8) * nx + ((n->z - cen[2]) >> 8) * nz) >> 14;
        if (side > 4) continue;
        s32 radius=i>=NB?WHEEL_R-1:2;
#ifdef WITH_VRD_NATIVE_SCALE
        if(vrd_rig_kind>=0)radius=i>=NB?(wheel_radius_q8(i-NB)+255)/256:1;
#endif
        s32 wx, wz, pen = world_collide(n->x >> 8, n->z >> 8, radius, &wx, &wz);
        if (pen > 0) add_contact(i, pen << 8, wx, 0, wz);
    }
    if (ncon) {
        s32 h = resolve_contacts();
        if (h > 64) stress = 5;
        // Ground knocks count as landings, the rest as wall hits.
        for (s32 c = 0; c < ncon; c++)
            if (cn_n[c][1]) { if (h > land) land = h; } else if (h > hit) hit = h;
    }
    for (s32 w = 0; w < 4; w++) {
        Node *h = &nd[HUB0 + w];
        if (hub_on[w]) continue;
        s32 radius=wheel_radius_q8(w);
        ground_node(h,radius,1);
        wall_node(h,(radius+255)>>8);
        hub_spin[w] += 40;
    }
    // Moving as one piece hardly strains the frame, so one quick pass keeps
    // it true; after a knock it gets the full treatment, and can bend.
    if (stress) { solve(2); stress--; }
    else if (!(step_n & 7)) solve(0);
    if (wing_off && (nd[16].y < nd[16].py || nd[17].y < nd[17].py)) {
        ground_node(&nd[16], rig_scale(NODE_R), 1);
        ground_node(&nd[17], rig_scale(NODE_R), 1);
    }
    if (!wing_off) {
        s32 alive = 0;
        for (s32 k = nbeams - (s32)(sizeof(wing_beams) / 2); k < nbeams; k++)
            if (bm[k].alive && !(bm[k].a == 16 && bm[k].b == 17)) alive++;
        if (!alive) { wing_off = 1; game_message("WING OFF!", "", PAL_RED, 90); }
    }

    // ---- results for the rest of the game
    frame();
    // A frame knocked inside out can't be simulated: stand a fresh one up.
    for (s32 i = 0; i < NF; i++)
        if (iabs(nd[i].x - cen[0]) > (90 << 8) || iabs(nd[i].y - cen[1]) > (90 << 8) || iabs(nd[i].z - cen[2]) > (90 << 8)) {
            c->x = cen[0]; c->z = cen[2];
            c->y = ground(cen[0] >> 8, cen[2] >> 8);
            c->vx = c->vy = c->vz = 0;
            sb_reset(c);
            break;
        }
    settle(!stress);
    s32 org[3];
    {
        // The car's origin: the ground point under the middle of the frame.
        for (s32 k = 0; k < 3; k++)
            org[k] = cen[k] - ((ax_r[k] * cl_rest[0] + ax_u[k] * cl_rest[1] + ax_f[k] * cl_rest[2]) >> 14);
    }
    c->x = out_x = org[0];
    c->y = org[1];
    c->z = out_z = org[2];
    c->vx = mv[0];
    c->vy = mv[1];
    c->vz = mv[2];
    s32 hlen = isqrt((u32)(ax_f[0] * ax_f[0]) + (u32)(ax_f[2] * ax_f[2]));
    s32 hd = iatan2(ax_f[0], ax_f[2]) * 64;
    c->heading += (s16)(hd - c->heading);
    c->pitch = iatan2(ax_f[1], hlen) * 256;
    c->roll = iatan2(-ax_r[1], ax_u[1]) * 256;
    c->bob = 0;
    c->throttle = (keys & KEY_A) != 0;
    c->hit = hit;
    c->landed = land;
    if (hit > 300 && hit > land) sound_play(SFX_SCRAPE);

    if (crash_cool > 0) crash_cool--;
    if (hit > CRASH_WALL && !crash_cool) {
        c->event = EV_CRASH;
        crash_cool = 90;
    }

    // In the air or on the ground; jumps and tricks for the stunt score.
    s32 on_ground = contacts >= 2;
    if (!on_ground && !contacts) {
        if (!air) {
            air = 1;
            if (tn.jump != 256 && mv[1] > 0) {
                // Jump power: more (or less) of the upward speed off the lip.
                s32 d = (mv[1] * (tn.jump - 256)) >> 8;
                for (s32 i = 0; i < NN; i++) if (attached(i)) nd[i].py -= d;
                c->vy += d;
            }
            c->air_steps = 0;
            c->trick_p = c->trick_r = c->trick_h = 0;
            c->launch_x = c->x; c->launch_z = c->z;
            launch_x = c->x >> 8;
            launch_z = c->z >> 8;
        }
        c->air_steps++;
        c->trick_p += turned(ax_f, prev_u);
        c->trick_r -= turned(ax_r, prev_u);
        // Like arcade motion, store yaw accumulation in Q16 turns.
        c->trick_h += turned(ax_f, prev_r) / 4;
        c->mode = CAR_AIR;
    } else {
        if (air && on_ground) {
            air = 0;
            if (c->air_steps > 15 && !c->event) {
                s32 dx = (c->x >> 8) - launch_x, dz = (c->z >> 8) - launch_z;
                const s32 turn = 1024 << 8, most = 768 << 8;
                c->event = land > 1800 ? EV_BIG_LANDING : EV_JUMP;
                c->event_a = isqrt(dx * dx + dz * dz) / 20;
                c->event_b = c->air_steps / 6;
                c->event_c = (iabs(c->trick_p) + turn - most) / turn;
                c->event_d = (iabs(c->trick_r) + turn - most) / turn;
                c->event_e = (iabs(c->trick_h) + (1 << 14)) >> 16;
            }
        }
        if (on_ground) { c->mode = CAR_GROUND; if(c->load<0)c->load=256; }
    }
    // The arcade solver may take ownership on the very next step (Options).
    // Export wrapped angular rates, including normal jumps, rather than
    // reusing stale rates from the previous arcade-controlled flight.
    if(c->mode==CAR_AIR){
        c->air_pv=(s32)(((u32)c->pitch-(u32)old_pitch)<<14)>>14;
        c->air_rv=(s32)(((u32)c->roll-(u32)old_roll)<<14)>>14;
        c->air_hv=(s16)((u32)c->heading-(u32)old_heading);
    }
    for (s32 k = 0; k < 3; k++) { prev_r[k] = ax_r[k]; prev_u[k] = ax_u[k]; prev_f[k] = ax_f[k]; }

    // Upside down and stuck: recover only after settling for a moment.
    s32 tipped_and_slow = iabs(c->vy) < 100 && ax_u[1] < 4000 && speed < 160;
#ifdef WITH_RD_SOURCE
    if (rd_active >= 0) {
        // A loaded loop can support inverted tyres. For RD recovery,
        // require the chassis to be resting on an upward-facing surface.
        if (!tipped_and_slow || contacts) {
            upside_steps = 0;
        } else {
            s32 resting = 0;
            for (s32 i = 0; i < ncon; i++) {
                if (cn_n[i][1] > 8192) { resting = 1; break; }
            }
            if (resting) {
                if (++upside_steps > 150) {
                    car_respawn(c);
                    game_message("RECOVERED", "RETURNED TO ROAD", PAL_CYAN, 100);
                    return;
                }
            } else if (upside_steps > 0) {
                // The settled body can bounce clear for a few ticks.
                // Decay the timer during gaps and recover on contact only.
                upside_steps--;
            }
        }
    } else
#endif
    if (tipped_and_slow && contacts > 0) {
        if (++upside_steps > 150) recover(c);
    } else {
        upside_steps = 0;
    }

    // Into the water: it sinks, then the car comes back at the last safe spot.
    s32 cx = cen[0] >> 8, cz = cen[2] >> 8;
    if (cen[1] < (-(16 << 8)) && world_in_water(cx, cz)) {
        if (!water_steps) { c->event = EV_SPLASH; sound_play(SFX_SPLASH); }
        for (s32 i = 0; i < NN; i++) {
            Node *n = &nd[i];
            n->px += (n->x - n->px) >> 3;
            n->py += (n->y - n->py) >> 2;
            n->pz += (n->z - n->pz) >> 3;
        }
        if (++water_steps > 110) { car_respawn(c); return; }
    }

    // Remember flat, dry spots to come back to.
    if (++safe_timer >= 30) {
        safe_timer = 0;
        s32 in_park = park_contains(cx, cz, 0);
        if (!g_track && !in_park && contacts == 4 && ax_u[1] > 15500 && !wheels_off &&
            world_height(cx, cz) == 0 && !world_in_water(cx, cz)) {
            c->safe_x = c->x >> 8;
            c->safe_z = c->z >> 8;
            c->safe_heading = c->heading;
        }
    }
}

// ---------------------------------------------------------------- drawing

EWRAM_BSS static u8  sk_n0[MESH_MAX_VERTS];
EWRAM_BSS static u8  sk_n1[MESH_MAX_VERTS];
EWRAM_BSS static u16 sk_w[MESH_MAX_VERTS];
EWRAM_BSS static s8  sk_o[MESH_MAX_VERTS][3];
EWRAM_BSS static u8  sk_wing[MESH_MAX_VERTS];
static u8  sk_ready;

// Ties each vertex of the body model to the two nearest frame nodes (the
// wing's to the wing tips), keeping its offset from them.
static void bind(const Mesh *m)
{
    for (s32 v = 0; v < m->vert_count; v++) {
        const s8 *p = &m->verts[v * 3];
        s32 a = 0, b = 1, da = 1 << 30, db = 1 << 30;
        s32 wing = v >= 16 && v <= 27;            // the rear wing and its endplates
        sk_wing[v] = wing;
        if (wing) {
            a = 16; b = 17;
            sk_w[v] = p[0] < 0 ? 256 : 0;
        } else {
            for (s32 i = 0; i < NF; i++) {
                s32 dx = p[0] - rest[i][0], dy = p[1] - rest[i][1], dz = p[2] - rest[i][2];
                s32 d = dx * dx + dy * dy + dz * dz;
                if (d < da) { b = a; db = da; a = i; da = d; }
                else if (d < db) { b = i; db = d; }
            }
            s32 sa = isqrt(da), sb = isqrt(db);
            sk_w[v] = sa + sb ? (sb * 256) / (sa + sb) : 128;
        }
        sk_n0[v] = a;
        sk_n1[v] = b;
        s32 w = sk_w[v];
        for (s32 k = 0; k < 3; k++)
            sk_o[v][k] = p[k] - ((rest[a][k] * w + rest[b][k] * (256 - w)) >> 8);
    }
    sk_ready = 1;
}

void sb_draw(const Car *c, const Mesh *body)
{
    if (owner != c) return;
    if (!sk_ready) bind(body);
    // A wing lying on the road keeps its own axes.
    s32 wr[3], wu[3] = { 0, 16384, 0 }, wf[3];
    if (wing_off) {
        wr[0] = nd[17].x - nd[16].x; wr[1] = 0; wr[2] = nd[17].z - nd[16].z;
        normalize(wr);
        wf[0] = -wr[2]; wf[1] = 0; wf[2] = wr[0];
    }
    EWRAM_BSS static Vec3 wv[MESH_MAX_VERTS];
    for (s32 v = 0; v < body->vert_count; v++) {
        const Node *a = &nd[sk_n0[v]], *b = &nd[sk_n1[v]];
        s32 w = sk_w[v];
        const s32 *R = ax_r, *U = ax_u, *F = ax_f;
        if (sk_wing[v] && wing_off) { R = wr; U = wu; F = wf; }
        s32 ox = sk_o[v][0], oy = sk_o[v][1], oz = sk_o[v][2];
        wv[v].x = ((a->x >> 8) * w + (b->x >> 8) * (256 - w)) / 256 + ((R[0] * ox + U[0] * oy + F[0] * oz) >> 14);
        wv[v].y = ((a->y >> 8) * w + (b->y >> 8) * (256 - w)) / 256 + ((R[1] * ox + U[1] * oy + F[1] * oz) >> 14);
        wv[v].z = ((a->z >> 8) * w + (b->z >> 8) * (256 - w)) / 256 + ((R[2] * ox + U[2] * oy + F[2] * oz) >> 14);
    }
    r_mesh_world(wv, body);

    for (s32 w = 0; w < 4; w++) {
        const Node *h = &nd[HUB0 + w];
        s32 m[9];
        if (hub_on[w]) {
            s32 delta = toe[w] + (w < 2 ? c->steer : 0);
            s32 cs = icos(delta), sn = isin(delta);
            for (s32 k = 0; k < 3; k++) {
                m[k] = (ax_r[k] * cs - ax_f[k] * sn) >> 14;
                m[3 + k] = ax_u[k];
                m[6 + k] = (ax_f[k] * cs + ax_r[k] * sn) >> 14;
            }
        } else {
            // A loose wheel tumbles as it rolls away.
            s32 a = hub_spin[w] >> 2, cs = icos(a), sn = isin(a);
            for (s32 k = 0; k < 3; k++) {
                m[k] = ax_r[k];
                m[3 + k] = (ax_u[k] * cs - ax_f[k] * sn) >> 14;
                m[6 + k] = (ax_f[k] * cs + ax_u[k] * sn) >> 14;
            }
        }
        r_box_mat(h->x >> 8, h->y >> 8, h->z >> 8, m, -4, -7, -7, 4, 6, 7, M_TIRE);
    }
}

#ifdef WITH_RD_MODELS
// The existing physics frame, including detached hubs, is the only source
// of the visible pose. Blend the 22 transformed nodes in camera space and
// rotate the precomputed source offsets: one transform per node, not per
// original vertex. No additional world-vertex buffer or collision change.
void sb_rd_project(const Car *c,const RdSkinVertex *v,s32 count,const s16 pivot[4][3])
{
    Vec3 nodes[NN],R,U,F;
    for(s32 i=0;i<NN;i++){
#ifdef WITH_RD_SCALE_PRECISION
        r_xform_q4((nd[i].x+8)>>4,(nd[i].y+8)>>4,(nd[i].z+8)>>4,nodes+i);
#else
        r_xform(nd[i].x>>8,nd[i].y>>8,nd[i].z>>8,nodes+i);
#endif
    }
    r_xform_dir(ax_r[0],ax_r[1],ax_r[2],&R);
    r_xform_dir(ax_u[0],ax_u[1],ax_u[2],&U);
    r_xform_dir(ax_f[0],ax_f[1],ax_f[2],&F);
    s32 co[4],si[4],sc[4],ss[4];
    for(s32 k=0;k<4;k++){
        s32 spin=hub_spin[k]>>2,steer=hub_on[k]?toe[k]+(k<2?c->steer:0):0;
        co[k]=icos(spin);si[k]=isin(spin);sc[k]=icos(steer);ss[k]=isin(steer);
    }
    r_source_begin_prepared(r_source_cache);
#if defined(WITH_RD_NATIVE_SKIN_OFFSETS) && defined(WITH_RD_SCALE_PRECISION) && defined(WITH_RD_SOURCE)
    const s16 (*native_offsets)[3]=0;
#ifdef WITH_VRD_NATIVE_SCALE
    if(vrd_rig_kind<0)
#endif
    native_offsets=rd_native_skin_offsets_for(v,count,rd_rig_kind,rd_hub_delta);
#endif
    for(s32 i=0;i<count;i++){
        const RdSkinVertex *p=v+i;const Vec3 *a=nodes+p->a,*b=nodes+p->b;
        s32 x,y,z,w=p->wheel,px=0,py=0,pz=0;
#if defined(WITH_RD_NATIVE_SKIN_OFFSETS) && defined(WITH_RD_SCALE_PRECISION) && defined(WITH_RD_SOURCE)
        if(native_offsets){
            x=native_offsets[i][0];y=native_offsets[i][1];z=native_offsets[i][2];
        }else
#endif
        {
        x=p->offset[0];y=p->offset[1];z=p->offset[2];
        if(w>=0){px=pivot[w][0];py=pivot[w][1];pz=pivot[w][2];}
#if defined(WITH_RD_SCALE_PRECISION) && defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS)
        if(rd_rig_kind>=0){
            if(w>=0){x-=rd_hub_delta[w][0];y-=rd_hub_delta[w][1];z-=rd_hub_delta[w][2];px=py=pz=0;}
            x=rig_scale(x);y=rig_scale(y);z=rig_scale(z);
        }
#endif
        }
        // Original tyre arch faces share body vertices. Rotate only the
        // isolated rim detail while attached; a torn-off tyre follows its hub.
        if(w>=0 && (p->rim || !hub_on[w])){
            x-=px;y-=py;z-=pz;
            s32 t=(y*co[w]-z*si[w])>>14;z=(y*si[w]+z*co[w])>>14;y=t;
            t=(x*sc[w]+z*ss[w])>>14;z=(z*sc[w]-x*ss[w])>>14;x=t;
            x+=px;y+=py;z+=pz;
        }
        Vec3 q;
        const s32 *ar=&a->x,*br=&b->x,*rr=&R.x,*ur=&U.x,*fr=&F.x;
        for(s32 k=0;k<3;k++){
#ifdef WITH_RD_SCALE_PRECISION
            (&q.x)[k]=(br[k]*256+(ar[k]-br[k])*p->weight+((rr[k]*x+ur[k]*y+fr[k]*z)>>10)+2048)>>12;
#else
            (&q.x)[k]=(br[k]*256+(ar[k]-br[k])*p->weight+((rr[k]*x+ur[k]*y+fr[k]*z)>>14)+128)>>8;
#endif
        }
        r_source_cache[i]=q;
        r_source_projected[i].info=r_source_outcode(q.x,q.y,q.z);
    }
}
#endif
