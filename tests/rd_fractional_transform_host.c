/* Direct camera transform checks on actual renderer: native half-unit and Q4 inputs. */
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include "../src/render.c"
int main(void){
    cam_x=8192;cam_y=40;cam_z=8192;
    cy_cos=16384;cy_sin=0;cp_cos=16384;cp_sin=0;
    Vec3 p;
    r_xform_q4(8192*16+8,40*16-8,8192*16+120*16+8,&p);
    assert(p.x==8&&p.y==-8&&p.z==1928);
    unsigned count=0;double olderr=0,newerr=0;
    for(int a=0;a<16;a++)for(int b=0;b<9;b++){
        double yaw=a*6.283185307179586/16,pitch=(b-4)*.12;
        cy_cos=round(cos(yaw)*16384);cy_sin=round(sin(yaw)*16384);
        cp_cos=round(cos(pitch)*16384);cp_sin=round(sin(pitch)*16384);
        for(int x=-16;x<=16;x++)for(int z=10;z<=30;z++){
            int dx=x*16+8,dy=11*16-8,dz=z*16+8;
            Vec3 old,now;
            r_xform(cam_x+(dx>>4),cam_y+(dy>>4),cam_z+(dz>>4),&old);
            r_xform_q4(cam_x*16+dx,cam_y*16+dy,cam_z*16+dz,&now);
            double X=(dx*cy_cos-dz*cy_sin)/16384.0;
            double Z=(dx*cy_sin+dz*cy_cos)/16384.0;
            double Y=(dy*cp_cos+Z*cp_sin)/16384.0;
            Z=(Z*cp_cos-dy*cp_sin)/16384.0;
            double e[3]={X/16,Y/16,Z/16};
            for(int k=0;k<3;k++){
                double u=(&old.x)[k]-e[k],v=(&now.x)[k]/16.0-e[k];olderr+=u*u;newerr+=v*v;count++;
            }
        }
    }
    unsigned batched=0;
    for(int a=0;a<16;a++)for(int b=0;b<9;b++){
        cy_cos=icos(a*64);cy_sin=isin(a*64);cp_cos=icos((b-4)*35);cp_sin=isin((b-4)*35);
        for(int shift=-24;shift<=24;shift+=8){
            Sh2Vertex v[64];u8 bits[64];Vec3 expected[64],actual[64];u32 info[64];
            for(int i=0;i<64;i++){
                v[i].x=cam_x+i*11-350;v[i].y=cam_y+i-30;v[i].z=cam_z+10+i*27;bits[i]=i&7;
                Vec3 q;r_xform_q4(v[i].x*16-(bits[i]&1)*8,(v[i].y-shift)*16-((bits[i]>>1)&1)*8,v[i].z*16-((bits[i]>>2)&1)*8,&q);
                expected[i]=(Vec3){(q.x+8)>>4,(q.y+8)>>4,(q.z+8)>>4};
                info[i]=r_source_outcode(expected[i].x,expected[i].y,expected[i].z);
            }
            r_rd_placed_prepare(v,bits,actual,64,shift);
            for(int i=0;i<64;i++){
                assert(expected[i].x==actual[i].x&&expected[i].y==actual[i].y&&expected[i].z==actual[i].z);
                assert(r_source_projected[i].info==info[i]);batched++;
            }
        }
    }
    printf("PASS %u batched RD residual transforms and outcodes\n",batched);
    printf("%u component comparisons: prior RMS %.5f, subunit RMS %.5f\n",count,sqrt(olderr/count),sqrt(newerr/count));
    assert(newerr<olderr/100);return 0;
}
