// Shared GBA hardware definitions and engine interface for No Tracin'.
#ifndef GBA_H
#define GBA_H

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;
typedef signed char    s8;
typedef signed short   s16;
typedef signed int     s32;

#define REG_DISPCNT   (*(volatile u16 *)0x04000000)
#define REG_VCOUNT    (*(volatile u16 *)0x04000006)
#define REG_WAITCNT   (*(volatile u16 *)0x04000204)
#define REG_TM0CNT    (*(volatile u32 *)0x04000100)
#define REG_TM1CNT    (*(volatile u32 *)0x04000104)
#define REG_TM0D      (*(volatile u16 *)0x04000100)
#define REG_TM1D      (*(volatile u16 *)0x04000104)
#ifdef WITH_SOURCE_MUSIC
// Timers 0/1 are available for Direct Sound; the game clock stays a
// full-rate cascaded 32-bit clock on timers 2/3.
#define REG_GAME_TLO_CNT (*(volatile u32 *)0x04000108)
#define REG_GAME_THI_CNT (*(volatile u32 *)0x0400010C)
#define REG_GAME_TLO (*(volatile u16 *)0x04000108)
#define REG_GAME_THI (*(volatile u16 *)0x0400010C)
#else
#define REG_GAME_TLO_CNT REG_TM0CNT
#define REG_GAME_THI_CNT REG_TM1CNT
#define REG_GAME_TLO REG_TM0D
#define REG_GAME_THI REG_TM1D
#endif
#define REG_KEYINPUT  (*(volatile u16 *)0x04000130)
#define PAL_BG        ((volatile u16 *)0x05000000)
#define VRAM_PAGE0    ((volatile u16 *)0x06000000)
#define VRAM_PAGE1    ((volatile u16 *)0x0600A000)

#define MODE4     0x0004
#define BG2_ON    0x0400
#define PAGE_BIT  0x0010

#define KEY_A      0x0001
#define KEY_B      0x0002
#define KEY_SELECT 0x0004
#define KEY_START  0x0008
#define KEY_RIGHT  0x0010
#define KEY_LEFT   0x0020
#define KEY_UP     0x0040
#define KEY_DOWN   0x0080
#define KEY_R      0x0100
#define KEY_L      0x0200

#define RGB15(r, g, b) ((r) | ((g) << 5) | ((b) << 10))

#define SCREEN_W 240
#define SCREEN_H 160

#define IWRAM_CODE __attribute__((section(".iwram"), target("arm"), noinline))
#define EWRAM_BSS  __attribute__((section(".ewram")))

// Angles: 1024 units per full turn. Trig results are Q14 (16384 = 1.0).
s32 isin(s32 a);
s32 icos(s32 a);
s32 iatan2(s32 y, s32 x);   // angle from +x toward +y, -512..511
s32 isqrt(u32 v);

// Materials: each owns 4 palette entries, shade 0 (brightest) to 3 (darkest).
enum {
    M_SKY, M_ASPHALT, M_LINE, M_SIDEWALK, M_GRASS, M_TREE,
    M_BLD0, M_BLD1, M_BLD2, M_BLD3, M_BLD4, M_BLD5,
    M_CAR, M_CAR_TRIM, M_GLASS, M_TIRE, M_RAMP, M_HUD, M_HUD_BG,
    M_WATER, M_STUNT_RED, M_STUNT_WHITE, M_FIRE, M_SMOKE, M_SHADOW, M_SPLASH,
    M_COUNT
};
#define COLOR(m, shade) ((u8)((m) * 4 + (shade)))

// Palette layout beyond the near colors (M_COUNT * 4 = 104 entries).
#define FOG1_BASE    104   // each near color part way into the haze
#define FOG2_BASE    208   // one deep-haze color per material
#define SKY_BASE     234   // sky gradient, horizon first
#define SKY_STEPS    20
#define SKYLINE_FAR  254
#define SKYLINE_NEAR 255

#define FOCAL  150     // projection scale in pixels
#define R_FAR_MAX 2400 // longest draw distance anything may ask for (sizes the recip table)
// The initial side tests use an envelope around the fixed-point projection.
// At z < 4800 the reciprocal loses less than one Q12 unit, and screen Y
// can round onto row zero. Widening by 1/32 covers both errors. The four
// depth units also cover integer interpolation at the near plane.
static inline s32 r_frustum_bound_depth(s32 z) { return z + (z >> 5) + 4; }

// Draw distance and haze for each place: r_far comes in toward the minimum
// while frames run long and goes back out toward the maximum when there is
// room. The haze starts at fog1 and is deep from fog2.
#define FAR_MIN_CITY   1100
#define FAR_MAX_CITY   1700
#define FOG1_CITY      680
#define FOG2_CITY      1060
#define FAR_MIN_TRACK  1500
#define FAR_MAX_TRACK  2400
#define FOG1_TRACK     1000
#define FOG2_TRACK     1600
// The imported courses have many more mesh faces per world unit. Their
// adaptive range keeps driving responsive without changing the map data.
#define FAR_MIN_VR_TRACK 900
#define FAR_MAX_VR_TRACK 1800
#define FOG1_VR_TRACK    550
#define FOG2_VR_TRACK    850
#define FAR_MENU       1100     // title and menu flyovers

typedef struct { s32 x, y, z; } Vec3;

typedef struct {
    s32 x, y, z;       // world position
    s32 yaw, pitch;    // 1024-unit angles; positive pitch looks down
    s32 roll;          // camera-local bank; zero for external cameras
} Camera;

extern s32 r_camera_roll;
void r_init(void);
void r_set_half_lines(s32 enable);
#ifdef WITH_PRESENTATION
void r_style_set(s32 style,s32 dither);
extern u8 r_graphics_style,r_dither_mode;
#endif
extern s32 r_half_pending, g_present_half;
enum { THEME_DAY, THEME_SUNSET, THEME_NIGHT, THEME_SYNTHWAVE, THEME_GAMEBOY, THEME_COUNT };
void r_init_palette(s32 theme, u16 paint);
void r_set_paint(u16 paint);
// Backdrop and ground colours for Freedom City or a race circuit. Takes
// effect at the next r_init_palette.
enum { SCENE_CITY, SCENE_FOREST, SCENE_BAY, SCENE_MOUNTAINS,
       SCENE_HIGHLAND, SCENE_DESERT };
void r_set_scene(s32 scene);
void r_begin(volatile u16 *page, const Camera *cam);
// A flat polygon lying on the ground, drawn immediately in submission order.
void r_ground(const Vec3 *v, s32 n, u8 color);
// The same with vertices already in camera space (see r_xform).
void r_ground_cam(const Vec3 *cv, s32 n, u8 color);
void r_xform(s32 x, s32 y, s32 z, Vec3 *out);          // world point to camera space
#if defined(WITH_RD_SCALE_PRECISION) || defined(WITH_VRD_NATIVE_SCALE)
// Subunit camera transform for owner-private source models. Both input
// and output are Q4 world coordinates; round only at polygon submission.
void r_xform_q4(s32 x,s32 y,s32 z,Vec3 *out);
#endif
void r_xform_dir(s32 dx, s32 dy, s32 dz, Vec3 *out);   // world direction (Q14) to camera space
// A solid polygon, depth-sorted and drawn by r_flush. Vertices clockwise
// as seen from the side that should be visible.
#define RF_TWO_SIDED 1   // draw from both sides
#define RF_SURFACE   2   // something you drive on: sorts behind objects resting on it
#define RF_DECAL     4   // lies on a surface (a shadow): sorts just in front of it
void r_face(const Vec3 *v, s32 n, u8 color, u32 flags);
#ifdef WITH_RD_ROAD_PRECISION
void r_rd_road_face(const Vec3 *v,u16 residual,u8 color);
// The two ordered triangles are (0,1,2) and (0,2,3), with three residual bits per vertex.
void r_rd_road_pair(const Vec3 *v,u16 residual,u8 first_color,u8 second_color);
#endif
// Axis-aligned box with shading per side (top brightest).
void r_box(s32 x0, s32 y0, s32 z0, s32 x1, s32 y1, s32 z1, s32 material);
// Box transformed by a Q14 3x3 matrix m (columns: local x, y, z axes) and
// placed at (px, py, pz).
void r_box_mat(s32 px, s32 py, s32 pz, const s32 *m,
               s32 x0, s32 y0, s32 z0, s32 x1, s32 y1, s32 z1, s32 material);
// Low-poly model: vertices as signed bytes (x, y, z), faces as
// { vertex count, color, indices... } listed clockwise from outside.
// A count with MESH_DECAL set marks a face lying on the face before it.
#define MESH_MAX_VERTS 48
#define MESH_DECAL     0x80
typedef struct {
    const s8 *verts;
    const u8 *faces;
    u8 vert_count, face_count;
} Mesh;
void r_mesh(s32 px, s32 py, s32 pz, const s32 *m, const Mesh *mesh);
// The same model with its vertices already placed in the world (a bent car).
void r_mesh_world(const Vec3 *v, const Mesh *mesh);
extern s32 r_far;      // current draw distance, r_far_min..r_far_max
extern s32 r_far_min, r_far_max, r_fog1, r_fog2;
void r_set_far(s32 far_min, s32 far_max, s32 fog1, s32 fog2);
// Returns camera-space depth of a world point (for culling).
s32  r_depth(s32 x, s32 z, s32 *side);
// Could anything within `radius` of ground point (x, z) be on screen?
s32  r_visible(s32 x, s32 z, s32 radius);
// Projects a world point; returns its depth, or 0 when behind the camera.
s32  r_project(s32 x, s32 y, s32 z, s32 *sx, s32 *sy);
void r_flush(void);
s32 r_faces_free(void);  // bounded mesh importers reserve room for the player

#endif
