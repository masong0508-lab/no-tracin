#include <assert.h>
#include <stdio.h>
#include "vrd32x_vehicle.h"
#include "sintab.h"
s32 isin(s32 a){return sintab[a&1023];}
s32 icos(s32 a){return sintab[(a+256)&1023];}
s32 isqrt(u32 v){u32 lo=0,hi=65536;while(hi-lo>1){u32 mid=(lo+hi)/2;if(mid*mid<=v)lo=mid;else hi=mid;}return (s32)lo;}
int main(void){
    for(int kind=0;kind<3;kind++){
        g_vrd_race_vehicle=kind;
        s32 n,h;
        vrd32x_set_native_scale(1);
        const s16 (*p)[2]=vrd32x_race_hull(&n,&h);
        assert(n>=4&&n<=18&&h>=6&&h<=9);
        for(int i=0;i<n;i++)assert(p[i][0]>=-10&&p[i][0]<=10&&p[i][1]>=-25&&p[i][1]<=18);
        s32 minx=100,maxx=-100,minz=100,maxz=-100;
        for(int i=0;i<n;i++){
            if(p[i][0]<minx)minx=p[i][0];if(p[i][0]>maxx)maxx=p[i][0];
            if(p[i][1]<minz)minz=p[i][1];if(p[i][1]>maxz)maxz=p[i][1];
        }
        s32 bounds[2][3],hubs[4][4];
        static const s32 expect_hubs[3][4][4]={
            {{-1504,528,328,506},{1504,528,328,506},{-1765,624,-5536,612},{1765,624,-5536,612}},
            {{-1680,552,1480,552},{1680,552,1480,552},{-1925,600,-3896,594},{1925,600,-3896,594}},
            {{-1352,480,2712,472},{1352,480,2712,472},{-1599,536,-2712,538},{1599,536,-2712,538}}
        };
        static const s32 expect_bounds[3][2][3]={
            {{-1514,138,-6244},{1514,1918,2366}},
            {{-2206,62,-5832},{2206,2082,3488}},
            {{-1920,98,-4344},{1920,1732,4438}}
        };
        vrd32x_native_rig(kind,bounds,hubs);
        for(int j=0;j<2;j++)for(int a=0;a<3;a++)assert(bounds[j][a]==expect_bounds[kind][j][a]);
        for(int w=0;w<4;w++)for(int a=0;a<4;a++)assert(hubs[w][a]==expect_hubs[kind][w][a]);
        s32 nx,nz,pen;
        assert(!vrd32x_native_contact_q8((maxx-minx)*256,0,0,0,&nx,&nz));
        pen=vrd32x_native_contact_q8((maxx-minx)*256-128,0,0,0,&nx,&nz);
        assert(pen>0&&pen<=130&&nx>16000);
        assert(!vrd32x_native_contact(maxx-minx,0,0,0,&nx,&nz));
        assert(!vrd32x_native_contact(54,0,0,0,&nx,&nz));
        assert(!vrd32x_native_contact(0,maxz-minz,0,0,&nx,&nz));
        pen=vrd32x_native_contact(maxx-minx-1,0,0,0,&nx,&nz);
        assert(pen>0&&pen<=260&&nx>16000);
        pen=vrd32x_native_contact(minx-maxx+1,0,0,0,&nx,&nz);
        assert(pen>0&&pen<=260&&nx<-16000);
        for(int a=0;a<65536;a+=4096){
            assert(vrd32x_native_contact(0,0,a,a,&nx,&nz)>0);
            assert(!vrd32x_native_contact(60,0,a,a,&nx,&nz));
        }
        u32 a=vrd32x_race_wheels_advance(0,kind,256);
        vrd32x_set_native_scale(0);
        p=vrd32x_race_hull(&n,&h);assert(h>=18&&h<=22);
        u32 b=vrd32x_race_wheels_advance(0,kind,256);
        assert((a&65535)>2*(b&65535));
        assert(vrd32x_race_wheels_advance(b,kind,-256)==0);
        vrd32x_set_native_scale(1);
        assert(vrd32x_race_wheels_advance(a,kind,-256)==0);
        printf("PASS native/adapted scale switching and source hull contacts, class %d\n",kind);
    }
}
