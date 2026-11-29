/* Host-only reference. Work directly with absolute rational coordinates and
 * squared Euclidean distances. No production predicate or index is used. */
#ifndef NT_AIRBORNE_CONTACT_ORACLE_H
#define NT_AIRBORNE_CONTACT_ORACLE_H
#include <stdint.h>
#include <stdlib.h>
#include "airborne_geometry.h"

typedef __int128 OracleWide;
typedef struct {
    int64_t n,d;
    uint32_t time;
    int32_t x,y,depth;
    unsigned face;
} OracleContact;

static int oracle_inside(const AirVertex *v,const AirFace *f,OracleWide x,OracleWide y,int64_t d){
    if(x<(OracleWide)f->box[0]*d || x>(OracleWide)f->box[2]*d ||
       y<(OracleWide)f->box[1]*d || y>(OracleWide)f->box[3]*d)return 0;
    int odd=0;
    for(unsigned i=0;i<f->count;i++){
        AirVertex a=v[i],b=v[(i+1)%f->count];
        int64_t dx=(int64_t)b.x-a.x,dy=(int64_t)b.y-a.y;
        if(!dx&&!dy)continue;
        OracleWide px=x-(OracleWide)a.x*d,py=y-(OracleWide)a.y*d;
        OracleWide ex=(OracleWide)dx*d,ey=(OracleWide)dy*d;
        OracleWide cross=dx*py-dy*px;
        if(cross==0 && px>=(dx<0?ex:0) && px<=(dx>0?ex:0) &&
                       py>=(dy<0?ey:0) && py<=(dy>0?ey:0))return 1;
        if((py<0)!=(py<ey) && ((cross>0)==(dy>0)))odd^=1;
    }
    return odd;
}
static int64_t oracle_slope(const AirVertex *v,const AirFace *f,int32_t x,int32_t y){
    return f->sx*((int64_t)x-v->x)+f->sy*((int64_t)y-v->y);
}
static int64_t oracle_plane(const AirVertex *v,const AirFace *f,int32_t x,int32_t y){
    return (int64_t)f->anchor_z*65536+oracle_slope(v,f,x,y);
}
/* 0 = no geometric crossing; 1 = crossing without a representable corner;
 * 2 = a certified contact, including original anchored depth at output XY. */
static int oracle_face(const AirVertex *v,const AirFace *f,AirVertex a,AirVertex b,int allow,int grid,OracleContact *out){
    if(!f->has_height || f->count<3 || f->sx < -196608 || f->sx>196608 ||
       f->sy < -196608 || f->sy>196608)return 0;
    int64_t dx=(int64_t)b.x-a.x,dy=(int64_t)b.y-a.y,dz=(int64_t)b.z-a.z;
    if(llabs(dx)>1048576 || llabs(dy)>1048576 || llabs(dz)>1048576 ||
       a.x%grid || a.y%grid || b.x%grid || b.y%grid)return 0;
    int64_t before=(int64_t)a.z*65536-oracle_plane(v,f,a.x,a.y);
    int64_t after=(int64_t)b.z*65536-oracle_plane(v,f,b.x,b.y);
    if(before>0 || after<0 || before>=after || (!allow && before==0))return 0;
    int64_t n=-before,d=after-before;
    OracleWide x=(OracleWide)a.x*d+dx*n,y=(OracleWide)a.y*d+dy*n;
    if(!oracle_inside(v,f,x,y,d))return 0;
    int64_t unit=grid*d;
    int64_t lx=(int64_t)(x/unit)-(x%unit<0),ly=(int64_t)(y/unit)-(y%unit<0);
    uint32_t t=(uint32_t)(65536*n/d);
    int64_t oldx=a.x+grid*(dx*t/(65536*grid)),oldy=a.y+grid*(dy*t/(65536*grid));
    OracleWide best=-1;
    for(int64_t iy=ly;iy<=ly+(y%unit!=0);iy++){
        for(int64_t ix=lx;ix<=lx+(x%unit!=0);ix++){
            int32_t cx=(int32_t)(ix*grid),cy=(int32_t)(iy*grid);
            if(!oracle_inside(v,f,cx,cy,1))continue;
            int64_t depth=(int64_t)f->anchor_z+oracle_slope(v,f,cx,cy)/65536;
            if(depth<INT32_MIN || depth>INT32_MAX)continue;
            OracleWide ex=(OracleWide)cx*d-x,ey=(OracleWide)cy*d-y;
            OracleWide dist=ex*ex+ey*ey;
            if(cx==oldx && cy==oldy)dist=-2;
            if(best==-1 || dist<best){
                *out=(OracleContact){n,d,t,cx,cy,(int32_t)depth,0};
                best=dist;
            }
        }
    }
    return best==-1?1:2;
}
static int oracle_bank(const AirBank *bank,AirVertex a,AirVertex b,int allow,OracleContact *best,unsigned *missing){
    int found=0;
    for(unsigned id=0;id<bank->face_count;id++){
        const AirFace *f=bank->faces+id;
        OracleContact h;
        int state=oracle_face(bank->vertices+f->first,f,a,b,allow,32,&h);
        if(state==1 && missing)(*missing)++;
        if(state!=2)continue;
        if(!found || (OracleWide)h.n*best->d < (OracleWide)best->n*h.d){
            h.face=id;
            *best=h;
            found=1;
        }
    }
    return found;
}
#endif
