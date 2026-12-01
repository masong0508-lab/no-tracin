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
    else abort();
    return 0;
}
