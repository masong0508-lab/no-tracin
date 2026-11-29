/* A native bank must fill its available face slots even on wide views. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "render.c"
#include "airborne_play.c"

u8 g_opt[OPT_COUNT];
void hspan(volatile u16 *p,s32 n,u32 color){while(n-->0)*p++=(u16)color;}

static u16 actual[SCREEN_H*SCREEN_W/2], expected[SCREEN_H*SCREEN_W/2];
static Face expected_faces[MAX_FACES];
static s16 expected_heads[BUCKETS];
static unsigned extra_only_pressure,primary_pressure,extra_only_growth;

typedef struct {s32 distance,index;} RankedGroup;
static int compare_groups(const void *a,const void *b){
    const RankedGroup *g=a,*h=b;
    return g->distance==h->distance?g->index-h->index:g->distance-h->distance;
}

static void reference_draw(const AirDrive *a,s32 limit){
    const AirScene *s=&air_scenes[a->bank];
    const AirCacheBank *b=&air_cache_banks[a->bank];
    RankedGroup ordered[s->count];
    s32 count=0;
    for(s32 i=0;i<s->count;i++){
        const AirGroup *g=&s->g[i];
        if(!air_group_visible(g,&b->g[i]))continue;
        s32 distance=max(0,ab(g->x-(a->x>>8))+ab(g->z-(a->z>>8))-g->radius);
        ordered[count++]=(RankedGroup){distance,i};
    }
    qsort(ordered,count,sizeof(*ordered),compare_groups);
    draw_car(a);
    for(s32 j=0;j<count && j<limit && r_faces_free()>4;j++){
        s32 group=ordered[j].index;
        const AirGroup *g=&s->g[group];
        const AirCacheGroup *cache=&b->g[group];
        r_source_q4_prepare(b->v+cache->first,r_source_cache,cache->count);
        for(s32 k=0;k<g->count && r_faces_free()>4;k++){
            s32 id=g->first+k;
            const AirPoly *p=&s->p[id];
            const AirCacheFace *f=&b->f[id];
            u16 vertices[4]={f->id[0],f->id[1],f->id[2],f->id[3]};
            r_source_indexed_face(vertices,p->n,p->color,R_SOURCE_AIR_SURFACE|4);
        }
    }
}

static void begin_frame(u16 *page,s32 reserved){
    memset(page,0,sizeof(actual));
    memset(faces,0,sizeof(faces));
    memset(heads,-1,sizeof(heads));
    face_count=reserved;
    target=page;
}

static int compare_frame(const AirDrive *a,s32 reserved,s32 far){
    s32 rise=a->ground?26:42,range=54+(ab(a->speed)>>7);
    int guided=!g_opt[OPT_AIR_ASSIST];
    if(guided){range-=a->ground?7:2;rise-=a->ground?7:4;}
    s32 yaw=a->heading,pitch=iatan2(rise-6,range+(guided?12+(ab(a->speed)>>7):0));
    cy_cos=icos(yaw);cy_sin=isin(yaw);
    cam_x=(a->x>>8)-isin(yaw)*range/16384;
    cam_y=(a->y>>8)+rise;
    cam_z=(a->z>>8)-icos(yaw)*range/16384;
    s32 floor=support(a->bank,cam_x*AIR_Q,cam_z*AIR_Q,(cam_y-90)*AIR_Q,
                      min((cam_y+10)*AIR_Q,a->y+8*AIR_Q),a->y,0);
    if(floor!=AIR_NO_HIT && cam_y<(floor>>8)+14){
        cam_y=(floor>>8)+14;
        pitch=iatan2(cam_y-(a->y>>8)-6,range);
    }
    cp_cos=icos(pitch);cp_sin=isin(pitch);
    r_set_far(1200,2400,1300,2000);
    r_far=far;
    begin_frame(expected,reserved);
    reference_draw(a,56);
    s32 expected_headroom=r_faces_free();
    begin_frame(expected,reserved);
    reference_draw(a,air_scenes[a->bank].count);
    s32 count=face_count;
    memcpy(expected_faces,faces,sizeof(faces));
    memcpy(expected_heads,heads,sizeof(heads));
    r_flush();
    begin_frame(actual,reserved);
    s32 headroom=air_draw_scene();
    r_flush();
    int valid=1;
    if(headroom!=expected_headroom){
        fprintf(stderr,"Airborne bank %d step %u %s reserved %d primary headroom %d/%d\n",
                a->bank+1,a->ticks,guided?"guided":"raw",reserved,headroom,expected_headroom);
        valid=0;
    }
    if(expected_headroom>=32 && r_faces_free()<32){
        extra_only_pressure++;
        air_update_range(headroom,480000);
        if(r_far!=far){
            fprintf(stderr,"Airborne bank %d step %u %s range fell to %d under extra-only pressure (%d primary, %d total free)\n",
                    a->bank+1,a->ticks,guided?"guided":"raw",r_far,expected_headroom,r_faces_free());
            valid=0;
        }
    }
    if(expected_headroom<32){
        primary_pressure++;
        air_update_range(headroom,480000);
        if(r_far!=far-48)valid=0;
    }
    if(far==2384 && expected_headroom>140 && r_faces_free()<=140){
        extra_only_growth++;
        air_update_range(headroom,459999);
        if(r_far!=2400)valid=0;
    }
    if(count!=face_count || memcmp(expected_faces,faces,sizeof(faces)) ||
       memcmp(expected_heads,heads,sizeof(heads)) || memcmp(expected,actual,sizeof(actual))){
        fprintf(stderr,"Airborne bank %d step %u reserved %d queued %d/%d faces\n",a->bank+1,a->ticks,reserved,face_count,count);
        return 0;
    }
    return valid;
}

static void check_range_policy(void){
    static const struct {s32 far,headroom;u32 work;s32 expected;} cases[]={
        {2000,31,460000,1952}, {2000,32,460000,2000},
        {2000,140,459999,2000}, {2000,141,459999,2016},
        {2000,141,460000,2000}, {2000,141,520000,2000},
        {2000,141,520001,1952}, {1210,31,460000,1200},
        {2390,141,459999,2400},
    };
    r_set_far(1200,2400,1300,2000);
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);i++){
        r_far=cases[i].far;
        air_update_range(cases[i].headroom,cases[i].work);
        assert(r_far==cases[i].expected);
    }
    static const s32 fixed[]={400,560,720,960};
    for(unsigned i=0;i<sizeof(fixed)/sizeof(*fixed);i++){
        r_set_far(fixed[i],fixed[i],1300,2000);
        air_update_range(4,520001);
        assert(r_far==fixed[i]);
        air_update_range(141,459999);
        assert(r_far==fixed[i]);
    }
}

int main(void){
    r_init();
    r_style_set(0,0);
    check_range_policy();
    unsigned checked=0,matched=0;
    for(s32 mode=0;mode<=1;mode++)for(s32 bank=0;bank<AIRBORNE_BANK_COUNT;bank++){
        g_opt[OPT_AIR_ASSIST]=mode;
        air_preview_reset(bank);
        for(s32 tick=1;tick<=350;tick++){
            u16 keys=tick<90?KEY_A:tick<185?KEY_A|KEY_UP:tick<275?KEY_B|KEY_L|KEY_DOWN:KEY_A|KEY_RIGHT;
            air_preview_step(keys,0);
            if(tick==85 || tick==350){
                matched+=compare_frame(&g_air_preview,0,2400);
                matched+=compare_frame(&g_air_preview,MAX_FACES-200,2400);
                matched+=compare_frame(&g_air_preview,12,2384);
                checked+=3;
            }
        }
    }
    printf("Airborne terrain priority: %u/%u queue, framebuffer and headroom matches, %u extra-only shrink, %u primary pressure and %u extra-only growth cases\n",
           matched,checked,extra_only_pressure,primary_pressure,extra_only_growth);
    return matched!=checked || !extra_only_pressure || !primary_pressure || !extra_only_growth;
}
