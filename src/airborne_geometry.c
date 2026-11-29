#include "airborne_geometry.h"

static int contains(const AirVertex *v, uint16_t count, int32_t x, int32_t y) {
    int inside=0;
    for (uint16_t i=0,j=count-1;i<count;j=i++) {
        const AirVertex *a=&v[j],*b=&v[i];
        // A horizontal ray can only meet edges spanning the query Y.
        // Outside the edge X interval its crossing is known without a
        // wide multiply. Retain inclusive collinear-edge membership.
        if((y<a->y&&y<b->y)||(y>a->y&&y>b->y))continue;
        int crossing=(a->y>y)!=(b->y>y);
        if(x<a->x&&x<b->x){inside^=crossing;continue;}
        if(x>a->x&&x>b->x)continue;
        if(a->y==b->y){if(a->x!=b->x)return 1;continue;}
        int64_t dx=(int64_t)b->x-a->x,dy=(int64_t)b->y-a->y;
        int64_t cross=dx*((int64_t)y-a->y)-dy*((int64_t)x-a->x);
        if(!cross)return 1;
        if(crossing && (dy>0?cross>0:cross<0))inside=!inside;
    }
    return inside;
}

static uint16_t strip_for(const AirBank *b, int64_t x) {
    uint16_t lo=0,hi=b->strip_count;
    while (lo<hi) { uint16_t mid=lo+(hi-lo)/2; if (b->cuts[mid]<x) lo=mid+1; else hi=mid; }
    return lo;
}

uint32_t air_height_query(const AirBank *b, int32_t x, int32_t y, AirHit *out, uint32_t cap) {
    uint16_t lo=strip_for(b,(int64_t)x-16),hi=strip_for(b,(int64_t)x+16);
    uint32_t n=0;
    for(uint16_t s=lo;s<=hi && s<b->strip_count;s++) {
        for(uint16_t k=b->offsets[s];k<b->offsets[s+1];k++) {
            uint16_t id=b->indices[k];const AirFace *f=&b->faces[id];
            if (!f->has_height || x<f->box[0] || y<f->box[1] || x>f->box[2] || y>f->box[3]) continue;
            int repeated=0;
            for(uint16_t prior=b->offsets[lo];prior<b->offsets[s];prior++) if (b->indices[prior]==id) { repeated=1; break; }
            if(repeated)continue;
            const AirVertex *v=b->vertices+f->first;
            if(!contains(v,f->count,x,y))continue;
            int64_t d=f->sx*((int64_t)x-v[0].x)+f->sy*((int64_t)y-v[0].y);
            int64_t z=(int64_t)f->anchor_z+d/65536;
            if(z<INT32_MIN || z>INT32_MAX)continue;
            if(n<cap)out[n]=(AirHit){id,(int32_t)z,f->flags};
            ++n;
        }
    }
    return n;
}

/* Only slopes eligible for support. Vertical scenery needs separate object
 * collision and is not silently treated as road. */
static int support_face(const AirFace *f){
    return f->has_height && f->count>=3 && f->sx>=-196608 && f->sx<=196608 && f->sy>=-196608 && f->sy<=196608;
}
static int64_t plane_q16(const AirVertex *v,const AirFace *f,int32_t x,int32_t y){
    return (int64_t)f->anchor_z*65536+f->sx*((int64_t)x-v->x)+f->sy*((int64_t)y-v->y);
}
static int bounded_step(AirVertex a,AirVertex b){
    int64_t dx=(int64_t)b.x-a.x,dy=(int64_t)b.y-a.y,dz=(int64_t)b.z-a.z;
    return dx>=-1048576 && dx<=1048576 && dy>=-1048576 && dy<=1048576 && dz>=-1048576 && dz<=1048576;
}
static int32_t interp(int32_t a,int32_t b,uint32_t t){
    return (int32_t)((int64_t)a+(((int64_t)b-a)*t)/65536);
}
static int face_contact(const AirVertex *v,const AirFace *f,AirVertex a,AirVertex b,int allow_start,AirContact *out){
    if(!support_face(f))return 0;
    if((a.x<f->box[0]&&b.x<f->box[0])||(a.x>f->box[2]&&b.x>f->box[2])||
       (a.y<f->box[1]&&b.y<f->box[1])||(a.y>f->box[3]&&b.y>f->box[3]))return 0;
    int64_t d0=(int64_t)a.z*65536-plane_q16(v,f,a.x,a.y);
    int64_t d1=(int64_t)b.z*65536-plane_q16(v,f,b.x,b.y);
    // Source depth increases downward. Require crossing from above, not
    // from beneath an overpass. Ignore resting contact when leaving an edge.
    if(d0>0 || d1<0 || d1<=d0 || (!allow_start && d0==0))return 0;
    // Bounded motion and slope guarantee that this product fits 64 bits.
    uint32_t t=(uint32_t)((-d0*65536)/(d1-d0));
    int32_t x=interp(a.x,b.x,t),y=interp(a.y,b.y,t);
    if(!contains(v,f->count,x,y))return 0;
    int64_t z=(int64_t)f->anchor_z+(f->sx*((int64_t)x-v->x)+f->sy*((int64_t)y-v->y))/65536;
    if(z<INT32_MIN || z>INT32_MAX)return 0;
    out->time=t;out->depth=(int32_t)z;out->face=0;return 1;
}
int air_face_contact(const AirVertex *v,const AirFace *f,AirVertex a,AirVertex b,int allow_start,AirContact *out){
    return out && bounded_step(a,b) && face_contact(v,f,a,b,allow_start,out);
}

#ifdef WITH_AIRBORNE_PREVIEW
#include "airborne_y_index.h"
extern const AirBank air_banks[6];
int32_t air_support_height(unsigned bank,int32_t x,int32_t y,int32_t lo,int32_t hi,int32_t ref,int highest){
    if(bank>=6 || lo>hi)return AIR_NO_SUPPORT;
    const AirBank *b=&air_banks[bank];const AirYIndex *ix=&air_y_indices[bank];
    if(y<ix->ymin)return AIR_NO_SUPPORT;
    uint32_t row=((uint32_t)y-(uint32_t)ix->ymin)>>ix->shift;
    if(row>=ix->rows)return AIR_NO_SUPPORT;
    uint16_t first=strip_for(b,(int64_t)x-16),last=strip_for(b,(int64_t)x+16);
    int32_t best=AIR_NO_SUPPORT;int64_t delta=INT64_MAX;
    for(uint16_t s=first;s<=last && s<b->strip_count;s++){
        uint32_t cell=(uint32_t)s*ix->rows+row;
        for(uint16_t k=ix->offsets[cell];k<ix->offsets[cell+1];k++){
            const AirFace *f=&b->faces[ix->indices[k]];
            if(!support_face(f)||x<f->box[0]||x>f->box[2]||y<f->box[1]||y>f->box[3])continue;
            const AirVertex *v=b->vertices+f->first;
            // The protected donor face bounds and anchor vertices have
            // signed-32-bit differences throughout each source bounding box.
            // support_face also bounds both Q16 slopes to +/-196608. Use
            // ARM signed long multiply directly, keeping the original sum
            // and truncation towards zero (see airborne_support_narrow_host.c).
            int32_t dx=x-v->x,dy=y-v->y;
            int64_t z=(int64_t)f->anchor_z+((int64_t)(int32_t)f->sx*dx+(int64_t)(int32_t)f->sy*dy)/65536;
            if(z<INT32_MIN||z>INT32_MAX)continue;
            int32_t h=-(int32_t)(z/AIR_NATIVE_SCALE);
            if(h<lo||h>hi)continue;
            int64_t d=(int64_t)h-ref;if(d<0)d=-d;
            if(best!=AIR_NO_SUPPORT && (highest?h<=best:d>=delta))continue;
            if(!contains(v,f->count,x,y))continue;
            best=h;delta=d;
        }
    }
    return best;
}
int air_sweep_contact(unsigned bank,AirVertex a,AirVertex b,int allow_start,AirContact *out){
    if(bank>=6 || !out || !bounded_step(a,b))return 0;
    const AirBank *g=&air_banks[bank];const AirYIndex *ix=&air_y_indices[bank];
    int32_t xmin=a.x<b.x?a.x:b.x,xmax=a.x>b.x?a.x:b.x;
    int32_t ymin=a.y<b.y?a.y:b.y,ymax=a.y>b.y?a.y:b.y;
    int64_t top=(int64_t)ix->ymin+((int64_t)ix->rows<<ix->shift);
    if(ymax<ix->ymin || ymin>=top)return 0;
    if(ymin<ix->ymin)ymin=ix->ymin;
    if(ymax>=top)ymax=(int32_t)(top-1);
    uint32_t r0=((uint32_t)ymin-(uint32_t)ix->ymin)>>ix->shift;
    uint32_t r1=((uint32_t)ymax-(uint32_t)ix->ymin)>>ix->shift;
    uint16_t s0=strip_for(g,(int64_t)xmin-16),s1=strip_for(g,(int64_t)xmax+16);
    AirContact best={65537,0,0};
    for(uint16_t s=s0;s<=s1&&s<g->strip_count;s++)for(uint32_t r=r0;r<=r1;r++){
        uint32_t c=(uint32_t)s*ix->rows+r;
        for(uint16_t k=ix->offsets[c];k<ix->offsets[c+1];k++){
            uint16_t id=ix->indices[k];const AirFace *f=&g->faces[id];AirContact h;
            if(face_contact(g->vertices+f->first,f,a,b,allow_start,&h) &&
               (h.time<best.time || (h.time==best.time && id<best.face))){h.face=id;best=h;}
        }
    }
    if(best.time>65536)return 0;
    *out=best;return 1;
}

uint32_t air_height_query_fast(unsigned bank,int32_t x,int32_t y,AirHit *out,uint32_t cap){
    if(bank>=6)return 0;
    const AirBank *b=&air_banks[bank];const AirYIndex *ix=&air_y_indices[bank];
    if(y<ix->ymin)return 0;
    uint32_t row=((uint32_t)y-(uint32_t)ix->ymin)>>ix->shift;
    if(row>=ix->rows)return 0;
    uint16_t lo=strip_for(b,(int64_t)x-16),hi=strip_for(b,(int64_t)x+16);
    uint32_t n=0;
    for(uint16_t s=lo;s<=hi && s<b->strip_count;s++){
        uint32_t cell=(uint32_t)s*ix->rows+row;
        for(uint16_t k=ix->offsets[cell];k<ix->offsets[cell+1];k++){
            uint16_t id=ix->indices[k];const AirFace *f=&b->faces[id];
            if(!f->has_height || x<f->box[0] || y<f->box[1] || x>f->box[2] || y>f->box[3])continue;
            // Near the original strip cut, retain first-occurrence order.
            // A face containing Y cannot have been removed from its prior bin.
            int repeat=0;
            for(uint16_t t=lo;t<s&&!repeat;t++){
                uint32_t q=(uint32_t)t*ix->rows+row;
                for(uint16_t j=ix->offsets[q];j<ix->offsets[q+1];j++)if(ix->indices[j]==id){repeat=1;break;}
            }
            if(repeat)continue;
            const AirVertex *v=b->vertices+f->first;
            if(!contains(v,f->count,x,y))continue;
            int64_t d=f->sx*((int64_t)x-v[0].x)+f->sy*((int64_t)y-v[0].y);
            int64_t z=(int64_t)f->anchor_z+d/65536;
            if(z<INT32_MIN || z>INT32_MAX)continue;
            if(n<cap)out[n]=(AirHit){id,(int32_t)z,f->flags};
            ++n;
        }
    }
    return n;
}
#endif
