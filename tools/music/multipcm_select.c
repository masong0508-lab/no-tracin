/* Standalone, bounded VGM renderer for the supplied dual YMW258 Model 1 log.
 * Envelope, rate, pan and LFO model adapted from libvgm emu/cores/multipcm.c
 * (Miguel Angel Horna, BSD-3-Clause); see MULTIPCM_LICENSE.txt.
 * DSP send/return is not modelled. Output native-clock floating stereo.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <assert.h>
#define FP 4096u
#define EG 65536
#define RATE 35714.285714285714
#define LIMIT (4u*1024*1024)
static const double base_ms[64]={0,0,0,0,6222.95,4978.37,4148.66,3556.01,3111.47,2489.21,2074.33,1778,1555.74,1244.63,1037.19,889.02,777.87,622.31,518.59,444.54,388.93,311.16,259.32,222.27,194.47,155.60,129.66,111.16,97.23,77.82,64.85,55.60,48.62,38.91,32.43,27.80,24.31,19.46,16.24,13.92,12.15,9.75,8.12,6.98,6.08,4.90,4.08,3.49,3.04,2.49,2.13,1.90,1.72,1.41,1.18,1.04,.91,.73,.59,.50,.45,.45,.45,.45};
static const double lfo_hz[8]={.168,2.019,3.196,4.206,5.215,5.888,6.224,7.066};
static const double pitch_cents[8]={0,3.378,5.065,6.750,10.114,20.170,40.180,79.307};
static const double amp_db[8]={0,.4,.8,1.5,3,6,12,24};
static int attack[64],decay[64];static float eg_gain[1024],pan_gain[16][128][2],pitch_scale[8][256],amp_scale[8][256];
typedef struct { uint8_t reg[11]; int playing,oct,pitch,stage,level,level_target,level_step,env,ar,d1,d2,rr,dl,format; uint32_t base,loop,end,pos,step; int prev; uint16_t pp,ap; uint32_t phase_step; } Voice;
typedef struct {uint8_t rom[LIMIT],covered[LIMIT];uint32_t size,bank[2];int banking,slot,reg;Voice voices[28];uint64_t writes,keys,missing,ignored,formats12;} Chip;
static Chip chips[2];
static double transpose_ratio=1.0;
static void fail(const char*s){fprintf(stderr,"%s\n",s);exit(1);}
static uint32_t le32(const uint8_t*p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static int clamp(int a,int lo,int hi){return a<lo?lo:a>hi?hi:a;}
static void tables(void){
 for(int i=4;i<64;i++){attack[i]=(int)((1024.0*EG)/(base_ms[i]*44.1));decay[i]=(int)((1024.0*EG)/(base_ms[i]*14.32833*44.1));}attack[63]=1024*EG;
 for(int i=0;i<1024;i++)eg_gain[i]=(float)pow(10,(-96+96.0*i/1024)/20);
 for(int p=0;p<16;p++)for(int t=0;t<128;t++){float g=(float)pow(10,-.375*t/20)/4;int n=p<8?p:16-p;float quiet=n==7?0:(float)pow(10,-3.0*n/20);pan_gain[p][t][0]=p==8?0:p<8?g*quiet:g;pan_gain[p][t][1]=p==8?0:p>=8?g*quiet:g;}
 for(int i=0;i<256;i++){int pv=i<64?i*2+128:i<128?383-i*2:i<192?384-i*2:i*2-383;int av=i<128?255-i*2:i*2-256;for(int j=0;j<8;j++){pitch_scale[j][i]=(float)pow(2,pitch_cents[j]*(pv-128)/128/1200);amp_scale[j][i]=(float)pow(10,-amp_db[j]*av/256/20);}}
}
static uint8_t rd(Chip*c,uint32_t a){if(!c->size)fail("sample ROM absent");a&=c->size-1;if(!c->covered[a])c->missing++;return c->rom[a];}
static int erate(int *a,int rate,int v){return a[v==0?0:v==15?63:clamp(4*v+rate,0,63)];}
static void env_rates(Voice*v){int o=v->oct&8?v->oct-16:v->oct;int k=v->reg[9]>>4;int r=k==15?0:(o+k)*2+(v->pitch>>9);v->ar=erate(attack,r,v->reg[7]>>4);v->d1=erate(decay,r,v->reg[7]&15);v->d2=erate(decay,r,v->reg[8]&15);v->rr=erate(decay,r,v->reg[9]&15);v->dl=15-(v->reg[8]>>4);}
static void key_on(Voice*v){v->pos=0;v->prev=0;v->level=v->level_target*FP;env_rates(v);v->stage=0;v->env=(1023-672)*EG;v->playing=1;}
static void lfo_rate(Voice*v){v->phase_step=(uint32_t)(65536*lfo_hz[(v->reg[6]>>3)&7]/RATE);}
static void slot_write(Chip*c,Voice*v,int r,int d){v->reg[r]=(uint8_t)d;switch(r){
 case 1:{unsigned i=(v->reg[1]|((v->reg[2]&1)<<8))*12;uint32_t a=(uint32_t)rd(c,i)<<16|(uint32_t)rd(c,i+1)<<8|rd(c,i+2);v->format=(a>>22)&1;v->base=a&0x3fffff;v->loop=(unsigned)rd(c,i+3)<<8|rd(c,i+4);v->end=65536-((unsigned)rd(c,i+5)<<8|rd(c,i+6));if(v->loop>=v->end)fail("sample loop outside sample");for(int k=6;k<=10;k++)v->reg[k]=rd(c,i+k+1);lfo_rate(v);if(c->banking){v->base&=0x1fffff;if(v->base&0x100000)v->base=(v->base&0x7ffff)|c->bank[!!(v->base&0x80000)];}if(v->playing)key_on(v);break;}
 case 2:case 3:{v->oct=v->reg[3]>>4;v->pitch=((v->reg[3]&15)<<6)|(v->reg[2]>>2);int o=(v->oct-1)&15;if(o>=8)o-=16;v->step=(uint32_t)(ldexp((1024+v->pitch)*4.0,o)*transpose_ratio);break;}
 case 4:if(d&128){if(!v->end)fail("key on without sample");c->keys++;c->formats12+=v->format;key_on(v);}else if(v->playing){if((v->reg[9]&15)==15)v->playing=0;else v->stage=3;}break;
 case 5:v->level_target=d>>1;if(d&1)v->level=v->level_target*FP;else v->level_step=(v->level>>12)>v->level_target?-152:76;break;
 case 6:case 10:lfo_rate(v);break;
 case 7:case 8:case 9:env_rates(v);break;
 }}
static void write(Chip*c,int port,int d){c->writes++;if(port==1){int x=d&31;c->slot=(x%8==7)?-1:x-x/8;}else if(port==2)c->reg=d;else if(port==0){if(c->slot>=0&&c->reg<11)slot_write(c,&c->voices[c->slot],c->reg,d);}else if(port==3)c->ignored++;else fail("unsupported MultiPCM port");}
static int sample(Chip*c,Voice*v,unsigned p){if(v->format){unsigned a=v->base+(p>>1)*3;return (int16_t)(p&1?((unsigned)rd(c,a+2)<<8)|(rd(c,a+1)&0xf0):((unsigned)rd(c,a)<<8)|((rd(c,a+1)&15)<<4));}return (int16_t)((unsigned)rd(c,v->base+p)<<8);}
static float envelope(Voice*v){switch(v->stage){case 0:v->env+=(int)(((int64_t)((0x817<<(16-1))-v->env)*v->ar)>>24);if(v->env>=1023*EG){v->env=1023*EG;v->stage=v->d1>=1024*EG?2:1;}break;case 1:v->env-=v->d1;if(v->env<0)v->env=0;if((v->env>>22)<=v->dl)v->stage=2;break;case 2:v->env-=v->d2;if(v->env<0)v->env=0;break;case 3:v->env-=v->rr;if(v->env<=0){v->env=0;v->playing=0;}break;}return eg_gain[clamp(v->env>>16,0,1023)];}
static void render(FILE*out,uint64_t n){for(uint64_t i=0;i<n;i++){float lr[2]={0,0};for(int j=0;j<2;j++){Chip*c=&chips[j];for(int k=0;k<28;k++){Voice*v=&c->voices[k];if(!v->playing)continue;unsigned p=v->pos>>12,f=v->pos&4095;int cur=sample(c,v,p);float s=(cur*(int)f+v->prev*(int)(4096-f))/4096.0f/32768;unsigned step=v->step;if(v->reg[6]&7){v->pp+=v->phase_step;step=(unsigned)(step*pitch_scale[v->reg[6]&7][v->pp>>8]);}v->pos+=step;if(p!=(v->pos>>12))v->prev=cur;while(v->pos>=v->end*FP)v->pos-=(v->end-v->loop)*FP;int vol=clamp(v->level>>12,0,127);if(vol!=v->level_target){v->level+=v->level_step;if((v->level_step<0&&v->level<(int)(v->level_target*FP))||(v->level_step>0&&v->level>(int)(v->level_target*FP)))v->level=v->level_target*FP;}if(v->reg[10]&7){v->ap+=v->phase_step;s*=amp_scale[v->reg[10]&7][v->ap>>8];}s*=envelope(v);int pan=v->reg[0]>>4;lr[0]+=s*pan_gain[pan][vol][0];lr[1]+=s*pan_gain[pan][vol][1];}}if(fwrite(lr,sizeof(float),2,out)!=2)fail("PCM output write");}}
/* Ratio changes command scheduling only. Native oscillator, sample, envelope
 * and LFO clocks remain unmodified. Bound the ratio and input ticks so the
 * cumulative 64-bit product cannot overflow and no per-wait rounding drifts. */
static unsigned tempo_value(const char *s){char *end;unsigned long n=strtoul(s,&end,10);if(!*s||*end||n<1||n>1000)fail("invalid tempo ratio");return (unsigned)n;}
static int semitone_value(const char*s){char *end;long n=strtol(s,&end,10);if(!*s||*end||n< -12||n>12)fail("invalid transpose semitones");return (int)n;}
int main(int argc,char**argv){if(argc!=3&&argc!=5&&argc!=6)fail("usage: multipcm_select uncompressed.vgm stereo.f32 [tempo_num tempo_den [semitones]]");unsigned tempo_num=argc>=5?tempo_value(argv[3]):1,tempo_den=argc>=5?tempo_value(argv[4]):1;int semitones=argc==6?semitone_value(argv[5]):0;transpose_ratio=pow(2.0,semitones/12.0);if(tempo_num<tempo_den||tempo_num>2*tempo_den)fail("tempo outside 1x-2x");FILE*f=fopen(argv[1],"rb");if(!f)fail("input");fseek(f,0,SEEK_END);long len=ftell(f);rewind(f);if(len<0xc0||len>64*1024*1024)fail("VGM size");uint8_t*b=malloc(len);if(!b||fread(b,1,len,f)!=(size_t)len)fail("VGM read");fclose(f);if(memcmp(b,"Vgm ",4)||le32(b+0x88)!=0x407a1200)fail("not dual 8MHz YMW258 log");if(le32(b+0x18)>44100u*180u)fail("source length bound");FILE*out=fopen(argv[2],"wb");if(!out)fail("output");tables();memset(chips[0].rom,255,LIMIT);memset(chips[1].rom,255,LIMIT);size_t p=0x34+le32(b+0x34);uint64_t ticks=0,frames=0;int done=0,blocks=0;while(p<(size_t)len&&!done){int op=b[p++];unsigned wait=0;if(op==0x67){if(p+6>(size_t)len||b[p++]!=0x66||b[p++]!=0x89)fail("data block type");uint32_t z=le32(b+p);p+=4;Chip*c=&chips[z>>31];z&=0x7fffffff;if(z<8||p+z>(size_t)len)fail("data block length");uint32_t size=le32(b+p),offset=le32(b+p+4);if(!size||size>LIMIT||(size&(size-1))||offset>size||z-8>size-offset)fail("sample ROM bounds");c->size=size;memcpy(c->rom+offset,b+p+8,z-8);memset(c->covered+offset,1,z-8);p+=z;blocks++;}else if(op==0xb5){if(p+2>(size_t)len)fail("write length");unsigned a=b[p++];write(&chips[a>>7],a&127,b[p++]);}else if(op==0xc3){if(p+3>(size_t)len)fail("bank length");unsigned a=b[p++],bank=b[p++];if(b[p++])fail("bank high");Chip*c=&chips[a>>7];c->banking=1;if(a&2)c->bank[0]=(bank&0xf8)<<16;if(a&1)c->bank[1]=((bank&0xf8)<<16)|((a&3)==3&&!(bank&8)?0x80000:0);}else if(op==0x61){if(p+2>(size_t)len)fail("wait length");wait=b[p]|b[p+1]<<8;p+=2;}else if(op==0x62)wait=735;else if(op==0x63)wait=882;else if(op>=0x70&&op<=0x7f)wait=(op&15)+1;else if(op==0x66)done=1;else fail("unsupported VGM opcode");if(wait){ticks+=wait;if(ticks>le32(b+0x18))fail("source timing overflow");uint64_t target=ticks*8000000ull*tempo_den/(224ull*44100*tempo_num);render(out,target-frames);frames=target;}}
 if(!done||ticks!=le32(b+0x18)){fail("source timing mismatch");}
 fclose(out);printf("tempo=%u/%u transpose_semitones=%d pitch_ratio=%.12f ",tempo_num,tempo_den,semitones,transpose_ratio);printf("samples44100=%llu native_frames=%llu blocks=%d chip0_writes=%llu chip1_writes=%llu keys=%llu/%llu uncovered_reads=%llu/%llu port3=%llu/%llu format12=%llu/%llu\n",(unsigned long long)ticks,(unsigned long long)frames,blocks,(unsigned long long)chips[0].writes,(unsigned long long)chips[1].writes,(unsigned long long)chips[0].keys,(unsigned long long)chips[1].keys,(unsigned long long)chips[0].missing,(unsigned long long)chips[1].missing,(unsigned long long)chips[0].ignored,(unsigned long long)chips[1].ignored,(unsigned long long)chips[0].formats12,(unsigned long long)chips[1].formats12);free(b);return 0;}
