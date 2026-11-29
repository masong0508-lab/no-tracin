// No Tracin': Race Drivin' x Payback x Virtua Racing for the GBA.
// A gas, B brake/reverse, L handbrake, d-pad steer, R nitro, SELECT change
// camera, START pause menu (options, saving, reset the car, the map editor).
#include "gba.h"
#ifdef WITH_VRD_SH2_SCENE
#include "vrd32x_sh2_scene.h"
#include "vrd32x_study.h"
#ifdef WITH_VRD_PIT_START
#include "vrd32x_race.h"
#ifdef WITH_VRD_PIT_CREW
#include "vrd32x_pit_crew.h"
#include "vrd32x_timing.h"
#endif
#endif
#endif
#include "world.h"
#include "car.h"
#include "hud.h"
#include "fx.h"
#include "sound.h"
#ifdef WITH_SOURCE_MUSIC
#include "source_music.h"
#endif
#include "game.h"
#include "menu.h"
#include "track.h"
#include "rd_surface.h"
#include "race.h"
#include "vr_cheats.h"
#include "props.h"
#include "softbody.h"
#include "edit.h"
#include "cockpit_camera.h"
#ifdef WITH_PRESENTATION
#include "replay.h"
#endif
#ifdef WITH_AIRBORNE_PREVIEW
#include "airborne_play.h"
#endif
#ifdef WITH_VRD_STUNT_GARAGE
#include "vrd32x_vehicle.h"
#endif

#include "sim_clock.h"
#include "present_fps.h"
#define STEP_CYCLES SIM_STEP_CYCLES
#define OBJ_ON      0x1000
#define OBJ_1D      0x0040

volatile u32 g_perf[9] EWRAM_BSS;
volatile u32 g_frames;       // read by the test harness
Car g_car;

// Cascaded timer reads must agree across a low-word rollover. A torn
// sample otherwise looks like a 65536-cycle jump in the fixed-step clock.
static inline u32 cycles(void)
{
    u32 hi, lo, check;
    do { hi = REG_GAME_THI; lo = REG_GAME_TLO; check = REG_GAME_THI; } while (hi != check);
    return (hi << 16) | lo;
}

static u32 seed = 4321;
static s32 rnd(s32 n)
{
    seed = seed * 1103515245 + 12345;
    return (seed >> 16) % n;
}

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

// ---------------------------------------------------------------- camera

enum { VIEW_CHASE, VIEW_FAR, VIEW_OVERHEAD, VIEW_COCKPIT, VIEW_COUNT };

typedef struct {
    s32 x, y, z;        // eye, Q8
    s32 lx, ly, lz;     // point looked at, Q8
    s32 heading;        // smoothed car heading, 65536 units
    s32 shake;          // shake amplitude, Q8 world units
    s32 ready;
    s32 prev_mode;
#ifdef WITH_VRD_SH2_CAMERA
    s32 camera_fraction, camera_blocked;
    s32 previous_car_x,previous_car_y,previous_car_z;
#endif
} CamState;

static void look_at(Camera *cam, s32 ex, s32 ey, s32 ez, s32 tx, s32 ty, s32 tz)
{
    s32 dx = (tx - ex) >> 8, dy = (ty - ey) >> 8, dz = (tz - ez) >> 8;
    cam->x = ex >> 8; cam->y = ey >> 8; cam->z = ez >> 8;
    cam->yaw = iatan2(dx, dz);
    cam->pitch = iatan2(-dy, isqrt(dx * dx + dz * dz));
    cam->roll = 0;
}

// Once per physics step, so the camera moves the same however fast we draw.
static void camera_step(CamState *cs, const Car *c, s32 view)
{
#ifdef WITH_VRD_SH2_CAMERA
    if(vrd32x_study_slot()>=0){
        // Recovery, a newly selected car pose or a course reload can move
        // the player farther in one tick than ordinary driving ever does.
        // Reset the smoothing history so the camera does not sweep through
        // buildings or the wrong bridge level on the way back to the road.
        s32 dx=(c->x-cs->previous_car_x)>>8,dy=(c->y-cs->previous_car_y)>>8,dz=(c->z-cs->previous_car_z)>>8;
        if(dx>80||dx<-80||dy>48||dy<-48||dz>80||dz<-80){cs->ready=0;cs->shake=0;}
        cs->previous_car_x=c->x;cs->previous_car_y=c->y;cs->previous_car_z=c->z;
    }
#endif
    // Impacts shake the camera; it settles quickly.
    s32 kick = 0;
    if (c->landed > 250) kick = c->landed;
    if (c->hit > 200) kick = c->hit;
    if (c->mode == CAR_CRASH && cs->prev_mode != CAR_CRASH) kick = 2600;
    cs->prev_mode = c->mode;
    if (g_opt[OPT_SHAKE]) kick = 0;
    if (kick > cs->shake) cs->shake = kick;
    cs->shake -= cs->shake / 10 + 1;
    if (cs->shake < 0) cs->shake = 0;

    s32 diff = (s16)(c->heading - cs->heading);
    if(!cs->ready)cs->heading=c->heading;
    else cs->heading += diff / (c->mode==CAR_CRASH && !g_track?20:9);
    if (view == VIEW_COCKPIT) { cs->ready = 0; return; }

    s32 speed = car_speed(c), h = cs->heading >> 6;
    s32 fx = isin(c->heading >> 6), fz = icos(c->heading >> 6);
    s32 lead = (c->mode == CAR_GROUND || c->mode == CAR_AIR) ? speed / 12 : 0;   // look ahead at speed
    s32 tx = c->x + ((fx * lead) >> 6), ty = c->y + (18 << 8), tz = c->z + ((fz * lead) >> 6);
    s32 ex, ey, ez;
    if ((c->mode==CAR_LOOP || (c->mode==CAR_AIR && c->load<0)) && view!=VIEW_OVERHEAD) {
        // Follow the actual car from a gently trailing three-quarter view.
        // Never pin the eye to the loop itself, or whip it by 180 degrees
        // as the heading crosses the top. Lead with actual velocity.
        s32 back=view==VIEW_FAR?300:200;
        ex=c->x-(back+40)*256;
        ez=c->z-back*128;
        ey=c->y+(view==VIEW_FAR?145:92)*256;
        tx=c->x+c->vx*5;ty=c->y+12*256+c->vy*3;tz=c->z+c->vz*5;
    } else if (c->mode == CAR_CRASH && cs->ready && g_track) {
        ex = cs->x; ey = cs->y; ez = cs->z;
        tx = c->x; ty = c->y + (10 << 8); tz = c->z;
    } else {
        // Pull back and up a little as the speed builds.
        s32 back, height;
        if (view == VIEW_OVERHEAD && g_track) { back = 210; height = 440; }
        else if (view == VIEW_OVERHEAD) { back = 300; height = MAX_BUILDING_H + 60; }   // over the city's rooftops
        else if (view == VIEW_FAR)  { back = 270 + speed / 40; height = 110 + speed / 90; }
        else                        { back = 168 + speed / 50; height = 62 + speed / 140; }
#ifdef WITH_VRD_NATIVE_SCALE
        if(vrd32x_study_slot()>=0 && vrd32x_native_scale()){
            // Match the source-sized vehicle without scaling or moving the world.
            back=back/2;height=height/2;ty=c->y+(7<<8);
        }
#endif
#if defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS) && defined(WITH_RD_SCALE_PRECISION)
        if(rd_slot()>=0 && rd_vehicle_kind<3 && view!=VIEW_OVERHEAD){
            // Half-distance puts the eye inside some Autocross scenery.
            // Keep three quarters of the adapted camera with a safe floor.
            back=(back*3+2)/4;height=(height*3+2)/4;
            s32 minimum=view==VIEW_FAR?83:53;
            if(height<minimum)height=minimum;
            ty=c->y+(7<<8);
        }
#endif
        ex = c->x - ((isin(h) * back) >> 6);
        ez = c->z - ((icos(h) * back) >> 6);
        ey = (c->y > 0 ? c->y : 0) + (height << 8);
    }

    s32 dx = (ex - cs->x) >> 8, dz = (ez - cs->z) >> 8;
    if (dx < 0) dx = -dx;
    if (dz < 0) dz = -dz;
    if (!cs->ready || dx + dz > 800) {
        cs->x = ex; cs->y = ey; cs->z = ez;
        cs->lx = tx; cs->ly = ty; cs->lz = tz;
        cs->ready = 1;
#ifdef WITH_VRD_SH2_CAMERA
        cs->camera_fraction=1024;
#endif
    } else {
        cs->x += (ex - cs->x) / 7;
        cs->y += (ey - cs->y) / 7;
        cs->z += (ez - cs->z) / 7;
        cs->lx += (tx - cs->lx) / 3;
        cs->ly += (ty - cs->ly) / 3;
        cs->lz += (tz - cs->lz) / 3;
    }
    // Keep the camera out of buildings and above the ground.
    s32 nx, nz, pen = world_collide(cs->x >> 8, cs->z >> 8, 20, &nx, &nz);
    if (pen > 0) {
        cs->x += (pen * nx) >> 6;
        cs->z += (pen * nz) >> 6;
    }
#ifdef WITH_VRD_SH2_CAMERA
    // The visual-height field can contain a roof or the other bridge deck.
    // The exact 3D camera ray handles these occluders on original maps.
    if(vrd32x_study_slot()>=0)return;
#endif
    s32 floor = world_height(cs->x >> 8, cs->z >> 8);
    if (floor < 0) floor = 0;
    if (cs->y < floor + (24 << 8)) cs->y = floor + (24 << 8);
}

// Once per frame: the final camera, with shake.
static void camera_frame(Camera *cam, CamState *cs, const Car *c, s32 view)
{
#ifdef WITH_VRD_SH2_CAMERA
    cs->camera_blocked=0;
#endif
    s32 s = cs->shake, mph = (car_speed(c) * 67) / 2560;
    if (c->mode == CAR_GROUND && mph > 70 && !g_opt[OPT_SHAKE] && s < (mph - 70) * 12) s = (mph - 70) * 12;   // road rumble
    s32 jx = s ? rnd(2 * s + 1) - s : 0, jy = s ? rnd(2 * s + 1) - s : 0;

    if (view == VIEW_COCKPIT) {
        s32 up = 30, fwd = 4;
#ifdef WITH_VRD_NATIVE_SCALE
        if(vrd32x_study_slot()>=0 && vrd32x_native_scale()){up=11;fwd=2;}
#endif
#if defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS) && defined(WITH_RD_SCALE_PRECISION)
        if(rd_slot()>=0 && rd_vehicle_kind<3){up=7;fwd=2;}
#endif
        cockpit_pose(cam,c,up,fwd,jx,jy);
        return;
    }

#ifdef WITH_VRD_SH2_CAMERA
    s32 slot=vrd32x_study_slot();
    if(slot>=0){
        s32 roof=30;
#ifdef WITH_VRD_NATIVE_SCALE
        s32 native=vrd32x_native_scale();if(native)roof=11;
#endif
        Vec3 anchor={c->x>>8,(c->y>>8)+roof,c->z>>8};
        Vec3 eye={(cs->x+jx)>>8,(cs->y+jy)>>8,cs->z>>8};
        s32 clear=vrd32x_sh2_camera_fraction(slot,&anchor,&eye);
        if(cs->camera_fraction>clear)cs->camera_fraction=clear;
        else if(cs->camera_fraction<clear)cs->camera_fraction+=clear-cs->camera_fraction>96?96:clear-cs->camera_fraction;
        s32 f=cs->camera_fraction;
        eye.x=anchor.x+((eye.x-anchor.x)*f)/1024;
        eye.y=anchor.y+((eye.y-anchor.y)*f)/1024;
        eye.z=anchor.z+((eye.z-anchor.z)*f)/1024;
        // Pulling the eye against the rear wing makes the car enormous.
        // Require a minimum standoff, then try an elevated rear view.
        s32 dx=eye.x-anchor.x,dy=eye.y-anchor.y,dz=eye.z-anchor.z;
        s32 min_dist=view==VIEW_OVERHEAD?180:124;
#ifdef WITH_VRD_NATIVE_SCALE
        if(native)min_dist/=2;
#endif
        if(dx*dx+dy*dy+dz*dz<min_dist*min_dist){
            s32 h=c->heading>>6,back=view==VIEW_FAR?270:178,up=92,step=80;
#ifdef WITH_VRD_NATIVE_SCALE
            if(native){back/=2;up/=2;step/=2;}
#endif
            s32 found=0;
            for(s32 k=0;k<2;k++){
                Vec3 alt={anchor.x-isin(h)*back/16384,anchor.y+up+step*k,anchor.z-icos(h)*back/16384};
                if(vrd32x_sh2_camera_fraction(slot,&anchor,&alt)==1024){eye=alt;found=1;break;}
            }
            if(!found){
                cam->x=anchor.x;cam->y=anchor.y;cam->z=anchor.z;
                cam->yaw=h;cam->pitch=-(c->pitch>>8);cam->roll=0;
                cs->camera_blocked=1;return;
            }
        }
        // Track the actual current player, not a stale smoothed target.
        // A small lookahead keeps the track visible and the car in frame.
        s32 lead=view==VIEW_OVERHEAD?0:26+car_speed(c)/128;
        if(lead>52)lead=52;
        s32 lookheight=15;
#ifdef WITH_VRD_NATIVE_SCALE
        if(native){lead/=2;lookheight=6;}
#endif
        s32 h=c->heading>>6;
        look_at(cam,eye.x*256,eye.y*256,eye.z*256,
                c->x+(isin(h)*lead)/64,c->y+(lookheight<<8),c->z+(icos(h)*lead)/64);
        return;
    }
#endif
#if defined(WITH_RD_SOURCE) && defined(WITH_RD_MODELS) && defined(WITH_RD_PITCH_CULL)
    if(rd_slot()>=0){
        // Check the actual interpolated eye against the source scenery.
        // If a wall blocks the desired view, prefer a raised chase eye
        // rather than hiding the wall or repainting road over its face.
        Vec3 anchor={c->x>>8,(c->y>>8)+12,c->z>>8};
        Vec3 eye={(cs->x+jx)>>8,(cs->y+jy)>>8,cs->z>>8};
        s32 f=rd_camera_fraction(rd_slot(),&anchor,&eye);
        if(f<1024){
            Vec3 raised=eye;raised.y+=64;
            s32 rf=rd_camera_fraction(rd_slot(),&anchor,&raised);
            if(rf>f){eye=raised;f=rf;}
            eye.x=anchor.x+(eye.x-anchor.x)*f/1024;
            eye.y=anchor.y+(eye.y-anchor.y)*f/1024;
            eye.z=anchor.z+(eye.z-anchor.z)*f/1024;
            s32 dx=eye.x-anchor.x,dy=eye.y-anchor.y,dz=eye.z-anchor.z;
            if(dx*dx+dy*dy+dz*dz<24*24){
                cockpit_pose(cam,c,rd_vehicle_kind<3?7:30,rd_vehicle_kind<3?2:4,0,0);
#ifdef WITH_VRD_SH2_CAMERA
                cs->camera_blocked=1;
#endif
                return;
            }
        }
        look_at(cam,eye.x*256,eye.y*256,eye.z*256,cs->lx,cs->ly,cs->lz);
        return;
    }
#endif
    look_at(cam, cs->x + jx, cs->y + jy, cs->z, cs->lx, cs->ly, cs->lz);
}

// ---------------------------------------------------------------- frame helpers

static inline void wait_vblank(void)
{
    while (REG_VCOUNT >= SCREEN_H) {}
    while (REG_VCOUNT < SCREEN_H) {}
}

volatile u16 *back_page(void)
{
    return (REG_DISPCNT & PAGE_BIT) ? VRAM_PAGE0 : VRAM_PAGE1;
}

s32 g_present_half;
static FpsMeter gameplay_fps;
static u8 gameplay_fps_armed;
/* Only a driving HUD arms the immediately following actual page flip.
 * Menus, results, pit intros and replay reset the measurement window. */
void gameplay_fps_draw(s32 x,s32 y){
    if(g_opt[OPT_HUD]!=2)return;
    gameplay_fps_armed=1;
    char text[]="FPS --.-";
    if(gameplay_fps.valid){
        u32 n=gameplay_fps.tenths;
        text[4]=n>=100?'0'+n/100:' ';
        text[5]='0'+n/10%10;text[7]='0'+n%10;
    }
    hud_text(x,y,text,0,PAL_CYAN);
}
void present(void)
{
    hud_end();
    wait_vblank();
    if(g_present_half!=r_half_pending){
        g_present_half=r_half_pending;
        *(volatile u16 *)0x04000026=g_present_half?0x0080:0x0100;
        *(volatile u32 *)0x04000028=0;
        *(volatile u32 *)0x0400002C=0;
    }
    r_half_pending=0;
    REG_DISPCNT ^= PAGE_BIT;
    hud_commit();
#ifdef WITH_SOURCE_MUSIC
    music_tick();
#endif
    g_frames++;
    if(gameplay_fps_armed)fps_meter_record(&gameplay_fps,cycles());
    else if(gameplay_fps.started)fps_meter_reset(&gameplay_fps);
    gameplay_fps_armed=0;
}

// ---------------------------------------------------------------- front end

// Menu colours (fixed palette entries, untouched by the time of day).
#define C_YELLOW COLOR(M_HUD, 0)
#define C_WHITE  COLOR(M_HUD, 1)
#define C_GREY   COLOR(M_HUD, 2)
#define C_CYAN   COLOR(M_HUD, 3)
#define C_PANEL  COLOR(M_HUD_BG, 0)
#define C_HILITE COLOR(M_HUD_BG, 1)
#define C_INK    COLOR(M_HUD_BG, 2)
#define C_RED    COLOR(M_HUD_BG, 3)

static void panel(volatile u16 *page, s32 x0, s32 y0, s32 x1, s32 y1, u32 c)
{
    u16 pair = c | (c << 8);
    if (y0 < 0) y0 = 0;
    if (y1 > SCREEN_H) y1 = SCREEN_H;
    for (s32 y = y0; y < y1; y++) {
        volatile u16 *row = page + y * (SCREEN_W / 2);
        for (s32 x = x0 >> 1; x < (x1 >> 1); x++) row[x] = pair;
    }
}

// A box with a one-pixel border.
static void box(volatile u16 *page, s32 x0, s32 y0, s32 x1, s32 y1, u32 fill, u32 edge)
{
    panel(page, x0, y0, x1, y1, edge);
    panel(page, x0 + 2, y0 + 1, x1 - 2, y1 - 1, fill);
}

// The arcade look: a red band across the top with the screen's name.
static void header(volatile u16 *page, const char *title)
{
    panel(page, 0, 4, SCREEN_W, 26, C_RED);
    panel(page, 0, 26, SCREEN_W, 28, C_YELLOW);
    hud_text_centered(9, title, 1, PAL_WHITE);
}

#ifdef WITH_VRD_STUNT_GARAGE
// Entry and pause share this garage. Preview changes never alter the live
// vehicle or its physics. B restores the previous choice, A commits it.
static s32 stunt_car_select(s32 switching){
    static const char *const names[]={"STUNT CAR","FORMULA","STOCK","PROTOTYPE"};
    s32 old=g_stunt_vehicle,sel=old,angle=76;
    s32 fmin=r_far_min,fmax=r_far_max,f1=r_fog1,f2=r_fog2,far=r_far;
    track_load(-1);options_apply();r_set_half_lines(0);r_set_far(800,800,600,750);
    u16 prev=~REG_KEYINPUT;
    for(;;){
        u16 p=~REG_KEYINPUT & 0x3ff,k=p & ~prev;prev=p;
        s32 next=sel;
        if(k&(KEY_UP|KEY_LEFT))next=(sel+STUNT_VEHICLE_COUNT-1)%STUNT_VEHICLE_COUNT;
        else if(k&(KEY_DOWN|KEY_RIGHT))next=(sel+1)%STUNT_VEHICLE_COUNT;
        if(next!=sel){sel=next;g_stunt_vehicle=sel;options_apply();sound_play(SFX_BEEP);}
        if(k&(KEY_A|KEY_START|KEY_B)){
            s32 ok=!(k&KEY_B);g_stunt_vehicle=ok?sel:old;
            options_apply();r_set_far(fmin,fmax,f1,f2);r_far=far;
            if(ok){if(!g_opt[OPT_AUTOSAVE])save_stunt_vehicle();sound_play(SFX_CHECKPOINT);}
            return ok;
        }
        Camera cam;look_at(&cam,-55*256,65*256,-165*256,-55*256,12*256,0);
        volatile u16 *page=back_page();r_begin(page,&cam);
        panel(page,0,0,240,160,C_INK);
        box(page,112,34,234,139,C_PANEL,C_CYAN);
        // A live preview of the same complete assembly used in the city.
        car_garage_preview(sel,angle);r_flush();angle=(angle+3)&1023;
        hud_begin();header(page,"STUNT GARAGE");
        for(s32 i=0;i<STUNT_VEHICLE_COUNT;i++){
            s32 y=34+i*26,on=i==sel;
            box(page,6,y,108,y+23,on?C_RED:C_PANEL,on?C_YELLOW:C_GREY);
            hud_text(12,y+4,names[i],0,on?PAL_YELLOW:PAL_WHITE);
            hud_text(12,y+13,i==0?"NO TRACIN'":"SEGA 32X",0,PAL_WHITE);
        }
        hud_text(120,39,sel?"ORIGINAL 32X":"CUSTOM CAR",0,PAL_CYAN);
        hud_text(120,117,"STUNT HANDLING",0,PAL_WHITE);
        hud_text(120,128,sel?"SEGA PAINT":"CUSTOM PAINT",0,PAL_WHITE);
        hud_text_centered(150,switching?"A SWITCH   B BACK":"A DRIVE   B BACK",0,PAL_WHITE);
        sound_menu_tick();present();
    }
}
#endif

// Camera gliding along a circuit (title and menu backdrops), FLY_SPEED
// units a frame. The hints carry over so each lookup only steps ahead.
#define FLY_SPEED 14
static void flyover(Camera *cam, s32 t, s32 *focus_x, s32 *focus_z)
{
#ifdef WITH_RD_SOURCE
    s32 rd=rd_slot();if(rd>=0){s32 x,y,z,h;rd_spawn(rd,&x,&y,&z,&h);s32 a=(h>>6)+(t&1023)/4;
        look_at(cam,x*256-isin(a)*4,y+120*256,z*256-icos(a)*4,x*256+isin(h>>6)*6,y+10*256,z*256+icos(h>>6)*6);
        *focus_x=x;*focus_z=z;return;}
#endif
    static s32 hint EWRAM_BSS, look_hint EWRAM_BSS;
    s32 d = (s32)(((u32)t * FLY_SPEED) % g_track->lap), x, z, y, h, tx, tz, ty;
    s32 lateral = -100;
#ifdef WITH_VRD_SH2_SCENE
    if (vrd32x_study_slot() >= 0) lateral = -40; // stay inside the authentic road
#endif
    track_point(d, lateral, &x, &z, &y, &h, &hint);
    track_point(d + 600, 30, &tx, &tz, &ty, &h, &look_hint);
    look_at(cam, x << 8, y + (90 << 8), z << 8, tx << 8, ty + (10 << 8), tz << 8);
    *focus_x = x;
    *focus_z = z;
}

static void scene_frame(s32 t)
{
    // Imported maps have detailed source meshes and collision sampling.
    // Never run a full live world render on a menu frame. The course page
    // draws its source-derived ROM thumbnail separately at its cached size.
    if (g_track && g_track >= g_tracks + TRACKS_PER_SET) {
        extern void hspan(volatile u16 *, s32, u32);
        volatile u16 *page = back_page();
        const u32 pair = C_INK * 0x01010101u;
        r_set_half_lines(0);
        r_half_pending = 0; // restore full-height display after turbo gameplay
        hspan(page, SCREEN_W * SCREEN_H / 2, pair);
        // Subtle framing above/below the course selector; no 3D submissions.
        panel(page, 0, 28, SCREEN_W, 41, C_PANEL);
        panel(page, 0, 145, SCREEN_W, SCREEN_H, C_PANEL);
        return;
    }
    Camera cam;
    s32 fx, fz;
    r_set_half_lines(0);
    r_set_far(FAR_MENU, FAR_MENU, FOG1_TRACK, FOG2_TRACK);
    flyover(&cam, t, &fx, &fz);
    r_begin(back_page(), &cam);
    world_draw(fx, fz);
    r_flush();
}

static u16 pressed_keys(u16 *prev)
{
    u16 keys = ~REG_KEYINPUT & 0x3FF, p = keys & ~*prev;
    *prev = keys;
    return p;
}

static void show_track(s32 i)
{
#ifdef WITH_AIRBORNE_PREVIEW
    // Virtual selection IDs are never passed to the normal TrackDef loader.
    if (i >= TRACK_COUNT && i < TRACK_COUNT+AIRBORNE_BANK_COUNT) i=TRACK_RD_FIRST+TRACK_RD_COUNT-1;
#endif
    if (i < 0 || i >= TRACK_COUNT) i = 0;
    if (g_track != &g_tracks[i]) {
        track_load(i);
        options_apply();
    }
}

static __attribute__((noinline)) void title_screen(s32 *t)
{
    u16 prev = ~REG_KEYINPUT;
    char courses[40];
#ifdef WITH_VRD_SH2_AI
    put(put_num(courses, TRACK_COUNT), " COURSES  15 RIVALS  STUNT CITY");
#else
    put(put_num(courses, TRACK_COUNT), " COURSES  7 RIVALS  STUNT CITY");
#endif
    sound_silence();
#ifdef WITH_SOURCE_MUSIC
    music_auto_cue(0x9d,0); /* actual title-screen cue, distinct from Select BGM */
#endif
#ifdef WITH_VRD_SH2_SCENE
    show_track(TRACK_VRD_FIRST);
#else
    show_track(0);
#endif
    for (;;) {
        u16 p = pressed_keys(&prev);
        if (p & (KEY_START | KEY_A)) { sound_play(SFX_START); return; }
        scene_frame(*t);
        hud_begin();
        hud_text_huge(26, "NO TRACIN'", PAL_YELLOW);
#ifdef WITH_VRD_SH2_SCENE
        hud_text_centered(56, "32X ORIGINAL MAPS", 1, PAL_WHITE);
#else
        hud_text_centered(56, "VIRTUA EDITION", 1, PAL_WHITE);
#endif
        if ((*t >> 5) & 1) hud_text_centered(112, "PRESS START", 1, PAL_YELLOW);
        hud_text_centered(148, courses, 0, PAL_WHITE);
        sound_menu_tick();present();
        (*t)++;
    }
}

enum { MODE_ARCADE, MODE_FREE, MODE_CITY, MODE_EDITOR, MODE_LOAD, MODE_OPTIONS, MODE_RECORDS,
#ifdef WITH_SOURCE_MUSIC
    MODE_MUSIC,
#endif
    MODE_COUNT };

// Returns a MODE_*, or -1 to go back to the title.
static __attribute__((noinline)) s32 mode_select(s32 *t, s32 *sel)
{
#ifdef WITH_SOURCE_MUSIC
    music_auto_cue(music_menu_cue(),1);
#endif
    static const char *const names[MODE_COUNT] = {
        "ARCADE", "FREE RUN", "STUNT CITY", "MAP EDITOR", "LOAD GAME", "OPTIONS", "RECORDS",
#ifdef WITH_SOURCE_MUSIC
        "MUSIC LIBRARY",
#endif
    };
    static const char *const about[MODE_COUNT][2] = {
#ifdef WITH_VRD_SH2_AI
        { "UP TO 15 CPU", "BEAT THE CLOCK" },
#else
        { "RACE 7 CARS", "BEAT THE CLOCK" },
#endif
        { "PRACTICE / DRIVE", "NO TIME LIMIT" },
        { "OPEN WORLD", "CRASH AND SMASH" }, { "BUILD STUNTS", "IN STUNT CITY" },
        { "STUNT CITY", "SAVE SLOTS" },
        { "GAME SETUP", "" }, { "STUNT RECORDS", "" },
#ifdef WITH_SOURCE_MUSIC
        { "32X SOURCE", "CUE PLAYER" },
#endif
    };
    u16 prev = ~REG_KEYINPUT;
    char courses[16];
#ifdef WITH_AIRBORNE_PREVIEW
    put(put_num(courses, TRACK_COUNT+AIRBORNE_BANK_COUNT), " MAPS");
#else
    put(put_num(courses, TRACK_COUNT), " COURSES");
#endif
    for (;;) {
        u16 p = pressed_keys(&prev);
        if (p & KEY_UP)   { *sel = (*sel + MODE_COUNT - 1) % MODE_COUNT; sound_play(SFX_BEEP); }
        if (p & KEY_DOWN) { *sel = (*sel + 1) % MODE_COUNT; sound_play(SFX_BEEP); }
        if (p & KEY_B) return -1;
#ifdef WITH_GENESIS_CHEATS
        if(p&KEY_SELECT){menu_freeze();menu_genesis_cheats();prev=~REG_KEYINPUT;continue;}
#endif
        if (p & (KEY_A | KEY_START)) { sound_play(SFX_CHECKPOINT); return *sel; }

        scene_frame(*t);
        volatile u16 *page = back_page();
        hud_begin();
        header(page, "MODE SELECT");
        for (s32 i = 0; i < MODE_COUNT; i++) {
            s32 row_height = MODE_COUNT>7?14:16;
            s32 y = 34 + i * row_height, on = i == *sel;
            box(page, 10, y, 122, y + row_height-1, on ? C_RED : C_PANEL, on ? C_YELLOW : C_GREY);
            hud_text(20, y + 4, names[i], 0, on ? PAL_YELLOW : PAL_WHITE);
        }
        box(page, 130, 36, 230, 84, C_PANEL, C_CYAN);
        hud_text(138, 44, about[*sel][0], 0, PAL_CYAN);
        hud_text(138, 56, about[*sel][1], 0, PAL_WHITE);
        if ((*t >> 4) & 1 && *sel < 2) hud_text(138, 72, courses, 0, PAL_YELLOW);
#ifdef WITH_GENESIS_CHEATS
        hud_text_centered(150, "A SELECT  B BACK  SELECT CHEATS", 0, PAL_WHITE);
#else
        hud_text_centered(150, "A SELECT  B BACK", 0, PAL_WHITE);
#endif
        sound_menu_tick();present();
        (*t)++;
    }
}

// Returns the circuit to race on, or -1 for back.
static __attribute__((noinline)) s32 course_select(s32 *t, s32 *sel, s32 mode)
{
    static const u8 level_pal[TRACK_VRD_COUNT] = { PAL_GREEN, PAL_YELLOW, PAL_RED, PAL_CYAN, PAL_WHITE };
#ifdef WITH_RD_SOURCE
    rd_practice=0; // the default is always the donor loader start, never loop practice
#endif
    if (*sel < 0 || *sel >= TRACK_COUNT
#ifdef WITH_AIRBORNE_PREVIEW
        +AIRBORNE_BANK_COUNT
#endif
       ) *sel = 0;
#ifdef WITH_VRD_RACE_GARAGE
    u8 old_car=g_vrd_race_vehicle;
#endif
    u16 prev = ~REG_KEYINPUT;
#ifdef WITH_SOURCE_MUSIC
    s32 music_set=-1;
#endif
    for (;;) {
        u16 p = pressed_keys(&prev);
        s32 set = *sel / TRACKS_PER_SET, course = *sel % TRACKS_PER_SET;
#ifdef WITH_VRD_32X_TRACKS
        if (*sel >= TRACK_VRD_FIRST){set=TRACK_SET_VRD;course=*sel-TRACK_VRD_FIRST;}
#endif
#ifdef WITH_RD_SOURCE
        if(*sel>=TRACK_RD_FIRST){set=TRACK_SET_RD;course=*sel-TRACK_RD_FIRST;}
#endif
#if defined(WITH_VR_ORIGINAL_TRACKS) || defined(WITH_VRD_32X_TRACKS)
        if (p & (KEY_L | KEY_R)) {
            set = (set + 1) % TRACK_SET_COUNT;
            if(course >= track_set_count(set)) course=0;
            sound_play(SFX_BEEP);
            *t = 0;
        }
#endif
        s32 choices=track_set_count(set);
#ifdef WITH_AIRBORNE_PREVIEW
        if(set==TRACK_SET_RD)choices+=AIRBORNE_BANK_COUNT;
#endif
        if (p & KEY_LEFT)  { course = (course + choices - 1) % choices; sound_play(SFX_BEEP); *t = 0; }
        if (p & KEY_RIGHT) { course = (course + 1) % choices; sound_play(SFX_BEEP); *t = 0; }
        s32 first = set * TRACKS_PER_SET;
#ifdef WITH_RD_SOURCE
        if(set==TRACK_SET_RD)first=TRACK_RD_FIRST;
#endif
#ifdef WITH_RD_SOURCE
        if(set!=TRACK_SET_RD || course==2 || *sel!=first+course)rd_practice=0;
#ifdef WITH_RD_MODELS
        u16 chord=(u16)(~REG_KEYINPUT);
        if(set==TRACK_SET_RD && course<TRACK_RD_COUNT && (chord&KEY_SELECT) && (p&(KEY_UP|KEY_DOWN))){
            rd_vehicle_kind=(rd_vehicle_kind+((p&KEY_UP)?3:1))&3;sound_play(SFX_BEEP);
        }else
#endif
        if(set==TRACK_SET_RD && course<2 && (p&(KEY_UP|KEY_DOWN))){rd_practice^=1;sound_play(SFX_BEEP);}
#ifdef WITH_RD_MODELS
        if(set==TRACK_SET_RD && course<TRACK_RD_COUNT)rd_scene_enabled=1;
#endif
#endif
        *sel = first + course;
#ifdef WITH_SOURCE_MUSIC
        if(set!=music_set){music_auto_cue(set==TRACK_SET_VRD?music_menu_cue():0,1);music_set=set;}
#endif
#ifdef WITH_AIRBORNE_PREVIEW
        if(set==TRACK_SET_RD && course>=TRACK_RD_COUNT){
            s32 bank=course-TRACK_RD_COUNT;
            if(p&KEY_B){
#ifdef WITH_VRD_RACE_GARAGE
                g_vrd_race_vehicle=old_car;options_apply();
#endif
                return -1;
            }
            if(p&(KEY_A|KEY_START)){
#ifdef WITH_VRD_RACE_GARAGE
                g_vrd_race_vehicle=old_car;options_apply();
#endif
                sound_play(SFX_START);return *sel;
            }
            show_track(*sel);scene_frame(*t);
            volatile u16 *page=back_page();hud_begin();header(page,"HARD/RACE DRIVIN");
            panel(page,0,29,240,40,C_PANEL);
            hud_text_centered(31,"AIRBORNE 2.7",0,PAL_CYAN);
            hud_text(10,31,"L",0,PAL_YELLOW);hud_text_right(230,31,"R",0,PAL_YELLOW);
            for(s32 j=0;j<AIRBORNE_BANK_COUNT;j++){
                s32 x=4+j*38;char name[]="AIR 1";name[4]='1'+j;
                box(page,x,44,x+36,60,j==bank?C_RED:C_PANEL,j==bank?C_YELLOW:C_GREY);
                hud_text(x+1,49,name,0,j==bank?PAL_YELLOW:PAL_WHITE);
            }
            box(page,6,66,116,144,C_PANEL,C_CYAN);airborne_course_map(page,bank,10,70);
            box(page,122,66,234,142,C_PANEL,C_CYAN);
            hud_text(130,73,"AIRBORNE",0,PAL_CYAN);
            hud_text(130,87,"DRIVE / GLIDE",0,PAL_WHITE);
            hud_text(130,101,"R WINGS U/D",0,PAL_YELLOW);
            hud_text(130,115,"NO LAP RECORDS",0,PAL_WHITE);
            hud_text(130,129,"PROTOTYPE 2.7",0,PAL_CYAN);
            hud_text(5,150,"< > MAPS",0,PAL_YELLOW);hud_text_right(234,150,"A DRIVE B BACK",0,PAL_WHITE);
            sound_menu_tick();present();(*t)++;continue;
        }
        // Only the three real RD TrackDefs participate in the legacy UI.
        if(set==TRACK_SET_RD)choices=TRACK_RD_COUNT;
#endif
#ifdef WITH_VRD_PIT_START
        if(set==TRACK_SET_VRD && (p&KEY_SELECT)){
            g_opt[OPT_VR_START]^=1;
            if(!g_opt[OPT_AUTOSAVE])save_vr_start();
            sound_play(SFX_BEEP);
        }
#endif
#ifdef WITH_VRD_RACE_GARAGE
        if(set==TRACK_SET_VRD && (p&(KEY_UP|KEY_DOWN))){
            g_vrd_race_vehicle=(g_vrd_race_vehicle+(p&KEY_UP?2:1))%3;
            options_apply();sound_play(SFX_BEEP);
        }
        if (p & KEY_B) {g_vrd_race_vehicle=old_car;options_apply();return -1;}
        if (p & (KEY_A | KEY_START)) {
            if(set==TRACK_SET_VRD){if(!g_opt[OPT_AUTOSAVE])save_race_vehicle();}
            else g_vrd_race_vehicle=old_car;
            sound_play(SFX_START);return *sel;
        }
#else
        if (p & KEY_B) return -1;
        if (p & (KEY_A | KEY_START)) { sound_play(SFX_START); return *sel; }
#endif
        show_track(*sel);
        const TrackDef *td = &g_tracks[*sel];

        scene_frame(*t);
        volatile u16 *page = back_page();
        hud_begin();
        #ifdef WITH_VRD_32X_TRACKS
        header(page,set==TRACK_SET_VRD ?
#ifdef WITH_VRD_SH2_SCENE
            (mode==MODE_ARCADE?"32X ARCADE":"32X FREE DRIVE") :
#else
            "32X FREE DRIVE" :
#endif
            mode == MODE_ARCADE ? "ARCADE" : "FREE RUN");
#else
        header(page, mode == MODE_ARCADE ? "ARCADE" : "FREE RUN");
#endif
        panel(page, 0, 29, SCREEN_W, 40, C_PANEL);
#ifdef WITH_AIRBORNE_PREVIEW
        hud_text_centered(31,set==TRACK_SET_RD?"DRIVIN ROADS + AIRBORNE >":track_set_name(set),0,PAL_CYAN);
#else
        hud_text_centered(31, track_set_name(set), 0, PAL_CYAN);
#endif
#if defined(WITH_VR_ORIGINAL_TRACKS) || defined(WITH_VRD_32X_TRACKS)
        hud_text(10, 31, "L", 0, PAL_YELLOW);
        hud_text_right(230, 31, "R", 0, PAL_YELLOW);
#endif
        for (s32 i = 0; i < choices; i++) {
            s32 stride=230/choices, x0=4+i*stride, on=i==course;
            const char *name = g_tracks[first + i].name;
#ifdef WITH_VRD_32X_TRACKS
            // Original source course indices map to the five named 32X
            // tracks. Tabs stay compact; the full name is shown at right.
            static const char *const source_tabs[TRACK_VRD_COUNT] = {
                "FOREST", "BRIDGE", "ACRO", "HIGHLND", "SAND"
            };
            if(set==TRACK_SET_VRD) name=source_tabs[i];
#ifdef WITH_RD_SOURCE
            if(set==TRACK_SET_RD)name=(const char*[]){"SPEED/STUNT","SUPER STUNT","AUTOCROSS"}[i];
#endif
#endif
            box(page, x0, 44, x0 + stride-2, 60, on ? C_RED : C_PANEL, on ? C_YELLOW : C_GREY);
            hud_text(x0 + stride/2 - hud_text_width(name, 0) / 2, 49, name, 0,
                     on ? PAL_YELLOW : PAL_WHITE);
        }
        // Course map with a dot following the camera, and the course facts.
        // Keep the 102x68 source bitmap fast path; move it up six pixels
        // for the car-name strip instead of resizing into the slow sampler.
        s32 map_y = 70;
#ifdef WITH_VRD_RACE_GARAGE
        if (set == TRACK_SET_VRD) map_y = 64;
#endif
        box(page, 6, map_y-4, 116, 144, C_PANEL, C_CYAN);
        track_map(page, *sel, 10, map_y, 102, 68,
                  C_WHITE, td->lap ? (s32)(((u32)*t * FLY_SPEED) % td->lap) : -1, C_YELLOW);
        box(page, 122, 66, 234, 142, C_PANEL, C_CYAN);
        char buf[24], *q;
        hud_text(130, 72,
#ifdef WITH_VRD_SH2_SCENE
                 set==TRACK_SET_VRD?td->name:
#endif
                 td->level, 0, level_pal[course]);
#ifdef WITH_VRD_32X_TRACKS
#ifdef WITH_RD_SOURCE
        if(set==TRACK_SET_RD){
#ifdef WITH_RD_MODELS
            hud_text(130,86,"SOURCE SCENE ON",0,PAL_YELLOW);
#else
            hud_text(130,86,"SOURCE 3D ROADS",0,PAL_YELLOW);
#endif
#ifdef WITH_RD_MODELS
            hud_text(130,100,rd_vehicle_name(),0,PAL_CYAN);
            hud_text(130,114,"SEL+UP/DN CAR",0,PAL_WHITE);
#else
            hud_text(130,100,"WHEEL CONTACT",0,PAL_CYAN);
            hud_text(130,114,"FREE DRIVE ONLY",0,PAL_WHITE);
#endif
            hud_text(130,130,rd_practice?"LOOP PRACTICE":"SOURCE START",0,PAL_YELLOW);
        }else
#endif
        if(set==TRACK_SET_VRD
#ifdef WITH_VRD_SH2_SCENE
           && mode!=MODE_ARCADE
#endif
          ){
#ifdef WITH_VRD_SH2_SCENE
            hud_text(130, 86, td->level, 0, PAL_YELLOW);
            hud_text(130, 100, "ORIGINAL MESH", 0, PAL_CYAN);
#else
            hud_text(130, 86, td->name, 0, PAL_YELLOW);
            hud_text(130, 100, "NATIVE 32X ROAD", 0, PAL_CYAN);
#endif
            hud_text(130, 114, "NO LAP RECORDS", 0, PAL_WHITE);
#ifdef WITH_VRD_SH2_SCENE
            hud_text(130, 130, "EXPLORE MAP", 0, PAL_YELLOW);
#else
            hud_text(130, 130, "START UNVERIFIED", 0, PAL_YELLOW);
#endif
        } else
#endif
        {
        q = put(buf, "LAPS ");
        if (mode == MODE_ARCADE) put_num(q, td->laps); else put(q, "FREE");
        hud_text(130, 84, buf, 0, PAL_WHITE);
        q = put(buf, "LENGTH ");
        q = put_num(q, td->lap / 20 / 1000);
        q = put(q, ".");
        q = put_num(q, (td->lap / 20 / 100) % 10);
        put(q, " KM");
        hud_text(130, 96, buf, 0, PAL_WHITE);
        hud_text(130, 110, "BEST LAP", 0, PAL_CYAN);
        s32 b = race_best_lap(*sel);
        if (b) { q = put_num(buf, b / 3600); *q++ = '\''; *q++ = '0' + (b / 60 % 60) / 10; *q++ = '0' + b / 60 % 10;
                 *q++ = '"'; *q++ = '0' + (b % 60 * 100 / 60) / 10; *q++ = '0' + (b % 60 * 100 / 60) % 10; *q = 0; }
        else put(buf, "--");
        hud_text_right(228, 110, buf, 0, PAL_WHITE);
        hud_text(130, 122, "BEST RACE", 0, PAL_CYAN);
        b = race_best_time(*sel);
        if (b) { q = put_num(buf, b / 3600); *q++ = '\''; *q++ = '0' + (b / 60 % 60) / 10; *q++ = '0' + b / 60 % 10;
                 *q++ = '"'; *q++ = '0' + (b % 60 * 100 / 60) / 10; *q++ = '0' + (b % 60 * 100 / 60) % 10; *q = 0; }
        else put(buf, "--");
        hud_text_right(228, 132, buf, 0, PAL_WHITE);
        }
#ifdef WITH_VRD_RACE_GARAGE
        if(set==TRACK_SET_VRD){
            // Dedicated strip below the rescaled course map; preserves all
            // checkpoint/lap and record text in the adjacent facts panel.
            panel(page, 8, 132, 114, 143, C_PANEL);
            hud_text(12,134,vrd32x_race_vehicle_name(),0,PAL_YELLOW);
#ifdef WITH_VRD_PIT_START
            hud_text_right(112,134,g_opt[OPT_VR_START]?"PIT":"GRID",0,PAL_CYAN);
#endif
            #ifdef WITH_VRD_PIT_START
            hud_text(5,150,"U/D CAR SEL START",0,PAL_YELLOW);
#else
            hud_text(5,150,"< > MAP  U/D CAR",0,PAL_YELLOW);
#endif
        } else
#endif
#ifdef WITH_RD_SOURCE
        if(set==TRACK_SET_RD && course<2)hud_text(5,150,"< > MAP  U/D SPAWN",0,PAL_YELLOW);else
#endif
        hud_text(10, 150, "< > COURSE", 0, (*t >> 3) & 1 ? PAL_YELLOW : PAL_WHITE);
#ifdef WITH_VRD_32X_TRACKS
        hud_text_right(234, 150,
#ifdef WITH_RD_SOURCE
            set==TRACK_SET_RD ||
#endif
            (set==TRACK_SET_VRD
#ifdef WITH_VRD_SH2_SCENE
            && mode!=MODE_ARCADE
#endif
            ) ? "A DRIVE  B BACK" : "A RACE  B BACK", 0, PAL_WHITE);
#else
        hud_text_right(234, 150, "A RACE  B BACK", 0, PAL_WHITE);
#endif
        sound_menu_tick();present();
        (*t)++;
    }
}

// ---------------------------------------------------------------- HUD

static void draw_hud(const Car *car, const Camera *cam, s32 view, s32 label_timer, s32 countdown)
{
    static const char *const view_names[VIEW_COUNT] = { "CHASE", "FAR CHASE", "OVERHEAD", "COCKPIT" };
    const Game *g = &g_game;
    char buf[24], *p;

    if (g_track) {
        if (countdown > 0) hud_text_huge(60, countdown > 120 ? "3" : countdown > 60 ? "2" : "1", PAL_YELLOW);
        else if (g->msg_timer > 0) {
            hud_text_centered(56, g->msg1, 1, g->msg_pal);
            if (g->msg2[0]) hud_text_centered(74, g->msg2, 0, PAL_WHITE);
        }
        if (label_timer > 0) hud_text_centered(120, view_names[view], 0, PAL_WHITE);
        (void)cam;
        return;
    }

    // Speed, revs and gear.
    s32 mph = (car_speed(car) * 67) / 2560;
    put_num(buf, g_opt[OPT_UNITS] ? mph * 16 / 10 : mph);
    hud_text_right(40, 4, buf, 1, PAL_YELLOW);
    hud_text(44, 10, g_opt[OPT_UNITS] ? "KMH" : "MPH", 0, PAL_YELLOW);
    s32 full = g_opt[OPT_HUD]!=1;
    if (full) hud_tach(4, 21, car->rpm);
    buf[0] = car->gear == 0 ? 'R' : '0' + car->gear;
    buf[1] = 0;
    if (full) {
        hud_text(78, 21, buf, 0, PAL_WHITE);
        hud_text(4, 31, "N", 0, PAL_CYAN);
        hud_bar(12, 31, 10, (g->nitro * 10 + NITRO_MAX - 1) / NITRO_MAX, PAL_CYAN);
        p = put(buf, "*");
        p = put_num(p, game_stars());
        p = put(p, "/");
        put_num(p, STAR_COUNT);
        hud_text(4, 41, buf, 0, PAL_YELLOW);
        if (sb_valid(car)) {
            // How bent the soft-body car is.
            s32 d = sb_damage();
            p = put(buf, "DMG ");
            p = put_num(p, d);
            put(p, "%");
            hud_text(4, 51, buf, 0, d < 25 ? PAL_WHITE : d < 60 ? PAL_YELLOW : PAL_RED);
        }
    }

    // Score, combo and lap.
    if (full) {
    put_num(buf, g->score);
    hud_text_right(236, 4, buf, 1, PAL_WHITE);
    if (g->combo > 1 && g->combo_timer > 0) {
        p = put(buf, "COMBO X");
        put_num(p, g->combo);
        hud_text_right(236, 21, buf, 0, (g->combo_timer & 32) || g->combo_timer > 60 ? PAL_YELLOW : PAL_RED);
    }
    if (g->lap_active) {
        p = put(buf, "LAP ");
        game_time_text(p, g->lap_steps);
        hud_text_right(236, 31, buf, 0, PAL_WHITE);
        if (g->best_steps) {
            p = put(buf, "BEST ");
            game_time_text(p, g->best_steps);
            hud_text_right(236, 41, buf, 0, PAL_CYAN);
        }
        s32 a = game_arrow(car->x >> 8, car->z >> 8);
        if (a >= 0) hud_arrow(120, 14, a - cam->yaw, g->cp_flash ? PAL_GREEN : PAL_YELLOW);
        if (g->cp_flash > 60) {
            p = put(buf, "CHECKPOINT ");
            p = put_num(p, g->next_cp - 1);
            put(p, "/3");
            hud_text_centered(30, buf, 0, PAL_GREEN);
        }
    } else if (g->best_steps) {
        p = put(buf, "BEST ");
        game_time_text(p, g->best_steps);
        hud_text_right(236, 31, buf, 0, PAL_CYAN);
    }
    }

    // Countdown, stunt messages, live drift and airtime.
    if (countdown > 0) {
        hud_text_huge(52, countdown > 120 ? "3" : countdown > 60 ? "2" : "1", PAL_YELLOW);
    } else if (g->msg_timer > 0) {
        hud_text_centered(44, g->msg1, 1, g->msg_pal);
        if (g->msg2[0]) hud_text_centered(62, g->msg2, 0, PAL_WHITE);
    }
    if (car->mode == CAR_AIR && car->air_steps > 12) {
        p = put(buf, "AIR ");
        p = put_num(p, car->air_steps / 60);
        *p++ = '.';
        *p++ = '0' + (car->air_steps / 6) % 10;
        *p = 0;
        hud_text_centered(118, buf, 1, PAL_WHITE);
    } else if (g->drift_steps > 20) {
        p = put(buf, "DRIFT ");
        put_num(p, g->drift_points);
        hud_text_centered(118, buf, 1, PAL_YELLOW);
    }
    if (label_timer > 0) hud_text_centered(148, view_names[view], 0, PAL_WHITE);
}

// ---------------------------------------------------------------- main loop

// Pause menu; returns 1 to quit to the title.
static s32 pause_menu(Car *car, CamState *cs)
{
    const char *const items[] = {
        "RESUME", "RESET CAR", g_edit_testing ? "BACK TO EDITOR" : "MAP EDITOR", "OPTIONS",
        "SAVE GAME", "LOAD GAME", "RECORDS", "CHEATS",
#ifdef WITH_VRD_STUNT_GARAGE
        "SWITCH CAR",
#endif
        "QUIT TO TITLE",
    };
    sound_silence();
    menu_freeze();
    for (;;) {
        s32 i = menu_list("PAUSED", items, sizeof(items)/sizeof(items[0]));
        if (i <= 0) return 0;
        if (i == 1) { car_respawn(car); edit_reset_props(); cs->ready = 0; return 0; }
        if (i == 2) { edit_run(car); cs->ready = 0; return 0; }
        if (i == 3) menu_options();
        if (i == 4) {
            s32 slot = menu_slot("SAVE GAME", 1);
            if (slot >= 0) {
                save_slot(slot, car, g_game.score);
                game_message("GAME SAVED", "", PAL_GREEN, 90);
                return 0;
            }
        }
        if (i == 5) {
            s32 slot = menu_slot("LOAD GAME", 0), score;
            if (slot >= 0 && load_slot(slot, car, &score)) {
                game_reset();
                fx_reset();
                g_game.score = score;
                cs->ready = 0;
                game_message("GAME LOADED", "", PAL_GREEN, 90);
                return 0;
            }
        }
        if (i == 6) menu_records();
        if (i == 7) menu_cheats();
#ifdef WITH_VRD_STUNT_GARAGE
        if(i==8){
            if(stunt_car_select(1)){game_message("CAR SELECTED","",PAL_GREEN,75);return 0;}
            continue;
        }
#endif
        if (i == (s32)(sizeof(items)/sizeof(items[0]))-1) {
            if (!g_opt[OPT_AUTOSAVE]) save_system();
            return 1;
        }
    }
}

#ifdef WITH_PRESENTATION
// Playback reads snapshots only: no race, score, physics, collision or RNG steps.
static void circuit_replay(s32 crash){
    s32 n=replay_count();if(n<2 || g_opt[OPT_REPLAY]==REPLAY_OFF)return;
    u32 end=replay_time(n-1);s32 first=crash&&end>300?replay_index_at(end-300):0;
    ReplayCursor c;replay_cursor_init(&c,first,g_opt[OPT_REPLAY]==REPLAY_GENESIS?1:0,cycles(),~REG_KEYINPUT&1023);
    c.hold_end=!crash;sound_silence();
    u32 last_draw=cycles()-12u*STEP_CYCLES;
    for(;;){
        if(!replay_cursor_step(&c,cycles(),~REG_KEYINPUT&1023))break;
        u32 now=cycles();
        if(!sim_render_due(now,last_draw,sim_render_period(r_graphics_style==GFX_GENESIS_SLOW,rd_slot()>=0))){wait_vblank();continue;}
        last_draw=now;
        ReplayRoadFrame f={0},next={0};Car pose;Camera cam;if(!replay_read(c.pos,&f))break;
        if(c.frac && replay_read(c.pos+1,&next))replay_interpolate_timed(&f,&next,c.frac,replay_time(c.pos+1)-replay_time(c.pos));
        ReplayPose p=f.p;replay_restore_car(&p,&pose);
        if(rd_slot()>=0){pose.throttle=!!(p.keys&KEY_A);sound_replay_step(&pose,c.paused);}
#ifdef WITH_RD_MODELS
        if(rd_slot()>=0)rd_replay_set_signal(p.signal);
#endif
        s32 h=pose.heading>>6,angle=h+c.azimuth;
        s32 range=rd_slot()>=0?126:170,up=rd_slot()>=0?56:74;
        s32 x=pose.x,y=pose.y,z=pose.z,ex,ey,ez;
        if(c.view==0){
            // Timeline-defined roadside shots, independent of seek order.
            ReplayRoadFrame shot={0};replay_read(replay_index_at((c.time/45)*45),&shot);
            ReplayPose anchor=shot.p;
            if(!replay_contiguous(anchor.x,anchor.y,anchor.z,x,y,z))anchor=p;
            s32 ah=(anchor.heading>>6)+c.azimuth;
            ex=anchor.x+(icos(ah)*180-isin(ah)*80)*c.zoom/(64*128);
            ey=anchor.y+(95+c.elevation)*c.zoom*2;
            ez=anchor.z+(-isin(ah)*180-icos(ah)*80)*c.zoom/(64*128);
        }else{
            if(c.view==2){range=90;up=330;}
            else if(c.view==4)angle+=c.time*3;
            else if(c.view==5)angle+=512;
            else if(c.view==6){range=220;up=145;}
            range=range*c.zoom/128;up=(up+c.elevation)*c.zoom/128;
            if(up<8)up=8;
            ex=x-isin(angle)*range/64;ey=y+up*256;ez=z-icos(angle)*range/64;
        }
        if(c.view==3){
            s32 eye=30,forward=4;
#ifdef WITH_VRD_NATIVE_SCALE
            if(vrd32x_study_slot()>=0 && vrd32x_native_scale()){eye=11;forward=2;}
#endif
#ifdef WITH_RD_MODELS
            if(rd_slot()>=0 && rd_vehicle_kind<3){eye=7;forward=2;}
#endif
            cockpit_pose(&cam,&pose,eye,forward,0,0);
            cam.yaw=(cam.yaw+c.azimuth)&1023;cam.pitch-=c.elevation;
        }
        else look_at(&cam,ex,ey,ez,x,y+8*256,z);
        r_begin(back_page(),&cam);if(c.view!=3)car_draw(&pose,0);world_draw(x>>8,z>>8);
#ifdef WITH_RD_MODELS
        if(rd_slot()>=0)rd_replay_draw(f.actors);
#endif
        r_flush();
        hud_begin();replay_hud(&c,crash?"INSTANT REPLAY":"REPLAY REVIEW",car_speed(&pose)*67/2560,p.keys);present();
    }
#ifdef WITH_RD_MODELS
    rd_replay_set_signal(-1);
#endif
    sound_silence();
}
#endif
// Pause menu on a circuit: 0 resume, 1 quit, 2 restart.
static s32 race_pause(Car *car, CamState *cs)
{
    static const char *const items[] = { "RESUME", "RECOVER CAR", "RESTART RACE", "OPTIONS", "QUIT TO MENU"
#ifdef WITH_PRESENTATION
        , "REPLAY REVIEW"
#endif
    };
    sound_silence();
    menu_freeze();
    for (;;) {
        s32 i = menu_list("PAUSED", items, sizeof(items)/sizeof(*items));
        if (i <= 0) return 0;
        if (i == 1) {
            car_respawn(car); // same safe-pose and checkpoint protections as a crash
            cs->ready = 0;
            game_message("RECOVERED", "RETURNED TO ROAD", PAL_CYAN, 100);
            return 0;
        }
        if (i == 2) return 2;
        if (i == 3) menu_options();
#ifdef WITH_PRESENTATION
        if(i==5){circuit_replay(0);return 0;}
#endif
        if (i == 4) {
            if (!g_opt[OPT_AUTOSAVE]) save_system();
            return 1;
        }
    }
}

#ifdef WITH_VRD_SH2_SCENE
static void source_render_range(s32 slot)
{
    static const s32 full_max[5]={2300,2100,2100,2300,2400};
    s32 mode=g_opt[OPT_RENDER_RANGE];
    r_set_half_lines(mode==3 || mode==4 || mode==5);
    if(mode==5)r_set_far(400,400,FOG1_TRACK,FOG2_TRACK);
    else if(mode==3)r_set_far(560,560,FOG1_TRACK,FOG2_TRACK);
    else if(mode==1)r_set_far(960,960,FOG1_TRACK,FOG2_TRACK);
    else if(mode==2)r_set_far(720,720,FOG1_TRACK,FOG2_TRACK);
    else if(mode==4){r_set_far(1200,2400,FOG1_TRACK,FOG2_TRACK);r_far=1500;}
    else r_set_far(1200,full_max[slot],FOG1_TRACK,FOG2_TRACK);
}
#endif

#ifdef WITH_RD_MODELS
static void rd_render_range(void)
{
    s32 mode=g_opt[OPT_RENDER_RANGE];
    r_set_half_lines(mode==3||mode==4||mode==5);
    if(mode==5)r_set_far(400,400,FOG1_TRACK,FOG2_TRACK);
    else if(mode==3)r_set_far(560,560,FOG1_TRACK,FOG2_TRACK);
    else if(mode==2)r_set_far(720,720,FOG1_TRACK,FOG2_TRACK);
    else if(mode==1)r_set_far(960,960,FOG1_TRACK,FOG2_TRACK);
    else if(rd_scene_enabled){
#ifdef WITH_PRESENTATION
        if(r_graphics_style>=2)r_set_far(1600,2400,FOG1_TRACK,FOG2_TRACK);
        else
#endif
        r_set_far(1500,1500,FOG1_TRACK,FOG2_TRACK);
    }
    else r_set_far(FAR_MIN_TRACK,FAR_MAX_TRACK,FOG1_TRACK,FOG2_TRACK);
}
#endif

#ifdef WITH_VRD_PIT_START
// Separate unscored source-lane presentation. The crew models, placement
// offsets and pose timing are extracted; the camera is still an adaptation.
#ifdef WITH_VRD_SH2_CAMERA
static __attribute__((noinline)) Vec3 pit_camera_eye(s32 slot,Vec3 anchor,Vec3 desired,Vec3 previous,s32 ready){
    // Check the actual 3D source scene before choosing a fallback, not just
    // the orbit. Prefer the old fallback where unobstructed.
    if(vrd32x_sh2_camera_fraction(slot,&anchor,&desired)<850){
        static const s16 offsets[][3]={{0,100,-72},{72,110,0},{-72,110,0},{0,120,72},{0,145,0}};
        s32 best=0;Vec3 candidate=desired;
        for(u32 i=0;i<sizeof(offsets)/sizeof(offsets[0]);i++){
            Vec3 q={anchor.x+offsets[i][0],anchor.y+offsets[i][1],anchor.z+offsets[i][2]};
            s32 f=vrd32x_sh2_camera_fraction(slot,&anchor,&q);
            if(f>best){best=f;candidate=q;}
            if(f==1024)break;
        }
        if(best>0)desired=candidate;
    }
    // Move smoothly between valid poses if the interpolated ray is clear;
    // otherwise use the checked candidate immediately. No crew timing changes.
    if(ready){
        Vec3 q={previous.x+(desired.x-previous.x)/4,previous.y+(desired.y-previous.y)/4,previous.z+(desired.z-previous.z)/4};
        if(vrd32x_sh2_camera_fraction(slot,&anchor,&q)>=850)return q;
    }
    return desired;
}
#endif
static __attribute__((noinline)) void source_pit_intro(s32 slot,Car *car)
{
    s32 x,z,y,h;
    if(!vrd32x_pit_pose(slot,&x,&z,&y,&h))return;
    vrd32x_study_set_height_reference(y);
    car_reset(car,x,z,h);car->y=car->safe_y=y;
#ifdef WITH_VRD_PIT_CREW
    u16 saved[VRD_PIT_COLORS];vrd32x_pit_palette(slot,saved);
    u32 source_step=0;
#endif
    const u32 start=cycles();
    u16 prev=~REG_KEYINPUT;
#ifdef WITH_VRD_SH2_CAMERA
    Vec3 previous_eye={0,0,0};s32 eye_ready=0;
#endif
#ifdef WITH_VRD_PIT_CREW
    while(source_step<VRD_PIT_SOURCE_STEPS){
        u32 elapsed=cycles()-start;
        u32 goal=elapsed/(VRD_SOURCE_TICKS_PER_STEP*STEP_CYCLES);
        // Never skip a recovered pose on a slow frame: 4 steps is less
        // than the original 4/5-step frame selection interval.
        source_step=goal>source_step+4?source_step+4:goal;
        if(source_step>=VRD_PIT_SOURCE_STEPS)break;
#else
    for(s32 frame=0;frame<90;frame++){
        u32 elapsed=cycles()-start;
        if(elapsed>=90u*STEP_CYCLES)break;
#endif
        u16 keys=~REG_KEYINPUT;
        if((keys&~prev)&(KEY_A|KEY_B|KEY_START))break;
        prev=keys;
#ifdef WITH_VRD_PIT_CREW
        s32 tick=source_step*VRD_SOURCE_TICKS_PER_STEP;
        s32 angle=(h>>6)+128+source_step*2;
#else
        s32 tick=elapsed/STEP_CYCLES;
        s32 angle=(h>>6)+128+tick*2;
#endif
        Vec3 anchor={x,(y>>8)+8,z};
        Vec3 eye={x+((isin(angle)*120)>>14),anchor.y+55,z+((icos(angle)*120)>>14)};
#ifdef WITH_VRD_SH2_CAMERA
        eye=pit_camera_eye(slot,anchor,eye,previous_eye,eye_ready);
        previous_eye=eye;eye_ready=1;
#endif
        Camera cam;
        look_at(&cam,eye.x*256,eye.y*256,eye.z*256,x*256,y+6*256,z*256);
        vrd32x_sh2_set_tick(tick);
        r_begin(back_page(),&cam);car_draw(car,0);
#ifdef WITH_VRD_PIT_CREW
        vrd32x_pit_crew_draw(g_vrd_race_vehicle,x,y,z,source_step);
#endif
        world_draw(x,z);r_flush();
        hud_begin();hud_text_centered(9,"PIT AREA",1,PAL_YELLOW);
        hud_text_centered(146,"A / START SKIP",0,PAL_WHITE);present();
    }
#ifdef WITH_VRD_PIT_CREW
    vrd32x_pit_palette_restore(saved);
#endif
}
#endif

// Drives Freedom City (track < 0) or a race on a circuit. Returns 1 when
// the race should start again. With `editor` the city opens in the map editor.
static s32 play(s32 load_from, s32 track, s32 race_mode, s32 editor)
{
    Car *car = &g_car;
    r_set_half_lines(0);
    track_load(track);
#ifdef WITH_GENESIS_CHEATS
    vr_cheat_begin(track,race_mode);
#endif
    options_apply();
#ifdef WITH_VRD_SH2_SCENE
    const s32 original_slot=vrd32x_study_slot();
    // Measured course-specific ceilings: preserve all nearby map faces and
    // leave display-list headroom for the car. Pressure also limits growth.
    if((u32)original_slot<5)
        source_render_range(original_slot);
    else
#endif
#ifdef WITH_VR_ORIGINAL_TRACKS
    if (track >= TRACKS_PER_SET)
        r_set_far(FAR_MIN_VR_TRACK, FAR_MAX_VR_TRACK, FOG1_VR_TRACK, FOG2_VR_TRACK);
    else
#endif
#ifdef WITH_RD_MODELS
    if(rd_slot()>=0)rd_render_range();
    else
#endif
    if (track >= 0) r_set_far(FAR_MIN_TRACK, FAR_MAX_TRACK, FOG1_TRACK, FOG2_TRACK);
    else r_set_far(FAR_MIN_CITY, FAR_MAX_CITY, FOG1_CITY, FOG2_CITY);
    game_reset();
#ifdef WITH_PRESENTATION
    replay_begin_session(track>=0?replay_car_stride():0);u32 replay_tick=0; s32 replay_crash=0;
#endif
    fx_reset();
#ifdef WITH_SOURCE_MUSIC
    // These named cues are adapted to the GBA events only on donor 32X
    // courses. Do not assign Sega music to RD or Airborne.
    static const u8 course_cue[5]={0x82,0x83,0x84,0x99,0x9e};
    s32 auto_slot=track-TRACK_VRD_FIRST;
    s32 source_audio=(u32)auto_slot<5 && music_auto_enabled();
    s32 audio_lap=0,audio_cp=0,audio_state=RS_RACING;
    music_auto_cue(source_audio?music_menu_cue():0,1);
#endif
#ifdef WITH_VRD_PIT_START
    if((u32)original_slot<5 && g_opt[OPT_VR_START]){
#ifdef WITH_SOURCE_MUSIC
        if(source_audio)music_auto_cue(0x91,0);
#endif
        source_pit_intro(original_slot,car);
    }
#endif
    if (track >= 0) race_begin(track, race_mode, car);
    else car_reset(car, the_loop.x, START_Z - 81, 0);     // the whole car behind the start line
#ifdef WITH_VRD_SH2_SCENE
    const s32 grid_x=car->x,grid_z=car->z;
#endif
    if (track < 0) edit_enter_city();                     // the saved map
    edit_reset_props();
    s32 countdown = 180;
    if (track < 0 && load_from >= 0) {
        s32 score;
        if (load_slot(load_from, car, &score)) {
            g_game.score = score;
            countdown = 0;
            game_message("GAME LOADED", "", PAL_GREEN, 90);
        }
    }
    if (editor && edit_run(car)) countdown = 0;
    Camera cam;
    CamState cs = { 0 };
#ifdef WITH_PRESENTATION
    CamState previous_camera={0};
#endif
    s32 view = VIEW_CHASE, label_timer = 0, frame = 0;
    u16 prev = ~REG_KEYINPUT;
    u32 last = cycles(), acc = 0, last_draw=last-12u*STEP_CYCLES;
#ifdef WITH_VRD_SH2_SCENE
    u32 source_ticks=0;
    vrd32x_sh2_set_tick(0);
#endif

    for (;;) {
        u32 frame_start = cycles();
        u16 keys = ~REG_KEYINPUT;
        u16 pressed = keys & ~prev;
        prev = keys;
#ifdef WITH_PRESENTATION
        if(g_track && (pressed&KEY_SELECT) && (keys&KEY_L) && replay_count()>1 && g_opt[OPT_REPLAY]!=REPLAY_OFF){
            circuit_replay(0);prev=~REG_KEYINPUT;last=cycles();acc=0;cs.ready=0;continue;
        }
#endif
        if (pressed & KEY_SELECT) {
            view = (view + 1) % VIEW_COUNT;
            label_timer = 90;
            cs.ready = 0;
        }
        if ((pressed & KEY_START) && countdown <= 0) {
            if (g_track) {
#ifdef WITH_VRD_SH2_SCENE
                u8 old_range=g_opt[OPT_RENDER_RANGE];
#ifdef WITH_PRESENTATION
                u8 old_style=g_opt[OPT_GRAPHICS];
#endif
#endif
                s32 r = race_pause(car, &cs);
                if (r) {
#ifdef WITH_GENESIS_CHEATS
                    if(vr_cheat_active()){vr_cheat_end();options_apply();}
#endif
                    return r == 2;
                }
#ifdef WITH_VRD_SH2_SCENE
                if((u32)original_slot<5 && (old_range!=g_opt[OPT_RENDER_RANGE]
#ifdef WITH_PRESENTATION
                    || old_style!=g_opt[OPT_GRAPHICS]
#endif
                    ))source_render_range(original_slot);
#endif
#ifdef WITH_RD_MODELS
                if(rd_slot()>=0)rd_render_range();
#endif
            } else if (pause_menu(car, &cs)) return 0;
            prev = ~REG_KEYINPUT;
            last = cycles();
            acc = 0;
            continue;
        }

        // Fixed 60 Hz physics, however long the last frame took to draw.
        // Game speed and air slow-mo stretch or shrink the step.
        u32 now = cycles();
        acc = sim_accumulate(acc,now-last,sim_step_cycles(g_opt[OPT_SPEED],g_opt[OPT_SLOWMO] && car->mode==CAR_AIR));
        last = now;
        s32 steps = 0;
        for (;;) {
            u32 len=sim_step_cycles(g_opt[OPT_SPEED],g_opt[OPT_SLOWMO] && car->mode==CAR_AIR);
            if (acc < len || steps >= SIM_CATCHUP_LIMIT) break;
            // Fuel, countdown, crashes and race state can change between
            // steps sharing this draw. Resolve their controls every step.
            if (g_track && g_race.state != RS_RACING) keys = g_race.state == RS_GOAL ? KEY_A : KEY_B;   // coast home
            car->boost = (((keys & KEY_R) && g_game.nitro > 0) || edit_boosting()) && countdown <= 0 && car->mode != CAR_CRASH;
            if (countdown > 0) {
                // Hold the car on the line; the gas still revs the engine.
                if (countdown % 60 == 0) sound_play(SFX_BEEP);
                car_step(car, 0);
#ifdef WITH_VRD_SH2_SCENE
                // A stationary source grid must remain stationary through
                // the countdown, including on a bank. Let suspension settle
                // vertically, but hold the horizontal pose/velocity until GO.
                if((original_slot>=0
#ifdef WITH_RD_SOURCE
                    || rd_slot()>=0
#endif
                    ) && (car->x!=grid_x || car->z!=grid_z || car->vx || car->vz)){
                    if(sb_valid(car))sb_road_correct(car,grid_x,car->y,grid_z,0,car->vy,0);
                    car->x=grid_x;car->z=grid_z;car->vx=car->vz=0;
                }
#endif
                if (keys & KEY_A) {
                    car->rpm += (6800 - car->rpm) / 5;
                    car->throttle = 1;
                }
                if (--countdown == 0) {
                    sound_play(SFX_GO);
#ifdef WITH_SOURCE_MUSIC
                    if(source_audio)music_auto_cue(course_cue[auto_slot],0);
#endif
                    game_message("GO!", g_track ? "" : "CROSS THE LINE TO START A LAP", PAL_GREEN, 120);
                }
            } else {
                car_step(car, keys);
            }
            props_step(car);
            fx_step(car);
            sound_step(car);
            game_step(car);
            if (g_track) race_step(car, countdown <= 0);
            else edit_step(car);
#ifdef WITH_SOURCE_MUSIC
            if(source_audio && countdown<=0){
                if(g_race.state!=audio_state && g_race.state!=RS_RACING){
                    music_auto_cue(g_race.state==RS_GOAL?0x96:0x95,0);
                }else if(g_race.lap!=audio_lap && g_race.state==RS_RACING){
                    s32 next=g_race.lap+1;
                    if(next>=2&&next<=5)music_auto_cue(0x8a+next-2,0);
                }else if(g_race.cp_given!=audio_cp && g_race.mode==RACE_ARCADE && g_race.state==RS_RACING){
                    music_auto_event(0x85+auto_slot);
                }
                audio_lap=g_race.lap;audio_cp=g_race.cp_given;audio_state=g_race.state;
            }
#endif
#ifdef WITH_PRESENTATION
            if(rd_slot()>=0)previous_camera=cs;
#endif
            camera_step(&cs, car, view);
#ifdef WITH_PRESENTATION
            if(g_track && g_opt[OPT_REPLAY]!=REPLAY_OFF && countdown<=0){
                if(!(replay_tick++&1))replay_record_car(car,keys);
                if(car->mode==CAR_CRASH && !replay_crash)replay_crash=1;
                else if(car->mode!=CAR_CRASH)replay_crash=0;
            }
#endif
            acc -= len;
            steps++;
        }
        acc=sim_finish(acc,sim_step_cycles(g_opt[OPT_SPEED],g_opt[OPT_SLOWMO] && car->mode==CAR_AIR),steps);
        label_timer -= steps;
        if (g_new_best) {
            g_new_best = 0;
            if (!g_opt[OPT_AUTOSAVE]) save_system();
        }
        #ifdef WITH_VRD_SH2_SCENE
        source_ticks+=(u32)steps;
#endif
#ifdef WITH_PRESENTATION
        if(!sim_render_due(cycles(),last_draw,sim_render_period(r_graphics_style==GFX_GENESIS_SLOW,rd_slot()>=0))){
            wait_vblank();
#ifdef WITH_SOURCE_MUSIC
            music_tick();
#endif
            continue;
        }
#endif
        last_draw=cycles();
        if (g_opt[OPT_PAINT] == PAINT_RAINBOW) r_set_paint(paint_color(frame));
        frame++;
#ifdef WITH_VRD_SH2_SCENE
        vrd32x_sh2_set_tick(source_ticks);
#endif
        g_perf[0]=cycles()-frame_start;
#ifdef WITH_PRESENTATION
        if(rd_slot()>=0 && view!=VIEW_COCKPIT && cs.ready && previous_camera.ready && replay_contiguous(previous_camera.x,previous_camera.y,previous_camera.z,cs.x,cs.y,cs.z)){
            CamState visual=cs;
            u32 tick=sim_step_cycles(g_opt[OPT_SPEED],g_opt[OPT_SLOWMO] && car->mode==CAR_AIR);
            u32 frac=acc>=tick?256:acc*256/tick;
            visual.x=replay_mix(previous_camera.x,cs.x,frac);visual.y=replay_mix(previous_camera.y,cs.y,frac);visual.z=replay_mix(previous_camera.z,cs.z,frac);
            visual.lx=replay_mix(previous_camera.lx,cs.lx,frac);visual.ly=replay_mix(previous_camera.ly,cs.ly,frac);visual.lz=replay_mix(previous_camera.lz,cs.lz,frac);
            camera_frame(&cam,&visual,car,view);
#ifdef WITH_VRD_SH2_CAMERA
            cs.camera_blocked=visual.camera_blocked;
#endif
        }else
#endif
        camera_frame(&cam, &cs, car, view);
        g_perf[1]=cycles()-frame_start;
        r_begin(back_page(), &cam);
        g_perf[2]=cycles()-frame_start;
        if (g_track) {
#ifdef WITH_VRD_SH2_VEHICLES
            // Source Formula car is more detailed. Queue it before track
            // geometry so a dense terrain view cannot truncate its mesh.
            if((original_slot>=0
#ifdef WITH_RD_MODELS
                || (rd_slot()>=0 && rd_vehicle_kind<3)
#endif
               ) && (view!=VIEW_COCKPIT)
#ifdef WITH_VRD_SH2_CAMERA
               && !cs.camera_blocked
#endif
            )car_draw(car,0);
#endif
#ifdef WITH_RD_MODELS
            if(rd_slot()<0)
#endif
            race_draw_rivals();
            g_perf[3]=cycles()-frame_start;
            world_draw(car->x >> 8, car->z >> 8);
#ifdef WITH_RD_MODELS
            if(rd_slot()>=0)rd_traffic_draw_after_world(rd_slot());
#endif
            g_perf[4]=cycles()-frame_start;
            fx_draw_ground();
        } else {
            world_draw(car->x >> 8, car->z >> 8);
            fx_draw_ground();
            game_draw_world();
            props_draw();
            Car ghost;
            if (!g_opt[OPT_GHOST] && game_ghost(&ghost)) car_draw(&ghost, 1);
        }
#ifdef WITH_VRD_SH2_VEHICLES
        if(original_slot<0
#ifdef WITH_RD_MODELS
           && (rd_slot()<0 || rd_vehicle_kind>=3)
#endif
          )
#endif
        if (view != VIEW_COCKPIT) car_draw(car, 0);
#ifdef WITH_VRD_SH2_SCENE
        s32 source_headroom=(u32)original_slot<5?r_faces_free():640;
#endif
        g_perf[5]=cycles()-frame_start;
        r_flush();
        g_perf[6]=cycles()-frame_start;

        hud_begin();
        gameplay_fps_draw(4,149);
        if (g_track) race_hud(car, frame);
        draw_hud(car, &cam, view, label_timer, countdown);
        if (!g_track) { game_draw_stars(frame); edit_draw_sprites(frame); }
        fx_draw_sprites();

        // Pull the draw distance in when a frame comes close to two vblanks,
        // and let it back out while there is room. The haze hides the edge.
        u32 work = cycles() - frame_start;
        g_perf[7]=work;g_perf[8]=steps;
        if (work > 520000
#ifdef WITH_VRD_SH2_SCENE
            || source_headroom<100
#endif
        ) r_far = r_far - 50 < r_far_min ? r_far_min : r_far - 50;
        else if (work < 460000 && r_far < r_far_max
#ifdef WITH_VRD_SH2_SCENE
                 && source_headroom>150
#endif
        ) r_far = r_far+10>r_far_max?r_far_max:r_far+10;
        present();
#ifdef WITH_PRESENTATION
        if(replay_crash==1 && rd_slot()>=0 && (g_opt[OPT_REPLAY]==REPLAY_ARCADE || g_opt[OPT_REPLAY]==REPLAY_GENESIS)){
            replay_crash=2;circuit_replay(1);last=cycles();acc=0;prev=~REG_KEYINPUT;cs.ready=0;
        }
#endif
        if (g_track && race_done()) {
#ifdef WITH_SOURCE_MUSIC
            if(source_audio)music_auto_cue(0x8e,1);
#endif
            race_results();
#ifdef WITH_GENESIS_CHEATS
            if(vr_cheat_active()){vr_cheat_end();options_apply();}
#endif
            return 0;
        }
    }
}

int main(void)
{
    // BIOS-skipping emulators are not required to initialize affine BG2.
    // Explicit display, interrupt, and DMA state also makes cold/soft reset
    // deterministic before palette, OAM and VRAM initialization.
    *(volatile u16 *)0x04000208 = 0; // IME
    *(volatile u16 *)0x04000200 = 0; // IE
    *(volatile u16 *)0x04000202 = 0x3fff; // IF: acknowledge pending interrupts
    REG_DISPCNT = 0x0080; // force blank until initialization is complete
    for (u32 i=0;i<4;i++) *(volatile u16 *)(0x040000BA+i*12)=0; // DMA control high
    *(volatile u16 *)0x04000020 = 0x0100; // BG2PA
    *(volatile u16 *)0x04000022 = 0;      // BG2PB
    *(volatile u16 *)0x04000024 = 0;      // BG2PC
    *(volatile u16 *)0x04000026 = 0x0100; // BG2PD
    *(volatile u32 *)0x04000028 = 0;      // BG2X
    *(volatile u32 *)0x0400002C = 0;      // BG2Y
    REG_WAITCNT = 0x4317;          // faster ROM access with prefetch
    REG_GAME_THI_CNT = 0x00840000;       // game timers: free-running cycle counter
    REG_GAME_TLO_CNT = 0x00800000;
    r_init();
    world_init();
    hud_init();
    sound_init();
    save_init();
    options_apply();
#ifdef WITH_SOURCE_MUSIC
    music_set_auto(1); /* selection music is audible without visiting the jukebox */
#endif
    REG_DISPCNT = MODE4 | BG2_ON | OBJ_ON | OBJ_1D;

    race_records_load();

    s32 t = 0, mode = 0, course =
#ifdef WITH_VRD_SH2_SCENE
        TRACK_VRD_FIRST;
#else
        0;
#endif
    for (;;) {
        title_screen(&t);
        for (;;) {
            s32 m = mode_select(&t, &mode);
            if (m < 0) break;

            if (m == MODE_OPTIONS) { menu_freeze(); menu_options(); continue; }
            if (m == MODE_RECORDS) { menu_freeze(); menu_records(); continue; }
#ifdef WITH_SOURCE_MUSIC
            if (m == MODE_MUSIC) { menu_freeze(); menu_music(); continue; }
#endif
            if (m == MODE_CITY || m == MODE_EDITOR) {
#ifdef WITH_VRD_STUNT_GARAGE
                if(m==MODE_CITY && !stunt_car_select(0)){show_track(course);continue;}
#endif
                play(-1,-1,0,m==MODE_EDITOR);show_track(course);continue;
            }
            if (m == MODE_LOAD) {
                menu_freeze();
                s32 slot = menu_slot("LOAD GAME", 0);
                if (slot >= 0) { sound_play(SFX_START); play(slot, -1, 0, 0); show_track(course); }
                continue;
            }
            for (;;) {
                s32 c = course_select(&t, &course, m);
                if (c < 0) break;
#ifdef WITH_AIRBORNE_PREVIEW
                if(c>=TRACK_COUNT && c<TRACK_COUNT+AIRBORNE_BANK_COUNT){
#ifdef WITH_SOURCE_MUSIC
                    music_auto_cue(0,1);
#endif
                    airborne_run(c-TRACK_COUNT);show_track(course);t=0;continue;
                }
#endif
                // Legacy road studies still stay free-drive only. The
                // owner-private display-mesh build has actual source gates.
                while (play(-1, c,
#if defined(WITH_VRD_32X_TRACKS) && !defined(WITH_VRD_SH2_SCENE)
                    c>=TRACK_VRD_FIRST ? RACE_FREE :
#endif
                    m == MODE_ARCADE ? RACE_ARCADE : RACE_FREE, 0)) {}
                show_track(course);
                t = 0;
            }
        }
    }
}
