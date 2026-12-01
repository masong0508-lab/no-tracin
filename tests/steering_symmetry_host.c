/* Flat, collision-free surface. Steering and tyre forces come from car_step. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "car.h"
#include "softbody.h"
#include "track.h"
#include "world.h"
#include "tune.h"

const TrackDef *g_track;
const TrackDef g_tracks[TRACK_COUNT] = {0};
const Loop the_loop = {1000, 1000, 200, 100, 100};
s32 world_height(s32 x, s32 z) { return 0; }
s32 world_surface(s32 x, s32 z) { return SURF_ROAD; }
s32 world_in_water(s32 x, s32 z) { return 0; }
s32 world_collide(s32 x, s32 z, s32 radius, s32 *nx, s32 *nz)
{
    *nx = *nz = 0;
    return 0;
}
s32 world_ground_plane(s32 x, s32 z, s32 radius, s32 *h, s32 *gx, s32 *gz)
{
    *h = *gx = *gz = 0;
    return 1;
}
s32 track_find(s32 x, s32 z, TrackHit *hit) { abort(); }
s32 track_find_road(s32 x, s32 z, TrackHit *hit) { abort(); }
s32 track_height_near(s32 seg, s32 x, s32 z) { abort(); }
void track_gradient(s32 x, s32 z, s32 *gx, s32 *gz) { abort(); }
void loop_point(s32 theta, s32 *x, s32 *y, s32 *z) { abort(); }
void race_on_respawn(Car *c) { abort(); }
void sound_play(s32 sound) {}
void game_message(const char *a, const char *b, s32 palette, s32 steps) {}

static Car drive_steering_pulse(s32 handling, s32 heading, u16 direction, s32 steps)
{
    Car c;
    car_physics_profile = handling;
    car_softbody = handling == CAR_PHYS_SOFT_BODY;
    car_reset(&c, 3000, 3000, heading);
    for (s32 tick = 0; tick < steps; tick++) {
        u16 steer = tick >= 20 && tick < 30 ? direction : 0;
        car_step(&c, KEY_A | steer);
        assert(c.mode == CAR_GROUND && !c.hit);
    }
    assert(c.steer == 0);
    return c;
}

static void balanced_softbody_steering(void)
{
    for (s32 quarter = 0; quarter < 4; quarter++) {
        s32 heading = quarter * 16384;
        Car c = drive_steering_pulse(CAR_PHYS_SOFT_BODY, heading, 0, 240);
        s32 dx = c.x - 3000 * 256, dz = c.z - 3000 * 256;
        s32 lateral = quarter & 1 ? dz : dx;
        s32 forward = quarter & 1 ? dx : dz;
        if (quarter >= 2) forward = -forward;
        assert(forward > 1200 * 256);
        // Less than a tenth of the chassis width after four seconds of throttle.
        assert(abs(lateral) < 4 * 256 && c.heading == heading);
    }
    Car left = drive_steering_pulse(CAR_PHYS_SOFT_BODY, 0, KEY_LEFT, 240);
    // Leave the previous chassis on an odd step, then replay from reset.
    drive_steering_pulse(CAR_PHYS_SOFT_BODY, 0, KEY_RIGHT, 241);
    Car repeated = drive_steering_pulse(CAR_PHYS_SOFT_BODY, 0, KEY_LEFT, 240);
    assert(memcmp(&left, &repeated, sizeof(left)) == 0);
    Car right = drive_steering_pulse(CAR_PHYS_SOFT_BODY, 0, KEY_RIGHT, 240);
    assert(left.x < 2900 * 256 && right.x > 3100 * 256);
    assert(abs((left.x - 3000 * 256) + (right.x - 3000 * 256)) < 10 * 256);
}

static void steering_release_settles(void)
{
    for (s32 profile = CAR_PHYS_ARCADE; profile < CAR_PHYS_COUNT; profile++) {
        Car left = drive_steering_pulse(profile, 0, KEY_LEFT, 240);
        Car right = drive_steering_pulse(profile, 0, KEY_RIGHT, 240);
        assert(left.heading < 0 && right.heading > 0);
        assert(left.yaw_v == 0 && right.yaw_v == 0);
        // Resting yaw must stay settled. A residual of even one signed unit
        // would keep changing the heading on every subsequent physics tick.
        s32 hl = left.heading, hr = right.heading;
        for (s32 tick = 0; tick < 30; tick++) {
            car_step(&left, KEY_A);
            car_step(&right, KEY_A);
        }
        assert(left.heading == hl && right.heading == hr);
        assert(abs(hl + hr) < 64);  // within one heading-table increment
    }
}

/* Opposing controller inputs cancel rather than selecting a hidden side.
 * Exercise all normal handling profiles through the actual car_step. */
static void opposing_steering_neutral(void)
{
    for (s32 profile = 0; profile < CAR_PHYS_COUNT; profile++) {
        Car neutral = drive_steering_pulse(profile, 0, 0, 240);
        Car opposed = drive_steering_pulse(profile, 0, KEY_LEFT | KEY_RIGHT, 240);
        assert(memcmp(&neutral, &opposed, sizeof(neutral)) == 0);
    }
}

/* Road-speed steps exercise the ordinary automatic gearbox without changing
 * traction, gear ratio tables or the original donor drivetrain. */
static void shift_control(void)
{
    car_physics_profile = CAR_PHYS_ARCADE;
    car_softbody = 0;
    Car c;
    car_reset(&c, 3000, 3000, 0);
    c.vz = 4000; c.gear = 1; c.rpm = 6000;
    car_step(&c, KEY_A);
    assert(c.gear == 2 && c.shift_timer == 8);
    for (int t = 7; t >= 1; t--) {
        car_step(&c, KEY_A);
        assert(c.gear == 2 && c.shift_timer == t);
    }
    car_step(&c, KEY_A);
    assert(c.gear == 3 && c.shift_timer == 8);
    // A fast backwards slide must not request a forward upshift.
    car_reset(&c, 3000, 3000, 0);
    c.vz = -3000; c.gear = 0; c.rpm = 3000;
    car_step(&c, KEY_A);
    assert(c.vz < -32 && c.gear == 0 && c.shift_timer == 0);
    // Never drag the running engine below idle after a sudden stop mid-shift.
    car_reset(&c, 3000, 3000, 0);
    c.gear = 2; c.shift_timer = 8; c.rpm = 900;
    for (int t = 0; t < 16; t++) {
        car_step(&c, 0);
        assert(c.rpm >= 900);
    }
    assert(c.gear == 1 && c.shift_timer == 0);
    // Integer RPM smoothing must reach idle, not hang three RPM high.
    c.rpm = 903;
    for (int t = 0; t < 4; t++) car_step(&c, 0);
    assert(c.rpm == 900);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    r_init();
    memset(g_tune, TUNE_STOCK, sizeof(g_tune));
    tune_apply();
    if (strcmp(argv[1], "softbody") == 0) balanced_softbody_steering();
    else if (strcmp(argv[1], "release") == 0) steering_release_settles();
    else if (strcmp(argv[1], "opposed") == 0) opposing_steering_neutral();
    else if (strcmp(argv[1], "shift") == 0) shift_control();
    else abort();
    return 0;
}
