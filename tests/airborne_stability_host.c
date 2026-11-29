/* Actual private Airborne runtime, no fake flat road or replacement mesh. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "airborne_play.c"
#include "airborne_contact_oracle.h"
extern s32 cam_x,cam_y,cam_z,cy_cos,cy_sin,cp_cos,cp_sin;
static uint32_t rng=0x29072026;
static uint32_t next(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static int rnd(int lo,int hi){return lo+(int)(next()%(uint32_t)(hi-lo+1));}
static int32_t old_support(unsigned bank,int32_t x,int32_t y,int32_t lo,int32_t hi,int32_t ref,int highest){
    AirHit h[128];uint32_t n=air_height_query_fast(bank,x,y,h,128);assert(n<=128);
    int32_t best=AIR_NO_HIT;int64_t delta=INT64_MAX;
    for(unsigned i=0;i<n;i++){
        const AirFace *f=&air_banks[bank].faces[h[i].face];
        if(f->sx>196608||f->sx< -196608||f->sy>196608||f->sy< -196608)continue;
        int32_t z=-(h[i].z/32);if(z<lo||z>hi)continue;
        int64_t d=(int64_t)z-ref;if(d<0)d=-d;
        if(best==AIR_NO_HIT||(highest?z>best:d<delta)){best=z;delta=d;}
    }
    return best;
}
static void synthetic(void){
    AirVertex v[]={{0,0,0},{100,0,0},{100,100,0},{0,100,0}};
    AirFace f={.box={0,0,100,100},.anchor_z=0,.count=4,.has_height=1};AirContact h;
    // Neither endpoint overlaps this thin rectangle; exact sweep must hit.
    assert(air_face_contact(v,&f,(AirVertex){-100,50,-100},(AirVertex){200,50,100},1,&h));assert(h.time==32768&&h.depth==0);
    // Upward traversal from below is not a landing.
    assert(!air_face_contact(v,&f,(AirVertex){50,50,100},(AirVertex){50,50,-100},1,&h));
    assert(!air_face_contact(v,&f,(AirVertex){50,50,0},(AirVertex){50,50,100},0,&h));
    assert(air_face_contact(v,&f,(AirVertex){50,50,0},(AirVertex){50,50,100},1,&h)&&h.time==0);
    // Rising ground can hit a vehicle even while the vehicle itself rises.
    f.sx=-65536;
    assert(air_face_contact(v,&f,(AirVertex){0,50,-40},(AirVertex){100,50,-60},1,&h));assert(h.time==32768&&h.depth==-50);
    assert(!air_face_contact(v,&f,(AirVertex){0,0,0},(AirVertex){INT32_MAX,0,0},1,&h));
    f.sx=262144;assert(!air_face_contact(v,&f,(AirVertex){50,50,-100},(AirVertex){50,50,100},1,&h));
}
static void geometry(void){
    unsigned points=0,sweeps=0,swept_hits=0;
    for(unsigned bank=0;bank<6;bank++){
        const AirBank *b=&air_banks[bank];
        for(unsigned i=0;i<b->face_count+1000u;i++){
            const AirFace *f=&b->faces[i%b->face_count];
            const AirVertex *v=b->vertices+f->first;
            int32_t x,y;
            if(i<b->face_count){int64_t xx=0,yy=0;for(unsigned j=0;j<f->count;j++){xx+=v[j].x;yy+=v[j].y;}x=xx/f->count;y=yy/f->count;}
            else{x=rnd(f->box[0],f->box[2]);y=rnd(f->box[1],f->box[3]);}
            int32_t ref=-(f->anchor_z/32)+rnd(-100000,100000);
            for(int h=0;h<2;h++){
                int32_t lo=h?ref-2000:-1000000,hi=h?ref+2000:1000000;
                assert(air_support_height(bank,x,y,lo,hi,ref,h)==old_support(bank,x,y,lo,hi,ref,h));points++;
            }
            // Sweep around the original polygon center or bounding box,
            // comparing accelerated lookup with independent all-face scan.
            if(i%2==0){
                int32_t floor=old_support(bank,x,y,-1000000,1000000,ref,0);
                int32_t z=floor==AIR_NO_HIT?f->anchor_z:-floor*32;
                AirVertex a={x+rnd(-60000,60000),y+rnd(-60000,60000),z-rnd(0,50000)};
                AirVertex c={x+rnd(-60000,60000),y+rnd(-60000,60000),z+rnd(0,50000)};
                // Gameplay endpoints come from the original world's Q8 lattice.
                a.x=a.x/32*32;a.y=a.y/32*32;a.z=a.z/32*32;
                c.x=c.x/32*32;c.y=c.y/32*32;c.z=c.z/32*32;
                int allow=i&2;
                OracleContact expected;
                int wanted=oracle_bank(b,a,c,allow,&expected,NULL);
                AirContact actual;
                int hit=air_sweep_contact(bank,a,c,allow,&actual);
                assert(hit==wanted);
                if(hit){
                    assert(actual.time==expected.time && actual.depth==expected.depth &&
                           actual.face==expected.face && actual.x==expected.x && actual.y==expected.y);
                    // Exercise the actual consumer including its scene-origin conversion.
                    const AirScene *scene=air_scenes+bank;
                    AirDrive pose={.bank=bank,.x=c.x/32-scene->ox*8,
                                   .z=c.y/32-scene->oz*8,.y=-c.z/32};
                    assert(sweep_floor(&pose,a.x/32-scene->ox*8,-a.z/32,a.y/32-scene->oz*8,allow));
                    AirVertex stored=source_point(scene,pose.x,pose.y,pose.z);
                    assert(stored.x==expected.x && stored.y==expected.y && pose.y==-(expected.depth/32));
                    swept_hits++;
                }
                sweeps++;
            }
        }
    }
    printf("PASS %u support selections, %u indexed vs full-scan swept contacts (%u hits)\n",points,sweeps,swept_hits);
}
static void rendering(void){
    unsigned faces=0,verts=0,unique=0,rejected=0,checked=0;
    for(unsigned bank=0;bank<6;bank++){
        const AirScene *s=&air_scenes[bank];const AirCacheBank *c=&air_cache_banks[bank];
        for(unsigned j=0;j<s->count;j++){
            const AirGroup *g=&s->g[j];const AirCacheGroup *cg=&c->g[j];assert(cg->count<=R_SOURCE_MAX_VERTICES);unique+=cg->count;
            for(unsigned k=0;k<g->count;k++){
                int i=g->first+k;const AirPoly *p=&s->p[i];assert(p->n==3||p->n==4);
                for(unsigned l=0;l<p->n;l++){unsigned id=c->f[i].id[l];assert(id<cg->count);assert(!memcmp(&s->v[p->first+l],&c->v[cg->first+id],sizeof(Vec3)));verts++;}faces++;
            }
        }
        // Test a broad range of camera inclinations, positions and ranges.
        for(int q=0;q<100;q++){
            int yaw=rnd(0,1023),pitch=rnd(-240,240);cy_cos=icos(yaw);cy_sin=isin(yaw);cp_cos=icos(pitch);cp_sin=isin(pitch);
            cam_x=rnd(s->bounds[0],s->bounds[1]);cam_z=rnd(s->bounds[2],s->bounds[3]);cam_y=rnd(-100,air_staging[bank].ymax+500);r_far=rnd(400,2400);
            for(unsigned j=0;j<s->count;j++){
                const AirGroup *g=&s->g[j];const AirCacheGroup *cg=&c->g[j];checked++;
                if(air_group_visible(g,cg))continue;rejected++;
                for(unsigned k=0;k<g->count;k++){
                    const AirPoly *p=&s->p[g->first+k];uint32_t common=31;int nearest=INT32_MAX;
                    for(int i=0;i<p->n;i++){
                        Vec3 v=s->v[p->first+i],cv;r_xform_q4(v.x,v.y,v.z,&cv);cv=(Vec3){(cv.x+8)>>4,(cv.y+8)>>4,(cv.z+8)>>4};
                        common&=r_source_outcode(cv.x,cv.y,cv.z)&31;if(cv.z<nearest)nearest=cv.z;
                    }
                    assert(common||nearest>r_far);
                }
            }
        }
    }
    printf("PASS %u exact ordered cached faces; %u -> %u unique vertex transforms if all groups submitted; %u group cull checks (%u rejects)\n",faces,verts,unique,checked,rejected);
}
static void driving(void){
    unsigned total=0;
    for(int bank=0;bank<6;bank++){
        air_preview_reset(bank);AirDrive *a=&g_air_preview;
        for(int i=0;i<85;i++)air_preview_step(KEY_A,i==35?KEY_R:0);
        assert(a->ground);for(int i=0;i<70;i++)air_preview_step(KEY_A|KEY_UP,0);assert(a->launches>0);
        for(int i=0;i<150;i++)air_preview_step(KEY_B|KEY_DOWN|KEY_L,0);
        assert(a->landings>0 && a->recoveries==0);
        // Randomized multi-frame driving and explicit reset operations.
        unsigned k=0;
        for(int i=0;i<5000;i++){
            if(i%20==0)k=next()&1023;
            k&=~(KEY_START|KEY_SELECT|KEY_R);
            air_preview_step(k,(i%103==0?KEY_R:0)|(i%601==0?KEY_SELECT:0));
            assert(a->bank==bank&&a->heading>=0&&a->heading<1024&&a->speed>=-520&&a->speed<=1800&&a->deployed>=0&&a->deployed<=16);
            assert(within(&air_scenes[bank],a->x,a->z,128*AIR_Q));
            assert(support(bank,a->safe_x,a->safe_z,a->safe_y-512,a->safe_y+512,a->safe_y,0)!=AIR_NO_HIT);
            // Continuous ground driving must stay within its existing support tolerance.
            if(a->ground){s32 h=support(bank,a->x,a->z,a->y-512,a->y+512,a->y,0);if(h==AIR_NO_HIT){fprintf(stderr,"unsupported ground bank %d tick %u x %d y %d z %d\n",bank,a->ticks,a->x,a->y,a->z);assert(0);}}
            total++;
        }
    }
    printf("PASS six takeoff/landing routes, %u randomized physics steps, all safe poses supported\n",total);
}
int main(void){r_init();synthetic();geometry();rendering();driving();return 0;}
