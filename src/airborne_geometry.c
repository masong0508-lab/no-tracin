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
/* Exact contacts use a signed two-limb value only for generic large edges or
 * same-Q16-bin ordering. Unsigned carry/negation define the limb operations
 * on ARM7, including negative intermediates. */
typedef struct { uint64_t lo,hi; } ContactWide;

static ContactWide wide_add(ContactWide a,ContactWide b){
    uint64_t lo=a.lo+b.lo;
    return (ContactWide){lo,a.hi+b.hi+(lo<a.lo)};
}
static ContactWide wide_neg(ContactWide a){
    return (ContactWide){0-a.lo,~a.hi+(a.lo==0)};
}
static ContactWide wide_mul(uint64_t a,uint64_t b){
    uint64_t a0=(uint32_t)a,a1=a>>32,b0=(uint32_t)b,b1=b>>32;
    uint64_t low=a0*b0;
    uint64_t middle=a1*b0+(low>>32);
    uint64_t high=a1*b1+(middle>>32);
    middle=(uint32_t)middle+a0*b1;
    return (ContactWide){(middle<<32)|(uint32_t)low,high+(middle>>32)};
}
static uint64_t magnitude(int64_t a){
    return a<0?0-(uint64_t)a:(uint64_t)a;
}
static ContactWide signed_product(int64_t a,int64_t b){
    ContactWide p=wide_mul(magnitude(a),magnitude(b));
    return (a<0)!=(b<0)?wide_neg(p):p;
}

/* The query point is (x+rx/d, y+ry/d), with both remainders in [0,d). */
typedef struct { int32_t x,y; int64_t rx,ry,d; } FractionPoint;
typedef struct { int64_t n,d; } ContactTime;

static int axis_cmp(int32_t base,int64_t rem,int32_t vertex){
    if(base!=vertex)return base<vertex?-1:1;
    return rem!=0;
}
static __attribute__((noinline)) int large_edge_sign(int64_t ex,int64_t ey,int64_t x,int64_t y,
                                                      const FractionPoint *p){
    ContactWide whole=wide_add(signed_product(ex,y),signed_product(-ey,x));
    ContactWide scaled=wide_mul(whole.lo,(uint64_t)p->d);
    scaled.hi+=whole.hi*(uint64_t)p->d;
    ContactWide frac=wide_add(signed_product(ex,p->ry),signed_product(-ey,p->rx));
    ContactWide cross=wide_add(scaled,frac);
    return (cross.hi>>63)?-1:(cross.hi!=0 || cross.lo!=0);
}
static int edge_sign(const AirVertex *a,const AirVertex *b,const FractionPoint *p){
    int64_t ex=(int64_t)b->x-a->x,ey=(int64_t)b->y-a->y;
    int64_t x=(int64_t)p->x-a->x,y=(int64_t)p->y-a->y;
    uint64_t span=magnitude(ex)+magnitude(ey);
    if(span>(1u<<24))return large_edge_sign(ex,ey,x,y,p);
    /* Both axis spans contain the query. Under the source edge guard, the
     * integer cross fits 48 bits and |frac| < span*d <= 7*2^60. */
    int64_t whole=ex*y-ey*x,frac=ex*p->ry-ey*p->rx;
    if(!whole)return (frac>0)-(frac<0);
    if(magnitude(whole)>=span || (whole>0)==(frac>0))return whole>0?1:-1;
    /* Opposite signs or zero: this bounded product and its sum fit int64. */
    int64_t cross=whole*p->d+frac;
    return (cross>0)-(cross<0);
}
static int contact_contains(const AirVertex *v,const AirFace *f,const FractionPoint *p){
    if(axis_cmp(p->x,p->rx,f->box[0])<0 || axis_cmp(p->x,p->rx,f->box[2])>0 ||
       axis_cmp(p->y,p->ry,f->box[1])<0 || axis_cmp(p->y,p->ry,f->box[3])>0)return 0;
    int inside=0;
    for(unsigned i=0,j=f->count-1;i<f->count;j=i++){
        const AirVertex *a=v+j,*b=v+i;
        int ya=axis_cmp(p->y,p->ry,a->y),yb=axis_cmp(p->y,p->ry,b->y);
        if((ya<0 && yb<0) || (ya>0 && yb>0))continue;
        int crossing=(ya<0)!=(yb<0);
        int xa=axis_cmp(p->x,p->rx,a->x),xb=axis_cmp(p->x,p->rx,b->x);
        if(xa<0 && xb<0){inside^=crossing;continue;}
        if(xa>0 && xb>0)continue;
        if(a->y==b->y){if(a->x!=b->x)return 1;continue;}
        int side=edge_sign(a,b,p);
        if(!side)return 1;
        if(crossing && ((side>0)==(b->y>a->y)))inside=!inside;
    }
    return inside;
}
static int32_t exact_axis(int32_t a,int64_t delta,ContactTime t,int64_t *rem){
    int64_t product=delta*t.n;
    int64_t q=product/t.d,r=product%t.d;
    if(r<0){q--;r+=t.d;}
    *rem=r;
    return (int32_t)(a+q);
}
static int32_t legacy_axis(int32_t a,int64_t delta,uint32_t t,int grid){
    /* Both public grids are powers of two. Preserve signed truncation. */
    int64_t product=delta*t;
    int64_t steps=(int64_t)(magnitude(product)>>(grid==1?16:21));
    return (int32_t)(a+(product<0?-steps:steps)*grid);
}
static int eligible_corner(const AirVertex *v,const AirFace *f,int32_t x,int32_t y,int32_t *depth){
    FractionPoint point={x,y,0,0,1};
    if(!contact_contains(v,f,&point))return 0;
    int64_t slope=f->sx*((int64_t)x-v->x)+f->sy*((int64_t)y-v->y);
    int64_t z=(int64_t)f->anchor_z+slope/65536;
    if(z<INT32_MIN || z>INT32_MAX)return 0;
    *depth=(int32_t)z;
    return 1;
}
static int choose_corner(const AirVertex *v,const AirFace *f,const FractionPoint *p,int grid,
                         int32_t oldx,int32_t oldy,AirContact *out){
    /* Aligned endpoints bracket each candidate. Unsigned low bits give the
     * floor residue for negative coordinates as well. An exact axis collapses. */
    int32_t offx=(uint32_t)p->x&(grid-1),offy=(uint32_t)p->y&(grid-1);
    int32_t lowx=p->x-offx,lowy=p->y-offy;
    int64_t rx=offx*p->d+p->rx,ry=offy*p->d+p->ry,unit=grid*p->d;
    int32_t highx=lowx+(rx?grid:0),highy=lowy+(ry?grid:0);
    if((oldx==lowx || oldx==highx) && (oldy==lowy || oldy==highy) &&
       eligible_corner(v,f,oldx,oldy,&out->depth)){
        out->x=oldx;out->y=oldy;
        return 1;
    }
    int found=0;
    int64_t best=0;
    for(int iy=0;iy<=(ry!=0);iy++)for(int ix=0;ix<=(rx!=0);ix++){
        int32_t x=ix?highx:lowx,y=iy?highy:lowy,depth;
        /* Removing the common constant and positive factor from squared
         * distance leaves this score. Enumeration breaks ties by Y then X. */
        int64_t score=ix*(unit-2*rx)+iy*(unit-2*ry);
        if((found && score>=best) || (x==oldx && y==oldy))continue;
        if(!eligible_corner(v,f,x,y,&depth))continue;
        out->x=x;out->y=y;out->depth=depth;
        best=score;found=1;
    }
    return found;
}
static int face_contact(const AirVertex *v,const AirFace *f,AirVertex a,AirVertex b,
                        int allow_start,int grid,AirContact *out,ContactTime *exact){
    if(!support_face(f))return 0;
    if((a.x<f->box[0]&&b.x<f->box[0])||(a.x>f->box[2]&&b.x>f->box[2])||
       (a.y<f->box[1]&&b.y<f->box[1])||(a.y>f->box[3]&&b.y>f->box[3]))return 0;
    int64_t d0=(int64_t)a.z*65536-plane_q16(v,f,a.x,a.y);
    int64_t d1=(int64_t)b.z*65536-plane_q16(v,f,b.x,b.y);
    if(d0>0 || d1<0 || d1<=d0 || (!allow_start && d0==0))return 0;
    /* Bounded motion (2^20) and support slopes (3*65536) imply
     * 0 <= n <= d <= 7*2^36, so delta*n and 65536*n fit int64. */
    ContactTime t={-d0,d1-d0};
    int64_t dx=(int64_t)b.x-a.x,dy=(int64_t)b.y-a.y;
    FractionPoint p;
    p.d=t.d;
    p.x=exact_axis(a.x,dx,t,&p.rx);
    p.y=exact_axis(a.y,dy,t,&p.ry);
    if(!contact_contains(v,f,&p))return 0;
    uint32_t summary=(uint32_t)(t.n*65536/t.d);
    if(!choose_corner(v,f,&p,grid,legacy_axis(a.x,dx,summary,grid),
                      legacy_axis(a.y,dy,summary,grid),out))return 0;
    out->time=summary;out->face=0;*exact=t;
    return 1;
}
int air_face_contact(const AirVertex *v,const AirFace *f,AirVertex a,AirVertex b,int allow_start,AirContact *out){
    ContactTime t;
    return out && bounded_step(a,b) && face_contact(v,f,a,b,allow_start,1,out,&t);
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
/* Q16 bins order disjoint times. Within a bin the full products can need
 * 78 bits, even when both endpoints and slopes meet the normal limits. */
static int compare_time(ContactTime a,ContactTime b){
    ContactWide left=wide_mul(a.n,b.d),right=wide_mul(b.n,a.d);
    if(left.hi!=right.hi)return left.hi<right.hi?-1:1;
    return (left.lo>right.lo)-(left.lo<right.lo);
}
int air_sweep_contact(unsigned bank,AirVertex a,AirVertex b,int allow_start,AirContact *out){
    if(bank>=6 || !out || !bounded_step(a,b))return 0;
    if(a.x%AIR_NATIVE_SCALE || a.y%AIR_NATIVE_SCALE ||
       b.x%AIR_NATIVE_SCALE || b.y%AIR_NATIVE_SCALE)return 0;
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
    AirContact best={.time=65537};
    ContactTime best_time={0,1};
    for(uint16_t s=s0;s<=s1&&s<g->strip_count;s++)for(uint32_t r=r0;r<=r1;r++){
        uint32_t c=(uint32_t)s*ix->rows+r;
        for(uint16_t k=ix->offsets[c];k<ix->offsets[c+1];k++){
            uint16_t id=ix->indices[k];const AirFace *f=&g->faces[id];AirContact h;
            ContactTime time;
            if(!face_contact(g->vertices+f->first,f,a,b,allow_start,AIR_NATIVE_SCALE,&h,&time))continue;
            if(h.time>best.time)continue;
            if(h.time==best.time){
                int order=compare_time(time,best_time);
                if(order>0 || (order==0 && id>=best.face))continue;
            }
            h.face=id;best=h;best_time=time;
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
