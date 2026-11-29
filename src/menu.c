// Options, menus and saves. Menus are drawn straight into the Mode 4
// bitmap over a frozen copy of the last frame, so they can hold any
// amount of text (sprites run out at 128).
#include "menu.h"
#include "softbody.h"
#include "game.h"
#include "sound.h"
#ifdef WITH_SOURCE_MUSIC
#include "source_music.h"
#endif
#include "hud.h"
#include "world.h"
#include "font.h"
#include "tune.h"
#include "vr_cheats.h"
#include "rd_surface.h"
#ifdef WITH_VRD_STUNT_GARAGE
#include "track.h"
#include "vrd32x_vehicle.h"
#endif

u8 g_opt[OPT_COUNT];

// ---------------------------------------------------------------- options

typedef struct { const char *name; u8 count; const char *values[8]; } OptDef;
static const OptDef defs[OPT_COUNT] = {
    [OPT_GRAVITY]  = { "GRAVITY",      3, { "EARTH", "MOON", "JUPITER" } },
    [OPT_ENGINE]   = { "ENGINE",       3, { "STOCK", "TUNED", "ROCKET" } },
    [OPT_TYRES]    = { "TYRES",        3, { "STREET", "RACING", "ICE" } },
    [OPT_CRASHES]  = { "CRASHES",      2, { "ON", "OFF" } },
    [OPT_SPEED]    = { "GAME SPEED",   3, { "NORMAL", "TURBO", "CHILL" } },
    [OPT_SLOWMO]   = { "AIR SLOW-MO",  2, { "OFF", "ON" } },
    [OPT_TIME]     = { "TIME OF DAY",  5, { "DAY", "SUNSET", "NIGHT", "SYNTHWAVE", "GAME BOY" } },
    [OPT_PAINT]    = { "PAINT",        8, { "RED", "BLUE", "GREEN", "GOLD", "BLACK", "WHITE", "PINK", "RAINBOW" } },
    [OPT_SHAKE]    = { "CAMERA SHAKE", 2, { "ON", "OFF" } },
    [OPT_UNITS]    = { "SPEED UNITS",  2, { "MPH", "KMH" } },
    [OPT_GHOST]    = { "GHOST CAR",    2, { "ON", "OFF" } },
    [OPT_HUD]      = { "HUD",          3, { "FULL", "CLEAN", "FULL + FPS" } },
    [OPT_SOUND]    = { "SOUND",        3, { "ON", "NO ENGINE", "OFF" } },
    [OPT_AUTOSAVE] = { "AUTOSAVE",     2, { "ON", "OFF" } },
    [OPT_PHYSICS]  = { "HANDLING",     4, { "SOFT-BODY", "ARCADE", "HARD STYLE", "RACE STYLE" } },
#ifdef WITH_RD_CLASSIC
    [OPT_MOTION]   = { "MOTION ENGINE",  3, { "ORIGINAL", "NEWTON", "RD CLASSIC" } },
#else
    [OPT_MOTION]   = { "MOTION ENGINE",  2, { "ORIGINAL", "NEWTON" } },
#endif
#ifdef WITH_RD_SOURCE
    [OPT_LOOP_AID] = { "RD LOOP AID", 2, { "ON", "OFF" } },
#endif
#ifdef WITH_VRD_PIT_START
    [OPT_VR_START] = { "VR START", 2, { "GRID", "PIT INTRO" } },
#endif
    [OPT_RENDER_RANGE] = { "3D VIEW RANGE", 6, { "FULL", "BALANCED", "FAST", "TURBO", "FAST WIDE", "MAX FPS" } },
#ifdef WITH_PRESENTATION
    [OPT_GRAPHICS] = { "3D ENGINE", 4, { "SOURCE FAST", "GENESIS FPS", "AUTO HD", "REMASTER" } },
    [OPT_DITHER] = { "SHADING", 3, { "SOURCE", "SMOOTH", "FINE DOTS" } },
    [OPT_REPLAY] = { "REPLAY", 4, { "MANUAL", "HD ARCADE", "RD GENESIS", "OFF" } },
    [OPT_AIR_ASSIST] = { "FLIGHT ASSIST", 2, { "GUIDED", "RAW" } },
#endif
};
// Keep persistent option IDs unchanged; organize only their presentation.
#define OPT_LAB 255
static const u8 opt_drive[]={OPT_LAB,OPT_MOTION,OPT_PHYSICS,
#ifdef WITH_RD_SOURCE
    OPT_LOOP_AID,
#endif
    OPT_GRAVITY,OPT_ENGINE,OPT_TYRES,OPT_CRASHES,OPT_SPEED,OPT_SLOWMO,
#ifdef WITH_PRESENTATION
    OPT_AIR_ASSIST,
#endif
};
static const u8 opt_display[]={
#ifdef WITH_PRESENTATION
    OPT_GRAPHICS,OPT_DITHER,
#endif
    OPT_RENDER_RANGE,OPT_TIME,OPT_PAINT,OPT_SHAKE,OPT_UNITS,OPT_HUD};
static const u8 opt_race[]={
#ifdef WITH_PRESENTATION
    OPT_REPLAY,
#endif
#ifdef WITH_VRD_PIT_START
    OPT_VR_START,
#endif
    OPT_GHOST};
static const u8 opt_system[]={OPT_SOUND,OPT_AUTOSAVE};
static const struct {const char *name; const u8 *rows; u8 n;} opt_tabs[]={
    {"DRIVE",opt_drive,sizeof(opt_drive)}, {"VIDEO",opt_display,sizeof(opt_display)},
    {"RACE",opt_race,sizeof(opt_race)}, {"SYSTEM",opt_system,sizeof(opt_system)}};

static const u16 paints[7] = {
    RGB15(31, 5, 3), RGB15(4, 10, 31), RGB15(4, 26, 6), RGB15(31, 24, 4),
    RGB15(6, 6, 7), RGB15(30, 30, 30), RGB15(31, 10, 22),
};

u16 paint_color(s32 frame)
{
    if (g_opt[OPT_PAINT] != PAINT_RAINBOW) return paints[g_opt[OPT_PAINT]];
    // Hue wheel: six ramps between the primaries.
    s32 h = (frame * 3) % 192, seg = h / 32, t = h % 32, d = 31 - t;
    s32 r = 0, g = 0, b = 0;
    switch (seg) {
    case 0: r = 31; g = t; break;
    case 1: r = d; g = 31; break;
    case 2: g = 31; b = t; break;
    case 3: g = d; b = 31; break;
    case 4: b = 31; r = t; break;
    default: b = d; r = 31; break;
    }
    return RGB15(r, g, b);
}

void options_apply(void)
{
    static const s16 grav[3] = { 35, 13, 54 }, grip[3] = { 38, 56, 13 };
    static const s32 power[3] = { 28000, 40000, 64000 };     // past s16: TUNED and ROCKET wrapped negative
    car_g = grav[g_opt[OPT_GRAVITY]];
    car_power = power[g_opt[OPT_ENGINE]];
    car_grip = grip[g_opt[OPT_TYRES]];
    car_crashes = g_opt[OPT_CRASHES] == 0;
    // Existing option slot 14 is preserved in SRAM; only its allowed values
    // expand. Original physics remain exactly as before for values 0 and 1.
    car_physics_profile = g_opt[OPT_PHYSICS];
    car_softbody = car_physics_profile == CAR_PHYS_SOFT_BODY || rd_slot()>=0;
    // Reuse opt[15], formerly reserved in the existing 16-byte NTR2 save.
    car_motion_profile = g_opt[OPT_MOTION];
#ifdef WITH_RD_SOURCE
    rd_loop_aid = g_opt[OPT_LOOP_AID]==0;
#endif
#ifdef WITH_RD_CLASSIC
    // Classic uses the same physical chassis/contacts, not an arcade rail.
    if(car_motion_profile==CAR_MOTION_RD_CLASSIC)car_softbody=1;
#endif
#ifdef WITH_VRD_NATIVE_SCALE
    // Geometry scale is a property of the source course, not the solver.
    vrd32x_set_native_scale(1);
#endif
    tune_apply();                      // the physics lab's sliders on top of the presets
#ifdef WITH_GENESIS_CHEATS
    if(vr_cheat_run.response){
        car_power=vr_cheat_response(car_power,192000);
        tn.a0=vr_cheat_response(tn.a0,48);
        tn.brake=vr_cheat_response(tn.brake,93);
        tn.v0=tn.a0?car_power/tn.a0:0;
    }
#endif
    g_units_kmh = g_opt[OPT_UNITS];
#ifdef WITH_PRESENTATION
    r_style_set(g_opt[OPT_GRAPHICS],g_opt[OPT_DITHER]);
#endif
    r_init_palette(g_opt[OPT_TIME], paint_color(0));
#ifdef WITH_VRD_STUNT_GARAGE
    if(!g_track)r_stunt_vehicle_palette(g_stunt_vehicle);
#endif
    sound_mode(g_opt[OPT_SOUND]);
}

// ---------------------------------------------------------------- bitmap drawing

#define C_YELLOW COLOR(M_HUD, 0)
#define C_WHITE  COLOR(M_HUD, 1)
#define C_GREY   COLOR(M_HUD, 2)
#define C_CYAN   COLOR(M_HUD, 3)
#define C_PANEL  COLOR(M_HUD_BG, 0)
#define C_HILITE COLOR(M_HUD_BG, 1)
#define C_INK    COLOR(M_HUD_BG, 2)
#define C_RED    COLOR(M_HUD_BG, 3)

static u16 frozen[SCREEN_W * SCREEN_H / 2] EWRAM_BSS;
static volatile u16 *page;

static void dma_copy32(volatile void *dst, const void *src, u32 words)
{
    *(volatile u32 *)0x040000D4 = (u32)src;
    *(volatile u32 *)0x040000D8 = (u32)dst;
    *(volatile u32 *)0x040000DC = 0x84000000 | words;
}

void menu_freeze(void)
{
    // The page just presented is the front one.
    volatile u16 *front = back_page() == VRAM_PAGE0 ? VRAM_PAGE1 : VRAM_PAGE0;
    if(g_present_half){
        for(s32 y=0;y<SCREEN_H/2;y++){
            const void *row=(const void *)(front+y*(SCREEN_W/2));
            dma_copy32(frozen+y*SCREEN_W,row,SCREEN_W/4);
            dma_copy32(frozen+y*SCREEN_W+SCREEN_W/2,row,SCREEN_W/4);
        }
    }else dma_copy32(frozen, (const void *)front, SCREEN_W * SCREEN_H / 4);
}

static void rect(s32 x0, s32 y0, s32 x1, s32 y1, u32 c)
{
    u16 pair = c | (c << 8);
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    for (s32 y = y0; y < y1; y++) {
        volatile u16 *row = page + y * (SCREEN_W / 2);
        for (s32 x = x0 >> 1; x < (x1 >> 1); x++) row[x] = pair;
    }
}

static void pixel(s32 x, s32 y, u32 c)
{
    if ((u32)x >= SCREEN_W || (u32)y >= SCREEN_H) return;
    volatile u16 *p = page + (y * SCREEN_W + x) / 2;
    *p = (x & 1) ? ((*p & 0x00FF) | (c << 8)) : ((*p & 0xFF00) | c);
}

// 5x7 text with a drop shadow; scale 1 or 2. Returns the end x.
static s32 text(s32 x, s32 y, const char *s, u32 c, s32 scale)
{
    for (; *s; s++, x += 6 * scale) {
        s32 ch = *s >= 'a' && *s <= 'z' ? *s - 32 : *s;
        if (ch < 32 || ch > 95) continue;
        const u8 *g = font[ch - 32];
        for (s32 gy = 0; gy < 7; gy++)
            for (s32 gx = 0; gx < 5; gx++) {
                if (!((g[gy] >> (4 - gx)) & 1)) continue;
                for (s32 k = 0; k < scale * scale; k++) {
                    s32 px = x + gx * scale + k % scale, py = y + gy * scale + k / scale;
                    pixel(px + 1, py + 1, C_INK);
                    pixel(px, py, c);
                }
            }
    }
    return x;
}

static s32 width(const char *s, s32 scale) { s32 n = 0; while (s[n]) n++; return n * 6 * scale; }
static void text_c(s32 y, const char *s, u32 c, s32 scale) { text((SCREEN_W - width(s, scale)) / 2, y, s, c, scale); }
static void text_r(s32 r, s32 y, const char *s, u32 c) { text(r - width(s, 1), y, s, c, 1); }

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

// Starts a menu frame: the frozen picture, a panel and a title.
static void frame_begin(const char *title, s32 rows)
{
    page = back_page();
    dma_copy32(page, frozen, SCREEN_W * SCREEN_H / 4);
    s32 h = 30 + rows * 10;
    s32 y0 = (SCREEN_H - h) / 2 - 4;
    if (y0 < 2) y0 = 2;
    rect(14, y0, 226, y0 + h + 8, C_PANEL);
    rect(14, y0, 226, y0 + 1, C_YELLOW);
    rect(14, y0 + h + 7, 226, y0 + h + 8, C_YELLOW);
    text_c(y0 + 5, title, C_YELLOW, 2);
}

static s32 menu_top(s32 rows)
{
    s32 h = 30 + rows * 10, y0 = (SCREEN_H - h) / 2 - 4;
    return (y0 < 2 ? 2 : y0) + 26;
}

static void frame_end(void)
{
    hud_begin();
    sound_menu_tick();present();
}

// Keys pressed this frame, with auto-repeat on the d-pad.
static u16 menu_keys(void)
{
    static u16 prev = 0xFFFF;
    static s32 held;
    u16 keys = ~REG_KEYINPUT & 0x3FF, pressed = keys & ~prev;
    if (keys & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT)) {
        if (++held > 12 && (held & 3) == 0) pressed |= keys & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
    } else held = 0;
    prev = keys;
    return pressed;
}

static void flush_keys(void) { menu_keys(); }

// Redraw only when something changed; otherwise just wait for the next frame.
static s32 idle(u16 k, s32 *first)
{
    if (k || *first) { *first = 0; return 0; }
    while (REG_VCOUNT >= SCREEN_H) {}
    while (REG_VCOUNT < SCREEN_H) {}
    sound_menu_tick();
#ifdef WITH_SOURCE_MUSIC
    music_tick();
#endif
    return 1;
}

// ---------------------------------------------------------------- menus

s32 menu_list(const char *title, const char *const *items, s32 n)
{
    s32 sel = 0, first = 1;
    flush_keys();
    for (;;) {
        u16 k = menu_keys();
        if (k & KEY_UP)   { sel = (sel + n - 1) % n; sound_play(SFX_BEEP); }
        if (k & KEY_DOWN) { sel = (sel + 1) % n; sound_play(SFX_BEEP); }
        if (k & (KEY_A | KEY_START)) { sound_play(SFX_CHECKPOINT); return sel; }
        if (k & KEY_B) return -1;
        if (idle(k, &first)) continue;
        frame_begin(title, n);
        s32 y = menu_top(n);
        for (s32 i = 0; i < n; i++, y += 10) {
            if (i == sel) rect(24, y - 2, 216, y + 8, C_HILITE);
            text_c(y, items[i], i == sel ? C_YELLOW : C_WHITE, 1);
        }
        frame_end();
    }
}

static void menu_tune(void);

void menu_options(void)
{
    s32 tab=0,sel=0,frame=0,first=1;
    flush_keys();
    for(;;){
        u16 k=menu_keys();
        if(k&(KEY_L|KEY_R)){tab=(tab+((k&KEY_L)?3:1))&3;sel=0;sound_play(SFX_BEEP);}
        s32 n=opt_tabs[tab].n;
        if(k&KEY_UP)sel=(sel+n-1)%n;
        if(k&KEY_DOWN)sel=(sel+1)%n;
        s32 o=opt_tabs[tab].rows[sel];
        if(k&(KEY_B|KEY_START)){if(!g_opt[OPT_AUTOSAVE])save_system();return;}
        if(o==OPT_LAB && (k&(KEY_A|KEY_RIGHT))){sound_play(SFX_CHECKPOINT);menu_tune();flush_keys();first=1;continue;}
        if(o!=OPT_LAB && (k&(KEY_LEFT|KEY_RIGHT|KEY_A))){
            s32 count=defs[o].count;g_opt[o]=(g_opt[o]+((k&KEY_LEFT)?count-1:1))%count;
            options_apply();sound_play(SFX_BEEP);
        }
        if(g_opt[OPT_PAINT]==PAINT_RAINBOW)r_set_paint(paint_color(frame));frame++;
        if(idle(k,&first))continue;
        frame_begin("OPTIONS",12);
        for(s32 i=0;i<4;i++){
            s32 x=17+i*52;if(i==tab)rect(x,24,x+50,34,C_HILITE);
            text(x+3,26,opt_tabs[i].name,i==tab?C_YELLOW:C_GREY,1);
        }
        for(s32 i=0;i<n;i++){
            s32 y=39+i*8,id=opt_tabs[tab].rows[i];
            if(i==sel)rect(18,y-1,222,y+7,C_HILITE);
            text(23,y,id==OPT_LAB?"PHYSICS LAB":defs[id].name,i==sel?C_YELLOW:C_WHITE,1);
            text_r(217,y,id==OPT_LAB?(tune_stock()?"STOCK >":"TUNED >"):defs[id].values[g_opt[id]],i==sel?C_CYAN:C_GREY);
        }
        const char *hint="L/R TABS  LEFT/RIGHT CHANGE";
#ifdef WITH_PRESENTATION
        if(o==OPT_GRAPHICS){static const char *const h[]={"SOURCE ART / FAST TIMING","RD: 5 FPS / FULL PHYSICS","ADAPTIVE DETAIL","SMOOTH + HIGH DETAIL"};hint=h[g_opt[o]];}
#endif
        if(o==OPT_MOTION)hint="MOTION / DRIVETRAIN MODEL";
        if(o==OPT_PHYSICS)hint="STEERING + TYRE RESPONSE";
        text_c(130,hint,C_CYAN,1);text_c(142,"L/R TAB   B/START DONE",C_WHITE,1);
        frame_end();
    }
}

// The physics lab: a slider a row, 10% a notch. UP/DOWN pick (the list
// scrolls), LEFT/RIGHT change, A puts the row back to 100%, SELECT all of
// them; B or START leaves and saves. Changes apply as they are made.
#define LAB_ROWS 11
#define LAB_BAR  114            // bar's left edge: 2 pixels a notch, the 100% mark at +20

static void menu_tune(void)
{
    s32 sel = 0, top = 0, first = 1, n = TUNE_COUNT;
    flush_keys();
    for (;;) {
        u16 k = menu_keys();
        s32 was = g_tune[sel], changed = 0;
        if (k & KEY_UP)   { sel = (sel + n - 1) % n; sound_play(SFX_BEEP); }
        if (k & KEY_DOWN) { sel = (sel + 1) % n; sound_play(SFX_BEEP); }
        if (k & (KEY_UP | KEY_DOWN)) was = g_tune[sel];
        if ((k & KEY_LEFT) && g_tune[sel] > tune_min(sel)) g_tune[sel]--;
        if ((k & KEY_RIGHT) && g_tune[sel] < tune_max(sel)) g_tune[sel]++;
        if (k & KEY_A) g_tune[sel] = TUNE_STOCK;
        if (k & KEY_SELECT) {
            for (s32 i = 0; i < n; i++) g_tune[i] = TUNE_STOCK;
            changed = 1;
        }
        if (g_tune[sel] != was) changed = 1;
        if (changed) { options_apply(); sound_play(SFX_BEEP); }
        if (k & (KEY_B | KEY_START)) {
            tune_save();
            sound_play(SFX_CHECKPOINT);
            return;
        }
        if (sel < top) top = sel;
        if (sel >= top + LAB_ROWS) top = sel - LAB_ROWS + 1;
        if (idle(k, &first)) continue;

        frame_begin("PHYSICS LAB", 12);
        s32 y = menu_top(12);
        char buf[8];
        for (s32 i = top; i < n && i < top + LAB_ROWS; i++, y += 10) {
            s32 on = i == sel, v = g_tune[i], stock = v == TUNE_STOCK;
            if (on) rect(18, y - 2, 216, y + 8, C_HILITE);
            text(20, y, tune_name(i), on ? C_YELLOW : C_WHITE, 1);
            // The bar: its range dark, the value filled, a mark at 100%.
            rect(LAB_BAR + tune_min(i) * 2, y + 1, LAB_BAR + tune_max(i) * 2, y + 6, C_INK);
            if (v) rect(LAB_BAR, y + 2, LAB_BAR + v * 2, y + 5, on ? C_YELLOW : stock ? C_GREY : C_CYAN);
            rect(LAB_BAR + 20, y, LAB_BAR + 22, y + 7, C_WHITE);
            put(put_num(buf, v * 10), "%");
            text_r(210, y, buf, on ? C_YELLOW : stock ? C_GREY : C_CYAN);
            if (on) {
                if (v > tune_min(i)) text(178, y, "<", C_CYAN, 1);
                if (v < tune_max(i)) text(211, y, ">", C_CYAN, 1);
            }
        }
        // Where the page is in the list.
        s32 h = (LAB_ROWS * 10 * LAB_ROWS) / n;
        s32 y0 = menu_top(12) - 2 + (top * LAB_ROWS * 10) / n;
        rect(220, menu_top(12) - 2, 222, menu_top(12) - 2 + LAB_ROWS * 10, C_INK);
        rect(220, y0, 222, y0 + h, C_GREY);
        rect(20, y - 1, 220, y, C_GREY);
        text_c(y + 2, tune_hint(sel), C_CYAN, 1);
        text_c(y + 12, "A 100%  SELECT ALL  B DONE", C_GREY, 1);
        frame_end();
    }
}

static void time_text(char *p, s32 steps)
{
    if (!steps) { put(p, "--"); return; }
    game_time_text(p, steps);
}

void menu_records(void)
{
    s32 first = 1;
    flush_keys();
    for (;;) {
        u16 k = menu_keys();
        if (k & (KEY_A | KEY_B | KEY_START)) return;
        if (idle(k, &first)) continue;
        const Records *r = &g_rec;
        char buf[24];
        frame_begin("RECORDS", 11);
        s32 y = menu_top(11);
        const char *names[11] = { "BEST LAP", "HIGH SCORE", "STUNTS", "LOOPS", "LONGEST JUMP",
                                  "MOST AIRTIME", "TOP SPEED", "CRASHES", "TIME PLAYED",
                                  "STARS", "TRICKS" };
        for (s32 i = 0; i < 11; i++, y += 10) {
            char *p = buf;
            switch (i) {
            case 0: time_text(buf, r->best_steps); break;
            case 1: put_num(p, r->high_score); break;
            case 2: put_num(p, r->stunts); break;
            case 3: put_num(p, r->loops); break;
            case 4: p = put_num(p, r->best_jump); put(p, " M"); break;
            case 5: p = put_num(p, r->best_air / 10); *p++ = '.'; p = put_num(p, r->best_air % 10); put(p, " S"); break;
            case 6:
                p = put_num(p, g_units_kmh ? r->top_mph * 16 / 10 : r->top_mph);
                put(p, g_units_kmh ? " KMH" : " MPH");
                break;
            case 7: put_num(p, r->crashes); break;
            case 9: p = put_num(p, game_stars()); p = put(p, "/"); put_num(p, STAR_COUNT); break;
            case 10: put_num(p, r->flips); break;
            case 8:
                p = put_num(p, r->play_secs / 3600); *p++ = 'H'; *p++ = ' ';
                p = put_num(p, (r->play_secs / 60) % 60); put(p, "M");
                break;
            }
            text(30, y, names[i], C_WHITE, 1);
            text_r(210, y, buf, C_CYAN);
        }
        frame_end();
    }
}

void menu_table(const char *title, const char *const *left, const char *const *right,
                const u8 *hilite, s32 n, const char *footer)
{
    s32 first = 1, frame = 0;
    flush_keys();
    for (;;) {
        u16 k = menu_keys();
        if (k & (KEY_A | KEY_B | KEY_START)) { sound_play(SFX_CHECKPOINT); return; }
        frame++;
        if (!(frame & 15)) first = 1;          // blink the highlights
        if (idle(k, &first)) continue;
        frame_begin(title, n + 1);
        s32 y = menu_top(n + 1);
        for (s32 i = 0; i < n; i++, y += 10) {
            s32 on = hilite && hilite[i];
            u32 c = on && (frame & 16) ? C_YELLOW : C_WHITE;
            text(30, y, left[i], c, 1);
            text_r(210, y, right[i], on ? C_YELLOW : C_CYAN);
        }
        text_c(y + 2, footer, C_GREY, 1);
        frame_end();
    }
}

// ---------------------------------------------------------------- cheats

// Button codes, typed on the cheat screen. Not saved: they last until power off.
enum { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_A, B_B, B_L, B_R };
static const u8 codes[4][8] = {
    { B_UP, B_UP, B_DOWN, B_DOWN, B_LEFT, B_RIGHT, B_LEFT, B_RIGHT },   // fly
    { B_B, B_A, B_B, B_A, B_UP, B_DOWN, B_B, B_A },                     // glitch launch
    { B_L, B_R, B_L, B_R, B_L, B_R, B_UP, B_UP },                       // super hop
    { B_R, B_R, B_R, B_R, B_LEFT, B_LEFT, B_A, B_A },                   // infinite nitro
};
static const char *const cheat_names[4] = { "FLY MODE", "GLITCH LAUNCH", "SUPER HOP", "INFINITE NITRO" };

static s32 *cheat_flag(s32 i)
{
    return i == 0 ? &cheat_fly : i == 1 ? &cheat_glitch : i == 2 ? &cheat_hop : &cheat_nitro;
}

void menu_cheats(void)
{
    static const u16 bits[8] = { KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_A, KEY_B, KEY_L, KEY_R };
    static const char sym[8] = { '^', 'V', '<', '>', 'A', 'B', 'L', 'R' };
    u8 typed[8] = { 255, 255, 255, 255, 255, 255, 255, 255 };
    s32 first = 1, flash = -1;
    flush_keys();
    for (;;) {
        u16 k = menu_keys();
        if (k & KEY_START) return;
        for (s32 b = 0; b < 8; b++) {
            if (!(k & bits[b])) continue;
            for (s32 i = 0; i < 7; i++) typed[i] = typed[i + 1];
            typed[7] = b;
            for (s32 c = 0; c < 4; c++) {
                s32 match = 1;
                for (s32 i = 0; i < 8; i++) match &= typed[i] == codes[c][i];
                if (!match) continue;
                *cheat_flag(c) = !*cheat_flag(c);
                flash = c;
                sound_play(*cheat_flag(c) ? SFX_BEST : SFX_FAIL);
                for (s32 i = 0; i < 8; i++) typed[i] = 255;
            }
        }
        if (idle(k, &first)) continue;
        frame_begin("CHEATS", 9);
        s32 y = menu_top(9);
        text_c(y, "TYPE A BUTTON CODE", C_WHITE, 1);
        char buf[20];
        for (s32 i = 0; i < 8; i++) { buf[i * 2] = typed[i] == 255 ? '-' : sym[typed[i]]; buf[i * 2 + 1] = ' '; }
        buf[15] = 0;
        text_c(y + 12, buf, C_CYAN, 2);
        y += 36;
        for (s32 c = 0; c < 4; c++, y += 10) {
            text(40, y, cheat_names[c], c == flash ? C_YELLOW : C_WHITE, 1);
            text_r(200, y, *cheat_flag(c) ? "ON" : "OFF", *cheat_flag(c) ? C_YELLOW : C_GREY);
        }
        text_c(y + 4, "START TO LEAVE", C_GREY, 1);
        frame_end();
    }
}

#ifdef WITH_GENESIS_CHEATS
// Enter from MODE SELECT with SELECT. Real edge presses are required for
// unlock; menu auto-repeat cannot advance the sequence.
void menu_genesis_cheats(void){
    if(!vr_cheat_unlocked){
        u16 prev=~REG_KEYINPUT&1023; s32 state=0,first=1;
        for(;;){
            u16 keys=~REG_KEYINPUT&1023,pressed=keys&~prev;prev=keys;
            if(pressed&(KEY_START|KEY_SELECT))return;
            if(pressed){state=vr_cheat_unlock_step(state,pressed);if(state==10){vr_cheat_unlocked=1;sound_play(SFX_BEST);break;}}
            if(idle(pressed,&first))continue;
            frame_begin("VR CHEATS LOCKED",7);
            s32 y=menu_top(7);char buf[24];
            text_c(y,"ENTER KONAMI CODE",C_WHITE,1);
            text_c(y+14,"UP UP DOWN DOWN",C_CYAN,1);
            text_c(y+24,"LEFT RIGHT LEFT RIGHT B A",C_CYAN,1);
            put(put_num(put(buf,"PROGRESS "),state),"/10");
            text_c(y+39,buf,C_YELLOW,1);text_c(y+56,"START / SELECT BACK",C_GREY,1);
            frame_end();
        }
    }
    s32 sel=0,first=1;flush_keys();
    for(;;){
        u16 k=menu_keys();
        if(k&(KEY_B|KEY_START|KEY_SELECT))return;
        if(k&KEY_UP)sel=(sel+VC_GROUPS)%(VC_GROUPS+1);
        if(k&KEY_DOWN)sel=(sel+1)%(VC_GROUPS+1);
        if(k&KEY_A){
            if(sel==VC_GROUPS){vr_cheat_reset();sound_play(SFX_BEEP);}
            else{
                const VrCheatGroup *g=&vr_cheat_groups[sel];const char *items[7];
                for(s32 i=0;i<g->count;i++)items[i]=g->choices[i].label;
                s32 c=menu_list(g->name,items,g->count);
                if(c>=0)vr_cheat_select(sel,c);
            }
            flush_keys();first=1;
        }
        if(idle(k,&first))continue;
        frame_begin("VR ARCADE CHEATS",12);s32 y=menu_top(12);
        for(s32 i=0;i<VC_GROUPS;i++,y+=10){
            if(i==sel)rect(24,y-2,216,y+8,C_HILITE);
            text(28,y,vr_cheat_groups[i].name,i==sel?C_YELLOW:C_WHITE,1);
            text_r(211,y,vr_cheat_selection[i]?"ON":"OFF",vr_cheat_selection[i]?C_CYAN:C_GREY);
        }
        if(sel==VC_GROUPS)rect(24,y-2,216,y+8,C_HILITE);
        text_c(y,"CLEAR ALL",sel==VC_GROUPS?C_YELLOW:C_WHITE,1);
        text_c(y+12,"VR ARCADE ONLY / NO RECORDS",C_GREY,1);
        frame_end();
    }
}
#endif

// ---------------------------------------------------------------- saves

// Battery SRAM, 32 KB, byte access only. The tag tells emulators the save type.
#define SRAM ((volatile u8 *)0x0E000000)
static const char sram_tag[] __attribute__((used, aligned(4))) = "SRAM_V113";

#define SYS_MAGIC  0x3252544E   // "NTR2": the city at its present size
#define SYS_OLD    0x3152544E   // "NTR1": the small city; options and stats still count
#define SLOT_MAGIC 0x3253544E   // "NTS2" (slots saved in the small city are gone)
#define SLOT_BASE  0x0100
#define SLOT_SIZE  0x0200
#define GHOST_BASE 0x0800
#define RANGE_MAGIC 0x31475256u
#ifdef WITH_RD_SOURCE
#define LOOP_AID_MAGIC 0x3144414Cu
#define LOOP_AID_SAVE_AT 0x7DA0u
#endif
#ifdef WITH_VRD_PIT_START
#define VR_START_MAGIC 0x31544950u
#define VR_START_SAVE_AT 0x7E80u // beyond the two alternate race record banks
void save_vr_start(void){save_blob(VR_START_MAGIC,VR_START_SAVE_AT,&g_opt[OPT_VR_START],1);}
#endif
#define RANGE_SAVE_AT 0x7D40u // separate from legacy 16-byte settings and tuning blob
#ifdef WITH_PRESENTATION
#define PRESENTATION_MAGIC 0x31524750u
#define PRESENTATION_SAVE_AT 0x7EC0u
static void presentation_load(void){
    if(!load_blob(PRESENTATION_MAGIC,PRESENTATION_SAVE_AT,g_opt+OPT_GRAPHICS,4))
        for(s32 i=OPT_GRAPHICS;i<OPT_COUNT;i++)g_opt[i]=0;
    for(s32 i=OPT_GRAPHICS;i<OPT_COUNT;i++)if(g_opt[i]>=defs[i].count)g_opt[i]=0;
}
#endif
#ifdef WITH_VRD_STUNT_GARAGE
#define STUNT_VEHICLE_MAGIC 0x31564353u
#define STUNT_VEHICLE_SAVE_AT 0x7D60u
void save_stunt_vehicle(void){save_blob(STUNT_VEHICLE_MAGIC,STUNT_VEHICLE_SAVE_AT,&g_stunt_vehicle,1);}
#ifdef WITH_VRD_RACE_GARAGE
#define RACE_VEHICLE_MAGIC 0x31564352u
#define RACE_VEHICLE_SAVE_AT 0x7D80u
void save_race_vehicle(void){save_blob(RACE_VEHICLE_MAGIC,RACE_VEHICLE_SAVE_AT,&g_vrd_race_vehicle,1);}
#endif
#endif

typedef struct {
    u32 magic;
    u8 opt[16];
    Records rec;
    s32 ghost_count;
    u32 sum;
} SysSave;

typedef struct {
    u32 magic;
    Car car;
    s32 score, play_secs;
    u32 sum;
} SlotSave;

static void sram_write(u32 at, const void *src, u32 n)
{
    const u8 *s = src;
    for (u32 i = 0; i < n; i++) SRAM[at + i] = s[i];
}

static void sram_read(u32 at, void *dst, u32 n)
{
    u8 *d = dst;
    for (u32 i = 0; i < n; i++) d[i] = SRAM[at + i];
}

static u32 checksum(const void *p, u32 n)
{
    const u8 *b = p;
    u32 s = 0x1234;
    for (u32 i = 0; i < n; i++) s = (s << 5) + s + b[i];
    return s;
}

void save_system(void)
{
    SysSave sv;
    s32 *count, max;
    void *ghost = game_ghost_data(&count, &max);
    sv.magic = SYS_MAGIC;
    for (s32 i = 0; i < 16; i++) sv.opt[i] = i < OPT_COUNT ? g_opt[i] : 0;
    sv.rec = g_rec;
    sv.ghost_count = *count;
    sv.sum = checksum(&sv, sizeof(sv) - 4);
    sram_write(GHOST_BASE, ghost, *count * 12);
    sram_write(0, &sv, sizeof(sv));
    save_blob(RANGE_MAGIC,RANGE_SAVE_AT,&g_opt[OPT_RENDER_RANGE],1);
#ifdef WITH_PRESENTATION
    save_blob(PRESENTATION_MAGIC,PRESENTATION_SAVE_AT,g_opt+OPT_GRAPHICS,4);
#endif
#ifdef WITH_VRD_PIT_START
    save_vr_start();
#endif
#ifdef WITH_RD_SOURCE
    save_blob(LOOP_AID_MAGIC,LOOP_AID_SAVE_AT,&g_opt[OPT_LOOP_AID],1);
#endif
#ifdef WITH_VRD_STUNT_GARAGE
    save_stunt_vehicle();
#ifdef WITH_VRD_RACE_GARAGE
    save_race_vehicle();
#endif
#endif
}

void save_init(void)
{
    (void)*(volatile const char *)sram_tag;
    *(volatile u16 *)0x04000204 |= 0x0003;     // SRAM wait states (8 cycles)
    tune_load();
#ifdef WITH_VRD_STUNT_GARAGE
    if(!load_blob(STUNT_VEHICLE_MAGIC,STUNT_VEHICLE_SAVE_AT,&g_stunt_vehicle,1) || g_stunt_vehicle>=STUNT_VEHICLE_COUNT)g_stunt_vehicle=STUNT_ORIGINAL;
#ifdef WITH_VRD_RACE_GARAGE
    if(!load_blob(RACE_VEHICLE_MAGIC,RACE_VEHICLE_SAVE_AT,&g_vrd_race_vehicle,1) || g_vrd_race_vehicle>=3)g_vrd_race_vehicle=0;
#endif
#endif
    SysSave sv;
    sram_read(0, &sv, sizeof(sv));
    if ((sv.magic != SYS_MAGIC && sv.magic != SYS_OLD) || sv.sum != checksum(&sv, sizeof(sv) - 4)) {
        for (s32 i = 0; i < OPT_COUNT; i++) g_opt[i] = 0;
#ifdef WITH_VRD_SH2_SCENE
        // The verified three-lap source course preset for new saves only.
        // Existing SRAM preferences and all optional profiles are unchanged.
        g_opt[OPT_PHYSICS] = CAR_PHYS_ARCADE;
#endif
#ifdef WITH_VRD_PIT_START
        // Course selection can save this preference before the first system save.
        if(!load_blob(VR_START_MAGIC,VR_START_SAVE_AT,&g_opt[OPT_VR_START],1) || g_opt[OPT_VR_START]>1)g_opt[OPT_VR_START]=0;
#endif
#ifdef WITH_PRESENTATION
        presentation_load();
#endif
        return;
    }
#ifdef WITH_PRESENTATION
    presentation_load();
#endif
    for (s32 i = 0; i < 16; i++)
        g_opt[i] = sv.opt[i] < defs[i].count ? sv.opt[i] : 0;
    if (!load_blob(RANGE_MAGIC,RANGE_SAVE_AT,&g_opt[OPT_RENDER_RANGE],1) || g_opt[OPT_RENDER_RANGE]>=6)
        g_opt[OPT_RENDER_RANGE]=0;
#ifdef WITH_RD_SOURCE
    if(!load_blob(LOOP_AID_MAGIC,LOOP_AID_SAVE_AT,&g_opt[OPT_LOOP_AID],1) || g_opt[OPT_LOOP_AID]>1)
        g_opt[OPT_LOOP_AID]=0;
#endif
#ifdef WITH_VRD_PIT_START
    if(!load_blob(VR_START_MAGIC,VR_START_SAVE_AT,&g_opt[OPT_VR_START],1) || g_opt[OPT_VR_START]>1)g_opt[OPT_VR_START]=0;
#endif
    g_rec = sv.rec;
    if (sv.magic == SYS_OLD) {
        // The Stunt Park lap, its ghost and the stars were all somewhere
        // else in the small city.
        g_rec.best_steps = 0;
        g_rec.stars = 0;
        return;
    }
    s32 *count, max;
    void *ghost = game_ghost_data(&count, &max);
    if (sv.ghost_count > 0 && sv.ghost_count * 12 <= max) {
        sram_read(GHOST_BASE, ghost, sv.ghost_count * 12);
        *count = sv.ghost_count;
    }
}

s32 save_slot(s32 slot, const Car *c, s32 score)
{
    SlotSave s;
    s.magic = SLOT_MAGIC;
    s.car = *c;
    s.score = score;
    s.play_secs = g_rec.play_secs;
    s.sum = checksum(&s, sizeof(s) - 4);
    sram_write(SLOT_BASE + slot * SLOT_SIZE, &s, sizeof(s));
    save_system();
    return 1;
}

static s32 read_slot(s32 slot, SlotSave *s)
{
    sram_read(SLOT_BASE + slot * SLOT_SIZE, s, sizeof(*s));
    return s->magic == SLOT_MAGIC && s->sum == checksum(s, sizeof(*s) - 4);
}

s32 load_slot(s32 slot, Car *c, s32 *score)
{
    SlotSave s;
    if (!read_slot(slot, &s)) return 0;
    *c = s.car;
    *score = s.score;
    return 1;
}

void save_blob(u32 magic, u32 at, const void *p, u32 n)
{
    u32 sum = checksum(p, n) ^ magic;
    sram_write(at, &magic, 4);
    sram_write(at + 4, p, n);
    sram_write(at + 4 + n, &sum, 4);
}

s32 load_blob(u32 magic, u32 at, void *p, u32 n)
{
    u32 m, sum;
    sram_read(at, &m, 4);
    if (m != magic) return 0;
    sram_read(at + 4, p, n);
    sram_read(at + 4 + n, &sum, 4);
    return sum == (checksum(p, n) ^ magic);
}

void save_erase(void)
{
    for (u32 i = 0; i < SLOT_BASE + 3 * SLOT_SIZE; i++) SRAM[i] = 0;
#ifdef WITH_PRESENTATION
    for(s32 i=OPT_GRAPHICS;i<OPT_COUNT;i++)g_opt[i]=0;
    save_blob(PRESENTATION_MAGIC,PRESENTATION_SAVE_AT,g_opt+OPT_GRAPHICS,4);
#endif
#ifdef WITH_VRD_PIT_START
    g_opt[OPT_VR_START]=0;save_vr_start();
#endif
#ifdef WITH_VRD_STUNT_GARAGE
    g_stunt_vehicle=STUNT_ORIGINAL;save_stunt_vehicle();
#ifdef WITH_VRD_RACE_GARAGE
    g_vrd_race_vehicle=0;save_race_vehicle();
#endif
#endif
}

s32 menu_slot(const char *title, s32 saving)
{
    s32 sel = 0, first = 1;
    flush_keys();
    for (;;) {
        u16 k = menu_keys();
        if (k & KEY_UP)   sel = (sel + 2) % 3;
        if (k & KEY_DOWN) sel = (sel + 1) % 3;
        if (k & KEY_B) return -1;
        if (!(k & (KEY_A | KEY_START)) && idle(k, &first)) continue;
        SlotSave s[3];
        s32 ok[3];
        for (s32 i = 0; i < 3; i++) ok[i] = read_slot(i, &s[i]);
        if (k & (KEY_A | KEY_START)) {
            if (saving || ok[sel]) return sel;
            sound_play(SFX_FAIL);
        }
        frame_begin(title, 7);
        s32 y = menu_top(7);
        for (s32 i = 0; i < 3; i++, y += 22) {
            char buf[32], *p;
            if (i == sel) rect(22, y - 3, 218, y + 18, C_HILITE);
            p = put(buf, "SLOT ");
            put_num(p, i + 1);
            text(30, y, buf, i == sel ? C_YELLOW : C_WHITE, 1);
            if (!ok[i]) { text(30, y + 9, "EMPTY", C_GREY, 1); continue; }
            s32 x = s[i].car.x >> 8, z = s[i].car.z >> 8;
            text_r(210, y, park_contains(x, z, 0) ? "STUNT PARK" : "CITY", C_CYAN);
            p = put(buf, "SCORE ");
            put_num(p, s[i].score);
            text(30, y + 9, buf, C_GREY, 1);
            p = put_num(buf, s[i].play_secs / 60);
            put(p, " MIN PLAYED");
            text_r(210, y + 9, buf, C_GREY);
        }
        text_c(y + 2, saving ? "A SAVE   B BACK" : "A LOAD   B BACK", C_GREY, 1);
        frame_end();
    }
}

#ifdef WITH_SOURCE_MUSIC
void menu_music(void){
    s32 sel=music_selected(),first=1;flush_keys();
    for(;;){
        u16 k=menu_keys();
        if(k&(KEY_LEFT|KEY_UP))sel=(sel+music_count()-1)%music_count();
        if(k&(KEY_RIGHT|KEY_DOWN))sel=(sel+1)%music_count();
        if((k&(KEY_LEFT|KEY_RIGHT|KEY_UP|KEY_DOWN))&&!music_auto_enabled())music_select(sel);
        if(k&KEY_R){music_set_auto(!music_auto_enabled());if(!music_auto_enabled())music_select(sel);}
        if(k&KEY_A){if(music_auto_enabled()){music_set_auto(0);music_play(sel);}else if(music_active())music_stop();else music_play(sel);}
        if(k&KEY_SELECT){music_set_auto(0);music_stop();}
        if(k&KEY_L){music_next_menu_source();if(music_auto_enabled())sel=music_selected();}
        if(k&(KEY_B|KEY_START))return;
        if(idle(k,&first))continue;
        frame_begin("MUSIC LIBRARY",10);
        s32 y=menu_top(10);char cue[]="CUE ID: 00";const char *hex="0123456789ABCDEF";s32 id=music_cue(sel);cue[8]=hex[(id>>4)&15];cue[9]=hex[id&15];
        text_c(y,music_platform(id),C_WHITE,1);
        text_c(y+12,music_name(sel),C_YELLOW,2);
        text_c(y+32,cue,C_GREY,1);
        text_c(y+43,music_auto_enabled()?"AUTO - SOURCE EVENTS":music_active()?"PLAYING - LOOP":"STOPPED",C_CYAN,1);
        text_c(y+54,"R AUTO/MANUAL  L MENU SOURCE",C_GREY,1);
        text_c(y+66,"LEFT / RIGHT  CUE",C_WHITE,1);
        text_c(y+78,"A PLAY / STOP   SELECT STOP",C_WHITE,1);
        text_c(y+90,music_platform(music_menu_cue()),C_CYAN,1);
        frame_end();
    }
}
#endif
