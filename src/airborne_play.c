/* Owner-private Airborne 2.7 road-bank exploration. The meshes and height
 * planes are donor-derived; controls/flight, scale, palette and spawns are
 * GBA adaptations, not the original arcade CPU physics or race rules. */
#include "airborne_play.h"
#ifdef WITH_AIRBORNE_PREVIEW
#include "airborne_geometry.h"
#include "hud.h"
#include "menu.h"
#include "sound.h"
#include "track.h"
#include "vrd32x_sh2_scene.h"
#include "car.h"
#ifdef WITH_PRESENTATION
#include "replay.h"
#endif

typedef struct {u16 first;u8 n,color;} AirPoly;
typedef struct {u16 first,count;s16 x,z;u16 radius;} AirGroup;
typedef struct {const Vec3 *v;const AirPoly *p;const AirGroup *g;u16 count;s32 ox,oz; s32 spawn[4],bounds[4];} AirScene;
typedef struct {s16 x,y,z;} AirModelVertex;
typedef struct {u16 ids[4];u8 n,color;} AirModelFace;
#include "airborne_play_data.h"
#include "airborne_menu_maps.h"
typedef struct {s32 x,y,z,heading,ymin,ymax;} AirStage;
typedef struct {u8 id[4];} AirCacheFace;
typedef struct {u16 first,count;s16 y;u16 half_y;} AirCacheGroup;
typedef struct {const Vec3 *v;const AirCacheFace *f;const AirCacheGroup *g;} AirCacheBank;
#include "airborne_staging_cache.h"
#ifdef WITH_PRESENTATION
#include "airborne_edge_data.h"
#include "airborne_hud_cache.h"
#endif
extern s32 cp_cos,cp_sin;
extern const AirBank air_banks[6];
extern volatile u16 *back_page(void);
extern void present(void);
extern void r_air_surface_cam(const Vec3 *,s32,u8);
#include "sim_clock.h"
#define AIR_STEP_CYCLES SIM_STEP_CYCLES
#define AIR_Q 256
#define AIR_SCALE AIR_NATIVE_SCALE
#define AIR_MIN_GLIDE 980
#define AIR_MAX_SPEED 1800
#define AIR_CANDIDATES 56
#define AIR_WING_STEPS 16
#define AIR_NO_HIT AIR_NO_SUPPORT
// Runtime-only; no SRAM format changes. Kept small and in the existing
// EWRAM safety budget. Exposed for the linked-binary regression probe.
typedef struct {s32 x,y,z,heading,speed,vy,pitch,roll,ground,wings,deployed,safe_x,safe_y,safe_z,safe_heading;u32 ticks,launches,landings,recoveries; s32 bank;} AirDrive;
AirDrive g_air_preview EWRAM_BSS;
#ifdef WITH_PRESENTATION
static u8 air_edge_warning;
typedef struct {AirDrive pose;u16 keys,reserved;} AirReplayFrame;
#endif
static s32 ab(s32 a){return a<0?-a:a;}
static s32 clamp(s32 a,s32 lo,s32 hi){return a<lo?lo:a>hi?hi:a;}
static s32 min(s32 a,s32 b){return a<b?a:b;}
static s32 max(s32 a,s32 b){return a>b?a:b;}
static s32 approach(s32 a,s32 target,s32 div){s32 d=target-a;return d?a+(d>0?max(1,d/div):min(-1,d/div)):a;}
static u32 timer(void){u32 h,l,c;do{h=REG_GAME_THI;l=REG_GAME_TLO;c=REG_GAME_THI;}while(h!=c);return (h<<16)|l;}
static s32 within(const AirScene *s,s32 x,s32 z,s32 pad){return x>=s->bounds[0]*AIR_Q-pad && x<=s->bounds[1]*AIR_Q+pad && z>=s->bounds[2]*AIR_Q-pad && z<=s->bounds[3]*AIR_Q+pad;}
/* Query the source X-strip index directly. Do not collapse multiple decks.
 * Only accept bounded slopes as suspension support; collision/landing is an
 * adaptation and does not assign original material semantics to flags. */
static s32 support(s32 bank,s32 x,s32 z,s32 lo,s32 hi,s32 ref,s32 highest){
    const AirScene *s=&air_scenes[bank];
    if(!within(s,x,z,0))return AIR_NO_HIT;
    return air_support_height(bank,x*AIR_SCALE+s->ox*AIR_Q,z*AIR_SCALE+s->oz*AIR_Q,lo,hi,ref,highest);
}
static AirVertex source_point(const AirScene *s,s32 x,s32 y,s32 z){
    return (AirVertex){x*AIR_SCALE+s->ox*AIR_Q,z*AIR_SCALE+s->oz*AIR_Q,-y*AIR_SCALE};
}
static s32 sweep_floor(AirDrive *a,s32 ox,s32 oy,s32 oz,s32 allow_start){
    const AirScene *s=&air_scenes[a->bank];AirContact h;
    AirVertex p=source_point(s,ox,oy,oz),q=source_point(s,a->x,a->y,a->z);
    if(!air_sweep_contact(a->bank,p,q,allow_start,&h))return 0;
    // Convert in source space first. Keep the contact point, not a later
    // frame endpoint that may be on the other side of the polygon.
    a->x=ox+(s32)(((a->x-ox)*(s32)h.time)/65536);
    a->z=oz+(s32)(((a->z-oz)*(s32)h.time)/65536);
    a->y=-(h.depth/AIR_SCALE);return 1;
}
// Follow the supported road layer in bounded increments. Do not snap across
// a gap or to a different vertical deck; use a slope-scaled allowance.
static s32 ground_path(AirDrive *a,s32 ox,s32 oz,s32 dx,s32 dz,s32 speed,s32 *floor){
    s32 n=max(1,(speed+2*AIR_Q-1)/(2*AIR_Q)),prev=a->y;
    for(s32 i=1;i<=n;i++){
        s32 x=ox+dx*i/n,z=oz+dz*i/n;
        s32 margin=AIR_Q/2+3*((speed+n-1)/n);
        s32 h=support(a->bank,x,z,prev-margin,prev+margin,prev,0);
        if(h==AIR_NO_HIT)return 0;
        // A height discontinuity greater than this limit is a ramp edge,
        // not a valid continuous suspension contact.
        if(ab(h-prev)>margin)return 0;
        prev=h;
    }
    *floor=prev;return 1;
}
void air_preview_reset(s32 bank){
    if((u32)bank>=AIRBORNE_BANK_COUNT)bank=0;
    AirDrive *a=&g_air_preview;const AirStage *s=&air_staging[bank];
    *a=(AirDrive){0};
#ifdef WITH_PRESENTATION
    air_edge_warning=0;
#endif
    a->bank=bank;a->x=a->safe_x=s->x;a->y=a->safe_y=s->y;a->z=a->safe_z=s->z;a->heading=a->safe_heading=s->heading;a->ground=1;
    s32 floor=support(bank,a->x,a->z,a->y-2*AIR_Q,a->y+2*AIR_Q,a->y,0);
    if(floor!=AIR_NO_HIT)a->y=a->safe_y=floor;
}
static void recover(AirDrive *a){
    const AirStage *s=&air_staging[a->bank];
    s32 floor=support(a->bank,a->safe_x,a->safe_z,a->safe_y-2*AIR_Q,a->safe_y+2*AIR_Q,a->safe_y,0);
    if(floor==AIR_NO_HIT){a->safe_x=s->x;a->safe_y=s->y;a->safe_z=s->z;a->safe_heading=s->heading;}
    else a->safe_y=floor;
#ifdef WITH_PRESENTATION
    air_edge_warning=0;
#endif
    a->x=a->safe_x;a->y=a->safe_y;a->z=a->safe_z;a->heading=a->safe_heading;a->speed=a->vy=a->pitch=a->roll=0;a->ground=1;a->wings=a->deployed=0;a->recoveries++;}
/* This is deliberately a separate mode, avoiding changes to any existing
 * car solver, race record, source timer, or course-selection state. */
void air_preview_step(u16 keys,u16 pressed){
    AirDrive *a=&g_air_preview;if((u32)a->bank>=AIRBORNE_BANK_COUNT){air_preview_reset(0);return;}const AirScene *s=&air_scenes[a->bank];a->ticks++;
    if(pressed&KEY_R)a->wings^=1;
    if(pressed&KEY_SELECT){recover(a);return;}
    if(a->deployed<a->wings*AIR_WING_STEPS)a->deployed++;
    if(a->deployed>a->wings*AIR_WING_STEPS)a->deployed--;
    s32 steer=!!(keys&KEY_RIGHT)-!!(keys&KEY_LEFT),nose=!!(keys&KEY_UP)-!!(keys&KEY_DOWN);
#ifdef WITH_PRESENTATION
    s32 assist=!g_opt[OPT_AIR_ASSIST];
    if(air_edge_warning)air_edge_warning--;
    // Holding gas and UP deploys wings even if the player has not learned R.
    if(assist && a->ground && nose>0 && (keys&KEY_A))a->wings=1;
#endif
    // Braking goes through zero before reverse engages; no reverse thrust
    // in flight. Pitch trades speed for altitude, with a bounded stall.
    if(keys&KEY_B){
#ifdef WITH_PRESENTATION
        if(assist && !a->ground && a->deployed && a->speed>0)a->speed=max(0,a->speed-18);
        else
#endif
        if(a->speed>0)a->speed=max(0,a->speed-48);
        else if(a->ground)a->speed=max(-520,a->speed-14);
        else a->speed=0;
    }else if(keys&KEY_A){
        s32 thrust=a->ground?22:6-a->pitch/6;
        a->speed=clamp(a->speed+thrust,-520,AIR_MAX_SPEED);
    }else if(a->speed>0)a->speed=max(0,a->speed-5);
    else if(a->speed<0)a->speed=min(0,a->speed+5);
    if(!a->ground && (keys&KEY_L))a->speed=a->speed>0?max(0,a->speed-25):min(0,a->speed+25);
    s32 speed=ab(a->speed);
    s32 turn=speed?1+(speed>>(a->ground?7:8)):0;
#ifdef WITH_PRESENTATION
    // In guided mode, permit a slow stationary turn without
    // gas/brake. RAW retains the original velocity-dependent steering.
    if(assist && a->ground){
        // Guided corner entry: at high speed a fully deflected wheel
        // progressively reduces speed rather than requiring the player to
        // hold brake/reverse. Preserve RAW and straight-line flight runs.
        if(steer && !a->wings && speed>900 && a->speed>0){
            a->speed=max(900,a->speed-36);speed=a->speed;
        }
        turn=speed?min(1+(speed>>7),speed>1300?6:8):((!(keys&(KEY_A|KEY_B)))?4:0);
    }
#endif
    a->heading=(a->heading+steer*turn*(a->speed<0?-1:1))&1023;
    a->roll=approach(a->roll,steer*(a->ground?3:20),3);
    s32 oldy=a->y,oldx=a->x,oldz=a->z;
    s32 dx=isin(a->heading)*a->speed/16384,dz=icos(a->heading)*a->speed/16384;
    a->x+=dx;a->z+=dz;
    if(!within(s,a->x,a->z,128*AIR_Q)){recover(a);return;}
    s32 was_ground=a->ground;
    if(a->ground){
        // Surface reference prevents jumping to the roof of an underpass.
        s32 floor=AIR_NO_HIT;
        s32 liftoff=a->wings && a->deployed==AIR_WING_STEPS && a->speed>=AIR_MIN_GLIDE && nose>0;
        if(!liftoff && ground_path(a,oldx,oldz,dx,dz,speed,&floor)){
            if(floor!=AIR_NO_HIT){
                a->vy=floor-oldy;a->y=floor;
                s32 pitch=clamp(iatan2(a->speed<0?-a->vy:a->vy,max(speed,1)),-80,80);
                a->pitch=approach(a->pitch,pitch,2);
                // Save only a supported, reasonably level vehicle footprint.
                if(ab(a->vy)<AIR_Q && (a->ticks&15)==0){
                    s32 fx=isin(a->heading)/8,fz=icos(a->heading)/8;
                    s32 sx=fz/2,sz=-fx/2;
                    if(support(a->bank,a->x+fx+sx,a->z+fz+sz,a->y-2*AIR_Q,a->y+2*AIR_Q,a->y,0)!=AIR_NO_HIT &&
                       support(a->bank,a->x+fx-sx,a->z+fz-sz,a->y-2*AIR_Q,a->y+2*AIR_Q,a->y,0)!=AIR_NO_HIT &&
                       support(a->bank,a->x-fx+sx,a->z-fz+sz,a->y-2*AIR_Q,a->y+2*AIR_Q,a->y,0)!=AIR_NO_HIT &&
                       support(a->bank,a->x-fx-sx,a->z-fz-sz,a->y-2*AIR_Q,a->y+2*AIR_Q,a->y,0)!=AIR_NO_HIT){
                        a->safe_x=a->x;a->safe_y=a->y;a->safe_z=a->z;a->safe_heading=a->heading;
                    }
                }
                return;
            }
        }
#ifdef WITH_PRESENTATION
        // Keep closed-wing guided driving on verified support at any speed.
        // Deliberate jumps remain available with wings selected or RAW.
        if(assist && !liftoff && !a->wings && !a->deployed){
            // Brake progressively at the last actually supported point.
            // This leaves room for reversing or steering rather than an
            // abrupt stop one whole step away from the road boundary.
            a->x=oldx;a->z=oldz;a->y=oldy;a->vy=0;
            s32 part=2,partial=AIR_NO_HIT;
            while(part<=8 && (dx/part||dz/part)){
                if(ground_path(a,oldx,oldz,dx/part,dz/part,max(1,speed/part),&partial)){
                    a->x=oldx+dx/part;a->z=oldz+dz/part;a->y=partial;break;
                }
                part*=2;
            }
            a->speed=part<=8?a->speed/part:0;
            air_edge_warning=45;return;
        }
#endif
        a->ground=0;a->launches++;a->vy=clamp(a->vy,-2*AIR_Q,5*AIR_Q);
        if(liftoff){a->vy=max(a->vy,180);a->pitch=max(a->pitch,12);}
    }
    a->pitch=clamp(a->pitch+nose*2,-60,55);
#ifdef WITH_PRESENTATION
    // Guided landing: with wings open, air brake and neutral pitch gently
    // reduce positive vertical momentum; never fabricate a support plane.
    if(assist && (keys&KEY_L) && !nose && a->pitch>0)a->pitch=max(0,a->pitch-2);
#endif
    if(!nose && a->pitch)a->pitch+=a->pitch>0?-1:1;
    // Independent energy-limited arcade glide model. At low speed the
    // wings cannot sustain flight; pitch and air brakes trade speed/lift.
    s32 lift=0;
    if(a->deployed && a->speed>=AIR_MIN_GLIDE){lift=(21+(a->speed-AIR_MIN_GLIDE)/48+a->pitch/7)*a->deployed/AIR_WING_STEPS;if(keys&KEY_L)lift-=12;}
    a->vy=clamp(a->vy-32+lift,-7*AIR_Q,2*AIR_Q);
    a->y+=a->vy;
    // Swept contact handles rising terrain even when world-Y velocity is
    // positive. It rejects upward crossings through an overhead deck.
    if(sweep_floor(a,oldx,oldy,oldz,!was_ground)){
        a->ground=1;a->landings++;
        if(a->vy< -4*AIR_Q)a->speed/=2;
        a->vy=0;a->pitch=approach(a->pitch,0,2);a->roll=approach(a->roll,0,2);
    }
    if(a->y<(air_staging[a->bank].ymin-192)*AIR_Q || a->y>(air_staging[a->bank].ymax+600)*AIR_Q)recover(a);
}
static void model_draw(const AirModelVertex *v,s32 nv,const AirModelFace *faces,s32 nf,const AirDrive *a,s32 wing){
    if(nv<3 || nv>R_SOURCE_MAX_VERTICES)return;
    Vec3 *cache=r_source_cache;
    s32 h=a->heading,p=a->pitch,r=a->roll;
    s32 sh=isin(h),ch=icos(h),sp=isin(p),cp=icos(p),sr=isin(r),cr=icos(r);
    for(s32 i=0;i<nv;i++){
        // Source local vertex scale /32 -> Q4 /2. Folding is adapted;
        // the fully deployed wing is the original local model exactly.
        s32 x=v[i].x/2,y=v[i].y/2,z=v[i].z/2;
        if(wing){x=x*a->deployed/AIR_WING_STEPS;y+=ab(v[i].x)*(AIR_WING_STEPS-a->deployed)/(AIR_WING_STEPS*8);}
        s32 t=(x*cr+y*sr)>>14;y=(y*cr-x*sr)>>14;x=t;
        t=(y*cp+z*sp)>>14;z=(z*cp-y*sp)>>14;y=t;
        t=(x*ch+z*sh)>>14;z=(z*ch-x*sh)>>14;x=t;
        Vec3 q;r_xform_q4((a->x>>4)+x,(a->y>>4)+y+8,(a->z>>4)+z,&q);
        cache[i]=(Vec3){(q.x+8)>>4,(q.y+8)>>4,(q.z+8)>>4};
        r_source_projected[i].info=r_source_outcode(cache[i].x,cache[i].y,cache[i].z);
    }
    r_source_begin_prepared(cache);
    for(s32 i=0;i<nf;i++){
        u8 color=faces[i].color;
#ifdef WITH_PRESENTATION
        if(r_graphics_style>=2)color=(wing?air_car2wing_shaded:air_car2_shaded)[i];
#endif
        r_source_indexed_face(faces[i].ids,faces[i].n,color,0);
    }
}
static void draw_car(const AirDrive *a){
    model_draw(air_car2_v,sizeof air_car2_v/sizeof *air_car2_v,air_car2_f,sizeof air_car2_f/sizeof *air_car2_f,a,0);
    if(a->deployed)model_draw(air_car2wing_v,sizeof air_car2wing_v/sizeof *air_car2wing_v,air_car2wing_f,sizeof air_car2wing_f/sizeof *air_car2wing_f,a,1);
}
// Conservative camera-space bounds for both level driving and steep flight.
// A horizontal group cylinder is transformed with the actual camera pitch.
// The extra margin covers Q14 transform and Q4 rounding of all source points.
static s32 air_group_visible(const AirGroup *g,const AirCacheGroup *c){
    Vec3 v;r_xform(g->x,c->y,g->z,&v);
    s32 r=g->radius+4,h=c->half_y+4,cc=ab(cp_cos),ss=ab(cp_sin);
    s32 yr=((h*cc+r*ss+16383)>>14)+4,zr=((h*ss+r*cc+16383)>>14)+4;
    s32 zmax=v.z+zr;
    if(zmax<24 || v.z-zr>r_far)return 0;
    if((ab(v.x)-r)*5>zmax*4 || (ab(v.y)-yr)*15>zmax*8)return 0;
    return 1;
}
static s32 air_draw_scene(void){
    const AirDrive *a=&g_air_preview;if((u32)a->bank>=AIRBORNE_BANK_COUNT)return r_faces_free();const AirScene *s=&air_scenes[a->bank];const AirCacheBank *b=&air_cache_banks[a->bank];
    // Sort by distance and then source order. A batch uses the same storage
    // as the original distance and ID arrays. Continue past it only when
    // more candidates exist and the face queue can still accept terrain.
    u32 candidates[AIR_CANDIDATES],first=0;
    s32 x=a->x>>8,z=a->z>>8;
    draw_car(a);
#ifdef WITH_PRESENTATION
    s32 edge_budget=32,edge_attempts=64;
#endif
    s32 headroom=r_faces_free(),primary_headroom=headroom;
    while(headroom>4){
        s32 count=0,more=0;
        for(s32 i=0;i<s->count;i++){
            const AirGroup *g=&s->g[i];if(!air_group_visible(g,&b->g[i]))continue;
            u32 d=max(0,ab(g->x-x)+ab(g->z-z)-g->radius);
            u32 key=(d<<16)|(u32)i;
            if(key<first)continue;
            if(count==AIR_CANDIDATES){
                more=1;
                if(key>=candidates[count-1])continue;
            }
            s32 j=count<AIR_CANDIDATES?count++:count-1;
            while(j && key<candidates[j-1]){candidates[j]=candidates[j-1];j--;}
            candidates[j]=key;
        }
        for(s32 j=0;j<count && r_faces_free()>4;j++){
            u32 group=candidates[j]&65535;
            const AirGroup *g=&s->g[group];const AirCacheGroup *cg=&b->g[group];
            Vec3 *cache=r_source_cache;const Vec3 *v=b->v+cg->first;
            // Each exact Q4 position is transformed at most once in its group.
            if(cg->count>R_SOURCE_MAX_VERTICES)continue;
            r_source_q4_prepare(v,cache,cg->count);
            for(s32 k=0;k<g->count && r_faces_free()>4;k++){
                s32 id=g->first+k;const AirPoly *p=&s->p[id];const AirCacheFace *f=&b->f[id];
                u16 ids[4]={f->id[0],f->id[1],f->id[2],f->id[3]};
                u8 color=p->color;
#ifdef WITH_PRESENTATION
                if(r_graphics_style>=2)color=air_terrain_shades[a->bank][id];
#endif
                u8 *queued=r_source_indexed_face(ids,p->n,color,R_SOURCE_AIR_SURFACE|4);
                (void)queued;
#ifdef WITH_PRESENTATION
                // Spend the shared edge budget only on queued, near faces.
                if(queued && r_graphics_style>=2 && edge_budget>0 && edge_attempts>0 && (candidates[j]>>16)<420 && r_faces_free()>80){
                    u8 mask=air_edge_masks[a->bank][id];
                    for(s32 i=0;i<p->n && edge_budget>0 && edge_attempts>0;i++)if(mask&(1<<i)){
                        edge_attempts--;
                        edge_budget-=r_source_line_cam(&cache[f->id[i]],&cache[f->id[(i+1)%p->n]],COLOR(M_LINE,2));
                    }
                }
#endif
            }
        }
        headroom=r_faces_free();
        // Keep the range's queue feedback tied to the original near set.
        if(!first)primary_headroom=headroom;
        if(!more)break;
        first=candidates[count-1]+1;
    }
    return primary_headroom;
}
void air_preview_draw(void){
    air_draw_scene();
}
static void air_update_range(s32 headroom,u32 work){
    if(headroom<32 || work>520000u)r_far=max(r_far_min,r_far-48);
    else if(headroom>140 && work<460000u)r_far=min(r_far_max,r_far+16);
}
static void digits(char *s,s32 n){n=clamp(n,0,999);s[0]='0'+(n/100)%10;s[1]='0'+(n/10)%10;s[2]='0'+n%10;s[3]=0;}
#ifdef WITH_PRESENTATION
/* Overview from the same source geometry as the course browser. The marker
 * uses the same centered aspect-preserving coordinate convention. */
static void air_map_hud(const AirDrive *a){
    const u16 *src=air_hud_maps[a->bank];
    volatile u16 *page=back_page();s32 half=r_half_pending;
    for(s32 y=0;y<34;y++){
        if(half && (y&1))continue;
        volatile u16 *row=page+((half?(31+y)>>1:31+y)*120)+92;
        const u16 *packed=src+25*y;
        for(s32 x=0;x<25;x++)row[x]=packed[x];
    }
    const s32 *transform=air_hud_transform[a->bank];
    s32 mx=transform[0],mz=transform[1],scale=transform[2];
    s32 x=clamp(25+((a->x>>8)-mx)*scale/4096,1,48),y=clamp(16-((a->z>>8)-mz)*scale/4096,1,32);
    // 2x3 yellow marker stays inside the minimap and is visible at half rows.
    for(s32 j=y-1;j<=y+1;j++)page[(half?(31+j)>>1:31+j)*120+92+x/2]=0x4444;
    s32 nx=clamp(x+isin(a->heading)*4/16384,0,49),ny=clamp(y-icos(a->heading)*4/16384,0,33);
    page[(half?(31+ny)>>1:31+ny)*120+92+nx/2]=0x0a0a;
}
// Bounded approach survey for the HUD. It is not a prediction of a
// guaranteed touchdown: the player remains in full control. Test the
// prospective surface and both sides of a vehicle-width landing lane,
// keeping the surveyed surface's actual height layer.
typedef struct {s32 below,ahead;u8 width;} AirGuide;
static AirGuide air_survey(const AirDrive *a){
    AirGuide g={AIR_NO_HIT,AIR_NO_HIT,0};
    if(a->ground)return g;
    s32 lo=a->y-600*AIR_Q,hi=a->y+8*AIR_Q;
    g.below=support(a->bank,a->x,a->z,lo,a->y,a->y,1);
    s32 advance=max(20*AIR_Q,ab(a->speed)*16);
    s32 sn=isin(a->heading),cs=icos(a->heading);
    s32 px=a->x+sn*advance/16384,pz=a->z+cs*advance/16384;
    g.ahead=support(a->bank,px,pz,lo,hi,a->y,1);
    if(g.ahead!=AIR_NO_HIT){
        s32 sx=cs/8,sz=-sn/8; // eight world units either side
        g.width=1;
        if(support(a->bank,px+sx,pz+sz,g.ahead-4*AIR_Q,g.ahead+4*AIR_Q,g.ahead,0)!=AIR_NO_HIT)g.width++;
        if(support(a->bank,px-sx,pz-sz,g.ahead-4*AIR_Q,g.ahead+4*AIR_Q,g.ahead,0)!=AIR_NO_HIT)g.width++;
    }
    return g;
}
static void air_replay(void){
    if(replay_count()<2 || g_opt[OPT_REPLAY]==REPLAY_OFF)return;
    AirDrive saved=g_air_preview;ReplayCursor c;
    replay_cursor_init(&c,0,1,timer(),~REG_KEYINPUT&1023);c.hold_end=1;sound_silence();
    for(;;){if(!replay_cursor_step(&c,timer(),~REG_KEYINPUT&1023))break;
        AirReplayFrame f,next;if(!replay_read(c.pos,&f))break;
        AirDrive a=f.pose;
        if(c.frac && replay_read(c.pos+1,&next) && a.recoveries==next.pose.recoveries && a.bank==next.pose.bank && replay_contiguous(a.x,a.y,a.z,next.pose.x,next.pose.y,next.pose.z)){
#define AIR_MIX(field) a.field=replay_mix(a.field,next.pose.field,c.frac)
            AIR_MIX(x);AIR_MIX(y);AIR_MIX(z);AIR_MIX(speed);AIR_MIX(vy);AIR_MIX(pitch);AIR_MIX(roll);AIR_MIX(deployed);
#undef AIR_MIX
            a.heading=replay_angle(a.heading,next.pose.heading,c.frac,1024);
        }
        g_air_preview=a;
        s32 angle=a.heading,range=68,rise=42;
        if(c.view==0){angle+=192;range=90;rise=60;}else if(c.view==2){range=24;rise=130;}else if(c.view==3){range=12;rise=12;}else if(c.view==4){angle+=c.time*4;range=80;rise=45;}else if(c.view==5){angle+=512;range=80;rise=45;}else if(c.view==6){range=120;rise=100;}
        angle+=c.azimuth;range=range*c.zoom/128;rise=(rise+c.elevation)*c.zoom/128;if(rise<8)rise=8;
        Camera cam={(a.x>>8)-isin(angle)*range/16384,(a.y>>8)+rise,(a.z>>8)-icos(angle)*range/16384,angle,iatan2(rise-6,range)};
        r_begin(back_page(),&cam);air_preview_draw();r_flush();hud_begin();replay_hud(&c,"AIRBORNE REPLAY",ab(a.speed)/16,f.keys);present();
    }
    g_air_preview=saved;
}
#endif
void airborne_run(s32 bank){
    if((u32)bank>=AIRBORNE_BANK_COUNT)return;
    track_load(-1);r_set_scene(SCENE_HIGHLAND);
#ifdef WITH_PRESENTATION
    r_init_palette(g_opt[OPT_TIME],paint_color(0));
#else
    r_init_palette(g_opt[OPT_TIME],RGB15(29,5,3));
#endif
    sound_silence();
    air_preview_reset(bank);AirDrive *a=&g_air_preview;
#ifdef WITH_PRESENTATION
    replay_begin_session(sizeof(AirReplayFrame));
#endif
    s32 preset=g_opt[OPT_RENDER_RANGE];
    r_set_half_lines(preset>=3);
    if(preset==5)r_set_far(400,400,1300,2000);
    else if(preset==3)r_set_far(560,560,1300,2000);
    else if(preset==2)r_set_far(720,720,1300,2000);
    else if(preset==1)r_set_far(960,960,1300,2000);
    else if(preset==4){r_set_far(1200,2400,1300,2000);r_far=1500;}
    else r_set_far(960,2000,1300,2000);
#ifdef WITH_PRESENTATION
    if(r_graphics_style>=2 && (preset==0||preset==4)){r_set_far(1200,2400,1300,2000);r_far=1500;}
#endif
    u32 last=timer(),acc=0,last_draw=last-5u*AIR_STEP_CYCLES;u16 prev=~REG_KEYINPUT&1023,pending=0;
    Car audio={0};
#ifdef WITH_PRESENTATION
    AirGuide guide={AIR_NO_HIT,AIR_NO_HIT,0};u32 guide_tick=0;u8 guide_ready=0;
#endif
    for(;;){
        u16 keys=~REG_KEYINPUT&1023,pressed=keys&~prev;prev=keys;if(pressed&KEY_START)break;
#ifdef WITH_PRESENTATION
        if((pressed&KEY_SELECT)&&(keys&KEY_L)&&replay_count()>1 && g_opt[OPT_REPLAY]!=REPLAY_OFF){air_replay();last=timer();acc=0;pending=0;guide_ready=0;prev=~REG_KEYINPUT&1023;continue;}
#endif
        pending|=pressed;
        u32 now=timer(),elapsed=now-last;last=now;
        // Identical game-speed policy to the legacy circuit engine.
        acc=sim_accumulate(acc,elapsed,sim_step_cycles(g_opt[OPT_SPEED],g_opt[OPT_SLOWMO]&&!a->ground));
        s32 steps=0;
        while(steps<SIM_CATCHUP_LIMIT){
            u32 len=sim_step_cycles(g_opt[OPT_SPEED],g_opt[OPT_SLOWMO]&&!a->ground);
            if(acc<len)break;
            air_preview_step(keys,pending);pending=0;acc-=len;steps++;
#ifdef WITH_PRESENTATION
            if(!(a->ticks&1) && g_opt[OPT_REPLAY]!=REPLAY_OFF){AirReplayFrame f={*a,keys&1023,0};replay_push(&f);}
#endif
            audio.mode=a->ground?CAR_GROUND:CAR_AIR;audio.rpm=1000+ab(a->speed)*3;audio.throttle=!!(keys&KEY_A);audio.vz=ab(a->speed);sound_step(&audio);
        }
        acc=sim_finish(acc,sim_step_cycles(g_opt[OPT_SPEED],g_opt[OPT_SLOWMO]&&!a->ground),steps);
#ifdef WITH_PRESENTATION
        if(!sim_render_due(timer(),last_draw,sim_render_period(r_graphics_style==1,0))){while(REG_VCOUNT>=SCREEN_H){}while(REG_VCOUNT<SCREEN_H){}continue;}
#endif
        last_draw=timer();
        s32 range=54+(ab(a->speed)>>7);s32 rise=a->ground?26:42;
#ifdef WITH_PRESENTATION
        if(!g_opt[OPT_AIR_ASSIST]){range-=a->ground?7:2;rise-=a->ground?7:4;}
#endif
        Camera cam={ (a->x>>8)-isin(a->heading)*range/16384,(a->y>>8)+rise,(a->z>>8)-icos(a->heading)*range/16384,a->heading,iatan2(rise-6,range
#ifdef WITH_PRESENTATION
        +(!g_opt[OPT_AIR_ASSIST]?12+(ab(a->speed)>>7):0)
#endif
        )};
        s32 floor=support(bank,cam.x*AIR_Q,cam.z*AIR_Q,(cam.y-90)*AIR_Q,min((cam.y+10)*AIR_Q,a->y+8*AIR_Q),a->y,0);
        if(floor!=AIR_NO_HIT && cam.y<(floor>>8)+14){cam.y=(floor>>8)+14;cam.pitch=iatan2(cam.y-(a->y>>8)-6,range);}
        r_begin(back_page(),&cam);
        s32 primary_headroom=air_draw_scene();
        r_flush();
        // Include the full draw in the work measurement before presentation waits.
        air_update_range(primary_headroom,timer()-now);
        hud_begin();gameplay_fps_draw(4,127);char val[4],name[]="AIRBORNE BANK 1";name[14]='1'+bank;
        hud_text(4,4,name,0,PAL_CYAN);hud_text_right(236,4,a->ground?"DRIVE":"AIR",0,a->ground?PAL_WHITE:PAL_YELLOW);
        digits(val,ab(a->speed)/16);hud_text(4,15,a->speed<0?"REV":"SPEED",0,PAL_WHITE);hud_text(40,15,val,0,PAL_YELLOW);
        hud_text_right(236,15,a->wings?(a->deployed==AIR_WING_STEPS?"WINGS OPEN":"WINGS MOVING"):"WINGS OFF",0,PAL_GREEN);
        if(!a->ground && a->speed<AIR_MIN_GLIDE)hud_text_centered(29,"LOW GLIDE SPEED",0,PAL_RED);
#ifdef WITH_PRESENTATION
        air_map_hud(a);
        if(!a->ground){
            if(!guide_ready || a->ticks-guide_tick>=8){guide=air_survey(a);guide_tick=a->ticks;guide_ready=1;}
            if(guide.below!=AIR_NO_HIT){digits(val,(a->y-guide.below)>>8);hud_text(4,39,"ALT",0,PAL_WHITE);hud_text(28,39,val,0,PAL_YELLOW);}else hud_text(4,39,"NO SURFACE BELOW",0,PAL_RED);
            const char *hint=guide.width==3?"CLEAR AREA AHEAD":guide.width?"NARROW / SLOPE AHEAD":"NO GROUND AHEAD";
            hud_text(4,50,hint,0,guide.width==3?PAL_GREEN:PAL_YELLOW);
        }else guide_ready=0;
        if(!a->ground){} // flight guidance takes precedence over driving hints
        else if(air_edge_warning)hud_text_centered(27,"EDGE - RELEASE GAS TO TURN",0,PAL_YELLOW);
        else if(a->wings&&a->deployed==AIR_WING_STEPS&&a->speed>=AIR_MIN_GLIDE)hud_text_centered(27,"UP TO TAKE OFF",0,PAL_GREEN);
        else if(!a->wings&&!g_opt[OPT_AIR_ASSIST])hud_text_centered(27,"GAS + UP TO FLY",0,PAL_GREEN);
        hud_text_centered(140,"A GAS  B BRAKE  R WINGS  U/D PITCH",0,PAL_WHITE);
        hud_text_centered(150,"L BRAKE  L+SEL REPLAY  SEL RESET",0,PAL_WHITE);present();
#else
        hud_text_centered(140,"A GAS B REV R WINGS U/D PITCH",0,PAL_WHITE);hud_text_centered(150,"L AIR BRAKE  SEL RESET  START EXIT",0,PAL_WHITE);present();
#endif
    }
    sound_silence();r_set_half_lines(0);r_half_pending=0;
}
// ROM-resident source polygon thumbnail; no live world render or collision
// queries on the course screen. Width 102 and height 68 match normal maps.
void airborne_course_map(volatile u16 *page,s32 bank,s32 x0,s32 y0){
    if((u32)bank>=AIRBORNE_BANK_COUNT || x0<0 || (x0&1) || x0+102>240 || y0<0 || y0+68>160)return;
    const u16 *src=airborne_menu_maps[bank];
    for(s32 y=0;y<68;y++){
        volatile u16 *dst=page+(y0+y)*120+x0/2;
        for(s32 x=0;x<51;x++)dst[x]=*src++;
    }
}
#endif
