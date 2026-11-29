/* Drive the real Race Drivin' chassis and source-road contacts with GBA keys. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "softbody.c"

const TrackDef *g_track;
const Loop the_loop = {0};
extern u32 rd_reset_serial;

s32 world_height(s32 x, s32 z) { return rd_ground_height(rd_slot(), x, z); }
s32 world_surface(s32 x, s32 z) { (void)x; (void)z; return SURF_ROAD; }
s32 world_in_water(s32 x, s32 z) { (void)x; (void)z; return 0; }
s32 world_collide(s32 x, s32 z, s32 r, s32 *nx, s32 *nz)
{
    (void)x; (void)z; (void)r;
    *nx = *nz = 0;
    return 0;
}
s32 world_ground_plane(s32 x, s32 z, s32 r, s32 *h, s32 *gx, s32 *gz)
{
    (void)x; (void)z; (void)r;
    *h = *gx = *gz = 0;
    return 1;
}
s32 track_find_road(s32 x, s32 z, TrackHit *hit)
{
    (void)x; (void)z;
    *hit = (TrackHit){0};
    return 1;
}
s32 track_find(s32 x, s32 z, TrackHit *hit) { return track_find_road(x, z, hit); }
s32 track_height_near(s32 seg, s32 x, s32 z) { (void)seg; return world_height(x, z); }
void track_gradient(s32 x, s32 z, s32 *gx, s32 *gz) { (void)x; (void)z; *gx = *gz = 0; }
void loop_point(s32 t, s32 *x, s32 *y, s32 *z) { (void)t; *x = *y = *z = 0; }
void sound_play(s32 sound) { (void)sound; }
void game_message(const char *a, const char *b, s32 p, s32 t) { (void)a; (void)b; (void)p; (void)t; }
void race_on_respawn(Car *c) { (void)c; }

static void practice_start(Car *c)
{
    static const TrackDef track;
    r_init();
    g_track = &track;
    rd_current_slot = 0;
    rd_vehicle_kind = 0;
    rd_practice = 1;
    rd_loop_aid = 1;
    rd_traffic_begin(0, 0);
    car_physics_profile = CAR_PHYS_SOFT_BODY;
    car_motion_profile = CAR_MOTION_NEWTON;
    car_g = 35;
    car_grip = 38;
    car_power = 28000;
    memset(g_tune, 10, sizeof(g_tune));
    tune_apply();
    car_rd_reset(c);
}

/* Stock Speed & Stunt controller trace, verified with both tyre solve orders. */
static u16 drive_keys(s32 step)
{
    static const struct { s32 end; u16 turn; } stages[] = {
        {43, 0}, {46, KEY_RIGHT}, {75, 0}, {77, KEY_RIGHT},
        {92, 0}, {94, KEY_RIGHT}, {121, 0}, {128, KEY_RIGHT},
        {150, 0}, {153, KEY_LEFT}, {166, 0}, {225, KEY_RIGHT},
        {230, 0}, {269, KEY_LEFT}, {274, 0}, {296, KEY_RIGHT},
    };
    for (u32 i = 0; i < sizeof(stages) / sizeof(stages[0]); i++) {
        if (step < stages[i].end) return KEY_A | stages[i].turn;
    }
    return KEY_A;
}

static s32 loaded_wheels(void)
{
    s32 count = 0;
    for (s32 i = 0; i < 4; i++) count += hub_load[i] > 0;
    return count;
}

static void supported_loop(void)
{
    Car c;
    practice_start(&c);
    for (s32 step = 0; step < 120; step++) car_step(&c, 0);
    u32 initial_reset = rd_reset_serial;
    s32 inverted = 0;
    for (s32 step = 0; step < 282; step++) {
        car_step(&c, drive_keys(step));
        if (ax_u[1] < -9830 && loaded_wheels() >= 2) inverted = 1;
        assert(rd_reset_serial == initial_reset);
        assert(c.mode != CAR_LOOP && c.mode != CAR_CRASH);
    }
    assert(inverted && ax_u[1] > 9830 && loaded_wheels() >= 2);
    puts("PASS native wheel-supported inversion and upright loop exit");
}

static void recover_after_roof_landing(s32 departure, s32 intermittent)
{
    Car c;
    practice_start(&c);
    s32 spawn_x = c.x, spawn_y = c.y, spawn_z = c.z, spawn_heading = c.heading;
    u32 initial_reset = rd_reset_serial;
    for (s32 step = 0; step < 120; step++) car_step(&c, 0);
    s32 supported_ticks = 0, resting = 0, longest_rest = 0;
    for (s32 step = 0; step < 900; step++) {
        /* Release the throttle and steer off the loop during its climb. */
        car_step(&c, step < departure ? drive_keys(step) : KEY_RIGHT);
        if (rd_reset_serial != initial_reset) {
            assert(supported_ticks >= 150);
            if (intermittent) assert(longest_rest < 150);
            assert(rd_reset_serial == initial_reset + 1);
            assert(c.x == spawn_x && c.y == spawn_y && c.z == spawn_z);
            assert(c.heading == spawn_heading && c.roll == 0 && c.mode == CAR_GROUND);
            printf("PASS recovered to the practice start at step %d after %d roof-supported ticks (longest run %d)\n",
                   step, supported_ticks + 1, longest_rest);
            return;
        }

        s32 roof_supported = 0;
        for (s32 i = 0; i < ncon; i++) roof_supported |= cn_n[i][1] > 8192;
        if (roof_supported && !loaded_wheels() && ax_u[1] < 4000 &&
            c.vx * c.vx + c.vy * c.vy + c.vz * c.vz < 160 * 160 && iabs(c.vy) < 100) {
            supported_ticks++;
            resting++;
            if (resting > longest_rest) longest_rest = resting;
        } else {
            resting = 0;
        }
    }
    fprintf(stderr, "Car never recovered after %d roof-supported ticks (longest run %d)\n",
            supported_ticks, longest_rest);
    assert(supported_ticks > 150 && "roof landing must reproduce the stall");
    assert(0 && "car must recover after settling on its roof");
}

static void leave_airborne_car_alone(void)
{
    Car c;
    practice_start(&c);
    c.y += 2000 * 256;
    c.mode = CAR_AIR;
    c.roll = 512 * 256;
    /* Zero gravity keeps the fixture airborne past the recovery delay. */
    car_g = 0;
    u32 initial_reset = rd_reset_serial;
    for (s32 step = 0; step < 240; step++) {
        car_step(&c, 0);
        assert(rd_reset_serial == initial_reset);
        assert(c.mode == CAR_AIR && ax_u[1] < 0 && !ncon && !loaded_wheels());
    }
    puts("PASS airborne inverted car remains under physics control");
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    if (strcmp(argv[1], "loop") == 0) supported_loop();
    else if (strcmp(argv[1], "airborne") == 0) leave_airborne_car_alone();
    else if (strcmp(argv[1], "intermittent") == 0) recover_after_roof_landing(171, 1);
    else {
        assert(strcmp(argv[1], "recovery") == 0);
        recover_after_roof_landing(164, 0);
    }
    return 0;
}
