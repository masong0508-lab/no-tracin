#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "airborne_contact_oracle.h"

static unsigned checks,failures;
static void check(const char *label,int ok){
    checks++;
    if(!ok && failures++<24)fprintf(stderr,"FAIL %s\n",label);
}
static uint32_t random_state=0x571da4cc;
static int32_t uniform(int32_t lo,int32_t hi){
    random_state^=random_state<<13;
    random_state^=random_state>>17;
    random_state^=random_state<<5;
    return lo+(int32_t)(random_state%(uint32_t)(hi-lo+1));
}
static int matches(AirContact h,OracleContact wanted){
    return h.time==wanted.time && h.face==wanted.face && h.depth==wanted.depth &&
           h.x==wanted.x && h.y==wanted.y;
}
#ifndef CONTACT_PRIVATE
/* Real indexed sweep over one synthetic cell. Mutating its source faces and
 * visit order lets us exercise coincident, reversed and repeated entries. */
static AirVertex vertices[16];
static AirFace faces[2];
static uint16_t ids[]={0,1,0},offsets[]={0,3};
static int32_t cuts[]={INT32_MAX};
const AirBank air_banks[6]={{vertices,faces,ids,offsets,cuts,2,1}};
const AirYIndex air_y_indices[6]={{ids,offsets,-1073741824,1,31}};
static void polygon(unsigned id,const AirVertex *v,unsigned count,int32_t depth){
    assert(count<=8);
    memcpy(vertices+8*id,v,count*sizeof(*v));
    AirFace f={.first=id*8,.count=count,.has_height=1,.anchor_z=depth,
               .box={v[0].x,v[0].y,v[0].x,v[0].y}};
    for(unsigned i=1;i<count;i++){
        if(v[i].x<f.box[0])f.box[0]=v[i].x;
        if(v[i].y<f.box[1])f.box[1]=v[i].y;
        if(v[i].x>f.box[2])f.box[2]=v[i].x;
        if(v[i].y>f.box[3])f.box[3]=v[i].y;
    }
    faces[id]=f;
}
static void rect(unsigned id,int32_t x0,int32_t y0,int32_t x1,int32_t y1,int32_t depth){
    AirVertex v[]={{x0,y0,0},{x1,y0,0},{x1,y1,0},{x0,y1,0}};
    polygon(id,v,4,depth);
}
static void face_case(const char *label,AirVertex a,AirVertex b,int allow){
    OracleContact expected;
    AirContact h;
    int want=oracle_face(vertices,faces,a,b,allow,1,&expected)==2;
    int hit=air_face_contact(vertices,faces,a,b,allow,&h);
    check(label,hit==want && (!hit || matches(h,expected)));
}
static void sweep_case(const char *label,AirVertex a,AirVertex b,int allow){
    OracleContact expected;
    int want=oracle_bank(air_banks,a,b,allow,&expected,NULL);
    for(unsigned i=0;i<2;i++){
        ids[0]=i;ids[1]=1-i;ids[2]=i;
        AirContact h;
        int hit=air_sweep_contact(0,a,b,allow,&h);
        check(label,hit==want && (!hit || matches(h,expected)));
    }
}
static void synthetic(void){
    rect(0,0,0,5,5,0);
    face_case("premature edge admission",(AirVertex){5,2,-1},(AirVertex){6,2,2},1);
    face_case("missed exact boundary",(AirVertex){-1,2,-1},(AirVertex){2,2,2},1);
    AirVertex v[]={{1,0,0},{1,1,0},{0,1,0},{0,0,0}};
    polygon(0,v,4,INT32_MAX-1);
    faces[0].sx=-131072;
    face_case("retry after upper depth overflow",(AirVertex){0,0,INT32_MAX},(AirVertex){1,0,INT32_MAX},1);
    face_case("retry when nearest overflows and old output is outside cell",
              (AirVertex){-524289,0,INT32_MAX},(AirVertex){524287,0,INT32_MAX},1);
    AirVertex tip[]={{1,1,0},{0,0,0},{0,-1,0}};
    polygon(0,tip,3,INT32_MAX-1);
    faces[0].sx=-131072;
    face_case("all supported depths overflow",(AirVertex){0,0,INT32_MAX},(AirVertex){1,0,INT32_MAX},1);
    rect(0,-2,-2,2,2,INT32_MIN);
    face_case("exact minimum depth",(AirVertex){0,0,INT32_MIN},(AirVertex){0,0,INT32_MIN+1},1);
    faces[0].anchor_z=INT32_MAX;
    face_case("exact maximum depth",(AirVertex){0,0,INT32_MAX-1},(AirVertex){0,0,INT32_MAX},0);
    rect(0,0,0,2,1,INT32_MIN+1);
    faces[0].sx=-131072;faces[0].sy=131072;
    face_case("retry after lower depth overflow",(AirVertex){0,0,INT32_MIN},(AirVertex){2,1,INT32_MIN},1);
    rect(0,-100,-100,100,100,1);
    rect(1,-100,-100,100,100,0);
    sweep_case("same time bin earlier face",(AirVertex){0,0,-524288},(AirVertex){0,0,524288},1);
    rect(0,0,0,1048576,1048576,586);
    rect(1,0,0,1048576,1048576,585);
    faces[0].sx=faces[0].sy=faces[1].sx=faces[1].sy=-196608;
    sweep_case("wide time products",(AirVertex){0,0,-3670016},(AirVertex){1048576,1048576,-2621440},1);
    rect(0,0,0,32,32,0);
    rect(1,0,0,32,32,-16);
    faces[1].sx=65536;
    sweep_case("equal unreduced fractions",(AirVertex){0,0,-32},(AirVertex){32,0,32},1);
    rect(0,0,0,32,64,0);
    rect(1,64,64,32,0,0);
    sweep_case("adjacent polygons share closed edge",(AirVertex){0,32,-32},(AirVertex){64,32,32},1);
    rect(0,1,1,3,3,0);
    rect(1,-64,-64,64,64,224);
    AirVertex a={0,0,-32},b={32,32,480};
    face_case("native tiny polygon",a,b,1);
    sweep_case("earlier face without any grid corner",a,b,1);
    faces[1].anchor_z=0;
    sweep_case("same time only second face has corner",a,b,1);
    faces[1].has_height=0;
    AirVertex diagonal[]={{0,32,0},{16,0,0},{32,32,0}};
    polygon(0,diagonal,3,0);
    sweep_case("no borrowing adjacent exact grid axis",(AirVertex){0,0,-32},(AirVertex){32,0,32},1);
    rect(0,-32,-32,-1,32,0);
    sweep_case("negative lattice correction",(AirVertex){0,0,-1},(AirVertex){-32,0,31},1);
    rect(0,-64,-64,64,64,0);
    sweep_case("misaligned start",(AirVertex){1,0,-1},b,1);
    sweep_case("misaligned end",a,(AirVertex){32,1,480},1);
    sweep_case("preserve supported former point",(AirVertex){0,0,-3},(AirVertex){32,32,1},1);
    AirVertex triangle[]={{32,0,0},{32,32,0},{0,32,0}};
    polygon(0,triangle,3,0);
    sweep_case("lower Y distance tie",(AirVertex){0,0,-32},(AirVertex){32,32,32},1);
    rect(0,0,1,32,32,0);
    sweep_case("lower X distance tie",(AirVertex){0,0,-32},(AirVertex){32,32,32},1);
    rect(0,-1048576,-32,1048576,32,0);
    sweep_case("supported legacy outside exact cell",(AirVertex){0,0,-64},(AirVertex){1048544,0,1048480},1);
    rect(0,0,0,64,64,32);
    faces[0].sx=-1024;
    sweep_case("anchored fractional depth",(AirVertex){32,0,0},(AirVertex){32,0,64},1);
    face_case("rest on plane",(AirVertex){0,0,32},(AirVertex){0,32,32},1);
    face_case("permit start",(AirVertex){0,0,32},(AirVertex){0,32,64},1);
    face_case("suppress start",(AirVertex){0,0,32},(AirVertex){0,32,64},0);
    face_case("exact end",(AirVertex){0,0,0},(AirVertex){0,32,32},0);
    face_case("reverse crossing",(AirVertex){0,0,64},(AirVertex){0,32,0},1);
    face_case("over movement limit",(AirVertex){0,0,32},(AirVertex){1048577,0,64},1);
    faces[0].sx=196609;
    face_case("over slope limit",(AirVertex){0,0,0},(AirVertex){0,0,64},1);
    AirVertex concave[]={{0,0,0},{64,0,0},{64,32,0},{32,32,0},{32,64,0},{0,64,0},{0,64,0}};
    AirVertex line[]={{64,0,0},{32,0,0},{0,0,0},{0,0,0}};
    for(unsigned shape=0;shape<2;shape++){
        polygon(0,shape?line:concave,shape?4:7,0);
        for(int x=-1;x<=65;x++)for(int y=-1;y<=65;y++){
            face_case("concave, repeated or collinear",(AirVertex){x,y,-1},(AirVertex){x,y,1},1);
        }
    }
    AirVertex giant[]={{INT32_MIN,INT32_MIN,0},{INT32_MAX,INT32_MIN,0},{INT32_MIN,INT32_MAX,0}};
    polygon(0,giant,3,0);
    for(unsigned i=0;i<4096;i++){
        int32_t x=uniform(-10,10),y=-x+uniform(-2,1),z=uniform(1,1048575);
        face_case("signed-limit diagonal",(AirVertex){x,y,-z},(AirVertex){x+1,y,1048576-z},1);
    }
}
#else
extern const AirBank air_banks[6];
static void boundaries(void){
    unsigned total=0,missing=0;
    for(unsigned bank=0;bank<6;bank++){
        const AirBank *g=air_banks+bank;
        unsigned checked=0,bank_missing=0;
        for(unsigned k=0;k<g->face_count;k++){
            const AirFace *f=g->faces+k;
            if(!f->has_height || f->count<3 || f->sx < -196608 || f->sx>196608 ||
               f->sy < -196608 || f->sy>196608)continue;
            const AirVertex *v=g->vertices+f->first;
            for(unsigned j=0;j<f->count;j++)for(unsigned trial=0;trial<16;trial++){
                const AirVertex *p=v+j,*q=v+(j+1)%f->count;
                int32_t dx=uniform(-55000,55000),dy=uniform(-55000,55000);
                int32_t x=p->x+(q->x-p->x)/2+uniform(-64,64);
                int32_t y=p->y+(q->y-p->y)/2+uniform(-64,64);
                AirVertex a={(x-dx)/32*32,(y-dy)/32*32,0},b={(x+2*dx)/32*32,(y+2*dy)/32*32,0};
                a.z=((int32_t)(oracle_plane(v,f,a.x,a.y)/65536)-24000+uniform(-12,12))/32*32;
                b.z=((int32_t)(oracle_plane(v,f,b.x,b.y)/65536)+48000+uniform(-12,12))/32*32;
                if(b.z<=a.z || b.z-a.z>57000 || abs(b.x-a.x)>57600 || abs(b.y-a.y)>57600)continue;
                checked++;
                OracleContact expected;
                AirContact actual;
                int want=oracle_face(v,f,a,b,1,1,&expected)==2;
                int hit=air_face_contact(v,f,a,b,1,&actual);
                check("original targeted face",hit==want && (!hit || matches(actual,expected)));
                want=oracle_bank(g,a,b,1,&expected,&bank_missing);
                hit=air_sweep_contact(bank,a,b,1,&actual);
                check("original indexed sweep",hit==want && (!hit || matches(actual,expected)));
            }
        }
        printf("bank %u: %u directed sweeps, %u geometric crossings without eligible corner\n",
               bank+1,checked,bank_missing);
        total+=checked;missing+=bank_missing;
    }
    check("retained boundary cases",total==5815);
    check("all original crossings representable",missing==0);
}
#endif
int main(void){
#ifdef CONTACT_PRIVATE
    boundaries();
#else
    synthetic();
#endif
    printf("%u checks, %u mismatches\n",checks,failures);
    return failures!=0;
}
