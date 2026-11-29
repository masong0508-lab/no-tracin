/* Owner-private PCM adaptations of original source sequences. DMA1 feeds
 * FIFO A (left/mono), DMA2 feeds FIFO B (right) for stereo cues; timer 0 supplies exactly 16384 Hz. Timers 2+3 time gameplay.
 * The stream includes 2 seconds of silence guard after every cue. */
#include "source_music.h"
typedef struct {u32 id,offset,length;} MusicTrack;
#include "source_music_index.h"
extern const u8 source_music_pcm[],source_music_pcm_end[];
#ifndef MUSIC_HOST_TEST
#define MUSIC_REG32(a) (*(volatile u32 *)(a))
#define MUSIC_REG16(a) (*(volatile u16 *)(a))
#else
extern u32 music_host_regs[256];
#define MUSIC_REG32(a) (music_host_regs[((a)&1023)/4])
#define MUSIC_REG16(a) (*(u16*)((u8*)music_host_regs+((a)&1023)))
#endif
#define DMA1_SRC MUSIC_REG32(0x040000BC)
#define DMA1_DST MUSIC_REG32(0x040000C0)
#define DMA1_CTL MUSIC_REG32(0x040000C4)
#define DMA2_SRC MUSIC_REG32(0x040000C8)
#define DMA2_DST MUSIC_REG32(0x040000CC)
#define DMA2_CTL MUSIC_REG32(0x040000D0)
#define FIFO_A MUSIC_REG32(0x040000A0)
#define FIFO_B MUSIC_REG32(0x040000A4)
#define MIX MUSIC_REG16(0x04000082)
#define TIMER MUSIC_REG32(0x04000100)
static u32 started EWRAM_BSS,play_samples EWRAM_BSS;
static u8 selected EWRAM_BSS,active EWRAM_BSS,muted EWRAM_BSS;
static u8 auto_mode EWRAM_BSS,auto_request EWRAM_BSS,auto_repeat EWRAM_BSS;
static u8 menu_source EWRAM_BSS;
static u32 clock_now(void){
#ifdef MUSIC_HOST_TEST
    extern u32 music_host_clock;return music_host_clock;
#else
    u32 h,l,c;do{h=REG_GAME_THI;l=REG_GAME_TLO;c=REG_GAME_THI;}while(h!=c);return (h<<16)|l;
#endif
}
s32 music_count(void){return SOURCE_MUSIC_COUNT;}
s32 music_cue(s32 i){return (u32)i<SOURCE_MUSIC_COUNT?source_music_tracks[i].id:0;}
static const char *const names[30]={
    "SELECT BGM",
    "BIG FOREST",
    "BAY BRIDGE",
    "ACROPOLIS",
    "TIME EXTEND 1",
    "TIME EXTEND 2",
    "TIME EXTEND 3",
    "TIME EXTEND 4",
    "TIME EXTEND 5",
    "LAPS 2",
    "LAPS 3",
    "LAPS 4",
    "LAPS 5",
    "RESULT",
    "RECORDS",
    "PIT IN",
    "PIT OUT",
    "NAME ENTRY",
    "TIME ATTACK",
    "LAPS 1",
    "GAME OVER",
    "GET GOAL",
    "FASTEST LAP",
    "2P BATTLE",
    "HIGHLAND",
    "REPLAY",
    "DEMONSTRATION",
    "CREDITS (USA)",
    "TITLE SCREEN",
    "SAND PARK",
};
const char *music_name(s32 i){s32 id=music_cue(i);return id==159||id==160?"COURSE SELECT":id>=0x81 && id<=0x9e?names[id-0x81]:"UNKNOWN CUE";}
static s32 cue_index(s32 id){for(s32 i=0;i<SOURCE_MUSIC_COUNT;i++)if(music_cue(i)==id)return i;return -1;}
const char *music_platform(s32 id){return id==160?"MODEL 1 ARCADE":id==159?"GENESIS / MEGA DRIVE":"VIRTUA RACING DELUXE";}
s32 music_menu_cue(void){
#ifdef SOURCE_MENU_ARCADE_LOOP
    return menu_source==0?160:menu_source==1?159:129;
#else
    return 129;
#endif
}
void music_next_menu_source(void){
#ifdef SOURCE_MENU_ARCADE_LOOP
    s32 old=music_menu_cue();menu_source=(menu_source+1)%3;
    if(auto_mode&&auto_request==old)music_auto_cue(music_menu_cue(),1);
#endif
}
static u32 loop_start(s32 i){
#ifdef SOURCE_MENU_ARCADE_LOOP
    if(music_cue(i)==159)return SOURCE_MENU_GENESIS_LOOP;
    if(music_cue(i)==160)return SOURCE_MENU_ARCADE_LOOP;
#else
    (void)i;
#endif
    return 0;
}
s32 music_selected(void){return selected;}
s32 music_active(void){return active;}
void music_stop(void){TIMER=0;DMA1_CTL=0;DMA2_CTL=0;MIX=0x8802;MIX=0x0002;active=0;}
static void music_start(s32 i,u32 skip){
    if((u32)i>=SOURCE_MUSIC_COUNT)return;
    music_stop();selected=i;if(muted)return;
    const MusicTrack *t=&source_music_tracks[i];
    if(t->length<32 || (t->offset&3) || (t->length&15) || (skip&15) || skip>t->length-32 || t->offset+t->length+32768u>(u32)(source_music_pcm_end-source_music_pcm))return;
    const u32 *p=(const u32 *)(source_music_pcm+t->offset+skip);
#ifdef SOURCE_MENU_ARCADE_RIGHT_OFFSET
    const u32 *right=0;
    if(music_cue(i)==160){
        const u32 ro=SOURCE_MENU_ARCADE_RIGHT_OFFSET;
        if((ro&3)||ro+t->length+32768u>(u32)(source_music_pcm_end-source_music_pcm))return;
        right=(const u32 *)(source_music_pcm+ro+skip);
    }
    if(right){
        MIX=0x9A0E;MIX=0x120E; /* A left, B right, both timer 0, full volume */
        for(s32 n=0;n<8;n++)FIFO_B=*right++;
        DMA2_SRC=(u32)(unsigned long)right;DMA2_DST=0x040000A4;DMA2_CTL=0xB6400004;
    } else
#endif
    {MIX=0x0B06;MIX=0x0306;}
    for(s32 n=0;n<8;n++)FIFO_A=*p++;
    DMA1_SRC=(u32)(unsigned long)p;DMA1_DST=0x040000A0;
    DMA1_CTL=0xB6400004;started=clock_now();play_samples=t->length-skip;active=1;
    TIMER=0x0080FC00; /* 16,777,216 / 1024 */
}
void music_play(s32 i){music_start(i,0);}
void music_select(s32 i){if((u32)i>=SOURCE_MUSIC_COUNT)return;if(active)music_play(i);else selected=i;}
void music_set_mute(s32 mute){
    s32 was=muted;muted=!!mute;
    if(muted&&active)music_stop();
    if(was&&!muted&&auto_mode&&auto_repeat&&auto_request)music_play(cue_index(auto_request));
}
s32 music_auto_enabled(void){return auto_mode;}
void music_set_auto(s32 enabled){
    if(!!enabled==auto_mode)return;
    music_stop();auto_mode=!!enabled;auto_request=0;auto_repeat=0;
}
// Cue numbers, not catalogue indices: invalid/zero explicitly silence
// automatic music. Manual listening remains independent of gameplay.
static void music_auto_request(s32 id,s32 loop,s32 restart){
    if(!auto_mode)return;
    s32 i=cue_index(id);if(i<0)id=0;
    if(auto_request==id&&auto_repeat==!!loop&&(!restart||!id))return;
    auto_request=id;auto_repeat=!!loop;
    if(!id)music_stop();else music_play(i);
}
void music_auto_cue(s32 id,s32 loop){music_auto_request(id,loop,0);}
void music_auto_event(s32 id){music_auto_request(id,0,1);}
void music_tick(void){
    if(active&&(u32)(clock_now()-started)>=play_samples*1024u){
        if(auto_mode&&!auto_repeat)music_stop();else music_start(selected,loop_start(selected));
    }
}
