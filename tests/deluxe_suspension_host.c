/* Exercise the production suspension with a synthetic native-size cage and road. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "softbody.c"

enum { FIXTURE_X = 120, FIXTURE_Z = 180, ROAD_Y = 16384 };
static Car car;
static s32 gx, gz, ledge, queries, surface_queries;
static s32 road_is_supported = 1;
const TrackDef g_tracks[TRACK_COUNT] = {0};
const TrackDef *g_track = g_tracks;
const Loop the_loop = {0};
u8 g_vrd_race_vehicle;

static s32 road_height(s32 x, s32 z)
{
    return ROAD_Y + gx * (x - FIXTURE_X) + gz * (z - FIXTURE_Z) + (x >= FIXTURE_X ? ledge : 0);
}

s32 vrd32x_study_slot(void) { return 0; }
s32 vrd32x_native_scale(void) { return 1; }
void vrd32x_study_set_height_reference(s32 ref_q8) {}
void vrd32x_native_rig(s32 kind, s32 bounds[2][3], s32 hubs[4][4])
{
    static const s32 cage[2][3] = {{-2048, 384, -4352}, {2048, 2944, 4352}};
    static const s32 wheels[4][4] = {
        {-1792, 832, 3328, 832}, {1792, 832, 3328, 832},
        {-1792, 896, -3328, 896}, {1792, 896, -3328, 896},
    };
    assert(kind == 0);
    memcpy(bounds, cage, sizeof(cage));
    memcpy(hubs, wheels, sizeof(wheels));
}

s32 vrd32x_road_height_near(s32 slot, s32 x, s32 z, s32 ref_q8)
{
    assert(slot == 0);
    queries++;
    return road_height(x, z);
}

void vrd32x_road_gradient_near(s32 slot, s32 x, s32 z, s32 ref_q8, s32 *out_x, s32 *out_z)
{
    *out_x = gx;
    *out_z = gz;
}

s32 track_surface(s32 x, s32 z)
{
    surface_queries++;
    return road_is_supported ? SURF_ROAD : SURF_GRASS;
}

s32 world_height(s32 x, s32 z) { return road_height(x, z); }
s32 world_in_water(s32 x, s32 z) { return 0; }
s32 world_collide(s32 x, s32 z, s32 r, s32 *nx, s32 *nz) { *nx = *nz = 0; return 0; }
s32 world_ground_plane(s32 x, s32 z, s32 r, s32 *h, s32 *out_x, s32 *out_z)
{
    *h = road_height(x, z);
    *out_x = gx;
    *out_z = gz;
    return 1;
}
s32 track_find_road(s32 x, s32 z, TrackHit *hit) { *hit = (TrackHit){0}; return 1; }
s32 track_height_near(s32 seg, s32 x, s32 z) { return road_height(x, z); }
void track_gradient(s32 x, s32 z, s32 *out_x, s32 *out_z) { *out_x = gx; *out_z = gz; }
void race_on_respawn(Car *c) { abort(); }
void sound_play(s32 sound) {}
void game_message(const char *a, const char *b, s32 palette, s32 steps) {}

static void reset_car(void)
{
    car_reset(&car, FIXTURE_X, FIXTURE_Z, 0);
    sb_reset(&car);
    assert(vrd_rig_kind == 0);
}

static void prepare_wheels(void)
{
    reset_car();
    // Exact axes isolate the suspension loads from frame reconstruction rounding.
    for (s32 k = 0; k < 3; k++) {
        cen[k] = (&car.x)[k];
        ax_r[k] = k == 0 ? 16384 : 0;
        ax_u[k] = k == 1 ? 16384 : 0;
        ax_f[k] = k == 2 ? 16384 : 0;
    }
    for (s32 w = 0; w < 4; w++) {
        Node *h = &nd[HUB0 + w];
        for (s32 k = 0; k < 3; k++) hub_loc[w][k] = (&h->x)[k] - cen[k];
        h->py = h->y = road_height(h->x >> 8, h->z >> 8) + wheel_radius_q8(w);
    }
    source_ground_slot = 0;
    source_ground_ref = ROAD_Y;
    queries = surface_queries = 0;
}

static void expect_load(s32 wheel, s32 expected)
{
    if (hub_load[wheel] != expected)
        fprintf(stderr, "wheel %d: expected load %d, observed %d\n", wheel, expected, hub_load[wheel]);
    assert(hub_load[wheel] == expected);
}

static void pure_heave(s32 old, s32 load)
{
    prepare_wheels();
    for (s32 w = 0; w < 4; w++) hub_s[w] = old;
    assert(suspension() == 4);
    assert(queries == 4);
    for (s32 w = 0; w < 4; w++) {
        assert(hub_s[w] == 480);
        expect_load(w, load);
    }
}

static void axle_load(s32 difference, s32 invalid, s32 roll, s32 result[2])
{
    prepare_wheels();
    if (difference > 0) hub_loc[0][1] -= difference;
    else hub_loc[1][1] += difference;
    hub_s[0] = difference > 0 ? 480 + difference : 480;
    hub_s[1] = difference < 0 ? 480 - difference : 480;
    if (hub_s[0] > 864) hub_s[0] = 864;
    if (hub_s[1] > 864) hub_s[1] = 864;
    if (invalid == 1) hub_on[1] = 0;
    if (invalid == 2) hub_loc[1][0] += 1441;
    tn.roll = roll;
    assert(suspension() == (invalid ? 3 : 4));
    assert(queries == (invalid == 1 ? 3 : 4));
    assert(wheels_off == (invalid == 2));
    result[0] = hub_load[0];
    result[1] = hub_load[1];
}

static void axle_force(void)
{
    // Stock preload 262, travel 480 and roll factor 1/2. Include odd
    // differences around the first nonzero force and above the bump stop.
    static const struct { s32 difference, force; } cases[] = {
        {1, 0}, {2, 1}, {3, 1}, {63, 34}, {65, 35}, {412, 209},
    };
    s32 stock_roll = tn.roll;
    for (u32 i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        for (s32 sign = -1; sign <= 1; sign += 2) {
            s32 neutral[2], rolled[2];
            axle_load(sign * cases[i].difference, 0, 0, neutral);
            axle_load(sign * cases[i].difference, 0, stock_roll, rolled);
            expect_load(0, neutral[0] + sign * cases[i].force);
            expect_load(1, neutral[1] - sign * cases[i].force);
        }
    }
}

static void invalid_wheel(void)
{
    s32 stock_roll = tn.roll;
    for (s32 invalid = 1; invalid <= 2; invalid++) {
        s32 neutral[2], rolled[2];
        axle_load(63, invalid, 0, neutral);
        axle_load(63, invalid, stock_roll, rolled);
        assert(!hub_on[1]);
        expect_load(0, neutral[0]);
        expect_load(1, 0);
    }
}

static void height_contact(void)
{
    static const struct {
        s32 step, penetration, road, touch, rollback, landing, query_count;
    } cases[] = {
        {0, -96, 1, 0, 0,    0, 1},
        {0, -95, 1, 1, 0,    0, 1},
        {0,   0, 1, 1, 0,    0, 1},
        {0, 1312, 1, 1, 0, 1344, 1},
        {1536, 1313, 1, 1, 0, 1345, 2},
        {1537, 1313, 1, 0, 1,    0, 2},
        {1536, 1313, 0, 0, 1,    0, 1},
    };
    for (u32 i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        ledge = cases[i].step;
        road_is_supported = cases[i].road;
        prepare_wheels();
        for (s32 w = 1; w < 4; w++) hub_on[w] = 0;
        Node *h = &nd[HUB0];
        h->x = FIXTURE_X * 256;
        h->px = h->x - 256;
        h->pz = h->z - 256;
        s32 gh = ROAD_Y + ledge + 832;
        h->y = gh - cases[i].penetration;
        h->py = gh + 32;
        hub_loc[0][0] = (cases[i].rollback ? h->px : h->x) - cen[0];
        hub_loc[0][2] = (cases[i].rollback ? h->pz : h->z) - cen[2];
        // Both outcomes have the same local compression, so this exercises
        // the support decision and the contact correction independently.
        hub_loc[0][1] = (cases[i].landing ? gh : h->y) - cen[1];
        assert(suspension() == cases[i].touch);
        assert(hub_gh[0] == gh && queries == cases[i].query_count);
        assert(surface_queries == (cases[i].query_count == 2 ? 2 : !cases[i].road));
        assert(hub_land == cases[i].landing && hub_s[0] == 480);
        assert(h->x == (FIXTURE_X - cases[i].rollback) * 256);
        assert(h->z == (FIXTURE_Z + 13 - cases[i].rollback) * 256);
        assert(h->py == gh + (cases[i].landing ? 0 : 32));
        expect_load(0, cases[i].touch ? 367 : 0);
    }
}

static Car drive_plane(s32 x_grade, s32 z_grade)
{
    gx = x_grade;
    gz = z_grade;
    reset_car();
    for (s32 tick = 0; tick < 180; tick++) {
        sb_step(&car, tick < 60 ? 0 : KEY_A);
        if (car.mode != CAR_GROUND || car.hit || wheels_off)
            fprintf(stderr, "plane %d,%d tick %d: mode %d, hit %d, wheels off %d\n",
                    gx, gz, tick, car.mode, car.hit, wheels_off);
        assert(car.mode == CAR_GROUND && !car.hit && !wheels_off);
    }
    return car;
}

static void signed_slopes(void)
{
    Car right = drive_plane(16, 0);
    Car left = drive_plane(-16, 0);
    Car uphill = drive_plane(0, 16);
    Car downhill = drive_plane(0, -16);
    assert(right.roll < 0 && left.roll > 0);
    assert(uphill.pitch > 0 && downhill.pitch < 0);
    assert(uphill.y > ROAD_Y && downhill.y < ROAD_Y);
    assert(uphill.z > FIXTURE_Z * 256 && downhill.z > FIXTURE_Z * 256);
}

static void replay(void)
{
    enum { STEPS = 48 };
    Car trace[STEPS];
    s32 loads[STEPS][4];
    reset_car();
    for (s32 tick = 0; tick < STEPS; tick++) {
        sb_step(&car, KEY_A | (tick < 20 ? KEY_LEFT : 0));
        trace[tick] = car;
        memcpy(loads[tick], hub_load, sizeof(hub_load));
    }
    // Reset the same live object after a different, odd-length input path.
    sb_step(&car, KEY_B | KEY_RIGHT);
    reset_car();
    for (s32 tick = 0; tick < STEPS; tick++) {
        sb_step(&car, KEY_A | (tick < 20 ? KEY_LEFT : 0));
        assert(memcmp(&car, &trace[tick], sizeof(car)) == 0);
        assert(memcmp(hub_load, loads[tick], sizeof(hub_load)) == 0);
    }
}

static void mirrored_tyre_stop(void)
{
    reset_car();
    assert(vrd_rig_kind == 0);
    for (s32 scale = 1; scale <= 7683; scale += 31)
        for (s32 slip = 0; slip <= 16000; slip += 47) {
            s32 wanted = (slip * scale + 128) / 256;
            assert(tyre_lateral_stop(slip, scale) == -wanted);
            assert(tyre_lateral_stop(-slip, scale) == wanted);
        }
    // Custom/adapted-scale callers retain their existing floor arithmetic.
    vrd_rig_kind = -1;
    assert(tyre_lateral_stop(1, 1) == -1);
    assert(tyre_lateral_stop(-1, 1) == 0);
}

#if defined(WITH_VRD_BALANCED_SETTLE)
/* Tests through the production settle dispatcher, not a duplicate solver. */
static void settle_fixture(s32 speed)
{
    reset_car();
    memset(nd, 0, sizeof nd);
    memset(cen, 0, sizeof cen);
    memset(ax_r, 0, sizeof ax_r);
    memset(ax_u, 0, sizeof ax_u);
    memset(ax_f, 0, sizeof ax_f);
    ax_r[0] = ax_u[1] = ax_f[2] = 16384;
    memcpy(prev_r, ax_r, sizeof prev_r);
    memcpy(prev_u, ax_u, sizeof prev_u);
    memcpy(prev_f, ax_f, sizeof prev_f);
    wing_off = 1;
    for (s32 i = 0; i < NF; ++i) {
        s32 sign = (i & 1) ? -1 : 1;
        nd[i].x = sign * 4096;
        nd[i].y = sign * -1024;
        nd[i].z = sign * 256;
        nd[i].px = nd[i].x - sign * speed;
        nd[i].py = nd[i].y + sign * speed;
        nd[i].pz = nd[i].z - sign * speed;
    }
    // Detached wing histories must stay untouched.
    nd[NF].x = 54321; nd[NF].px = 12345;
    nd[NF+1].y = -54321; nd[NF+1].py = -12345;
}
static void assert_velocity(const Node *n, s32 x, s32 y, s32 z)
{
    assert(n->x - n->px == x);
    assert(n->y - n->py == y);
    assert(n->z - n->pz == z);
}
static void assert_pair_motion(s32 speed)
{
    for (s32 i = 0; i < NF; ++i) {
        s32 sign = (i & 1) ? -1 : 1;
        assert(nd[i].x == sign * 4096 && nd[i].y == sign * -1024 && nd[i].z == sign * 256);
        assert_velocity(&nd[i], sign * speed, -sign * speed, sign * speed);
    }
    assert(nd[NF].x == 54321 && nd[NF].px == 12345);
    assert(nd[NF+1].y == -54321 && nd[NF+1].py == -12345);
}
static void balanced_settle_partial(void)
{
    s32 maximum_ticks = 0;
    for (s32 speed = 1; speed <= 6000; ++speed) {
        settle_fixture(speed);
        s32 residual = speed, ticks = 0;
        while (residual && ticks < 64) {
            s32 step = residual / 4;
            residual -= step ? step : 1;
            settle(0);
            assert_pair_motion(residual);
            ++ticks;
        }
        assert(!residual && ticks <= 31);
        if (ticks > maximum_ticks) maximum_ticks = ticks;
        settle(0);
        assert_pair_motion(0);
        settle_fixture(speed);
        settle(1);
        assert_pair_motion(0);
    }
    assert(maximum_ticks == 31);
    puts("PASS 6000 mirrored damping magnitudes, exact convergence and detached wing isolation");
}
// Independent division/remainder oracle; no production rounding helper.
static s32 fixture_round(s32 n, s32 denominator)
{
    s32 q = n / denominator, rem = n % denominator;
    if (rem >= denominator / 2) ++q;
    if (rem <= -denominator / 2) --q;
    return q;
}
static void balanced_settle_full(void)
{
    // Three opposite synthetic angular inputs around each coordinate axis.
    // Their two nonzero basis cross terms sum to sine * 32768, hence
    // the correct rounded angular velocity is exactly sine in Q14.
    for (s32 axis = 0; axis < 3; ++axis)
        for (s32 sine = -128; sine <= 128; ++sine) {
            settle_fixture(0);
            s32 *axes[3] = {ax_r, ax_u, ax_f};
            s32 j1 = (axis + 1) % 3, j2 = (axis + 2) % 3;
            axes[j1][j2] = sine; axes[j2][j1] = -sine;
            settle(1);
            for (s32 i = 0; i < NF; ++i) {
                s32 r[3] = {nd[i].x, nd[i].y, nd[i].z}, want[3] = {0,0,0};
                want[j1] = fixture_round(-sine * r[j2], 16384);
                want[j2] = fixture_round(sine * r[j1], 16384);
                assert_velocity(&nd[i], want[0], want[1], want[2]);
            }
        }
    // Mean translation on all axes: sixteen equal-mass frame nodes.
    for (s32 sum = -64; sum <= 64; ++sum) {
        settle_fixture(0);
        nd[0].px -= sum; nd[0].py += sum; nd[0].pz -= sum;
        settle(1);
        s32 expected = fixture_round(sum, NF);
        for (s32 i = 0; i < NF; ++i)
            assert_velocity(&nd[i], expected, -expected, expected);
    }
    // Attached wings follow the same rounded full translation.
    settle_fixture(0);
    wing_off = 0;
    nd[NF] = nd[NF+1] = (Node){256,512,1024,256,512,1024};
    nd[0].px -= 24;
    settle(1);
    assert_velocity(&nd[NF], 2, 0, 0);
    assert_velocity(&nd[NF+1], 2, 0, 0);
    puts("PASS 771 angular and 129 translation fixtures; attached wing translation");
}
/* Independent wide division/remainder reference for both arithmetic paths.
 * Deliberately sample beyond ordinary normalized frames; those cases verify
 * the retained wide fallback, not a physically achievable orientation. */
static s32 wide_reference_round(long long n, s32 divisor)
{
    long long q = n / divisor, rem = n % divisor;
    if (rem >= divisor / 2) ++q;
    if (rem <= -divisor / 2) --q;
    return (s32)q;
}
static u32 settle_random = 0x5634ad19u;
static s32 settle_sample(s32 limit)
{
    settle_random ^= settle_random << 13;
    settle_random ^= settle_random >> 17;
    settle_random ^= settle_random << 5;
    return (s32)(settle_random % (u32)(2 * limit + 1)) - limit;
}
static void balanced_settle_equivalence(void)
{
    settle_fixture(0);
    unsigned narrow_a = 0, wide_a = 0, narrow_r = 0, wide_r = 0;
#ifdef WITH_VRD_SETTLE_CONSERVE_FRAME
    unsigned residual_axes = 0, odd_residuals = 0;
#endif
    for (unsigned case_id = 0; case_id < 4096; ++case_id) {
        s32 *old_axes[3] = {prev_r, prev_u, prev_f};
        s32 *new_axes[3] = {ax_r, ax_u, ax_f};
        const s32 limit = case_id & 1 ? 32768 : 16384;
        const s32 full = (case_id >> 1) & 1;
        wing_off = (case_id >> 2) & 1;
        step_n = case_id & 15;
        const s32 last = wing_off ? NF : NB;
        int normal = 1;
        for (s32 j = 0; j < 3; ++j)
            for (s32 k = 0; k < 3; ++k) {
                old_axes[j][k] = settle_sample(limit);
                new_axes[j][k] = settle_sample(limit);
            }
        // Force the angular maximum for each envelope periodically.
        if ((case_id & 24) == 0)
            for (s32 j = 0; j < 3; ++j) {
                old_axes[j][0] = new_axes[j][0] = 0;
                old_axes[j][1] = new_axes[j][1] = limit;
                old_axes[j][2] = -limit; new_axes[j][2] = limit;
            }
        for (s32 j = 0; j < 3; ++j)
            for (s32 k = 0; k < 3; ++k)
                if (iabs(old_axes[j][k]) > 16384 || iabs(new_axes[j][k]) > 16384)
                    normal = 0;
        if (normal) ++narrow_a; else ++wide_a;

        // Near both ends of the candidate's position envelope.
        cen[0] = ((case_id & 1) ? -1 : 1) * ((1 << 29) - 32768);
        cen[1] = 0; cen[2] = settle_sample(100000);
        long long sum_v[3] = {0,0,0}, sum_w[3] = {0,0,0};
        Node expected[NN];
        memset(nd, 0, sizeof nd);
        for (s32 i = 0; i < last; ++i) {
            s32 p[3], history[3];
            for (s32 k = 0; k < 3; ++k) {
                s32 r = settle_sample(32768), v = settle_sample(32768);
                if ((case_id & 24) == 0) r = i & 1 ? -32768 : 32768;
                p[k] = cen[k] + r; history[k] = p[k] - v;
                if (i < NF) sum_v[k] += v;
            }
            nd[i] = (Node){p[0],p[1],p[2],history[0],history[1],history[2]};
        }
        if (wing_off) {
            nd[NF].x = 2147483647;
            nd[NF+1].py = -2147483647 - 1;
        }
        memcpy(expected, nd, sizeof nd);
        for (s32 j = 0; j < 3; ++j) {
            const s32 *a = old_axes[j], *b = new_axes[j];
            sum_w[0] += (long long)a[1]*b[2] - (long long)a[2]*b[1];
            sum_w[1] += (long long)a[2]*b[0] - (long long)a[0]*b[2];
            sum_w[2] += (long long)a[0]*b[1] - (long long)a[1]*b[0];
        }
        s32 w[3], mean[3];
        int small_rotation = 1;
        for (s32 k = 0; k < 3; ++k) {
            w[k] = wide_reference_round(sum_w[k], 32768);
            mean[k] = wide_reference_round(sum_v[k], 16);
            if (iabs(w[k]) > 32767) small_rotation = 0;
        }
        if (small_rotation) ++narrow_r; else ++wide_r;
        for (s32 i = 0; i < last; ++i) {
            Node *n = &expected[i];
            s32 p[3] = {n->x,n->y,n->z};
            s32 prev[3] = {n->px,n->py,n->pz};
            s32 r[3] = {p[0]-cen[0],p[1]-cen[1],p[2]-cen[2]};
            long long cross[3] = {
                (long long)w[1]*r[2]-(long long)w[2]*r[1],
                (long long)w[2]*r[0]-(long long)w[0]*r[2],
                (long long)w[0]*r[1]-(long long)w[1]*r[0]
            };
            for (s32 k = 0; k < 3; ++k) {
                s32 target = mean[k] + wide_reference_round(cross[k],16384);
                s32 velocity = p[k] - prev[k];
                s32 difference = target - velocity;
                s32 adjustment = difference / 4;
                if (!adjustment && difference) adjustment = difference > 0 ? 1 : -1;
                prev[k] = p[k] - (full ? target : velocity + adjustment);
            }
            n->px=prev[0];n->py=prev[1];n->pz=prev[2];
        }
        assert(settle_deluxe_balanced(full));
#ifdef WITH_VRD_SETTLE_CONSERVE_FRAME
        // The independent wide oracle above is the pre-correction target.
        // Check the exact frame sum and the smallest uniform integer
        // adjustment needed to recover it, without reusing production code.
        assert(!memcmp(nd + last, expected + last, (NN-last)*sizeof(Node)));
        for (s32 i = 0; i < last; ++i)
            assert(nd[i].x == expected[i].x && nd[i].y == expected[i].y &&
                   nd[i].z == expected[i].z);
        for (s32 k = 0; k < 3; ++k) {
            long long actual_sum = 0, predicted_sum = 0;
            for (s32 i = 0; i < NF; ++i) {
                const Node *p = &expected[i], *q = &nd[i];
                const s32 pos[3] = {p->x,p->y,p->z};
                const s32 pre[3] = {p->px,p->py,p->pz};
                const s32 post[3] = {q->px,q->py,q->pz};
                predicted_sum += (long long)pos[k] - pre[k];
                actual_sum += (long long)pos[k] - post[k];
            }
            assert(actual_sum == sum_v[k]);
            long long residual = sum_v[k] - predicted_sum;
            s32 uniform = (s32)(residual / NF);
            s32 rem = (s32)(residual % NF), sign = rem < 0 ? -1 : 1;
            s32 count = iabs(rem), extras = 0, split_pairs = 0, pair_extra = 0;
            if (residual) ++residual_axes;
            if (count & 1) ++odd_residuals;
            for (s32 i = 0; i < last; ++i) {
                const Node *p = &expected[i], *q = &nd[i];
                const s32 pre[3] = {p->px,p->py,p->pz};
                const s32 post[3] = {q->px,q->py,q->pz};
                s32 adjustment = pre[k] - post[k];
                if (i < NF) {
                    s32 extra = adjustment != uniform;
                    assert(adjustment == uniform || (count && adjustment == uniform + sign));
                    extras += extra;
                    if (i & 1) split_pairs += pair_extra != extra;
                    else pair_extra = extra;
                } else {
                    assert(adjustment == wide_reference_round(residual, NF));
                }
            }
            assert(extras == count && split_pairs == (count & 1));
        }
#else
        assert(!memcmp(nd, expected, sizeof nd));
#endif
    }
#ifdef WITH_VRD_SETTLE_CONSERVE_FRAME
    assert(residual_axes && odd_residuals);
    printf("PASS exact frame velocity sums across 4096 reference cases; residual axes=%u odd=%u\n",
           residual_axes,odd_residuals);
#endif
    assert(narrow_a && wide_a && narrow_r && wide_r);
    printf("PASS 4096 wide-reference frames: axes narrow=%u wide=%u; rotation narrow=%u wide=%u\n",
           narrow_a,wide_a,narrow_r,wide_r);
}

#ifdef WITH_VRD_SETTLE_CONSERVE_FRAME
/* An exact phase-cycle check with small translations. Every node receives
 * the same total correction over 16 phases, and both signs are exercised. */
static void balanced_settle_conservation(void)
{
    for (s32 sum = -31; sum <= 31; ++sum) {
        s32 correction_total[NF] = {0};
        s32 predicted = fixture_round(sum,NF);
        for (s32 phase = 0; phase < 16; ++phase) {
            settle_fixture(0);
            nd[0].px -= sum;
            step_n = phase;
            settle(1);
            s32 observed = 0;
            for (s32 i = 0; i < NF; ++i) {
                s32 v = nd[i].x - nd[i].px;
                observed += v;
                correction_total[i] += v - predicted;
                assert(nd[i].y == nd[i].py && nd[i].z == nd[i].pz);
            }
            assert(observed == sum);
            assert(nd[NF].x == 54321 && nd[NF].px == 12345);
        }
        for (s32 i = 0; i < NF; ++i)
            assert(correction_total[i] == sum - NF * predicted);
    }
    puts("PASS 1008 signed translation/phase fixtures with unbiased remainder allocation");
}
#endif

static void balanced_settle_scope(void)
{
    // Other chassis must retain the old partial solver even in a build
    // containing the experimental code.
    settle_fixture(1);
    vrd_rig_kind = -1;
    settle(0);
    assert_velocity(&nd[0], 0, -1, 0);
    assert_velocity(&nd[1], -1, 0, -1);

    // Reject an out-of-envelope late node without modifying earlier ones.
    settle_fixture(1);
    nd[NF-1].x = 2147483647;
    nd[NF-1].px = -2147483647 - 1;
    Node before[NN];
    memcpy(before, nd, sizeof nd);
    assert(!settle_deluxe_balanced(0));
    assert(!memcmp(before, nd, sizeof nd));
    settle_fixture(1);
    ax_f[2] = 32769;
    memcpy(before, nd, sizeof nd);
    assert(!settle_deluxe_balanced(1));
    assert(!memcmp(before, nd, sizeof nd));

    // A benign but oversized lever arm also takes the legacy dispatcher.
    settle_fixture(1);
    nd[0].x = 40000; nd[0].px = 39999;
    settle(0);
    assert_velocity(&nd[0], 0, -1, 0);
    assert_velocity(&nd[1], -1, 0, -1);
    puts("PASS opt-in scope and no-write fallback");
}
#endif


#if defined(WITH_VRD_MIRROR_FRAME)
static void mirror_snapshot(s32 out[4][3])
{
    memcpy(out[0],cen,sizeof cen);
    memcpy(out[1],ax_r,sizeof ax_r);
    memcpy(out[2],ax_u,sizeof ax_u);
    memcpy(out[3],ax_f,sizeof ax_f);
}
static int mirror_matches(const s32 a[4][3],const s32 b[4][3],s32 centre)
{
    if (b[0][0] != 2*centre-a[0][0] || b[0][1]!=a[0][1] || b[0][2]!=a[0][2])
        return 0;
    // Swapping left/right node IDs changes the sign of the reflected
    // right basis. Up and forward are ordinary reflected vectors.
    for (s32 i=1;i<4;++i)
        for (s32 k=0;k<3;++k) {
            s32 sign = (i==1 ? -1 : 1)*(k==0 ? -1 : 1);
            if (b[i][k] != sign*a[i][k]) return 0;
        }
    return 1;
}
static void mirror_frame_fixture(void)
{
    reset_car();
    Node rest_nodes[NN];
    memcpy(rest_nodes,nd,sizeof nd);
    // Fixed sagittal rest calibration, including a nonzero pitch block.
    // This calibration itself is invariant under left/right reflection.
    memset(corr,0,sizeof corr);
    corr[0][0]=16384;
    corr[1][1]=corr[2][2]=16200;
    corr[2][1]=1800;corr[1][2]=-1800;
    settle_random=0xf3a2d419u;
    unsigned legacy_fail=0;
    for (s32 trial=0;trial<2048;++trial) {
        Node original[NN], mirrored[NN], unchanged[NN];
        memcpy(original,rest_nodes,sizeof original);
        const s32 centre=FIXTURE_X*256+(trial&255)-128;
        // A genuine nondegenerate native-size chassis with bounded
        // deformation, varying shear and sub-unit coordinate offsets.
        for (s32 i=0;i<NF;++i) {
            Node *n=&original[i];
            s32 x=n->x-FIXTURE_X*256,z=n->z-FIXTURE_Z*256;
            n->x=centre+x+z*((trial%17)-8)/16+settle_sample(97);
            n->y+=x*((trial%13)-6)/16+settle_sample(97);
            n->z+=settle_sample(97);
        }
        memcpy(mirrored,original,sizeof mirrored);
        for (s32 i=0;i<NF;++i) {
            mirrored[i]=original[i^1];
            mirrored[i].x=2*centre-mirrored[i].x;
        }
        s32 a[4][3],b[4][3],direct[4][3];
        memcpy(nd,original,sizeof nd);
        memcpy(unchanged,nd,sizeof nd);
        assert(frame_deluxe_mirror());
        mirror_snapshot(direct);
        frame();mirror_snapshot(a);
        assert(!memcmp(direct,a,sizeof a) && !memcmp(unchanged,nd,sizeof nd));
        memcpy(nd,mirrored,sizeof nd);
        assert(frame_deluxe_mirror());
        mirror_snapshot(direct);
        frame();mirror_snapshot(b);
        assert(!memcmp(direct,b,sizeof b) && !memcmp(mirrored,nd,sizeof nd));
        assert(mirror_matches(a,b,centre));
        // Run the same paired frame through the actual legacy dispatcher.
        vrd_rig_kind=-1;
        memcpy(nd,original,sizeof nd);frame();mirror_snapshot(a);
        memcpy(nd,mirrored,sizeof nd);frame();mirror_snapshot(b);
        legacy_fail+=!mirror_matches(a,b,centre);
        vrd_rig_kind=0;
    }
    assert(legacy_fail>0);
    // Extreme/degenerate inputs must not partially overwrite the pose.
    s32 before[4][3], after[4][3];
    mirror_snapshot(before);
    nd[NF-1].x=2147483647;
    assert(!frame_deluxe_mirror());
    mirror_snapshot(after);
    assert(!memcmp(before,after,sizeof before));
    for (s32 i=0;i<NF;++i) nd[i]=(Node){0};
    assert(!frame_deluxe_mirror());
    mirror_snapshot(after);
    assert(!memcmp(before,after,sizeof before));
    printf("FRAME_MIRROR 2048 legacy_mismatches=%u candidate_mismatches=0\n",legacy_fail);
}
#endif

/* Matched end-to-end synthetic driving witnesses. These exercise the real
 * native-size chassis, suspension, tyre forces and car controls. No
 * private map or donor drivetrain is present. Endpoints are diagnostics,
 * not assertions that the experimental solver must beat the baseline. */
static void settle_drive_matrix(void)
{
    const s32 grades[][2] = {{0,0},{16,0},{-16,0},{0,16},{0,-16}};
    const u16 dirs[] = {0, KEY_LEFT, KEY_RIGHT};
    for (s32 profile = CAR_PHYS_SOFT_BODY; profile < CAR_PHYS_COUNT; ++profile)
        for (unsigned terrain = 0; terrain < sizeof grades/sizeof grades[0]; ++terrain)
            for (unsigned turn = 0; turn < sizeof dirs/sizeof dirs[0]; ++turn)
                for (s32 bumps = 0; bumps < 2; ++bumps) {
                    Car expected, expected_accel, accel;
                    s32 stats[4] = {0,0,0,0};
                    gx = grades[terrain][0]; gz = grades[terrain][1];
                    ledge = 0; road_is_supported = 1;
                    car_physics_profile = profile;
                    // Repeat each route from reset to detect stale solver state.
                    for (s32 repeat = 0; repeat < 2; ++repeat) {
                        reset_car();
                        s32 grounded = 0, hits = 0, detached = 0, stressed = 0;
                        for (s32 tick = 0; tick < 240; ++tick) {
                            u16 keys = tick < 60 ? 0 : tick < 200 ? KEY_A : KEY_B;
                            if (tick >= 80 && tick < 90) keys |= dirs[turn];
                            if (bumps && (tick == 100 || tick == 145)) {
                                // Paired, modest vertical suspension impacts:
                                // perturb history, not position or road geometry.
                                for (s32 w = 0; w < 4; ++w)
                                    nd[HUB0+w].py += 96;
                                stress = 5;
                            }
                            if (stress) ++stressed;
                            sb_step(&car, keys);
                            if (tick == 199) accel = car;
                            grounded += car.mode == CAR_GROUND;
                            hits += car.hit != 0;
                            if (wheels_off > detached) detached = wheels_off;
                            assert(car.mode >= CAR_GROUND && car.mode <= CAR_CRASH);
                            assert(car.steer >= -100 && car.steer <= 100);
                            assert(car.x > -(1 << 27) && car.x < (1 << 27));
                            assert(car.z > -(1 << 27) && car.z < (1 << 27));
                        }
                        if (!repeat) {
                            expected = car;
                            expected_accel = accel;
                            stats[0]=grounded;stats[1]=hits;stats[2]=detached;stats[3]=stressed;
                        } else {
                            assert(!memcmp(&expected,&car,sizeof car));
                            assert(!memcmp(&expected_accel,&accel,sizeof accel));
                            assert(stats[0]==grounded && stats[1]==hits &&
                                   stats[2]==detached && stats[3]==stressed);
                        }
                    }
                    printf("DRIVE %d %u %u %d %d %d %d %d %d %d %d %d\n",
                           profile,terrain,turn,bumps,car.x-FIXTURE_X*256,
                           car.z-FIXTURE_Z*256,(s16)car.heading,car.steer,
                           stats[0],stats[1],stats[2],stats[3]);
                    printf("THROTTLE %d %u %u %d %d %d %d %d %d %d\n",
                           profile,terrain,turn,bumps,accel.x-FIXTURE_X*256,
                           accel.z-FIXTURE_Z*256,(s16)accel.heading,
                           accel.vx,accel.vz,accel.steer);
                }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    r_init();
    memset(g_tune, TUNE_STOCK, sizeof(g_tune));
    car_g = 35;
    car_grip = 38;
    car_power = 28000;
    car_physics_profile = CAR_PHYS_SOFT_BODY;
    tune_apply();
    if (strcmp(argv[1], "compress") == 0) pure_heave(416, 472);
    else if (strcmp(argv[1], "steady") == 0) pure_heave(480, 367);
    else if (strcmp(argv[1], "extend") == 0) pure_heave(544, 262);
    else if (strcmp(argv[1], "axle") == 0) axle_force();
    else if (strcmp(argv[1], "invalid") == 0) invalid_wheel();
    else if (strcmp(argv[1], "contact") == 0) height_contact();
    else if (strcmp(argv[1], "slopes") == 0) signed_slopes();
    else if (strcmp(argv[1], "replay") == 0) replay();
    else if (strcmp(argv[1], "tyre") == 0) mirrored_tyre_stop();
    else if (strcmp(argv[1], "settle_drive") == 0) settle_drive_matrix();
#ifdef WITH_VRD_MIRROR_FRAME
    else if (strcmp(argv[1], "frame_mirror") == 0) mirror_frame_fixture();
#endif
#if defined(WITH_VRD_BALANCED_SETTLE)
    else if (strcmp(argv[1], "settle_partial") == 0) balanced_settle_partial();
    else if (strcmp(argv[1], "settle_full") == 0) balanced_settle_full();
    else if (strcmp(argv[1], "settle_scope") == 0) balanced_settle_scope();
    else if (strcmp(argv[1], "settle_equivalence") == 0) balanced_settle_equivalence();
#ifdef WITH_VRD_SETTLE_CONSERVE_FRAME
    else if (strcmp(argv[1], "settle_conservation") == 0) balanced_settle_conservation();
#endif
#endif
    else abort();
    return 0;
}
