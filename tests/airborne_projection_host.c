/* Compare the actual old general surface queue with shared projected vertices.
 * At short range, the only permitted difference is retention of a long face
 * with a visible near portion. No donor vertices are changed. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "render.c"
typedef struct {u16 first;u8 n,color;} AirPoly;
typedef struct {u16 first,count;s16 x,z;u16 radius;} AirGroup;
typedef struct {const Vec3 *v;const AirPoly *p;const AirGroup *g;u16 count;s32 ox,oz; s32 spawn[4],bounds[4];} AirScene;
typedef struct {s16 x,y,z;} AirModelVertex;
typedef struct {u16 ids[4];u8 n,color;} AirModelFace;
#include "airborne_play_data.h"
typedef struct {s32 x,y,z,heading,ymin,ymax;} AirStage;
typedef struct {u8 id[4];} AirCacheFace;
typedef struct {u16 first,count;s16 y;u16 half_y;} AirCacheGroup;
typedef struct {const Vec3 *v;const AirCacheFace *f;const AirCacheGroup *g;} AirCacheBank;
#include "airborne_staging_cache.h"
static unsigned rng=0x78fa218c;
static unsigned next(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static int rand_range(int lo,int hi){return lo+(int)(next()%(unsigned)(hi-lo+1));}
static void clear_queue(void){face_count=0;for(int i=0;i<BUCKETS;i++)heads[i]=-1;}
static void compare(const Vec3 *v,const u16 *ids,s32 n,u8 color,unsigned *same,unsigned *retained,unsigned *shown){
    Vec3 cv[4];for(int i=0;i<n;i++)cv[i]=v[ids[i]];
    clear_queue();s32 key=queue_cam_face(cv,n,color,RF_TWO_SIDED|RF_SURFACE,-1);Face old=faces[0];
    clear_queue();int have=r_source_indexed_face(ids,n,color,R_SOURCE_AIR_SURFACE|4)!=0;
    if(key>=0){assert(have);assert(faces[0].key==key && old.n==faces[0].n && old.color==faces[0].color);for(int i=0;i<old.n;i++){assert(old.x[i]==faces[0].x[i]);assert(old.y[i]==faces[0].y[i]);}(*shown)++;}
    else if(have){assert(r_far<960);int nearest=32767,sum=0;for(int i=0;i<n;i++){if(cv[i].z<nearest)nearest=cv[i].z;sum+=cv[i].z;}assert(nearest<=r_far && ((sum*(n==3?0x5556:0x4000))>>16)>r_far);(*retained)++;return;}
    (*same)++;
}
int main(void){r_init();unsigned same=0,retained=0,shown=0,vertices=0,occurrences=0;
    for(unsigned bank=0;bank<6;bank++){
        const AirScene *s=&air_scenes[bank];const AirCacheBank *b=&air_cache_banks[bank];
        for(int k=0;k<24;k++){
            r_far=(int[]){400,560,720,960,1500,2400}[k%6];int h=rand_range(0,1023),p=rand_range(-210,210);cy_cos=icos(h);cy_sin=isin(h);cp_cos=icos(p);cp_sin=isin(p);
            cam_x=rand_range(s->bounds[0],s->bounds[1]);cam_z=rand_range(s->bounds[2],s->bounds[3]);cam_y=rand_range(air_staging[bank].ymin-40,air_staging[bank].ymax+250);
            for(unsigned j=0;j<s->count;j++){
                const AirGroup *g=&s->g[j];const AirCacheGroup *cg=&b->g[j];const Vec3 *v=b->v+cg->first;
                for(unsigned i=0;i<cg->count;i++){Vec3 t;r_xform_q4(v[i].x,v[i].y,v[i].z,&t);r_source_cache[i]=(Vec3){(t.x+8)>>4,(t.y+8)>>4,(t.z+8)>>4};}
                r_source_prepare(r_source_cache,cg->count);
                Vec3 expected[R_SOURCE_MAX_VERTICES];u32 info[R_SOURCE_MAX_VERTICES];
                memcpy(expected,r_source_cache,cg->count*sizeof(Vec3));
                for(unsigned i=0;i<cg->count;i++)info[i]=r_source_projected[i].info;
                r_source_q4_prepare(v,r_source_cache,cg->count);
                assert(!memcmp(expected,r_source_cache,cg->count*sizeof(Vec3)));
                for(unsigned i=0;i<cg->count;i++)assert(info[i]==r_source_projected[i].info);
                vertices+=cg->count;
                for(unsigned i=0;i<g->count;i++){unsigned id=g->first+i;const AirPoly *p=&s->p[id];const AirCacheFace *f=&b->f[id];u16 ids[]={f->id[0],f->id[1],f->id[2],f->id[3]};occurrences+=p->n;compare(r_source_cache,ids,p->n,p->color,&same,&retained,&shown);}
            }
        }
    }
    // Explicit long face intersects a near portion at minimum range.
    Vec3 q[]={{-80,0,100},{80,0,100},{80,0,1400},{-80,0,1400}};u16 ids[]={0,1,2,3};r_far=400;r_source_prepare(q,4);compare(q,ids,4,4,&same,&retained,&shown);
    assert(retained>0 && shown>1000);printf("PASS %u matched face decisions and projections, %u accepted exact near portions previously culled, %u matching visible faces; %u vertex occurrences -> %u cached positions\n",same,retained,shown,occurrences,vertices);return 0;
}
