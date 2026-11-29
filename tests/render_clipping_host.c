// Validate production camera clipping and scanline fill under signed-shift UBSan.
#include <assert.h>
#include <stdio.h>
#include "render.c"

void hspan(volatile u16 *p, s32 count, u32 value)
{
    for (s32 i = 0; i < count; ++i) p[i] = (u16)value;
}

int main(void)
{
    static u16 frame[SCREEN_W * SCREEN_H / 2];
    target = frame;
    r_init();

    // A screen edge can travel toward negative X while scanning downward.
    assert(edge_slope(-105, 7) < 0);
    assert(edge_slope(105, 7) > 0);

    // Scissor the visible area of a quad whose left corners are offscreen.
    const s16 sx[] = {-20, 90, 90, -20};
    const s16 sy[] = {12, 12, 85, 85};
    fill_poly(sx, sy, 4, 7);
    s32 painted = 0;
    for (s32 i = 0; i < SCREEN_W * SCREEN_H / 2; i++)
        if (frame[i]) painted++;
    assert(painted > 150);

    // The inside-to-outside edge has a *negative* near-plane numerator.
    const Vec3 q[] = {
        {-80, -30, 92}, {80, -30, 92}, {80, 30, 8}, {-80, 30, 8}
    };
    s16 px[MAXV], py[MAXV];
    s32 n = project_poly(q, 4, px, py, 0);
    assert(n >= 3 && n <= MAXV);
    for (s32 i = 0; i < n; i++)
        assert(px[i] >= -LIMIT && px[i] <= LIMIT &&
               py[i] >= -LIMIT && py[i] <= LIMIT);

    // One outside vertex of a convex hexagon yields SEVEN vertices.
    // Use a planar convex six-corner shadow crossing the camera near plane.
    const Vec3 hex[]={{0,0,8},{40,0,40},{40,0,80},{0,0,112},{-40,0,80},{-40,0,40}};
    s16 hx[7],hy[7];
    assert(project_poly(hex,6,hx,hy,0)==7);
    for(int i=0;i<BUCKETS;i++)heads[i]=-1;
    face_count=0;r_far=1000;
    assert(queue_cam_face(hex,6,7,RF_TWO_SIDED|RF_DECAL,-1)>=0);
    assert(face_count==2);
    for(int i=0;i<face_count;i++)assert(faces[i].n>=3 && faces[i].n<=MAXV);
    assert(faces[0].key==faces[1].key);
    // Adjacent faces traverse their shared edge in opposite directions.
    const Vec3 left[]={{-3,0,11},{5,1,46},{-20,-8,60}};
    const Vec3 right[]={{5,1,46},{-3,0,11},{20,8,60}};
    s16 lx[7],ly[7],rx[7],ry[7];
    assert(project_poly(left,3,lx,ly,0)==4);
    assert(project_poly(right,3,rx,ry,0)==4);
    assert(lx[0]==rx[1] && ly[0]==ry[1]);
    // An endpoint precisely at NEAR must not be emitted twice.
    const Vec3 atplane[]={{-10,0,NEAR},{-20,0,10},{20,0,60},{10,0,60}};
    assert(project_poly(atplane,4,lx,ly,0)==4);
    printf("PASS: near-plane clipping and left-of-screen polygon edges (%d filled spans)\n", painted);
    return 0;
}
