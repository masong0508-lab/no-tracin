/* Executes the original 32X Z80 sample decoder using the existing research
 * instruction probe. Private source ROM only; no samples embedded. */
#define main genesis_sound_main
#include "genesis_sound_probe.c"
#undef main
int main(int argc,char **argv){
    if(argc!=5){fprintf(stderr,"usage: %s donor sample-command volume trace\n",argv[0]);return 2;}
    unsigned cmd=strtoul(argv[2],0,0),vol=strtoul(argv[3],0,0);
    if(!cmd||cmd>49||vol>15)return 2;
    FILE *f=fopen(argv[1],"rb");if(!f)return 2;
    romsize=3145728;rom=malloc(romsize);if(!rom||fread(rom,1,romsize,f)!=romsize||fgetc(f)!=EOF)return 2;fclose(f);
    family=2;memcpy(ram,rom+0x31688,653);memcpy(ram+0x1000,rom+0x31915,4096);
    q.sp=0xff0;run(1000000);if(failed||q.pc<0x29||q.pc>0x2f)return 1;
    trace=fopen(argv[4],"w");if(!trace)return 2;capture_start=q.cycles;
    ram[0xffd]=vol;ram[0xffe]=cmd;
    unsigned started=0;
    u64 end=q.cycles+3579545ull*15;
    while(!failed&&q.cycles<end){
        step();
        if(ram[0xffe]&128)started=1;
        if(started&&!ram[0xffe])break;
    }
    fprintf(stderr,"cmd=%u volume=%u bank=%03x pc=%04x started=%u status=%u cycles=%"PRIu64" reads=%"PRIu64" bad=%"PRIu64"\n",cmd,vol,bank,q.pc,started,ram[0xffe],q.cycles-capture_start,bankreads,badreads);
    fclose(trace);free(rom);
    return failed||badreads||!started||ram[0xffe]!=0;
}
