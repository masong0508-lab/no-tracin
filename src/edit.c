// The map editor. A cursor on the city seen from above: the d-pad moves it,
// A places the item shown at the top (or picks up the one under the
// cursor), B deletes, L/R change the item, SELECT turns it, START opens the
// menu (test drive, size, zoom, save, load). Everything placed is kept as a
// short list of packed words; the world features and props are rebuilt
// from the list whenever it changes.
#include "edit.h"
#include "world.h"
#include "props.h"
#include "game.h"
#include "menu.h"
#include "hud.h"
#include "sound.h"
#include "track.h"

#define EDIT_MAX 100        // items in a map
#define GRID     20         // items sit on a 1 m grid

// ---------------------------------------------------------------- items

enum {
    EI_KICKER, EI_BIG_KICKER, EI_LAUNCH, EI_LANDING, EI_WALL, EI_PAD,
    EI_CONE, EI_DRUM, EI_CRATES, EI_CONCRETE, EI_STAR,
    EI_WIDE_RAMP, EI_DECK, EI_HIGH_WALL, EI_STEEP_DROP, EI_SLALOM, EI_COUNT
};
enum { IK_RAMP, IK_WALL, IK_PAD, IK_PROP, IK_STAR };

// Ramps: hw across, hl along, from h0 at the back to h1 at the front, at
// MEDIUM. Walls: h0 tall. Props: a row of them across the heading, hw
// apart, hl their radius.
typedef struct {
    const char *name;
    u8 kind, prop, def_size;
    s16 hw, hl, h0, h1;
} ItemDef;

static const ItemDef defs[EI_COUNT] = {
    [EI_KICKER]     = { "KICKER",       IK_RAMP, 0, 1, 50, 70, 0, 40 },
    [EI_BIG_KICKER] = { "BIG KICKER",   IK_RAMP, 0, 1, 70, 90, 0, 72 },
    [EI_LAUNCH]     = { "LAUNCH RAMP",  IK_RAMP, 0, 1, 60, 180, 0, 120 },
    [EI_LANDING]    = { "LANDING RAMP", IK_RAMP, 0, 1, 80, 140, 70, 0 },
    [EI_WALL]       = { "WALL",         IK_WALL, 0, 1, 8, 60, 30, 0 },
    [EI_PAD]        = { "BOOST PAD",    IK_PAD,  0, 0, 40, 50, 0, 0 },
    [EI_CONE]       = { "CONES",        IK_PROP, PROP_CONE, 0, 24, 5, 0, 0 },
    [EI_DRUM]       = { "OIL DRUMS",    IK_PROP, PROP_DRUM, 0, 15, 6, 0, 0 },
    [EI_CRATES]     = { "CRATE STACK",  IK_PROP, PROP_CRATE, 2, 16, 8, 0, 0 },
    [EI_CONCRETE]   = { "CONCRETE",     IK_PROP, PROP_BLOCK, 0, 22, 10, 0, 0 },
    [EI_STAR]       = { "BONUS STAR",   IK_STAR, 0, 0, 16, 16, 0, 0 },
    [EI_WIDE_RAMP]  = { "WIDE JUMP",    IK_RAMP, 0, 1, 120, 180, 0, 94 },
    [EI_DECK]       = { "ELEVATED DECK",IK_RAMP, 0, 1, 80, 100, 40, 40 },
    [EI_HIGH_WALL]  = { "HIGH BARRIER", IK_WALL, 0, 1, 12, 80, 72, 0 },
    [EI_STEEP_DROP] = { "STEEP DROP",   IK_RAMP, 0, 1, 72, 180, 120, 0 },
    [EI_SLALOM]     = { "CONE SLALOM",  IK_PROP, PROP_CONE, 1, 60, 5, 0, 0 },
};

static const u16 ramp_scale[4] = { 154, 256, 358, 461 };    // Q8, length and height
static const u16 wall_scale[4] = { 128, 256, 512, 1024 };   // Q8, length
static const u8 prop_count[4][4] = {
    { 1, 3, 5, 8 }, { 1, 2, 4, 6 }, { 1, 2, 3, 4 }, { 1, 2, 3, 5 },   // crates: rows of a pyramid
};
static const char *const size_names[4] = { "SMALL", "MEDIUM", "LARGE", "HUGE" };
static const u8 star_high[4] = { 16, 60, 110, 170 };   // a star's size is how high it floats
static const char *const star_names[4] = { "LOW", "MID", "HIGH", "SKY" };
static const char *const dir_names[16] = {
    "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE", "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW",
};

// An item packed in a word: x and z in grid steps (10 bits each), type,
// heading in sixteenths of a turn clockwise from north (+z), and size.
#define IT_X(v)    ((s32)((v) & 1023) * GRID)
#define IT_Z(v)    ((s32)(((v) >> 10) & 1023) * GRID)
#define IT_TYPE(v) ((s32)((v) >> 20) & 15)
#define IT_ROT(v)  ((s32)((v) >> 24) & 15)
#define IT_SIZE(v) ((s32)((v) >> 28) & 3)

static u32 pack(s32 type, s32 x, s32 z, s32 rot, s32 size)
{
    return (u32)(x / GRID) | (u32)(z / GRID) << 10 | (u32)type << 20 | (u32)rot << 24 | (u32)size << 28;
}

static u32 items[EDIT_MAX] EWRAM_BSS;
static s32 item_count EWRAM_BSS;
static u32 got_star[(EDIT_MAX + 31) / 32] EWRAM_BSS;   // bonus stars picked up this run
static s32 boost_timer EWRAM_BSS;
s32 g_edit_testing EWRAM_BSS;

static s32 sizes(s32 type) { return defs[type].kind == IK_PAD ? 1 : 4; }

// Height of a bonus star's centre above the ground.
static s32 star_y(u32 v)
{
    s32 g = world_height(IT_X(v), IT_Z(v)) >> 8;
    return (g < 0 ? 0 : g) + star_high[IT_SIZE(v)];
}

// The item's footprint (half width across, half length along) and, for
// ramps and walls, its heights.
static void shape(s32 type, s32 size, s32 *hw, s32 *hl, s32 *h0, s32 *h1)
{
    const ItemDef *d = &defs[type];
    *hw = d->hw; *hl = d->hl; *h0 = d->h0; *h1 = d->h1;
    if (d->kind == IK_RAMP) {
        s32 s = ramp_scale[size];
        *hl = (d->hl * s) >> 8; *h0 = (d->h0 * s) >> 8; *h1 = (d->h1 * s) >> 8;
    } else if (d->kind == IK_WALL) {
        *hl = (d->hl * wall_scale[size]) >> 8;
    } else if (d->kind == IK_PROP) {
        s32 n = prop_count[d->prop][size];
        *hw = d->prop == PROP_CRATE ? n * 8 : ((n - 1) * d->hw) / 2 + d->hl;
        *hl = d->hl;
        if(type==EI_SLALOM){*hw=33;*hl=(n-1)*d->hw/2+5;}
    }
}

static void size_text(char *buf, s32 type, s32 size);

// The features of one item (ramps, walls, pads). 0 when the table is full.
static s32 spawn_feature(u32 v)
{
    s32 t = IT_TYPE(v), k = defs[t].kind, hw, hl, h0, h1;
    if (k != IK_RAMP && k != IK_WALL && k != IK_PAD) return 1;
    shape(t, IT_SIZE(v), &hw, &hl, &h0, &h1);
    return world_dyn_add(k == IK_RAMP ? DYN_RAMP : k == IK_WALL ? DYN_WALL : DYN_PAD,
                         IT_X(v), IT_Z(v), IT_ROT(v) << 6, hw, hl, h0, h1);
}

// The props of one item: a row across its heading, or a pyramid of crates.
static s32 spawn_props(u32 v)
{
    s32 t = IT_TYPE(v);
    const ItemDef *d = &defs[t];
    if (d->kind != IK_PROP) return 1;
    s32 x = IT_X(v), z = IT_Z(v), a = IT_ROT(v) << 6, n = prop_count[d->prop][IT_SIZE(v)];
    s32 rx = icos(a), rz = -isin(a), ok = 1;          // across, to the right
    if(t==EI_SLALOM){
        s32 fx=isin(a),fz=icos(a);
        for(s32 i=0;i<n;i++){
            s32 along=(2*i-(n-1))*d->hw/2,side=(i&1)?28:-28;
            ok&=props_add(PROP_CONE,x+((fx*along+rx*side)>>14),z+((fz*along+rz*side)>>14),0,a<<6);
        }
        return ok;
    }
    if (d->prop == PROP_CRATE) {
        for (s32 row = 0; row < n; row++)
            for (s32 i = 0; i < n - row; i++) {
                s32 off = (i * 2 - (n - row - 1)) * 8;
                ok &= props_add(PROP_CRATE, x + ((rx * off) >> 14), z + ((rz * off) >> 14), row * 16, a << 6);
            }
        return ok;
    }
    for (s32 i = 0; i < n; i++) {
        s32 off = ((2 * i - (n - 1)) * d->hw) / 2;
        ok &= props_add(d->prop, x + ((rx * off) >> 14), z + ((rz * off) >> 14), 0, a << 6);
    }
    return ok;
}

s32 edit_reset_props(void)
{
    props_reset();
    boost_timer = 0;
    for (u32 i = 0; i < sizeof(got_star) / 4; i++) got_star[i] = 0;
    if (g_track) return 1;
    s32 ok = 1;
    for (s32 i = 0; i < item_count; i++) ok &= spawn_props(items[i]);
    return ok;
}

// Rebuilds the world from the list. 0 when something had no room.
static s32 apply(void)
{
    s32 ok = 1, overflow=world_overflow;
    world_dyn_clear();
    for (s32 i = 0; i < item_count; i++) ok &= spawn_feature(items[i]);
    world_dyn_done();
    return edit_reset_props() && ok && world_overflow==overflow;
}

// ---------------------------------------------------------------- saving

// Two maps in the save at MAP_AT, each a checksummed blob. The one saved or
// loaded last (the higher sequence number) is loaded on entering the city.
#define MAP_MAGIC 0x5045544E   // "NTEP"
#define MAP_AT    0x7880       // up to 0x7C00, where the race records start
#define MAP_SLOT  0x01C0
typedef struct { u16 seq; u8 count, version; u32 item[EDIT_MAX]; } MapSave;
static MapSave map_buf EWRAM_BSS;
static s32 slot_ok[2] EWRAM_BSS, slot_seq[2] EWRAM_BSS, slot_items[2] EWRAM_BSS;

static s32 valid_map(const MapSave *m)
{
    if(m->count>EDIT_MAX || (m->version!=1 && m->version!=2))return 0;
    for(s32 i=0;i<m->count;i++){
        u32 v=m->item[i];
        if(IT_TYPE(v)>=EI_COUNT || (m->version==1 && IT_TYPE(v)>EI_STAR) ||
           IT_X(v)<GRID || IT_X(v)>=WORLD-GRID || IT_Z(v)<GRID || IT_Z(v)>=WORLD-GRID ||
           IT_SIZE(v)>=sizes(IT_TYPE(v)) || (v>>30))return 0;
    }
    return 1;
}
static s32 read_map(s32 slot)
{
    return (u32)slot<2 && load_blob(MAP_MAGIC, MAP_AT + slot * MAP_SLOT, &map_buf, sizeof(map_buf)) && valid_map(&map_buf);
}

static void scan_maps(void)
{
    for (s32 s = 0; s < 2; s++) {
        slot_ok[s] = read_map(s);
        slot_seq[s] = slot_ok[s] ? map_buf.seq : 0;
        slot_items[s] = slot_ok[s] ? map_buf.count : 0;
    }
}

static s32 newest_seq(void)
{
    s32 s = slot_ok[0] ? slot_seq[0] : 0;
    if (slot_ok[1] && (!slot_ok[0] || (s16)(slot_seq[1] - s) > 0)) s = slot_seq[1];
    return s;
}

static s32 write_map(s32 slot)
{
    scan_maps();
    map_buf.seq = newest_seq() + 1;
    map_buf.count = item_count;
    map_buf.version = 1;
    for (s32 i = 0; i < EDIT_MAX; i++) {
        map_buf.item[i] = i < item_count ? items[i] : 0;
        if(i<item_count && IT_TYPE(items[i])>EI_STAR)map_buf.version=2;
    }
    save_blob(MAP_MAGIC, MAP_AT + slot * MAP_SLOT, &map_buf, sizeof(map_buf));
    if(!read_map(slot) || map_buf.count!=item_count)return 0;
    for(s32 i=0;i<item_count;i++)if(map_buf.item[i]!=items[i])return 0;
    scan_maps();return 1;
}

static s32 load_map(s32 slot)
{
    if (!read_map(slot)) return 0;
    item_count = 0;
    for (s32 i = 0; i < map_buf.count; i++)
        if (IT_TYPE(map_buf.item[i]) < EI_COUNT) items[item_count++] = map_buf.item[i];
    return 1;
}

// ---------------------------------------------------------------- the editor's state

typedef struct {
    s32 x, z;                   // cursor, world units (items snap to the grid)
    s32 rot, type, zoom;
    u8 size[EI_COUNT];
    s32 ready;                  // sizes set up
    s32 held;                   // carrying a picked-up item
    u32 held_item;              // where it was, for B to put it back
    s32 held_index, stamp, plan, grid;
    s32 dirty, slot;            // unsaved changes; the map slot in use
    s32 cam_x, cam_z;           // camera focus, following the cursor
    char msg[24];
    s32 msg_timer, msg_pal;
} Editor;
static Editor ed EWRAM_BSS;
#define HISTORY 9
typedef struct { s32 count; u32 item[EDIT_MAX]; } EditSnapshot;
static EditSnapshot history[HISTORY] EWRAM_BSS, saved_map EWRAM_BSS;
static s32 hist_pos EWRAM_BSS, hist_len EWRAM_BSS;
static void snapshot(EditSnapshot *s){s->count=item_count;for(s32 i=0;i<item_count;i++)s->item[i]=items[i];}
static void restore(const EditSnapshot *s){item_count=s->count;for(s32 i=0;i<item_count;i++)items[i]=s->item[i];}
static s32 same_map(const EditSnapshot *s){if(item_count!=s->count)return 0;for(s32 i=0;i<item_count;i++)if(items[i]!=s->item[i])return 0;return 1;}
static void dirty_state(void){ed.dirty=!same_map(&saved_map);}
static void history_reset(void){hist_pos=0;hist_len=1;snapshot(&history[0]);snapshot(&saved_map);dirty_state();}
static void history_commit(void){
    if(same_map(&history[hist_pos])){dirty_state();return;}
    hist_len=hist_pos+1;
    if(hist_len==HISTORY){for(s32 i=1;i<HISTORY;i++)history[i-1]=history[i];hist_len--;hist_pos--;}
    hist_pos=hist_len++;snapshot(&history[hist_pos]);dirty_state();
}
static void cancel_held(void){if(!ed.held)return;restore(&history[hist_pos]);ed.held=0;apply();dirty_state();}
static s32 history_move(s32 dir){
    if(ed.held){cancel_held();return 1;}
    s32 next=hist_pos+dir;
    if(next<0 || next>=hist_len)return 0;
    restore(&history[next]);
    if(!apply()){restore(&history[hist_pos]);apply();return 0;}
    hist_pos=next;dirty_state();return 1;
}


static char *put(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *put_num(char *p, s32 v)
{
    char tmp[12];
    s32 i = 0;
    do { tmp[i++] = '0' + v % 10; v /= 10; } while (v);
    while (i) *p++ = tmp[--i];
    *p = 0;
    return p;
}

static void message(const char *s, s32 pal)
{
    put(ed.msg, s);
    ed.msg_pal = pal;
    ed.msg_timer = 100;
}

void edit_enter_city(void)
{
    g_edit_testing = 0;
    ed.held = 0;
    ed.dirty = 0;
    item_count = 0;
    scan_maps();
    s32 slot = -1;
    if (slot_ok[0]) slot = 0;
    if (slot_ok[1] && (slot < 0 || (s16)(slot_seq[1] - slot_seq[0]) > 0)) slot = 1;
    ed.slot = slot < 0 ? 0 : slot;
    if (slot >= 0) load_map(slot);
    if(!apply()){item_count=0;apply();}
    history_reset();
}

// ---------------------------------------------------------------- driving on it

void edit_step(Car *c)
{
    if (boost_timer > 0) boost_timer--;
    if (c->mode == CAR_CRASH) { boost_timer = 0; return; }
    s32 x = c->x >> 8, z = c->z >> 8, y = c->y >> 8;
    if (c->mode != CAR_LOOP && world_dyn_pad(x, z) && y - (world_height(x, z) >> 8) < 30) {
        if (!boost_timer) sound_play(SFX_CHECKPOINT);
        boost_timer = 45;
        g_game.nitro = NITRO_MAX;
    }
    for (s32 i = 0; i < item_count; i++) {
        u32 v = items[i];
        if (IT_TYPE(v) != EI_STAR || ((got_star[i >> 5] >> (i & 31)) & 1)) continue;
        s32 dx = x - IT_X(v), dz = z - IT_Z(v);
        if (dx < -40 || dx > 40 || dz < -40 || dz > 40) continue;
        s32 dy = y + 12 - star_y(v);
        if (dy < -50 || dy > 50) continue;
        got_star[i >> 5] |= 1u << (i & 31);
        g_game.score += 500;
        g_game.nitro = NITRO_MAX;
        game_message("BONUS STAR", "+500", PAL_CYAN, 120);
        sound_play(SFX_COMBO);
    }
}

s32 edit_boosting(void) { return boost_timer > 0; }

void edit_draw_sprites(s32 frame)
{
    for (s32 i = 0; i < item_count; i++) {
        u32 v = items[i];
        if (IT_TYPE(v) != EI_STAR || ((got_star[i >> 5] >> (i & 31)) & 1)) continue;
        s32 x = IT_X(v), z = IT_Z(v), side, d = r_depth(x, z, &side);
        if (d < 30 || d > r_far) continue;
        s32 sx, sy, bob = (isin(frame * 12 + i * 90) * 4) >> 14;
        if (!r_project(x, star_y(v) + bob, z, &sx, &sy)) continue;
        if (sx < -8 || sx > SCREEN_W + 8 || sy < -8 || sy > SCREEN_H + 8) continue;
        if (d < 450) hud_text(sx - 6, sy - 7, "*", 1, PAL_CYAN);   // steady: nothing here blinks
        else         hud_text(sx - 3, sy - 3, "*", 0, PAL_CYAN);
    }
}

// ---------------------------------------------------------------- editing

static s32 snap(s32 v) { return (v + GRID / 2) / GRID * GRID; }

// The item under (x, z): the last placed whose footprint holds it, or -1.
static s32 under(s32 x, s32 z)
{
    for (s32 i = item_count - 1; i >= 0; i--) {
        u32 v = items[i];
        s32 hw, hl, h0, h1, a = IT_ROT(v) << 6;
        shape(IT_TYPE(v), IT_SIZE(v), &hw, &hl, &h0, &h1);
        s32 dx = x - IT_X(v), dz = z - IT_Z(v);
        s32 along = (dx * isin(a) + dz * icos(a)) >> 14, across = (dx * icos(a) - dz * isin(a)) >> 14;
        if (along < 0) along = -along;
        if (across < 0) across = -across;
        if (along <= hl + 6 && across <= hw + 6) return i;
    }
    return -1;
}

// Would it stand in a building, a tree, the canal or off the edge of town?
// Checks the corners, the middles of the sides and the centre.
static s32 blocked(u32 v)
{
    s32 hw, hl, h0, h1, t = IT_TYPE(v), a = IT_ROT(v) << 6;
    shape(t, IT_SIZE(v), &hw, &hl, &h0, &h1);
    s32 fx = isin(a), fz = icos(a), x = IT_X(v), z = IT_Z(v);
    if (defs[t].kind == IK_STAR) return world_blocked(x, z, 4) && !world_in_water(x, z);
    for (s32 i = -1; i <= 1; i++)
        for (s32 j = -1; j <= 1; j++) {
            s32 l = i * hl, w = j * hw;
            if (world_blocked(x + ((fx * l + fz * w) >> 14), z + ((fz * l - fx * w) >> 14), 2)) return 1;
        }
    return 0;
}

static void remove_item(s32 i)
{
    for (item_count--; i < item_count; i++) items[i] = items[i + 1];
}

static s32 prop_cost(u32 v){
    const ItemDef *d=&defs[IT_TYPE(v)];if(d->kind!=IK_PROP)return 0;
    s32 n=prop_count[d->prop][IT_SIZE(v)];return d->prop==PROP_CRATE?n*(n+1)/2:n;
}
static s32 feature_cost(u32 v){s32 k=defs[IT_TYPE(v)].kind;return k==IK_RAMP||k==IK_WALL||k==IK_PAD;}
static s32 features_used(void){s32 n=0;for(s32 i=0;i<item_count;i++)n+=feature_cost(items[i]);return n;}
static u32 preview_item(void){return pack(ed.type,snap(ed.x),snap(ed.z),ed.rot,ed.size[ed.type]);}
static const char *placement_error(u32 v){
    if(item_count>=EDIT_MAX)return "MAP FULL";
    if(feature_cost(v)+features_used()>MAX_DYN)return "STRUCTURE LIMIT";
    if(prop_cost(v)>props_free())return "PROP LIMIT";
    if(blocked(v))return "CAN'T BUILD THERE";
    for(s32 i=0;i<item_count;i++)if(items[i]==v)return "ALREADY PLACED";
    return 0;
}
static s32 place(void)
{
    u32 v=preview_item();const char *err=placement_error(v);
    if(err){message(err,PAL_RED);sound_play(SFX_FAIL);return 0;}
    s32 at=ed.held?ed.held_index:item_count;
    for(s32 i=item_count;i>at;i--)items[i]=items[i-1];
    items[at]=v;item_count++;
    if(!apply()){remove_item(at);apply();message("NO ROOM FOR MORE",PAL_RED);sound_play(SFX_FAIL);return 0;}
    ed.held=0;history_commit();sound_play(SFX_CHECKPOINT);return 1;
}
static void sample_item(u32 v){ed.type=IT_TYPE(v);ed.rot=IT_ROT(v);ed.size[ed.type]=IT_SIZE(v);}

static void name_message(const char *verb, u32 v)
{
    char buf[24];
    put(put(buf, verb), defs[IT_TYPE(v)].name);
    message(buf, PAL_WHITE);
}

// ---------------------------------------------------------------- drawing

// Zoom levels: camera height and how far back it sits, the draw distance
// and the haze, and the cursor's top speed (units per 60th of a second).
static const s16 zoom_h[3] = { 300, 520, 900 }, zoom_back[3] = { 120, 210, 360 };
static const s16 zoom_far[3] = { 700, 1000, 1500 }, zoom_speed[3] = { 10, 20, 40 };
static const char *const zoom_names[3] = { "NEAR", "MID", "FAR" };

static void set_far(void)
{
    s32 f = zoom_far[ed.zoom];
    r_set_far(f, f, f * 3 / 4, f + 300);
}

// A preview of an item at the cursor: ramps, walls and pads as they will
// look; props as plain boxes.
static void draw_preview(s32 type, s32 x, s32 z, s32 rot, s32 size)
{
    const ItemDef *d = &defs[type];
    s32 hw, hl, h0, h1, a = rot << 6;
    shape(type, size, &hw, &hl, &h0, &h1);
    if (d->kind == IK_RAMP) { world_draw_dyn(DYN_RAMP, x, z, a, hw, hl, h0, h1); return; }
    if (d->kind == IK_WALL) { world_draw_dyn(DYN_WALL, x, z, a, hw, hl, h0, h1); return; }
    if (d->kind == IK_PAD)  { world_draw_dyn(DYN_PAD, x, z, a, hw, hl, h0, h1); return; }
    if (d->kind != IK_PROP) return;
    static const u8 mats[4] = { M_FIRE, M_STUNT_RED, M_BLD4, M_SIDEWALK };
    static const u8 tall[4] = { 12, 16, 16, 16 };
    s32 fx = isin(a), fz = icos(a), r = d->hl;
    s32 m[9] = { fz, 0, -fx, 0, 16384, 0, fx, 0, fz };
    s32 n = prop_count[d->prop][size];
    if(type==EI_SLALOM){
        for(s32 i=0;i<n;i++){
            s32 along=(2*i-(n-1))*d->hw/2,side=(i&1)?28:-28;
            s32 px=x+((fx*along+fz*side)>>14),pz=z+((fz*along-fx*side)>>14);
            r_box_mat(px,world_height(px,pz)>>8,pz,m,-5,0,-5,5,12,5,M_FIRE);
        }
        return;
    }
    if (d->prop == PROP_CRATE) {
        // The pyramid as one stepped block per row.
        for (s32 row = 0; row < n; row++) {
            s32 w = (n - row) * 8;
            r_box_mat(x, (world_height(x, z) >> 8) + row * 16, z, m, -w, 0, -8, w, 16, 8, M_BLD4);
        }
        return;
    }
    for (s32 i = 0; i < n; i++) {
        s32 off = ((2 * i - (n - 1)) * d->hw) / 2;
        s32 px = x + ((fz * off) >> 14), pz = z - ((fx * off) >> 14);
        r_box_mat(px, world_height(px, pz) >> 8, pz, m, -r, 0, -r, r, tall[d->prop], r, mats[d->prop]);
    }
}

// A yellow arrow on the ground under the cursor, pointing its heading.
static void draw_arrow(s32 x, s32 z, s32 rot)
{
    s32 a = rot << 6, fx = isin(a), fz = icos(a), s = 14 + ed.zoom * 10;
    Vec3 t[3] = {
        { x + ((fx * s * 2) >> 14), 0, z + ((fz * s * 2) >> 14) },
        { x + ((fz * s - fx * s) >> 14), 0, z + ((-fx * s - fz * s) >> 14) },
        { x + ((-fz * s - fx * s) >> 14), 0, z + ((fx * s - fz * s) >> 14) },
    };
    for(s32 i=0;i<3;i++){s32 g=world_height(t[i].x,t[i].z)>>8;t[i].y=(g>0?g:0)+2;}
    r_face(t,3,COLOR(M_LINE,0),RF_TWO_SIDED|RF_DECAL);
}

static void guide_strip(s32 x0,s32 z0,s32 x1,s32 z1,s32 width,u8 color){
    s32 dx=x1-x0,dz=z1-z0,den=isqrt((u32)(dx*dx+dz*dz));if(!den)return;
    s32 wx=dz*width/den,wz=-dx*width/den;
    Vec3 q[4]={{x0+wx,0,z0+wz},{x1+wx,0,z1+wz},{x1-wx,0,z1-wz},{x0-wx,0,z0-wz}};
    for(s32 i=0;i<4;i++){s32 h=world_height(q[i].x,q[i].z)>>8;q[i].y=(h>0?h:0)+3;}
    r_face(q,4,color,RF_TWO_SIDED|RF_DECAL);
}
static void draw_guides(u32 v,s32 invalid){
    s32 x=IT_X(v),z=IT_Z(v),w,l,h0,h1,a=IT_ROT(v)*64;
    shape(IT_TYPE(v),IT_SIZE(v),&w,&l,&h0,&h1);
    if(ed.grid){s32 step=ed.zoom==0?20:ed.zoom==1?40:80,span=step*5;
        for(s32 i=-5;i<=5;i++){
            s32 d=i*step;guide_strip(x+d,z-span,x+d,z+span,1,COLOR(M_SIDEWALK,2));
            guide_strip(x-span,z+d,x+span,z+d,1,COLOR(M_SIDEWALK,2));
        }
    }
    s32 fx=isin(a),fz=icos(a),wx=fz*w/16384,wz=-fx*w/16384,lx=fx*l/16384,lz=fz*l/16384;
    s32 xs[4]={x-lx-wx,x-lx+wx,x+lx+wx,x+lx-wx};s32 zs[4]={z-lz-wz,z-lz+wz,z+lz+wz,z+lz-wz};
    for(s32 i=0;i<4;i++)guide_strip(xs[i],zs[i],xs[(i+1)&3],zs[(i+1)&3],2,invalid?COLOR(M_STUNT_RED,0):COLOR(M_LINE,0));
}

static void draw_frame(const Car *car, s32 frame, s32 hover)
{
    s32 sx = snap(ed.x), sz = snap(ed.z);
    s32 h = zoom_h[ed.zoom], back = zoom_back[ed.zoom];
    s32 g = world_height(sx, sz) >> 8;
    if (g < 0) g = 0;
    Camera cam;
    cam.x = ed.cam_x; cam.z = ed.cam_z - (ed.plan?0:back); cam.y = g + h;
    cam.yaw = 0; cam.roll = 0;
    cam.pitch = ed.plan?256:iatan2(h, back);

    r_begin(back_page(), &cam);
    world_draw(ed.cam_x, ed.cam_z);
    u32 preview=preview_item();
    const char *err=(hover>=0&&!ed.stamp)?0:placement_error(preview);
    draw_guides(hover>=0&&!ed.stamp?items[hover]:preview,err!=0);
    draw_arrow(sx, sz, ed.rot);
    game_draw_world();
    props_draw();
    car_draw(car, 0);
    if (hover < 0 || ed.stamp) draw_preview(ed.type, sx, sz, ed.rot, ed.size[ed.type]);
    r_flush();

    hud_begin();
    edit_draw_sprites(frame);
    s32 px, py;
    if (r_project(sx, g + 2, sz, &px, &py))
        hud_text(px - 6, py - 7, "+", 1, hover >= 0 ? PAL_GREEN : PAL_YELLOW);   // steady colours, no blinking
    if (defs[ed.type].kind == IK_STAR && hover < 0 && r_project(sx, g + star_high[ed.size[ed.type]], sz, &px, &py))
        hud_text(px - 6, py - 7, "*", 1, PAL_CYAN);

    char buf[40], *p;
    hud_text_centered(4, defs[ed.type].name, 1, err?PAL_RED:ed.held?PAL_GREEN:PAL_YELLOW);
    hud_text(4, 8, "L<", 0, PAL_CYAN);
    hud_text_right(236, 8, ">R", 0, PAL_CYAN);
    p = buf;
    if (ed.held) p = put(p, "MOVING  ");
    if (sizes(ed.type) > 1) { size_text(p, ed.type, ed.size[ed.type]); while (*p) p++; p = put(p, "  "); }
    p = put(p, dir_names[ed.rot]);
    p = put(p, "  ");
    p = put_num(p, item_count);
    p = put(p, "/");
    put_num(p, EDIT_MAX);
    hud_text_centered(22, buf, 0, PAL_WHITE);
    p=put_num(put(buf,"X:"),sx/GRID);p=put_num(put(p," Z:"),sz/GRID);p=put(p,ed.plan?" PLAN":" 3D");if(ed.dirty)put(p," *");
    hud_text_centered(33,buf,0,PAL_CYAN);
    if(ed.msg_timer>0)hud_text_centered(45,ed.msg,0,ed.msg_pal);
    else if(err)hud_text_centered(45,err,0,PAL_RED);
    else if(hover>=0&&!ed.stamp)hud_text_centered(45,defs[IT_TYPE(items[hover])].name,0,PAL_GREEN);
    p=put_num(put(buf,"STRUCT:"),features_used());p=put_num(put(p,"/64 PROP FREE:"),props_free());
    hud_text_centered(126,buf,0,PAL_CYAN);

    const char *l1=ed.held?"A:DROP B:CANCEL":ed.stamp?"STAMP: A:PLACE B:DELETE":hover>=0?"A:PICK UP B:DELETE":"A:PLACE B:DELETE";
    hud_text_centered(139,l1,0,PAL_WHITE);
    hud_text_centered(150,"SEL+L/R:UNDO/REDO START:TOOLS",0,PAL_CYAN);
    present();
}

// ---------------------------------------------------------------- menus

static void size_text(char *buf, s32 type, s32 size)
{
    const ItemDef *d = &defs[type];
    if (d->kind == IK_STAR) { put(buf, star_names[size]); return; }
    if (d->kind != IK_PROP) { put(buf, size_names[size]); return; }
    s32 n = prop_count[d->prop][size];
    if (d->prop == PROP_CRATE) n = n * (n + 1) / 2;
    put_num(put(buf, "X"), n);
}

// Picks a map slot; -1 for back.
static s32 pick_slot(const char *title)
{
    static char lines[2][24] EWRAM_BSS;
    const char *list[2] = { lines[0], lines[1] };
    scan_maps();
    for (s32 s = 0; s < 2; s++) {
        char *p = put(lines[s], s ? "MAP B  " : "MAP A  ");
        if (!slot_ok[s]) put(p, "EMPTY");
        else { p = put_num(p, slot_items[s]); put(p, " ITEMS"); }
    }
    return menu_list(title, list, 2);
}

static void help(void)
{
    static const char *const left[]={"D-PAD","A / B","L / R","SELECT","SEL+^/V","SEL+A/B","SEL+L/R","SEL+START","START"};
    static const char *const right[]={"MOVE CURSOR","PLACE / DELETE","CHANGE ITEM","TURN 22.5 DEG","ZOOM IN / OUT","SIZE UP / DOWN","UNDO / REDO","COPY ITEM","EDITOR MENU"};
    menu_table("EDITOR CONTROLS",left,right,0,9,"STAMP, PLAN AND GRID IN TOOLS");
}
enum { MR_EDIT, MR_TEST, MR_EXIT };
static s32 save_to(s32 slot)
{
    if(!write_map(slot)){message("SAVE FAILED",PAL_RED);sound_play(SFX_FAIL);return MR_EDIT;}
    ed.slot=slot;snapshot(&saved_map);dirty_state();
    message(slot?"SAVED TO MAP B":"SAVED TO MAP A",PAL_GREEN);sound_play(SFX_BEST);return MR_EDIT;
}
static void history_action(s32 direction){
    if(history_move(direction)){message(direction<0?"UNDO":"REDO",PAL_GREEN);sound_play(SFX_BEEP);}
    else {message(direction<0?"NOTHING TO UNDO":"NOTHING TO REDO",PAL_RED);sound_play(SFX_FAIL);}
}
static void choose_catalog(void){
    static const char *const cats[]={"RAMPS & PLATFORMS","WALLS & BOOST","LOOSE OBJECTS","REWARDS"};
    static const u8 ids[4][8]={{EI_KICKER,EI_BIG_KICKER,EI_LAUNCH,EI_LANDING,EI_WIDE_RAMP,EI_DECK,EI_STEEP_DROP},
        {EI_WALL,EI_HIGH_WALL,EI_PAD},{EI_CONE,EI_DRUM,EI_CRATES,EI_CONCRETE,EI_SLALOM},{EI_STAR}};
    static const u8 counts[]={7,3,5,1};
    s32 cat=menu_list("BUILD CATALOG",cats,4);if(cat<0)return;
    const char *names[8];for(s32 i=0;i<counts[cat];i++)names[i]=defs[ids[cat][i]].name;
    s32 i=menu_list(cats[cat],names,counts[cat]);if(i>=0){ed.type=ids[cat][i];ed.stamp=1;}
}
static void editor_tools(const Car *car){
    const char *const tools[]={ed.stamp?"MODE: STAMP":"MODE: PICK / PLACE",ed.plan?"VIEW: PLAN":"VIEW: 3D",ed.grid?"GRID: ON":"GRID: OFF",
        "ZOOM","UNDO","REDO","COPY UNDER CURSOR","GO TO LOCATION"};
    s32 t=menu_list("EDITOR TOOLS",tools,8);
    if(t==0)ed.stamp=!ed.stamp;else if(t==1)ed.plan=!ed.plan;else if(t==2)ed.grid=!ed.grid;
    else if(t==3){s32 z=menu_list("ZOOM",zoom_names,3);if(z>=0)ed.zoom=z;}
    else if(t==4)history_action(-1);else if(t==5)history_action(1);
    else if(t==6){s32 i=under(snap(ed.x),snap(ed.z));if(i>=0){sample_item(items[i]);ed.stamp=1;message("COPIED - A TO STAMP",PAL_GREEN);}else message("NO ITEM HERE",PAL_RED);}
    else if(t==7){const char *const locations[]={"LOOP ENTRANCE","LOOP EXIT","STUNT START","CITY CENTER","CURRENT CAR"};
        s32 j=menu_list("GO TO LOCATION",locations,5);
        if(j==0){ed.x=snap(the_loop.x);ed.z=snap(the_loop.z-180);ed.rot=0;}
        if(j==1){ed.x=snap(the_loop.x+the_loop.shift);ed.z=snap(the_loop.z+180);ed.rot=0;}
        if(j==2){ed.x=snap(the_loop.x);ed.z=snap(START_Z);ed.rot=0;}
        if(j==3){ed.x=ed.z=snap(WORLD/2);ed.rot=0;}
        if(j==4){ed.x=snap(car->x>>8);ed.z=snap(car->z>>8);ed.rot=((car->heading+2048)>>12)&15;}
        if(j>=0){ed.cam_x=ed.x;ed.cam_z=ed.z;}}
}
static s32 editor_menu(const Car *car)
{
    static char size_line[24] EWRAM_BSS;
    menu_freeze();
    for(;;){
        char *p=put(size_line,defs[ed.type].kind==IK_STAR?"HEIGHT: ":"SIZE: ");
        if(sizes(ed.type)>1)size_text(p,ed.type,ed.size[ed.type]);else put(p,"-");
        const char *list[]={"KEEP EDITING","TEST DRIVE","BUILD CATALOG",size_line,"EDITOR TOOLS","SAVE MAP","LOAD MAP","CLEAR MAP","HOW TO USE","EXIT EDITOR"};
        s32 i=menu_list("MAP EDITOR",list,10);
        if(i<=0)return MR_EDIT;if(i==1)return MR_TEST;
        if(i==2){choose_catalog();return MR_EDIT;}
        if(i==3){if(sizes(ed.type)==1){sound_play(SFX_FAIL);continue;}
            static char lines[4][16] EWRAM_BSS;const char *l[4]={lines[0],lines[1],lines[2],lines[3]};
            for(s32 j=0;j<4;j++)size_text(lines[j],ed.type,j);
            s32 j=menu_list(defs[ed.type].name,l,4);if(j>=0)ed.size[ed.type]=j;return MR_EDIT;}
        if(i==4){editor_tools(car);return MR_EDIT;}
        if(i==5){s32 j=pick_slot("SAVE MAP");if(j>=0){if(slot_ok[j]&&j!=ed.slot){const char *const yn[]={"CANCEL","OVERWRITE"};if(menu_list("REPLACE SAVED MAP?",yn,2)!=1)continue;}return save_to(j);}}
        if(i==6){s32 j=pick_slot("LOAD MAP");if(j>=0){
            if(ed.dirty){const char *const yn[]={"KEEP EDITING","DISCARD UNSAVED"};if(menu_list("LOAD SAVED MAP?",yn,2)!=1)continue;}
            if(!load_map(j)||!apply()){restore(&history[hist_pos]);apply();message("MAP LOAD FAILED",PAL_RED);return MR_EDIT;}
            if(!write_map(j)){restore(&history[hist_pos]);apply();message("SAVE FAILED",PAL_RED);return MR_EDIT;}
            ed.slot=j;ed.held=0;history_reset();message(j?"LOADED MAP B":"LOADED MAP A",PAL_GREEN);return MR_EDIT;}}
        if(i==7){const char *const yn[]={"NO","YES, CLEAR IT"};if(menu_list("CLEAR MAP?",yn,2)==1){item_count=0;ed.held=0;apply();history_commit();message("CLEARED - UNDO OK",PAL_GREEN);return MR_EDIT;}}
        if(i==8)help();
        if(i==9){if(!ed.dirty)return MR_EXIT;const char *const l[]={"SAVE CHANGES","DISCARD CHANGES","KEEP EDITING"};
            s32 j=menu_list("SAVE CHANGES?",l,3);if(j==0){save_to(ed.slot);if(!ed.dirty)return MR_EXIT;}
            if(j==1){restore(&saved_map);apply();history_reset();return MR_EXIT;}}
    }
}

// ---------------------------------------------------------------- the editor

#define TICK 280896   // CPU cycles in a 60th of a second
static inline u32 cycles(void) { u32 h,l,c;do{h=REG_GAME_THI;l=REG_GAME_TLO;c=REG_GAME_THI;}while(h!=c);return (h<<16)|l; }

s32 edit_run(Car *car)
{
    if (!ed.ready) {
        for (s32 t = 0; t < EI_COUNT; t++) ed.size[t] = defs[t].def_size;
        ed.zoom = 1;ed.grid=1;
        ed.ready = 1;
    }
    if (!g_edit_testing) {
        // Start where the car is, facing its way.
        ed.x = snap(car->x >> 8);
        ed.z = snap(car->z >> 8);
        ed.rot = ((car->heading + 2048) >> 12) & 15;
    }
    g_edit_testing = 0;
    ed.cam_x = ed.x;
    ed.cam_z = ed.z;
    ed.msg_timer = 0;
    sound_silence();
    apply();                    // everything back where it was placed
    set_far();

    u16 prev = ~REG_KEYINPUT & 0x3FF;
    u32 last = cycles(), acc = 0;
    s32 frame = 0, hold = 0, sel_used = 0, result = 0;
    for (;;) {
        u32 now = cycles();
        acc += now - last;
        last = now;
        s32 ticks = acc / TICK;
        acc -= ticks * TICK;
        if (ticks > 4) ticks = 4;

        u16 keys = ~REG_KEYINPUT & 0x3FF, pressed = keys & ~prev, released = prev & ~keys;
        prev = keys;
        const u16 pad = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;

        if (keys & KEY_SELECT) {
            // SELECT held: up/down zoom, left/right turn a quarter.
            if (pressed & KEY_SELECT) sel_used = 0;
            if (pressed & (pad|KEY_A|KEY_B|KEY_L|KEY_R|KEY_START)) sel_used = 1;
            if ((pressed & KEY_UP) && ed.zoom > 0) ed.zoom--;
            if ((pressed & KEY_DOWN) && ed.zoom < 2) ed.zoom++;
            if (pressed & KEY_LEFT)  ed.rot = (ed.rot + 12) & 15;
            if (pressed & KEY_RIGHT) ed.rot = (ed.rot + 4) & 15;
            if (pressed & (KEY_UP | KEY_DOWN)) set_far();
            if (pressed & pad) sound_play(SFX_BEEP);
            if(pressed & KEY_A){ed.size[ed.type]=(ed.size[ed.type]+1)%sizes(ed.type);sound_play(SFX_BEEP);}
            if(pressed & KEY_B){ed.size[ed.type]=(ed.size[ed.type]+sizes(ed.type)-1)%sizes(ed.type);sound_play(SFX_BEEP);}
            if(pressed & KEY_L)history_action(-1);
            if(pressed & KEY_R)history_action(1);
            if(pressed & KEY_START){s32 i=under(snap(ed.x),snap(ed.z));if(i>=0&&!ed.held){sample_item(items[i]);ed.stamp=1;message("COPIED - A TO STAMP",PAL_GREEN);}else message("NO ITEM HERE",PAL_RED);}
            pressed&=pad|KEY_SELECT;hold = 0;
        } else {
            if ((released & KEY_SELECT) && !sel_used) { ed.rot = (ed.rot + 1) & 15; sound_play(SFX_BEEP); }
            // The d-pad: a tap moves one grid step, holding it speeds up.
            s32 dx = !!(keys & KEY_RIGHT) - !!(keys & KEY_LEFT), dz = !!(keys & KEY_UP) - !!(keys & KEY_DOWN);
            if (pressed & pad) {
                s32 px = !!(pressed & KEY_RIGHT) - !!(pressed & KEY_LEFT), pz = !!(pressed & KEY_UP) - !!(pressed & KEY_DOWN);
                ed.x = snap(ed.x) + px * GRID;
                ed.z = snap(ed.z) + pz * GRID;
                hold = 0;
            } else if (keys & pad) {
                hold += ticks;
                if (hold > 12) {
                    s32 v = 1 + (hold - 12) / 3, top = zoom_speed[ed.zoom];
                    if (v > top) v = top;
                    ed.x += dx * v * ticks;
                    ed.z += dz * v * ticks;
                }
            } else {
                hold = 0;
                ed.x = snap(ed.x);
                ed.z = snap(ed.z);
            }
            if (ed.x < 2 * GRID) ed.x = 2 * GRID;
            if (ed.z < 2 * GRID) ed.z = 2 * GRID;
            if (ed.x > WORLD - 2 * GRID) ed.x = WORLD - 2 * GRID;
            if (ed.z > WORLD - 2 * GRID) ed.z = WORLD - 2 * GRID;
        }

        s32 hover = ed.held ? -1 : under(snap(ed.x), snap(ed.z));
        if ((pressed & KEY_L) && !ed.held) { ed.type = (ed.type + EI_COUNT - 1) % EI_COUNT; sound_play(SFX_BEEP); }
        if ((pressed & KEY_R) && !ed.held) { ed.type = (ed.type + 1) % EI_COUNT; sound_play(SFX_BEEP); }
        if (pressed & KEY_A) {
            if (ed.held) {
                if (place()) { name_message("MOVED ", preview_item()); }
            } else if (hover >= 0 && !ed.stamp) {
                // Pick it up: the cursor takes its place, type, heading and size.
                u32 v = items[hover];
                ed.held_item = v;ed.held_index=hover;
                ed.held = 1;
                ed.type = IT_TYPE(v);
                ed.rot = IT_ROT(v);
                ed.size[ed.type] = IT_SIZE(v);
                ed.x = IT_X(v);
                ed.z = IT_Z(v);
                remove_item(hover);
                apply();
                message("A TO DROP IT", PAL_GREEN);
                sound_play(SFX_BEEP);
            } else if (place()) {
                name_message("PLACED ", items[item_count - 1]);
            }
        }
        if (pressed & KEY_B) {
            if (ed.held) {
                cancel_held();
                message("PUT BACK", PAL_WHITE);
                sound_play(SFX_BEEP);
            } else {
                s32 i = hover;
                const char *verb = "DELETED ";
                if (i < 0) { message("NOTHING TO DELETE", PAL_RED); sound_play(SFX_FAIL); }
                else {
                    name_message(verb, items[i]);
                    remove_item(i);
                    apply();
                    history_commit();
                    sound_play(SFX_SCRAPE);
                }
            }
            hover = under(snap(ed.x), snap(ed.z));
        }
        if (pressed & KEY_START) {
            cancel_held();
            s32 r = editor_menu(car);
            if (r == MR_TEST) {
                s32 x = snap(ed.x), z = snap(ed.z);
                s32 nx,nz;
                if (world_blocked(x, z, 24)||world_collide(x,z,24,&nx,&nz)>0) {
                    message("MOVE TO A ROAD FIRST", PAL_RED);
                    sound_play(SFX_FAIL);
                } else {
                    edit_reset_props();
                    car_reset(car, x, z, ed.rot << 12);
                    g_edit_testing = 1;
                    result = 1;
                    break;
                }
            }
            if (r == MR_EXIT) break;
            set_far();
            prev = ~REG_KEYINPUT & 0x3FF;
            last = cycles();
            acc = 0;
            continue;
        }

        hover=ed.held?-1:under(snap(ed.x),snap(ed.z));
        if (ed.msg_timer > 0) ed.msg_timer -= ticks;
        // The camera glides after the cursor.
        ed.cam_x += (snap(ed.x) - ed.cam_x + (ed.cam_x < snap(ed.x) ? 1 : 0)) / 2;
        ed.cam_z += (snap(ed.z) - ed.cam_z + (ed.cam_z < snap(ed.z) ? 1 : 0)) / 2;
        draw_frame(car, frame++, hover);
    }
    r_set_far(FAR_MIN_CITY, FAR_MAX_CITY, FOG1_CITY, FOG2_CITY);
    return result;
}
