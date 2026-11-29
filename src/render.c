// Flat-shaded polygon renderer for Mode 4 (240x160, 256 colors).
// Pipeline: world -> camera space -> near-plane clip -> project -> cull ->
// bucket sort (at queue time) -> convex scanline fill, far to near.
// The backdrop is a sky gradient with a distant skyline and hazy ground.
#include "gba.h"
#include "sintab.h"
#ifdef WITH_RD_SCENE_RUNTIME
#include "rd_surface.h"
#include "racedrivin_materials.h"
static s32 rd_palette_active;
static inline __attribute__((always_inline)) s32 rd_native_color(u32 color){return rd_palette_active && color>=104 && color<176;}
#else
#define rd_native_color(color) 0
#endif
#ifdef WITH_PRESENTATION
u8 r_graphics_style EWRAM_BSS,r_dither_mode EWRAM_BSS;
void r_style_set(s32 style,s32 dither){r_graphics_style=style<4?style:0;r_dither_mode=dither<3?dither:0;}
#endif
#ifdef WITH_PRESENTATION
#ifdef WITH_VRD_SH2_SCENE
static s32 source_palette_active;
#endif
static __attribute__((noinline)) u32 raster_pair(u32 color){
#else
static inline __attribute__((always_inline)) u32 raster_pair(u32 color){
#endif
#ifdef WITH_RD_SCENE_RUNTIME
    if(rd_native_color(color)){
#ifdef WITH_PRESENTATION
        if(r_dither_mode==1 || (r_graphics_style>=2 && !r_dither_mode))return color*0x01010101u;
#endif
        return rd_material_pair[color-104];
    }
#endif
#ifdef WITH_PRESENTATION
    // A blend between adjacent shades only where the engine palette owns
    // both entries. Do not reinterpret original source palette indices.
    if(r_dither_mode==2 && color<104 && (color&3)<3 &&
#ifdef WITH_VRD_SH2_SCENE
       !source_palette_active &&
#endif
#ifdef WITH_RD_SCENE_RUNTIME
       !rd_palette_active &&
#endif
       (color/4==M_ASPHALT || color/4==M_GRASS || color/4==M_WATER)){
        return (color | ((color+1)<<8))*0x00010001u;
    }
#endif
    return color*0x01010101u;
}
#ifdef WITH_VRD_SH2_SCENE
#include "vrd32x_study.h"
#include "vrd32x_sh2_scene.h"
#ifdef WITH_VRD_SH2_VEHICLES
#include "vrd32x_vehicle.h"
#endif
#ifndef WITH_PRESENTATION
static s32 source_palette_active;
#endif
#ifdef WITH_VRD_STUNT_GARAGE
static s32 stunt_palette_active;
void r_stunt_vehicle_palette(s32 kind){
    stunt_palette_active=kind>0 && kind<STUNT_VEHICLE_COUNT;
    if(stunt_palette_active)vrd32x_stunt_palette(kind);
}
#endif
#ifdef WITH_VRD_SH2_BACKGROUND
#include "vrd32x_background_data.h"
#endif
#endif

#define NEAR      24       // near clip plane in world units
#ifdef WITH_VRD_SH2_SCENE
#define MAX_FACES 640
#else
#define MAX_FACES 320
#endif
#define MAXV      6        // a quad clipped by the near plane has at most 5
#define BUCKETS   512      // depth buckets, 8 units each
#define SUB       12       // fixed-point bits for edge walking
#define RECIPS    (R_FAR_MAX * 2)
#define LIMIT     32000    // projected coordinates are clamped to this

#define PANO_W    944      // skyline panorama: about FOCAL * 2 * pi pixels round
#define PANO_H    32

#define REG_DMA3SAD (*(volatile u32 *)0x040000D4)
#define REG_DMA3DAD (*(volatile u32 *)0x040000D8)
#define REG_DMA3CNT (*(volatile u32 *)0x040000DC)
#define DMA_FILL32  (0x80000000 | 0x04000000 | 0x01000000)
#define DMA_COPY16  0x80000000

typedef struct {
    s16 x[MAXV], y[MAXV];
    s16 key, next;
    u8  n, color;
} Face;

static Face faces[MAX_FACES] EWRAM_BSS;
// Reading two bucket heads at once lets the ARM skip empty depth ranges.
// A union keeps both views aligned and avoids strict-aliasing violations.
static union { s16 entry[BUCKETS]; u32 packed[BUCKETS/2]; } bucket_heads;
#define heads bucket_heads.entry
static s32  face_count;
IWRAM_CODE s32 r_faces_free(void) { return MAX_FACES - face_count; }
s32 r_far = FAR_MENU, r_far_min = FAR_MENU, r_far_max = FAR_MENU;
s32 r_fog1 = FOG1_TRACK, r_fog2 = FOG2_TRACK;

void r_set_far(s32 far_min, s32 far_max, s32 fog1, s32 fog2)
{
    if (far_max > R_FAR_MAX) far_max = R_FAR_MAX;
    if (far_min > far_max) far_min = far_max;
    r_far = r_far_min = far_min;
    r_far_max = far_max;
    r_fog1 = fog1;
    r_fog2 = fog2;
}

static volatile u16 *target;
static s32 half_lines;
s32 r_half_pending;
void r_set_half_lines(s32 enable){
#ifdef WITH_PRESENTATION
    if(r_graphics_style>=2)enable=0;
#endif
    half_lines=enable!=0;
}
// The vehicle batch reuses these exact per-frame camera values; no per-vertex call.
// Layout also lets the compiler load the constants into a local register set.
s32 cam_x, cam_y, cam_z;
s32 cy_cos, cy_sin, cp_cos, cp_sin;
s32 r_camera_roll;
static s32 bank_sin,bank_cos=16384;
static __attribute__((noinline)) void bank_view(Vec3 *p){
    s32 x=p->x,y=p->y;
    if(x>=-65535 && x<=65535 && y>=-65535 && y<=65535){
        p->x=(x*bank_cos-y*bank_sin)>>14;
        p->y=(x*bank_sin+y*bank_cos)>>14;
    }else{
        p->x=(s32)(((long long)x*bank_cos-(long long)y*bank_sin)>>14);
        p->y=(s32)(((long long)x*bank_sin+(long long)y*bank_cos)>>14);
    }
}

static u16 recip[RECIPS] EWRAM_BSS;           // (FOCAL << 12) / z
static u32 inv_dy[1024] EWRAM_BSS;           // 65536 / dy, for edge slopes
static u16 pano[PANO_H][PANO_W / 2] EWRAM_BSS;  // skyline, row 0 just above the horizon

extern void hspan(volatile u16 *p, s32 count, u32 value);
#ifdef __arm__
extern void hspan_rows(volatile u16 *row, const s16 *left, s32 x, s32 slope, s32 rows, u32 pair);
extern void hspan_rows_half(volatile u16 *row, const s16 *left, s32 x, s32 slope, s32 rows, u32 pair);
extern void hspan_rows_fine(volatile u16 *row, const s16 *left, s32 x, s32 slope, s32 rows, u32 pair);
#ifdef WITH_PRESENTATION
extern void hspan_rows_pixel(volatile u16 *row, const s16 *left, s32 x, s32 slope, s32 rows, u32 pair, s32 rotate);
#endif
#endif

s32 isin(s32 a) { return sintab[a & 1023]; }
s32 icos(s32 a) { return sintab[(a + 256) & 1023]; }

// atan(i / 256) in 1024-unit angles, i = 0..256.
static u8 atan_tab[257] EWRAM_BSS;

s32 iatan2(s32 y, s32 x)
{
    if (x == 0 && y == 0) return 0;
    s32 ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, a;
    if (ax >= ay) a = atan_tab[(ay << 8) / ax];
    else          a = 256 - atan_tab[(ax << 8) / ay];
    if (x < 0) a = 512 - a;
    return y < 0 ? -a : a;
}

#ifndef __arm__
s32 isqrt(u32 v)
{
    u32 r = 0, bit = v < (1u<<16) ? (1u<<14) : (1u<<30);
    // Find the highest power of four <= v with a fixed short search.
    // The restoring square root below is unchanged.
    if(v<(bit>>8))bit>>=8;
    if(v<(bit>>4))bit>>=4;
    if(v<(bit>>2))bit>>=2;
    if(v<bit)bit>>=2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}
#endif // ARM uses the identical restoring square root in fill.s.

static u32 rng_state = 12345;
static s32 scene;
static u32 rnd(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state >> 16;
}

static s32 ground_mat = M_ASPHALT;

// Distant skyline drawn once into the panorama: city towers over low hills,
// forest hills, the bay's skyline over the water, or mountains.
static void build_panorama(void)
{
    static u8 far[PANO_W] EWRAM_BSS, near[PANO_W] EWRAM_BSS;
    rng_state = 12345 + scene * 977;
    for (s32 x = 0; x < PANO_W; x++) {
        s32 a = (x * 1024) / PANO_W;
        if (scene == SCENE_MOUNTAINS || scene == SCENE_HIGHLAND)
            far[x] = 8 + ((isin(a * 2) + isin(a * 5 + 300) / 2 + isin(a * 11 + 50) / 4 + 2 * 16384) * 3 >> 13);
        else if (scene == SCENE_FOREST || scene == SCENE_DESERT)
            far[x] = 4 + ((isin(a * 3) + isin(a * 5 + 100) + 2 * 16384) * 3 >> 14);
        else
            far[x] = 3 + ((isin(a * 3) + isin(a * 7 + 100) + 2 * 16384) >> 13);
        near[x] = 0;
    }
    if (scene == SCENE_MOUNTAINS || scene == SCENE_HIGHLAND) {
        // Jagged peaks.
        for (s32 x = 0; x < PANO_W;) {
            s32 w = 20 + rnd() % 40, h = 14 + rnd() % 17, x0 = x;
            for (; x < x0 + w && x < PANO_W; x++) {
                s32 d = x - x0 < w / 2 ? x - x0 : x0 + w - x;
                s32 v = d * h * 2 / w + (rnd() & 1);
                if (far[x] < v) far[x] = v > PANO_H - 1 ? PANO_H - 1 : v;
            }
        }
        for (s32 x = 0; x < PANO_W; x++) {
            s32 a = (x * 1024) / PANO_W;
            near[x] = 3 + ((isin(a * 4 + 200) + 16384) * 7 >> 15);
        }
    } else if (scene == SCENE_DESERT) {
        // Broad sandstone mesas are distinct from Acropolis peaks.
        for(s32 x=0;x<PANO_W;){
            s32 w=32+rnd()%68,h=9+rnd()%17,x0=x;
            for(;x<x0+w && x<PANO_W;x++)
                if(far[x]<h)far[x]=h;
            x+=5+rnd()%14;
        }
    } else if (scene == SCENE_FOREST) {
        // Tree tops along the near hills.
        for (s32 x = 0; x < PANO_W;) {
            s32 w = 3 + rnd() % 5, h = 3 + rnd() % 5;
            s32 a = (x * 1024) / PANO_W;
            s32 base = 2 + ((isin(a * 6) + 16384) * 3 >> 15);
            for (s32 i = 0; i < w && x < PANO_W; i++, x++)
                near[x] = base + (i == 0 || i == w - 1 ? h - 1 : h);
        }
    } else {
        for (s32 x = 0; x < PANO_W;) {
            s32 w = 6 + rnd() % 14, h = 6 + rnd() % 13;
            if (rnd() % 7 == 0) h += 8;
            for (s32 i = 0; i < w && x < PANO_W; i++, x++)
                if (far[x] < h) far[x] = h;
            x += rnd() % 10;
        }
        for (s32 x = 0; x < PANO_W;) {
            s32 w = 10 + rnd() % 22, h = 2 + rnd() % 9;
            if (scene == SCENE_BAY) h = 1 + rnd() % 3;     // low waterfront
            for (s32 i = 0; i < w && x < PANO_W; i++, x++) near[x] = h;
            s32 gap = rnd() % 6;
            for (s32 i = 0; i < gap && x < PANO_W; i++, x++) near[x] = 1;
        }
    }
    for (s32 k = 0; k < PANO_H; k++)
        for (s32 x = 0; x < PANO_W; x += 2) {
            u32 c[2];
            for (s32 j = 0; j < 2; j++) {
                c[j] = SKY_BASE + (k >> 2);
                if (k < far[x + j]) c[j] = SKYLINE_FAR;
                if (k < near[x + j]) c[j] = SKYLINE_NEAR;
            }
            pano[k][x / 2] = c[0] | (c[1] << 8);
        }
}

void r_set_scene(s32 s)
{
    if (s == scene) return;
    scene = s;
    ground_mat = s == SCENE_CITY ? M_ASPHALT : M_GRASS;
    build_panorama();
}

void r_init(void)
{
    for (s32 z = 1; z < RECIPS; z++)
        recip[z] = (FOCAL << 12) / z;
    for (s32 d = 1; d < 1024; d++)
        inv_dy[d] = 65536 / d;
    // atan via binary search on tan, using the Q14 sine table.
    for (s32 i = 0; i <= 256; i++) {
        s32 a = 0;
        while (a < 128 && (isin(a + 1) << 8) <= i * icos(a + 1)) a++;
        atan_tab[i] = a;
    }
    build_panorama();
}

// (dx << SUB) / dy without a division for common heights.
static inline __attribute__((always_inline)) s32 edge_slope(s32 dx, s32 dy)
{
    // Projection clamps each endpoint to +/-32000. For dy>=2 the
    // reciprocal is at most 32768, so the signed product fits 32 bits.
    // dy=1 is exactly dx*4096 (no table fetch or widening multiply).
    if (dy == 1) return dx * (1 << SUB);
    if (dy < 1024) return (dx * (s32)inv_dy[dy]) >> (16 - SUB);
    return (dx * (1 << SUB)) / dy;
}

// Blend (r, g, b) t/32 of the way toward (hr, hg, hb).
static u16 mix(s32 r, s32 g, s32 b, s32 hr, s32 hg, s32 hb, s32 t)
{
    return RGB15(r + ((hr - r) * t) / 32, g + ((hg - g) * t) / 32, b + ((hb - b) * t) / 32);
}

// Looks: haze, sky overhead and light tint (out of 32) for each time of day.
static const u8 themes[THEME_COUNT][9] = {
    { 23, 26, 30,  8, 14, 29,  32, 32, 32 },   // day
    { 30, 19, 13, 10,  6, 18,  32, 24, 20 },   // sunset
    {  3,  4,  9,  0,  0,  4,  12, 12, 18 },   // night
    { 24,  6, 20,  4,  0, 12,  26, 14, 32 },   // synthwave
    { 23, 26, 30,  8, 14, 29,  32, 32, 32 },   // game boy (recoloured below)
};
static s32 cur_theme;

static u16 tint(u16 c, const u8 *t)
{
    return RGB15((c & 31) * t[6] / 32, ((c >> 5) & 31) * t[7] / 32, ((c >> 10) & 31) * t[8] / 32);
}

void r_init_palette(s32 theme, u16 paint)
{
    const u8 *t = themes[theme];
    const s32 HAZE_R = t[0], HAZE_G = t[1], HAZE_B = t[2];
    cur_theme = theme;
#ifdef WITH_VRD_STUNT_GARAGE
    stunt_palette_active=0;
#endif
    static const u16 base[M_COUNT] = {
        [M_SKY]      = RGB15(14, 20, 30),
        [M_ASPHALT]  = RGB15(11, 11, 13),
        [M_LINE]     = RGB15(30, 28, 12),
        [M_SIDEWALK] = RGB15(23, 21, 18),
        [M_GRASS]    = RGB15(9, 21, 6),
        [M_TREE]     = RGB15(5, 15, 5),
        [M_BLD0]     = RGB15(28, 24, 18),
        [M_BLD1]     = RGB15(25, 11, 8),
        [M_BLD2]     = RGB15(14, 18, 26),
        [M_BLD3]     = RGB15(26, 26, 25),
        [M_BLD4]     = RGB15(28, 20, 7),
        [M_BLD5]     = RGB15(15, 22, 18),
        [M_CAR]      = RGB15(31, 5, 3),
        [M_CAR_TRIM] = RGB15(7, 7, 9),
        [M_GLASS]    = RGB15(9, 16, 24),
        [M_TIRE]     = RGB15(5, 5, 6),
        [M_RAMP]     = RGB15(31, 22, 4),
        [M_HUD]      = RGB15(31, 30, 8),
        [M_HUD_BG]   = RGB15(4, 4, 7),
        [M_WATER]    = RGB15(5, 13, 25),
        [M_STUNT_RED]   = RGB15(30, 4, 4),
        [M_STUNT_WHITE] = RGB15(30, 30, 30),
        [M_FIRE]     = RGB15(31, 18, 2),
        [M_SMOKE]    = RGB15(10, 10, 10),
        [M_SHADOW]   = RGB15(5, 5, 6),
        [M_SPLASH]   = RGB15(24, 28, 31),
    };
    // Colours that change with the scene (circuits reuse city materials).
    static const u16 forest[M_COUNT] = {
        [M_GRASS] = RGB15(8, 20, 5), [M_TREE] = RGB15(4, 13, 4), [M_BLD1] = RGB15(15, 9, 5),
        [M_ASPHALT] = RGB15(12, 12, 13),
    };
    static const u16 bay[M_COUNT] = {
        [M_GRASS] = RGB15(10, 20, 8), [M_ASPHALT] = RGB15(12, 12, 14), [M_WATER] = RGB15(4, 12, 24),
    };
    static const u16 mountains[M_COUNT] = {
        [M_GRASS] = RGB15(20, 18, 9), [M_TREE] = RGB15(7, 13, 5), [M_BLD5] = RGB15(18, 14, 10),
        [M_BLD1] = RGB15(14, 9, 5), [M_BLD3] = RGB15(29, 28, 25), [M_ASPHALT] = RGB15(13, 12, 12),
    };
    static const u16 highland[M_COUNT] = {
        [M_GRASS] = RGB15(10, 19, 7), [M_TREE] = RGB15(4, 13, 6),
        [M_BLD4] = RGB15(21, 19, 15),[M_BLD5] = RGB15(15, 16, 12),
        [M_ASPHALT] = RGB15(12, 12, 14),
    };
    static const u16 desert[M_COUNT] = {
        [M_GRASS] = RGB15(24, 18, 9), [M_TREE] = RGB15(13, 14, 6),
        [M_BLD1] = RGB15(22, 12, 7), [M_BLD3] = RGB15(29, 24, 17),
        [M_BLD4] = RGB15(29, 20, 10), [M_BLD5] = RGB15(24, 15, 9),
        [M_ASPHALT] = RGB15(13, 12, 12),
    };
    const u16 *over = scene == SCENE_FOREST ? forest : scene == SCENE_BAY ? bay :
                      scene == SCENE_MOUNTAINS ? mountains :
                      scene == SCENE_HIGHLAND ? highland :
                      scene == SCENE_DESERT ? desert : 0;
    static const s32 scale[4] = { 32, 26, 20, 14 };
#ifdef WITH_PRESENTATION
    static const s32 remaster_scale[4]={32,28,23,18};
    const s32 *shading=r_graphics_style==3?remaster_scale:scale;
#else
    const s32 *shading=scale;
#endif
    for (s32 m = 0; m < M_COUNT; m++) {
        u16 bc = m == M_CAR ? paint : (over && over[m]) ? over[m] : base[m];
        if (m != M_LINE && m != M_FIRE) bc = tint(bc, t);   // road paint and fire stay bright
        s32 r = bc & 31, g = (bc >> 5) & 31, b = (bc >> 10) & 31;
        for (s32 s = 0; s < 4; s++) {
            s32 sr = r * shading[s] / 32, sg = g * shading[s] / 32, sb = b * shading[s] / 32;
            PAL_BG[m * 4 + s] = RGB15(sr, sg, sb);
            PAL_BG[FOG1_BASE + m * 4 + s] = mix(sr, sg, sb, HAZE_R, HAZE_G, HAZE_B, 13);
        }
        PAL_BG[FOG2_BASE + m] = mix(r * 23 / 32, g * 23 / 32, b * 23 / 32,
                                    HAZE_R, HAZE_G, HAZE_B, 23);
    }
    // Sky: haze at the horizon up to deep blue overhead.
    for (s32 i = 0; i < SKY_STEPS; i++)
        PAL_BG[SKY_BASE + i] = mix(HAZE_R, HAZE_G, HAZE_B, t[3], t[4], t[5], (i * 32) / (SKY_STEPS - 1));
    static const u8 skyline[6][6] = {
        { 14, 17, 23, 10, 12, 17 },     // city
        { 12, 17, 18,  4, 11,  5 },     // forest
        { 14, 17, 23, 10, 12, 17 },     // bay
        { 15, 15, 21, 15, 12,  8 },     // mountains
        {  9, 16, 13,  5, 13,  8 },     // Highland green ridgelines
        { 24, 17, 11, 18, 12,  8 },     // Sand Park ochre mesas
    };
    const u8 *sk = skyline[scene];
    PAL_BG[SKYLINE_FAR]  = mix(sk[0] * t[6] / 32, sk[1] * t[7] / 32, sk[2] * t[8] / 32, HAZE_R, HAZE_G, HAZE_B, 14);
    PAL_BG[SKYLINE_NEAR] = mix(sk[3] * t[6] / 32, sk[4] * t[7] / 32, sk[5] * t[8] / 32, HAZE_R, HAZE_G, HAZE_B, 8);
    // Menu colours, untouched by the time of day.
    static const u16 ui[8] = {
        RGB15(31, 29, 8), RGB15(31, 31, 31), RGB15(16, 17, 20), RGB15(12, 28, 31),
        RGB15(3, 3, 8), RGB15(9, 11, 22), RGB15(0, 0, 2), RGB15(31, 8, 6),
    };
    if (theme == THEME_GAMEBOY) {
        static const u16 gb[4] = { RGB15(3, 7, 3), RGB15(8, 15, 4), RGB15(17, 23, 6), RGB15(24, 28, 13) };
        for (s32 i = 0; i < 256; i++) {
            u16 c = PAL_BG[i];
            s32 l = (c & 31) * 5 + ((c >> 5) & 31) * 9 + ((c >> 10) & 31) * 2;   // 0..496
            PAL_BG[i] = gb[l * 4 / 497];
        }
    }
    for (s32 i = 0; i < 8; i++) PAL_BG[COLOR(M_HUD, 0) + i] = ui[i];
#ifdef WITH_VRD_SH2_SCENE
    // Retain all 104 engine/HUD colors and 22 sky slots. Imported source
    // RGB555 colors use the otherwise fog-only slots, with no remapping loss.
    s32 count; const u16 *colors=vrd32x_sh2_colors(vrd32x_study_slot(),&count);
    source_palette_active=colors!=0;
    if(colors) {
        for(s32 i=0;i<count;i++) PAL_BG[FOG1_BASE+i]=colors[i];
#ifdef WITH_VRD_SH2_VEHICLES
        vrd32x_vehicle_palette(vrd32x_study_slot(),paint);
#endif
#ifdef WITH_VRD_SH2_BACKGROUND
        s32 slot=vrd32x_study_slot();
        for(s32 i=0;i<bg_count[slot];i++)PAL_BG[bg_pal[slot][i][0]]=bg_pal[slot][i][1];
#endif
    }
#endif
#ifdef WITH_RD_SCENE_RUNTIME
    rd_palette_active=rd_slot()>=0;
    if(rd_palette_active){
        for(s32 i=0;i<72;i++)PAL_BG[104+i]=rd_material_blend[i];
        for(s32 i=0;i<16;i++)PAL_BG[176+i]=rd_material_cram[i];
    }
#endif
}

// Repaint just the car (for the rainbow paint job).
void r_set_paint(u16 paint)
{
#ifdef WITH_VRD_SH2_VEHICLES
    if(source_palette_active)vrd32x_vehicle_paint(paint);
#endif
    const u8 *t = themes[cur_theme];
    static const s32 scale[4] = { 32, 26, 20, 14 };
    u16 bc = tint(paint, t);
    s32 r = bc & 31, g = (bc >> 5) & 31, b = (bc >> 10) & 31;
    for (s32 s = 0; s < 4; s++) {
        s32 sr = r * scale[s] / 32, sg = g * scale[s] / 32, sb = b * scale[s] / 32;
        PAL_BG[M_CAR * 4 + s] = RGB15(sr, sg, sb);
        #ifdef WITH_VRD_SH2_SCENE
        if(!source_palette_active)
#endif
#ifdef WITH_RD_SCENE_RUNTIME
        if(!rd_palette_active)
#endif
        PAL_BG[FOG1_BASE + M_CAR * 4 + s] = mix(sr, sg, sb, t[0], t[1], t[2], 13);
    }
}

// Distance haze in three bands; colors past the near set are left alone.
static inline __attribute__((always_inline)) u32 fog(u32 c, s32 depth)
{
#ifdef WITH_RD_SCENE_RUNTIME
    if(rd_palette_active)return c;
#endif
    #ifdef WITH_VRD_SH2_SCENE
    if(source_palette_active)return c;
#endif
    if (c >= FOG1_BASE) return c;
    if (depth > r_fog2) return FOG2_BASE + (c >> 2);
    if (depth > r_fog1) {
#ifdef WITH_VRD_STUNT_GARAGE
        if(stunt_palette_active && c<48)return stunt_fog1[c];
#endif
        return c + FOG1_BASE;
    }
    return c;
}

static inline __attribute__((always_inline)) void to_camera(s32 x, s32 y, s32 z, Vec3 *out)
{
    s32 dx = x - cam_x, dy = y - cam_y, dz = z - cam_z;
    s32 x1 = (dx * cy_cos - dz * cy_sin) >> 14;
    s32 z1 = (dx * cy_sin + dz * cy_cos) >> 14;
    out->x = x1;
    out->y = (dy * cp_cos + z1 * cp_sin) >> 14;
    out->z = (z1 * cp_cos - dy * cp_sin) >> 14;
    if(r_camera_roll)bank_view(out);
}

IWRAM_CODE s32 r_depth(s32 x, s32 z, s32 *side)
{
    s32 dx = x - cam_x, dz = z - cam_z;
    *side = (dx * cy_cos - dz * cy_sin) >> 14;
    return (dx * cy_sin + dz * cy_cos) >> 14;
}

IWRAM_CODE s32 r_visible(s32 x, s32 z, s32 radius)
{
    // Horizontal-only coarse culling is unsafe when the driver's eye
    // is tilted vertically or banked. Final faces still use exact outcodes.
    if(r_camera_roll || cp_cos<8192){
        s32 dx=x-cam_x,dz=z-cam_z,reach=r_far*2+radius;
        return dx>=-reach&&dx<=reach&&dz>=-reach&&dz<=reach;
    }
    s32 dx = x - cam_x, dz = z - cam_z;
    s32 depth = (dx * cy_sin + dz * cy_cos) >> 14;
    if (depth < -radius || depth > r_far + radius) return 0;
    s32 side = (dx * cy_cos - dz * cy_sin) >> 14;
    if (side < 0) side = -side;
    // Half the view is 0.8 wide per unit of depth (120 / FOCAL pixels).
    return side * 5 < depth * 4 + radius * 7;
}

IWRAM_CODE s32 r_project(s32 x, s32 y, s32 z, s32 *sx, s32 *sy)
{
    Vec3 c;
    to_camera(x, y, z, &c);
    if (c.z < NEAR) return 0;
    if (c.z < RECIPS) {
        s32 r = recip[c.z];
        *sx = SCREEN_W / 2 + ((c.x * r) >> 12);
        *sy = SCREEN_H / 2 - ((c.y * r) >> 12);
    } else {
        *sx = SCREEN_W / 2 + (c.x * FOCAL) / c.z;
        *sy = SCREEN_H / 2 - (c.y * FOCAL) / c.z;
    }
    return c.z;
}

// ---------------------------------------------------------------- backdrop

static void fill32(volatile void *dst, u32 value, u32 words)
{
    static volatile u32 src;
    src = value;
    REG_DMA3SAD = (u32)&src;
    REG_DMA3DAD = (u32)dst;
    REG_DMA3CNT = DMA_FILL32 | words;
}

static void fill_rows(s32 y0, s32 y1, u32 color)
{
    if (y0 < 0) y0 = 0;
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    if(half_lines){y0=(y0+1)>>1;y1=(y1+1)>>1;}
    if (y0 < y1) {
#ifdef WITH_PRESENTATION
        // Background fills span many rows. Keep them solid in fine-dot mode
        // rather than turning a halfword blend into conspicuous stripes.
        u32 pair=r_dither_mode==2?color*0x01010101u:raster_pair(color);
#else
        u32 pair=raster_pair(color);
#endif
        fill32(target + y0 * (SCREEN_W / 2), pair, (y1 - y0) * (SCREEN_W / 4));
    }
}

static void copy16(volatile u16 *dst, const u16 *src, u32 halfwords)
{
    REG_DMA3SAD = (u32)src;
    REG_DMA3DAD = (u32)dst;
    REG_DMA3CNT = DMA_COPY16 | halfwords;
}

// Screen row where flat ground at camera depth d appears.
static s32 ground_row(s32 d)
{
    if (cp_cos < 2000) return SCREEN_H;
    s32 t = (d * 16384 - cam_y * cp_sin) / cp_cos;          // distance ahead
    if (t <= 0) return SCREEN_H;
    if (t > 30000) t = 30000;
    s32 yc = (-cam_y * cp_cos + t * cp_sin) >> 14;
    return SCREEN_H / 2 - (yc * FOCAL) / d;
}

/* A banked camera needs a tilted horizon, not the usual horizontal
 * panorama. Draw two bounded spans per row from the world-up plane. */
static __attribute__((noinline)) void draw_banked_backdrop(void){
    s32 sky=SKY_BASE+6,ground=COLOR(ground_mat,0);
#ifdef WITH_RD_SCENE_RUNTIME
    if(rd_palette_active){ground=105;sky=107;
#ifdef WITH_PRESENTATION
        if(r_graphics_style>=2)sky=SKY_BASE+6;
#endif
    }
#endif
    s32 ax=-(cp_cos*bank_sin>>14),ay=cp_cos*bank_cos>>14;
#ifdef WITH_PRESENTATION
    const s32 exact=r_graphics_style==3 && !half_lines;
#else
    const s32 exact=0;
#endif
    s32 step=exact?ax:2*ax;
    s32 across=(exact?SCREEN_W-1:SCREEN_W-2)*ax;
    u32 sp=raster_pair(sky),gp=raster_pair(ground);
    for(s32 y=0;y<SCREEN_H;y+=half_lines?2:1){
        s32 a=-120*ax+(80-y)*ay-FOCAL*cp_sin,b=a+across;
        volatile u16 *row=target+(half_lines?y>>1:y)*120;
        if(a>=0 && b>=0){hspan(row,120,sp);continue;}
        if(a<0 && b<0){hspan(row,120,gp);continue;}
        // The endpoints straddle the horizon. Count samples of the first
        // material, keeping a ray exactly on the horizon in the sky.
        s32 count=step>0?(-a+step-1)/step:a/(-step)+1;
        u32 first=a>=0?sp:gp,second=a>=0?gp:sp;
        s32 pairs=exact?count/2:count;
        if(pairs)hspan(row,pairs,first);
        if(exact && (count&1)){
            row[pairs++]=(first&255)|(second&0xff00);
        }
        if(pairs<120)hspan(row+pairs,120-pairs,second);
    }
}
static void draw_backdrop(s32 yaw)
{
    if(r_camera_roll){draw_banked_backdrop();return;}
    // Horizon row; upside down (cos < 0) the sky is below it.
    s32 num = FOCAL * cp_sin, den = cp_cos, horizon;
    if (den > -64 && den < 64)
        horizon = ((num > 0) == (den >= 0)) ? -1 : SCREEN_H + 1;
    else
        horizon = SCREEN_H / 2 - num / den;
    if (horizon < -1000) horizon = -1000;
    if (horizon > 1000) horizon = 1000;
#ifdef WITH_RD_SCENE_RUNTIME
    if(rd_palette_active
#ifdef WITH_PRESENTATION
       && r_graphics_style<2
#endif
       ){
        // Flat source-palette colors; do not invent panoramic mountains.
        // Source 3D scene supplies the actual foreground landscape.
        if(cp_cos<0){fill_rows(0,horizon,105);fill_rows(horizon,SCREEN_H,107);}
        else{fill_rows(0,horizon,107);fill_rows(horizon,SCREEN_H,105);}return;
    }
#endif
#ifdef WITH_VRD_SH2_SCENE
    if(source_palette_active){
#ifdef WITH_VRD_SH2_BACKGROUND
        s32 slot=vrd32x_study_slot();
        // Original 1024px scrolling plane, scaled 3:4 and aligned to our horizon.
        // Direction comes from the original heading/64 scroll convention.
        s32 ofs=((768-((yaw&1023)*3/4))%768)>>1;
        s32 first=384-ofs;if(first>120)first=120;
        for(s32 y=0;y<SCREEN_H;y+=half_lines?2:1){
            s32 sy=66+(cp_cos<0?horizon-y:y-horizon);
            if(sy<0)sy=0;if(sy>215)sy=215;
            const u16 *src=bg_rows[slot][bg_index[slot][sy]];
            volatile u16 *dst=target+(half_lines?y>>1:y)*120;
            copy16(dst,src+ofs,first);
            if(first<120)copy16(dst+first,src,120-first);
        }
        return;
#endif
        // No invented mountains/trees over the authentic mesh. Original MD
        // background layers are not imported yet; use plain sky and ground.
        s32 ground=COLOR(scene==SCENE_BAY?M_WATER:M_GRASS,0);
        if(cp_cos<0){fill_rows(0,horizon,ground);fill_rows(horizon,SCREEN_H,SKY_BASE+6);return;}
        fill_rows(0,horizon,SKY_BASE+6);fill_rows(horizon,SCREEN_H,ground);return;
    }
#endif
#if defined(WITH_PRESENTATION) && defined(WITH_RD_SCENE_RUNTIME)
    if(rd_palette_active){
        if(cp_cos<0){fill_rows(0,horizon,105);fill_rows(horizon,SCREEN_H,SKY_BASE+6);return;}
        fill_rows(0,horizon-4*(SKY_STEPS-1),SKY_BASE+SKY_STEPS-1);
        for(s32 k=SKY_STEPS-2;k>=0;k--)fill_rows(horizon-4*k-4,horizon-4*k,SKY_BASE+k);
        fill_rows(horizon,SCREEN_H,105);return;
    }
#endif
    if (cp_cos < 0) {
        fill_rows(0, horizon, COLOR(ground_mat, 0));
        fill_rows(horizon, SCREEN_H, SKY_BASE + 6);
        return;
    }
    // Sky gradient, four rows per step, above the skyline band.
    fill_rows(0, horizon - 4 * (SKY_STEPS - 1), SKY_BASE + SKY_STEPS - 1);
    for (s32 k = SKY_STEPS - 2; k >= PANO_H / 4; k--)
        fill_rows(horizon - 4 * k - 4, horizon - 4 * k, SKY_BASE + k);
    s32 ofs = (((yaw & 1023) * PANO_W) >> 10) - SCREEN_W / 2;
    if (ofs < 0) ofs += PANO_W;
    ofs >>= 1;                                        // in halfwords
    s32 first = PANO_W / 2 - ofs;
    if (first > SCREEN_W / 2) first = SCREEN_W / 2;
    for (s32 k = 0; k < PANO_H; k++) {
        s32 y = horizon - 1 - k;
        if (y < 0) break;
        if (y >= SCREEN_H) continue;
        if(half_lines && (y&1))continue;
        volatile u16 *row = target + (half_lines?y>>1:y) * (SCREEN_W / 2);
        copy16(row, &pano[k][ofs], first);
        if (first < SCREEN_W / 2) copy16(row + first, &pano[k][0], SCREEN_W / 2 - first);
    }
    // Ground fades into the haze toward the horizon.
    s32 r2 = ground_row(r_fog2), r1 = ground_row(r_fog1);
    if (r2 < horizon) r2 = horizon;
    if (r1 < r2) r1 = r2;
    fill_rows(horizon, r2, FOG2_BASE + ground_mat);
    fill_rows(r2, r1, FOG1_BASE + COLOR(ground_mat, 0));
    fill_rows(r1, SCREEN_H, COLOR(ground_mat, 0));
}

void r_begin(volatile u16 *page, const Camera *cam)
{
    target = page;
    cam_x = cam->x; cam_y = cam->y; cam_z = cam->z;
    cy_cos = icos(cam->yaw);   cy_sin = isin(cam->yaw);
    cp_cos = icos(cam->pitch); cp_sin = isin(cam->pitch);
    r_camera_roll=cam->roll&1023;bank_sin=isin(r_camera_roll);bank_cos=icos(r_camera_roll);
    face_count = 0;
    fill32(heads, 0xFFFFFFFFu, BUCKETS / 2);
    draw_backdrop(cam->yaw);
}

// ---------------------------------------------------------------- rasterizer

// Rasterize a convex screen-space polygon. Edges that run upward in vertex
// order form one side and are stepped into lbuf first; the other side's
// edges are then stepped row by row and each row filled against lbuf.
// Rows cover pixel pairs, rounded outward so neighbouring polygons never
// leave a crack.
static s16 lbuf[SCREEN_H];

// Optional Turbo raster: use the exact even scanlines of the full raster.
// No extra framebuffer, no changes to projected coordinates or collision.
// Hardware BG2 affine scaling presents the compact 240x80 page at 240x160.
IWRAM_CODE static __attribute__((noinline)) void fill_poly_half(const s16 *sx,const s16 *sy,s32 n,u32 color){
    for(s32 i=0,j=n-1;i<n;j=i++){
        s32 y0=sy[i],y1=sy[j];
        if(y0>=y1||y0>=SCREEN_H||y1<=0)continue;
        s32 step=edge_slope(sx[j]-sx[i],y1-y0);
        s32 y=y0<0?0:y0,yend=y1>SCREEN_H?SCREEN_H:y1;y=(y+1)&~1;
        s32 x=sx[i]*(1<<SUB)+step*(y-y0);
        s16 *l=&lbuf[y];step*=2;
        for(;y<yend;y+=2,x+=step,l+=2)*l=x>>SUB;
    }
    u32 pair=raster_pair(color);
    for(s32 i=0,j=n-1;i<n;j=i++){
        s32 y0=sy[j],y1=sy[i];
        if(y0>=y1||y0>=SCREEN_H||y1<=0)continue;
        s32 step=edge_slope(sx[i]-sx[j],y1-y0);
        s32 y=y0<0?0:y0,yend=y1>SCREEN_H?SCREEN_H:y1;y=(y+1)&~1;
        if(y>=yend)continue;
        s32 x=sx[j]*(1<<SUB)+step*(y-y0);step*=2;
        const s16 *l=&lbuf[y];volatile u16 *row=target+(y>>1)*(SCREEN_W/2);
#ifdef __arm__
        if(yend-y<=2){
            s32 a=*l,b=x>>SUB;
            if(a>b){s32 t=a;a=b;b=t;}
            if(a<0)a=0;if(b>=SCREEN_W)b=SCREEN_W-1;
            a>>=1;b=(b>>1)+1;
            s32 count=b-a;
            if(count==1)row[a]=(u16)pair;
            else if(count==2){row[a]=(u16)pair;row[a+1]=(u16)pair;}
            else if(count>0)hspan(row+a,count,pair);
        }else hspan_rows_half(row,l,x,step,(yend-y+1)>>1,pair);
#else
        for(;y<yend;y+=2,x+=step,l+=2,row+=SCREEN_W/2){
            s32 a=*l,b=x>>SUB;
            if(a>b){s32 t=a;a=b;b=t;}
            if(a<0)a=0;if(b>=SCREEN_W)b=SCREEN_W-1;
            a>>=1;b=(b>>1)+1;if(b>a)hspan(row+a,b-a,pair);
        }
#endif
    }
}

#if defined(WITH_PRESENTATION) && !defined(__arm__)
static __attribute__((noinline)) void fine_spans(volatile u16 *row,const s16 *l,s32 x,s32 slope,s32 y,s32 end,u32 pair){
    // A stable 1-pixel checkerboard, no temporal flicker or enlarged pixels.
    if(y&1)pair=(pair>>8)|(pair<<24);
    for(;y<end;y++,row+=SCREEN_W/2,x+=slope){
        s32 a=*l++,b=x>>SUB;
        if(a>b){s32 t=a;a=b;b=t;}
        if(a<0)a=0;if(b>=SCREEN_W)b=SCREEN_W-1;
        a>>=1;b=(b>>1)+1;
        if(b>a)hspan(row+a,b-a,pair);
        pair=(pair>>8)|(pair<<24);
    }
}
#endif
#ifdef WITH_PRESENTATION
// Remaster uses true pixel boundaries. Mode 4 VRAM only accepts halfword
// stores: preserve the neighbouring byte at either odd/even edge and use
// the existing fast word fills for the interior. Polygon setup stays in ROM;
// the ARM scanline loop runs in IWRAM.
#ifndef __arm__
static void hspan_rows_pixel(volatile u16 *row,const s16 *left,s32 x,s32 slope,s32 rows,u32 pair,s32 rotate){
    for(s32 i=0;i<rows;i++,row+=SCREEN_W/2,x+=slope){
        s32 a=left[i],b=x>>SUB;
        if(a>b){s32 t=a;a=b;b=t;}
        if(a<0)a=0;if(b>=SCREEN_W)b=SCREEN_W-1;
        if(a<=b){
            if(a&1){row[a>>1]=(row[a>>1]&255)|(pair&0xff00);a++;}
            if(!(b&1)){row[b>>1]=(row[b>>1]&0xff00)|(pair&255);b--;}
            if(a<=b)hspan(row+(a>>1),((b-a)>>1)+1,pair);
        }
        if(rotate)pair=(pair>>8)|(pair<<24);
    }
}
#endif
static __attribute__((noinline)) void fill_poly_remaster(const s16 *sx,const s16 *sy,s32 n,u32 color){
    for(s32 i=0,j=n-1;i<n;j=i++){
        s32 y0=sy[i],y1=sy[j];
        if(y0>=y1 || y0>=SCREEN_H || y1<=0)continue;
        s32 step=edge_slope(sx[j]-sx[i],y1-y0);
        s32 y=y0<0?0:y0,end=y1>SCREEN_H?SCREEN_H:y1;
        s32 x=sx[i]*(1<<SUB)+step*(y-y0);s16 *l=&lbuf[y];
        for(;y<end;y++,x+=step)*l++=x>>SUB;
    }
    u32 pair=raster_pair(color);s32 rotate=r_dither_mode==2 && (pair&255)!=((pair>>8)&255);
    for(s32 i=0,j=n-1;i<n;j=i++){
        s32 y0=sy[j],y1=sy[i];
        if(y0>=y1 || y0>=SCREEN_H || y1<=0)continue;
        s32 step=edge_slope(sx[i]-sx[j],y1-y0);
        s32 y=y0<0?0:y0,end=y1>SCREEN_H?SCREEN_H:y1;
        s32 x=sx[j]*(1<<SUB)+step*(y-y0);
        u32 first=(rotate&&(y&1))?((pair>>8)|(pair<<24)):pair;
        hspan_rows_pixel(target+y*(SCREEN_W/2),lbuf+y,x,step,end-y,first,rotate);
    }
}
#endif
IWRAM_CODE static void fill_poly(const s16 *sx, const s16 *sy, s32 n, u32 color)
{
    if(half_lines){fill_poly_half(sx,sy,n,color);return;}
#ifdef WITH_PRESENTATION
    if(r_graphics_style==3){fill_poly_remaster(sx,sy,n,color);return;}
#endif
    for (s32 i = 0, j = n - 1; i < n; j = i++) {
        // Edge from vertex j up to vertex i.
        s32 y0 = sy[i], y1 = sy[j];
        if (y0 >= y1 || y0 >= SCREEN_H || y1 <= 0) continue;
        s32 s = edge_slope(sx[j] - sx[i], y1 - y0);
        s32 y = y0 < 0 ? 0 : y0, yend = y1 > SCREEN_H ? SCREEN_H : y1;
        s32 x = sx[i] * (1 << SUB) + s * (y - y0);
        s16 *l = &lbuf[y];
        for (; y < yend; y++, x += s) *l++ = x >> SUB;
    }

    u32 pair = raster_pair(color);
    for (s32 i = 0, j = n - 1; i < n; j = i++) {
        // Edge from vertex j down to vertex i.
        s32 y0 = sy[j], y1 = sy[i];
        if (y0 >= y1 || y0 >= SCREEN_H || y1 <= 0) continue;
        s32 s = edge_slope(sx[i] - sx[j], y1 - y0);
        s32 y = y0 < 0 ? 0 : y0, yend = y1 > SCREEN_H ? SCREEN_H : y1;
        s32 x = sx[j] * (1 << SUB) + s * (y - y0);
        const s16 *l = &lbuf[y];
        volatile u16 *row = target + y * (SCREEN_W / 2);
#ifdef WITH_PRESENTATION
        if(r_dither_mode==2 && (pair&255)!=((pair>>8)&255)){
#ifdef __arm__
            u32 first_pair=(y&1)?((pair>>8)|(pair<<24)):pair;
            hspan_rows_fine(row,l,x,s,yend-y,first_pair);
#else
            fine_spans(row,l,x,s,y,yend,pair);
#endif
            continue;
        }
#endif
#ifdef __arm__
        if(yend-y==1){
            s32 a=*l,b=x>>SUB;
            if(a>b){s32 t=a;a=b;b=t;}
            if(a<0)a=0;if(b>=SCREEN_W)b=SCREEN_W-1;
            a>>=1;b=(b>>1)+1;
            s32 count=b-a;
            if(count==1)row[a]=(u16)pair;
            else if(count==2){row[a]=(u16)pair;row[a+1]=(u16)pair;}
            else if(count>0)hspan(row+a,count,pair);
        }else if(y<yend)hspan_rows(row,l,x,s,yend-y,pair);
#else
        for (; y < yend; y++, x += s, row += SCREEN_W / 2) {
            s32 a = *l++, b = x >> SUB;
            if (a > b) { s32 t = a; a = b; b = t; }
            if (a < 0) a = 0;
            if (b >= SCREEN_W) b = SCREEN_W - 1;
            a >>= 1;
            b = (b >> 1) + 1;
            // Most distant source faces cover just one or two pixel pairs.
            // Avoid the assembly call/setup for those very short spans.
            s32 count=b-a;
            if(count==1)row[a]=(u16)pair;
            else if(count==2){row[a]=(u16)pair;row[a+1]=(u16)pair;}
            else if(count>0)hspan(row+a,count,pair);
        }
#endif
    }
}

// Clip a camera-space polygon against the near plane, project it and
// reject it when it is off screen or (with cull) facing away.
// Returns the vertex count written to sx/sy, 0 when nothing is visible.
// Always traverse a crossing edge from behind to in front. The same
// shared edge must produce the same intersection in both winding orders.
// Divide the original coordinate delta, not a separately quantized Q12 t.
static s32 near_component(s32 a,s32 b,s32 t,s32 dz){
    s32 delta=b-a;
    if(delta>=-32767 && delta<=32767 && t<=65535)return a+delta*t/dz;
    return a+(s32)((long long)delta*t/dz);
}
static __attribute__((noinline)) Vec3 near_intersection(const Vec3 *a,const Vec3 *b){
    if(a->z>b->z){const Vec3 *tmp=a;a=b;b=tmp;}
    s32 t=NEAR-a->z,dz=b->z-a->z;
    return (Vec3){near_component(a->x,b->x,t,dz),near_component(a->y,b->y,t,dz),NEAR};
}
// Convex input has at most n+1 vertices after a single plane clip. In
// particular the original six-point shadow can require seven slots.
static __attribute__((noinline)) s32 clip_near(const Vec3 *v,s32 n,Vec3 *out){
    s32 m=0;
    for(s32 i=0;i<n;i++){
        const Vec3 *a=v+i,*b=v+(i+1==n?0:i+1);
        if(a->z>=NEAR){if(m>=MAXV+1)return 0;out[m++]=*a;}
        if((a->z<NEAR && b->z>NEAR)||(b->z<NEAR && a->z>NEAR)){
            if(m>=MAXV+1)return 0;
            out[m++]=near_intersection(a,b);
        }
    }
    return m;
}
IWRAM_CODE static s32 project_poly(const Vec3 *v, s32 n, s16 *sx, s16 *sy, s32 cull)
{
    Vec3 clip[MAXV+1];
    const Vec3 *p = v;
    s32 m = n, behind = 0;
    if(n<3 || n>MAXV)return 0;
    for (s32 i = 0; i < n; i++) behind |= v[i].z < NEAR;
    if (behind) {
        m=clip_near(v,n,clip);
        if (m < 3) return 0;
        p = clip;
    }

    u32 left = 1, right = 1, top = 1, bottom = 1;
    for (s32 i = 0; i < m; i++) {
        s32 z = p[i].z, x, y;
        if (z < RECIPS) {
            s32 r = recip[z];
            x = SCREEN_W / 2 + ((p[i].x * r) >> 12);
            y = SCREEN_H / 2 - ((p[i].y * r) >> 12);
        } else {
            x = SCREEN_W / 2 + (p[i].x * FOCAL) / z;
            y = SCREEN_H / 2 - (p[i].y * FOCAL) / z;
        }
        if (x < -LIMIT) x = -LIMIT; else if (x > LIMIT) x = LIMIT;
        if (y < -LIMIT) y = -LIMIT; else if (y > LIMIT) y = LIMIT;
        sx[i] = x;
        sy[i] = y;
        left   &= x < 0;
        right  &= x >= SCREEN_W;
        top    &= y < 0;
        bottom &= y >= SCREEN_H;
    }
    if (left | right | top | bottom) return 0;

    if (cull) {
        long long area = 0;
        for (s32 i = 0; i < m; i++) {
            s32 j = (i + 1 == m) ? 0 : i + 1;
            area += (long long)sx[i] * sy[j] - (long long)sx[j] * sy[i];
        }
        if (area <= 0) return 0;
    }
    return m;
}

// Cheap tests in camera space, before any projection work.
// The view is 120 / FOCAL = 0.8 wide and 80 / FOCAL = 0.53 tall per unit of depth.
static inline __attribute__((always_inline)) s32 in_view(const Vec3 *v, s32 n)
{
    u32 left = 1, right = 1, top = 1, bottom = 1;
    for (s32 i = 0; i < n; i++) {
        s32 bound = r_frustum_bound_depth(v[i].z);
        s32 x5 = v[i].x * 5, z4 = bound * 4, y15 = v[i].y * 15, z8 = bound * 8;
        right  &= x5 > z4;
        left   &= -x5 > z4;
        top    &= y15 > z8;
        bottom &= -y15 > z8;
    }
    return !(left | right | top | bottom);
}

IWRAM_CODE void r_ground_cam(const Vec3 *cv, s32 n, u8 color)
{
    s32 near = 0, sum = 0, nearest=32767;
    for (s32 i = 0; i < n; i++) {
        near += cv[i].z < NEAR;
        sum += cv[i].z;
        if(cv[i].z<nearest)nearest=cv[i].z;
    }
    if (near == n || (rd_native_color(color)?nearest>r_far:sum>r_far*n) || !in_view(cv, n)) return;
    s16 sx[MAXV+1], sy[MAXV+1];
    s32 m = project_poly(cv, n, sx, sy, 0);
    if (m) fill_poly(sx, sy, m, fog(color, sum / n));
}

// Keep the hot scanline and indexed-face routines in IWRAM. The outer
// world-to-camera wrapper can reside in ROM without relaxing RAM guards.
#ifdef WITH_PRESENTATION
__attribute__((noinline)) void r_ground(const Vec3 *v, s32 n, u8 color)
#else
IWRAM_CODE void r_ground(const Vec3 *v, s32 n, u8 color)
#endif
{
    Vec3 cv[MAXV];
    for (s32 i = 0; i < n; i++) to_camera(v[i].x, v[i].y, v[i].z, &cv[i]);
    r_ground_cam(cv, n, color);
}

IWRAM_CODE void r_xform(s32 x, s32 y, s32 z, Vec3 *out) { to_camera(x, y, z, out); }

#if defined(WITH_RD_SCALE_PRECISION) || defined(WITH_VRD_NATIVE_SCALE)
// Near source objects fit a signed 32-bit product sum. Use the wide path
// only for unusually distant input; avoid signed overflow on full maps.
static inline s32 rd_camera_dot(s32 a,s32 b,s32 c,s32 d){
    if(a>=-65535 && a<=65535 && c>=-65535 && c<=65535)
        return (a*b+c*d+8192)>>14;
    return (s32)(((long long)a*b+(long long)c*d+8192)>>14);
}
void r_xform_q4(s32 x,s32 y,s32 z,Vec3 *out){
    s32 dx=x-cam_x*16,dy=y-cam_y*16,dz=z-cam_z*16;
    s32 z1=rd_camera_dot(dx,cy_sin,dz,cy_cos);
    out->x=rd_camera_dot(dx,cy_cos,dz,-cy_sin);
    out->y=rd_camera_dot(dy,cp_cos,z1,cp_sin);
    out->z=rd_camera_dot(z1,cp_cos,dy,-cp_sin);
    if(r_camera_roll)bank_view(out);
}
#endif

IWRAM_CODE void r_xform_dir(s32 dx, s32 dy, s32 dz, Vec3 *out)
{
    s32 x1 = (dx * cy_cos - dz * cy_sin) >> 14;
    s32 z1 = (dx * cy_sin + dz * cy_cos) >> 14;
    out->x = x1;
    out->y = (dy * cp_cos + z1 * cp_sin) >> 14;
    out->z = (z1 * cp_cos - dy * cp_sin) >> 14;
    if(r_camera_roll)bank_view(out);
}

// A face listed clockwise from outside faces away from the eye (at the
// origin) when its first vertex is on the inner side of its plane.
static inline __attribute__((always_inline)) s32 facing_away(const Vec3 *v)
{
    s32 ax = v[1].x - v[0].x, ay = v[1].y - v[0].y, az = v[1].z - v[0].z;
    s32 bx = v[2].x - v[0].x, by = v[2].y - v[0].y, bz = v[2].z - v[0].z;
    s32 nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
    long long d = (long long)nx * v[0].x + (long long)ny * v[0].y + (long long)nz * v[0].z;
    return d >= 0;
}

static inline __attribute__((always_inline)) s32 insert_face(Face *f,s32 key,s32 forced)
{
    if (forced >= 0) key = forced;
    if (key < 0) key = 0;
    f->key = key;
    s32 b = key >> 3;
    if (b >= BUCKETS) b = BUCKETS - 1;
    s16 *link = &heads[b];
    while (*link >= 0 && faces[*link].key > key) link = &faces[*link].next;
    f->next = *link;
    *link = face_count++;
    return key;
}

// Keep the existing compact six-slot face records and RAM budget. A
// clipped hexagon is rare; split its seven projected points into two
// convex pieces at the same painter depth. Reserve both slots atomically.
static __attribute__((noinline)) s32 queue_clipped_hex(const Vec3 *cv,u8 color,s32 avg,s32 key,s32 forced){
    s16 x[MAXV+1],y[MAXV+1];s32 m=project_poly(cv,6,x,y,0);
    if(!m || (m>MAXV && face_count+1>=MAX_FACES))return -1;
    Face *f=&faces[face_count];s32 first=m>MAXV?MAXV:m;
    for(s32 i=0;i<first;i++){f->x[i]=x[i];f->y[i]=y[i];}
    f->n=first;f->color=fog(color,avg);
    s32 result=insert_face(f,key,forced);
    if(m>MAXV){
        f=&faces[face_count];f->x[0]=x[0];f->y[0]=y[0];
        f->x[1]=x[MAXV-1];f->y[1]=y[MAXV-1];
        f->x[2]=x[MAXV];f->y[2]=y[MAXV];f->n=3;f->color=fog(color,avg);
        insert_face(f,key,forced);
    }
    return result;
}

// Queues a face; returns its sort key, or -1 when it isn't drawn.
// A key of 0 or more passed in `forced` is used instead of the computed one.
IWRAM_CODE static s32 queue_cam_face(const Vec3 *cv, s32 n, u32 color, u32 flags, s32 forced)
{
    if (face_count >= MAX_FACES) return -1;
    s32 sum = 0, near = 0, far = -32768;
#ifdef WITH_VRD_SH2_SCENE
    s32 source_mode=(flags>>8)&14, nearest=32767;
#endif
    for (s32 i = 0; i < n; i++) {
        s32 z = cv[i].z;
        sum += z;
        near += z < NEAR;
        if (z > far) far = z;
#ifdef WITH_VRD_SH2_SCENE
        if(z<nearest)nearest=z;
#endif
    }
    if (near == n || !in_view(cv, n)) return -1;
    static const u16 inv_n[MAXV + 1] = { 0, 0, 0, 0x5556, 0x4000, 0x3334, 0x2AAB };
    s32 avg = (sum * inv_n[n]) >> 16;
    // The collision ribbon is terrain, not an object centred at its
    // mean depth. Keep a visible near portion in the wide-view modes.
    if (avg > r_far) {
#ifdef WITH_VRD_SH2_SCENE
        if(!(flags&RF_SURFACE) || (!rd_native_color(color) && r_far<960) || nearest>r_far)return -1;
#else
        return -1;
#endif
    }
    if (!(flags & RF_TWO_SIDED) && facing_away(cv)) return -1;
    // Drivable surfaces sort by their farthest point so things on them draw
    // on top; decals (shadows) sort just in front of the surface below.
    s32 key = (flags & RF_SURFACE) ? far + 8 : (flags & RF_DECAL) ? far + 4 : avg;
#ifdef WITH_VRD_SH2_SCENE
    // Original mesh depth policy uses the extrema we already collected.
    // This removes the separate vertex scan in r_source_face_cam.
    if(source_mode==2)key=nearest;
    else if(source_mode==4)key=far;
    else if(source_mode==6)key=far+192;
    else if(source_mode==8)key=far+128;
    else if(source_mode==10)key=far+288;
    else if(source_mode)key=0;
#endif
    if(n==MAXV && near)return queue_clipped_hex(cv,color,avg,key,forced);
    Face *f = &faces[face_count];
    s32 m = project_poly(cv,n,f->x,f->y,0);
    if(!m)return -1;
    f->n=m;f->color=fog(color,avg);
    return insert_face(f,key,forced);
}

IWRAM_CODE void r_face(const Vec3 *v, s32 n, u8 color, u32 flags)
{
    Vec3 cv[MAXV];
    for (s32 i = 0; i < n; i++) to_camera(v[i].x, v[i].y, v[i].z, &cv[i]);
    queue_cam_face(cv, n, color, flags, -1);
}

#ifdef WITH_RD_ROAD_PRECISION
// Match the original source scenery's Q4 camera transform and rounding.
// The masks encode the lost half-world-unit components, not new topology.
static void rd_road_prepare(const Vec3 *v,u16 residual,Vec3 *cv,s32 count){
    const s32 cx=cam_x*16,cy=cam_y*16,cz=cam_z*16;
    const s32 cc=cy_cos,cs=cy_sin,pc=cp_cos,ps=cp_sin;
    for(s32 i=0;i<count;i++,residual>>=3){
        s32 dx=v[i].x*16-(residual&1)*8-cx;
        s32 dy=v[i].y*16-((residual>>1)&1)*8-cy;
        s32 dz=v[i].z*16-((residual>>2)&1)*8-cz;
        s32 z1=rd_camera_dot(dx,cs,dz,cc);
        Vec3 q={(rd_camera_dot(dx,cc,dz,-cs)+8)>>4,
                (rd_camera_dot(dy,pc,z1,ps)+8)>>4,
                (rd_camera_dot(z1,pc,dy,-ps)+8)>>4};
        if(r_camera_roll)bank_view(&q);
        cv[i]=q;
    }
}
void r_rd_road_face(const Vec3 *v,u16 residual,u8 color){
    Vec3 cv[3];
    rd_road_prepare(v,residual,cv,3);
    queue_cam_face(cv,3,color,RF_TWO_SIDED|RF_SURFACE,-1);
}
void r_rd_road_pair(const Vec3 *v,u16 residual,u8 first_color,u8 second_color){
    Vec3 cv[4];
    rd_road_prepare(v,residual,cv,4);
    queue_cam_face(cv,3,first_color,RF_TWO_SIDED|RF_SURFACE,-1);
    cv[1]=cv[2];cv[2]=cv[3];
    queue_cam_face(cv,3,second_color,RF_TWO_SIDED|RF_SURFACE,-1);
}
#endif

#ifdef WITH_VRD_SH2_SCENE
// Source depth modes from the SH-2 polygon header. In this GBA coordinate
// system one original SH-2 world unit is eight GBA units. Keep source
// ordering offsets, source culling, and the existing clipping/fill pipeline.
void r_source_vertices_cam(const Sh2Vertex *v,Vec3 *cv,s32 count)
{
    for(s32 i=0;i<count;i++)to_camera(v[i].x,v[i].y,v[i].z,&cv[i]);
}

void r_source_face_cam(const Vec3 *cv,s32 n,u8 color,u32 header)
{
    queue_cam_face(cv,n,color,((header&16)?0:RF_TWO_SIDED)|((header&14)<<8),-1);
}
#ifdef WITH_AIRBORNE_PREVIEW
void r_air_surface_cam(const Vec3 *cv,s32 n,u8 color)
{
    queue_cam_face(cv,n,color,RF_TWO_SIDED|RF_SURFACE,-1);
}
#endif

// Shared transformed vertices are projected at most once per mesh. A face
// crossing the near plane still uses the identical general-purpose clipper.
// Cache only one mesh; no second framebuffer or persistent per-course heap.
// signed depth in high 22 bits; low 5 outcode, next 5 screen mask (31=unprojected)
SourceProjected r_source_projected[R_SOURCE_MAX_VERTICES] EWRAM_BSS __attribute__((aligned(4)));
// One shared mesh scratch buffer: protects the IWRAM call stack when
// rendering large original groups or the detailed Formula model.
Vec3 r_source_cache[R_SOURCE_MAX_VERTICES] __attribute__((aligned(4)));
static const Vec3 *source_cv;
void r_source_begin_prepared(const Vec3 *cv){source_cv=cv;}
// Static meshes need only one traversal: the transform already has the
// camera-space coordinates in registers, so emit outcodes at the same time.
IWRAM_CODE void r_source_static_prepare(const Sh2Vertex *v,Vec3 *cv,s32 count)
{
    source_cv=cv;
    const s32 cx=cam_x,cy=cam_y,cz=cam_z,cc=cy_cos,cs=cy_sin,pc=cp_cos,ps=cp_sin;
    for(s32 i=0;i<count;i++){
        s32 dx=v[i].x-cx,dy=v[i].y-cy,dz=v[i].z-cz;
        s32 z1=(dx*cs+dz*cc)>>14;
        Vec3 q={(dx*cc-dz*cs)>>14,(dy*pc+z1*ps)>>14,(z1*pc-dy*ps)>>14};
        if(r_camera_roll)bank_view(&q);
        cv[i]=q;
        r_source_projected[i].info=r_source_outcode(q.x,q.y,q.z);
    }
}
#ifdef WITH_RD_SCALE_PRECISION
// Batch the original Genesis placement residuals with identical Q4 and
// final pixel-space rounding. Camera constants load once per source mesh.
void r_rd_placed_prepare(const Sh2Vertex *v,const u8 *bits,Vec3 *cv,s32 count,s32 floor_shift){
    source_cv=cv;
    const s32 cx=cam_x*16,cy=(cam_y+floor_shift)*16,cz=cam_z*16;
    const s32 cc=cy_cos,cs=cy_sin,pc=cp_cos,ps=cp_sin;
    for(s32 i=0;i<count;i++){
        u8 b=bits[i];
        s32 dx=v[i].x*16-(b&1)*8-cx,dy=v[i].y*16-((b>>1)&1)*8-cy,dz=v[i].z*16-((b>>2)&1)*8-cz;
        s32 z1=rd_camera_dot(dx,cs,dz,cc);
        Vec3 q={(rd_camera_dot(dx,cc,dz,-cs)+8)>>4,
                (rd_camera_dot(dy,pc,z1,ps)+8)>>4,
                (rd_camera_dot(z1,pc,dy,-ps)+8)>>4};
        if(r_camera_roll)bank_view(&q);
        cv[i]=q;
        r_source_projected[i].info=r_source_outcode(q.x,q.y,q.z);
    }
}
#endif
#ifdef WITH_AIRBORNE_PREVIEW
// Q4 source positions retain both roundings of r_xform_q4. Batch the
// camera setup and calculate outcodes before the transformed vertex spills.
void r_source_q4_prepare(const Vec3 *v,Vec3 *cv,s32 count){
    source_cv=cv;
    const s32 cx=cam_x*16,cy=cam_y*16,cz=cam_z*16;
    const s32 cc=cy_cos,cs=cy_sin,pc=cp_cos,ps=cp_sin;
    for(s32 i=0;i<count;i++){
        s32 dx=v[i].x-cx,dy=v[i].y-cy,dz=v[i].z-cz;
        s32 z1=rd_camera_dot(dx,cs,dz,cc);
        Vec3 q={(rd_camera_dot(dx,cc,dz,-cs)+8)>>4,
                (rd_camera_dot(dy,pc,z1,ps)+8)>>4,
                (rd_camera_dot(z1,pc,dy,-ps)+8)>>4};
        if(r_camera_roll)bank_view(&q);
        cv[i]=q;
        r_source_projected[i].info=r_source_outcode(q.x,q.y,q.z);
    }
}
#endif
IWRAM_CODE void r_source_prepare(const Vec3 *cv,s32 count)
{
    source_cv=cv;
    for(s32 i=0;i<count;i++){
        s32 x=cv[i].x,y=cv[i].y,z=cv[i].z;
        r_source_projected[i].info=r_source_outcode(x,y,z);
    }
}
IWRAM_CODE u8 *r_source_indexed_face(const u16 *ids,s32 n,u8 color,u32 header)
{
    if(face_count>=MAX_FACES)return 0;
    // The source format only contains triangles and quads. Reject shared
    // frustum bits before reading depth, then calculate only the requested
    // sort extremum. Preserve the exact original average/culling semantics.
    s32 i0=ids[0],i1=ids[1],i2=ids[2],i3=n==4?ids[3]:i2;
    u32 o0=r_source_projected[i0].info,o1=r_source_projected[i1].info,
        o2=r_source_projected[i2].info,o3=r_source_projected[i3].info;
    if((o0&o1&o2&o3)&31)return 0;
    s32 z0=(s32)o0>>10,z1=(s32)o1>>10,z2=(s32)o2>>10,z3=(s32)o3>>10;
    s32 sum=z0+z1+z2+(n==4?z3:0);
    s32 avg=(sum*(n==3?0x5556:0x4000))>>16;
    if(avg>r_far){
        s32 world_face=(header&R_SOURCE_WORLD_FACE)&&r_far>=960;
#ifdef WITH_AIRBORNE_PREVIEW
        if(header&R_SOURCE_AIR_SURFACE)world_face=1;
#endif
        if((!world_face&&!rd_native_color(color))||(z0>r_far&&z1>r_far&&z2>r_far&&z3>r_far))return 0;
    }
    s32 near=(o0|o1|o2|o3)&16;
    s32 key=avg,mode=header&14;
    if(mode==2){key=z0<z1?z0:z1;if(z2<key)key=z2;if(z3<key)key=z3;}
    else if(mode>=4&&mode<=10){key=z0>z1?z0:z1;if(z2>key)key=z2;if(z3>key)key=z3;
        if(mode==6)key+=192;else if(mode==8)key+=128;else if(mode==10)key+=288;}
    else if(mode)key=0;
#ifdef WITH_AIRBORNE_PREVIEW
    if(header&R_SOURCE_AIR_SURFACE)key+=8;
#endif
    if(header&16){
        const Vec3 *a=&source_cv[i0],*b=&source_cv[i1],*c=&source_cv[i2];
        s32 ax=b->x-a->x,ay=b->y-a->y,az=b->z-a->z;
        s32 bx=c->x-a->x,by=c->y-a->y,bz=c->z-a->z;
        s32 nx=ay*bz-az*by,ny=az*bx-ax*bz,nz=ax*by-ay*bx;
        long long dot=(long long)nx*a->x+(long long)ny*a->y+(long long)nz*a->z;
        if(dot>=0)return 0;
    }
    Face *f=&faces[face_count];
    s32 m=n;
    if(near){
        Vec3 v[4];for(s32 i=0;i<n;i++)v[i]=source_cv[ids[i]];
        m=project_poly(v,n,f->x,f->y,0);
        if(!m)return 0;
    }else{
        u32 outside=15;
        for(s32 i=0;i<n;i++){
            s32 j=ids[i];SourceProjected *p=&r_source_projected[j];
            if((p->info&0x3e0u)==0x3e0u){
                const Vec3 *q=&source_cv[j];s32 x,y,z=q->z;
                if(z<RECIPS){s32 r=recip[z];x=120+((q->x*r)>>12);y=80-((q->y*r)>>12);}
                else{x=120+q->x*FOCAL/z;y=80-q->y*FOCAL/z;}
                if(x<-LIMIT)x=-LIMIT;else if(x>LIMIT)x=LIMIT;
                if(y<-LIMIT)y=-LIMIT;else if(y>LIMIT)y=LIMIT;
                p->x=x;p->y=y;p->info=(p->info&~0x3e0u)|(((x<0)|((x>=SCREEN_W)<<1)|((y<0)<<2)|((y>=SCREEN_H)<<3))<<5);
            }
            outside&=(p->info>>5)&15;f->x[i]=p->x;f->y[i]=p->y;
        }
        if(outside)return 0;
    }
    f->n=m;f->color=fog(color,avg);
    insert_face(f,key,-1);
    return &f->color;
}

#endif

#ifdef WITH_VRD_SH2_SCENE
#define LEGACY_MESH_CODE
#else
#define LEGACY_MESH_CODE IWRAM_CODE
#endif
// Corner index bits: bit0 = x1, bit1 = y1, bit2 = z1. Each face is listed
// clockwise as seen from outside the box.
static const u8 box_faces[5][4] = {
    { 2, 3, 1, 0 },   // front  (z0)
    { 7, 6, 4, 5 },   // back   (z1)
    { 6, 2, 0, 4 },   // left   (x0)
    { 3, 7, 5, 1 },   // right  (x1)
    { 6, 7, 3, 2 },   // top    (y1)
};
static const u8 box_shade[5] = { 1, 2, 2, 3, 0 };

LEGACY_MESH_CODE static void queue_box(const Vec3 *cv, s32 material, u32 mask)
{
    s32 behind = 0, far = 0;
    for (s32 i = 0; i < 8; i++) {
        behind += cv[i].z < NEAR;
        far    += cv[i].z > r_far;
    }
    if (behind == 8 || far == 8) return;
    for (s32 f = 0; f < 5; f++) {
        if (!(mask & (1 << f))) continue;
        Vec3 q[4];
        for (s32 k = 0; k < 4; k++) q[k] = cv[box_faces[f][k]];
        queue_cam_face(q, 4, COLOR(material, box_shade[f]), 0, -1);
    }
}

LEGACY_MESH_CODE void r_box(s32 x0, s32 y0, s32 z0, s32 x1, s32 y1, s32 z1, s32 material)
{
    Vec3 cv[8];
    for (s32 i = 0; i < 8; i++)
        to_camera(i & 1 ? x1 : x0, i & 2 ? y1 : y0, i & 4 ? z1 : z0, &cv[i]);
    // Only faces whose outside the camera is on can be visible.
    u32 mask = (cam_z < z0) | (cam_z > z1) << 1 | (cam_x < x0) << 2 |
               (cam_x > x1) << 3 | (cam_y > y1) << 4;
    queue_box(cv, material, mask);
}

LEGACY_MESH_CODE void r_box_mat(s32 px, s32 py, s32 pz, const s32 *m,
                          s32 x0, s32 y0, s32 z0, s32 x1, s32 y1, s32 z1, s32 material)
{
    Vec3 cv[8];
    for (s32 i = 0; i < 8; i++) {
        s32 lx = i & 1 ? x1 : x0, ly = i & 2 ? y1 : y0, lz = i & 4 ? z1 : z0;
        to_camera(px + ((m[0] * lx + m[3] * ly + m[6] * lz) >> 14),
                  py + ((m[1] * lx + m[4] * ly + m[7] * lz) >> 14),
                  pz + ((m[2] * lx + m[5] * ly + m[8] * lz) >> 14), &cv[i]);
    }
    queue_box(cv, material, 31);
}

LEGACY_MESH_CODE static void queue_mesh(const Vec3 *cv, const Mesh *mesh)
{
    const u8 *f = mesh->faces;
    s32 parent = -1;
    for (s32 i = 0; i < mesh->face_count; i++) {
        s32 n = f[0] & 7;
        Vec3 q[MAXV];
        for (s32 k = 0; k < n; k++) q[k] = cv[f[2 + k]];
        if (!(f[0] & MESH_DECAL))
            parent = queue_cam_face(q, n, f[1], 0, -1);
        else if (parent > 0)
            queue_cam_face(q, n, f[1], 0, parent - 1);
        f += 2 + n;
    }
}

LEGACY_MESH_CODE void r_mesh(s32 px, s32 py, s32 pz, const s32 *m, const Mesh *mesh)
{
#ifdef WITH_VRD_SH2_SCENE
    // Sequential mesh submissions can reuse the existing transform cache.
    // Avoid 576-byte stack frames in the city and nested garage menus.
    Vec3 *cv=r_source_cache;
#else
    Vec3 cv[MESH_MAX_VERTS];
#endif
    const s8 *v = mesh->verts;
    for (s32 i = 0; i < mesh->vert_count; i++, v += 3) {
        s32 lx = v[0], ly = v[1], lz = v[2];
        to_camera(px + ((m[0] * lx + m[3] * ly + m[6] * lz) >> 14),
                  py + ((m[1] * lx + m[4] * ly + m[7] * lz) >> 14),
                  pz + ((m[2] * lx + m[5] * ly + m[8] * lz) >> 14), &cv[i]);
    }
    queue_mesh(cv, mesh);
}

LEGACY_MESH_CODE void r_mesh_world(const Vec3 *v, const Mesh *mesh)
{
#ifdef WITH_VRD_SH2_SCENE
    // Sequential mesh submissions can reuse the existing transform cache.
    // Avoid 576-byte stack frames in the city and nested garage menus.
    Vec3 *cv=r_source_cache;
#else
    Vec3 cv[MESH_MAX_VERTS];
#endif
    for (s32 i = 0; i < mesh->vert_count; i++) to_camera(v[i].x, v[i].y, v[i].z, &cv[i]);
    queue_mesh(cv, mesh);
}

/* Two-vertex source commands: clip in 3D, then clip to the visible pixel
 * rectangle. Mode 4 requires 16-bit writes even for single pixels. No new
 * vertex/frame buffers and no IWRAM allocation. */
#ifdef WITH_RD_MODELS
static s32 line_code(s32 x,s32 y){return (x<0?1:x>=SCREEN_W?2:0)|(y<0?4:y>=SCREEN_H?8:0);}
static s32 line_clip(s32 *x0,s32 *y0,s32 *x1,s32 *y1){
    for(s32 k=0;k<8;k++){
        s32 a=line_code(*x0,*y0),b=line_code(*x1,*y1);
        if(!(a|b))return 1;
        if(a&b)return 0;
        s32 code=a?a:b,x,y;
        if(code&12){y=(code&4)?0:SCREEN_H-1;x=*x0+(s32)((long long)(*x1-*x0)*(y-*y0)/(*y1-*y0));}
        else{x=(code&1)?0:SCREEN_W-1;y=*y0+(s32)((long long)(*y1-*y0)*(x-*x0)/(*x1-*x0));}
        if(a){*x0=x;*y0=y;}else{*x1=x;*y1=y;}
    }
    return 0;
}
s32 r_source_line_cam(const Vec3 *a,const Vec3 *b,u8 color){
    if(face_count>=MAX_FACES || (a->z<NEAR && b->z<NEAR) || (a->z>r_far && b->z>r_far))return 0;
    Vec3 p=*a,q=*b;
    if(p.z<NEAR || q.z<NEAR){
        Vec3 *v=p.z<NEAR?&p:&q,*w=p.z<NEAR?&q:&p;
        *v=near_intersection(v,w);
    }
    s32 x0=120+p.x*FOCAL/p.z,y0=80-p.y*FOCAL/p.z,x1=120+q.x*FOCAL/q.z,y1=80-q.y*FOCAL/q.z;
    if(!line_clip(&x0,&y0,&x1,&y1))return 0;
    Face *f=&faces[face_count];f->x[0]=x0;f->x[1]=x1;f->y[0]=y0;f->y[1]=y1;f->n=2;
    s32 depth=(p.z+q.z)/2;f->color=fog(color,depth);insert_face(f,depth>1?depth-1:0,-1);return 1;
}
static __attribute__((noinline)) void draw_source_line(const Face *f){
    s32 x=f->x[0],y=f->y[0],x1=f->x[1],y1=f->y[1],dx=x1-x,dy=y1-y;
    s32 sx=dx<0?-1:1,sy=dy<0?-1:1;dx=dx<0?-dx:dx;dy=dy<0?-dy:dy;
    s32 err=dx-dy;
#ifdef WITH_PRESENTATION
    u32 line_pair=raster_pair(f->color);
#endif
    for(;;){
        if(!half_lines || !(y&1)){
            volatile u16 *p=target+(half_lines?y>>1:y)*(SCREEN_W/2)+(x>>1);
            u32 color=f->color;
#ifdef WITH_PRESENTATION
            color=(line_pair>>(((x^(r_dither_mode==2?y:0))&1)*8))&255;
#elif defined(WITH_RD_SCENE_RUNTIME)
            if(rd_native_color(color))color=(rd_material_pair[color-104]>>((x&1)*8))&255;
#endif
            u16 old=*p;*p=(x&1)?((old&255)|(color<<8)):((old&0xff00)|color);
        }
        if(x==x1&&y==y1)break;
        s32 e=err*2;if(e> -dy){err-=dy;x+=sx;}if(e<dx){err+=dx;y+=sy;}
    }
}
#endif

IWRAM_CODE void r_flush(void)
{
    for(s32 b=BUCKETS/2-1;b>=0;b--){
        u32 pair=bucket_heads.packed[b];
        if(pair==0xffffffffu)continue;
        // GBA is little endian: high half is the farther bucket.
        for(s32 phase=1;phase>=0;phase--)
        for(s32 i=phase?(s32)pair>>16:(s16)pair;i>=0;i=faces[i].next){
            const Face *f = &faces[i];
#ifdef WITH_RD_MODELS
            if(f->n==2){draw_source_line(f);continue;}
#endif
            fill_poly(f->x, f->y, f->n, f->color);
        }
    }
#ifdef __arm__
    // Set presentation mode only when a complete scene has been rendered.
    r_half_pending=half_lines;
#else
    if(half_lines){
        // Test harness presents a full-size equivalent of the affine display.
        for(s32 y=SCREEN_H/2-1;y>=0;y--){
            volatile u16 *src=target+y*(SCREEN_W/2), *dst=target+y*SCREEN_W;
            for(s32 x=0;x<SCREEN_W/2;x++)dst[x+SCREEN_W/2]=src[x];
            for(s32 x=0;x<SCREEN_W/2;x++)dst[x]=src[x];
        }
    }
#endif
}
