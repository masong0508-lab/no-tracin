/* Compare the broad cull with the actual clip, project and draw pipeline.
 * Synthetic camera-space polygons keep this regression source-independent. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "render.c"

void hspan(volatile u16 *p, s32 n, u32 color)
{
    while (n-- > 0) *p++ = (u16)color;
}

static u16 expected[SCREEN_W * SCREEN_H / 2], actual[SCREEN_W * SCREEN_H / 2];

static unsigned differences;

static void compare(const char *name, const Vec3 *v, s32 n)
{
    const u16 ids[] = {0, 1, 2, 3};
    const u8 color = 44;
    s16 sx[MAXV + 1], sy[MAXV + 1];
    s32 m = project_poly(v, n, sx, sy, 0);
    assert(m >= 3);
    memset(expected, 0, sizeof(expected));
    target = expected;
    fill_poly(sx, sy, m, color);
    unsigned pixels = 0;
    for (unsigned i = 0; i < sizeof(expected); i++)
        pixels += ((const u8 *)expected)[i] != 0;
    assert(pixels > 0);
    for (int indexed = 0; indexed <= 1; indexed++) {
        memset(heads, -1, sizeof(heads));
        face_count = 0;
        memset(actual, 0, sizeof(actual));
        target = actual;
        if (indexed) {
            r_source_prepare(v, n);
            r_source_indexed_face(ids, n, color, R_SOURCE_WORLD_FACE);
        } else {
            queue_cam_face(v, n, color, RF_TWO_SIDED | RF_SURFACE, -1);
        }
        r_flush();
        if (face_count != 1 || memcmp(expected, actual, sizeof(actual))) {
            fprintf(stderr, "%s: %s submission lost projected pixels (%u in reference)\n",
                    name, indexed ? "indexed" : "ordinary", pixels);
            differences++;
        }
    }
}

int main(void)
{
    r_init();
    r_far = 2400;
    source_palette_active = 1;
    r_graphics_style = 3;
    /* These edges are outside the ideal planes. The reciprocal projection
     * rounds their inner edges onto the viewport. */
    const Vec3 left[] = {{-1350,-100,1537},{-1230,-100,1537},{-1230,100,1537},{-1350,100,1537}};
    const Vec3 right[] = {{1230,-100,1537},{1350,-100,1537},{1350,100,1537},{1230,100,1537}};
    const Vec3 top[] = {{-100,820,1537},{100,820,1537},{100,920,1537},{-100,920,1537}};
    compare("left edge", left, 4);
    compare("right edge", right, 4);
    compare("top edge", top, 4);
    /* Integer near clipping pulls the intersections from below the screen
     * into the last few visible rows. Reverse the winding as well. */
    const Vec3 bottom[] = {{-8,26,-50},{8,26,-50},{8,-14,26},{-8,-14,26}};
    const Vec3 reverse[] = {bottom[3],bottom[2],bottom[1],bottom[0]};
    compare("bottom near crossing", bottom, 4);
    compare("reversed bottom near crossing", reverse, 4);
    for (s32 z = RECIPS - 1; z <= RECIPS + 1; z++) {
        const Vec3 crossing[] = {{-1230,-100,1537},{-1350,-100,1537},{-(z*4/5+1),z/10,z}};
        compare("reciprocal transition", crossing, 3);
    }
    const Vec3 outside[] = {{3000,0,500},{3100,0,500},{3000,100,500}};
    assert(!in_view(outside, 3));
    const u16 ids[] = {0,1,2};
    const Vec3 distant[] = {{-100,-50,2401},{100,-50,2401},{0,100,2401}};
    const Vec3 behind[] = {{-10,0,10},{10,0,10},{0,10,23}};
    for (int i = 0; i < 2; i++) {
        const Vec3 *v = i ? behind : distant;
        r_source_prepare(v, 3);
        assert(!r_source_indexed_face(ids, 3, 44, R_SOURCE_WORLD_FACE));
        assert(queue_cam_face(v, 3, 44, RF_TWO_SIDED | RF_SURFACE, -1) < 0);
    }
    const s32 depths[] = {-100,-1,0,23,24,25,2400,RECIPS-1,RECIPS,RECIPS+1};
    for (unsigned i = 0; i < sizeof(depths)/sizeof(depths[0]); i++) {
        u32 code = r_source_outcode(0, 0, depths[i]);
        assert(((s32)code >> 10) == depths[i]);
        assert(!!(code & 16) == (depths[i] < NEAR));
    }
    assert(!differences);
    puts("PASS: fixed-point projected viewport edges and true camera depths");
}
