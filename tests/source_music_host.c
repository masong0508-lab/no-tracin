/* MMIO fixture, not an audio emulator. Tests actual PCM player control. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "source_music.c"
u32 music_host_regs[256],music_host_clock;

static void check_auto_events(void){
 const s32 time_extend=0x85;
 const MusicTrack *track=&source_music_tracks[4];
 music_set_auto(1);
 music_auto_event(time_extend);
 assert(active && music_cue(selected)==time_extend);
 music_host_clock+=track->length*1024u;music_tick();
 assert(!active);

 music_auto_event(time_extend);
 assert(active && started==music_host_clock);
 music_host_clock+=1024u;
 music_auto_event(time_extend);
 assert(active && started==music_host_clock);
 music_host_clock+=track->length*1024u;music_tick();
 assert(!active);

 music_auto_cue(0x81,1);
 music_set_mute(1);
 music_auto_event(time_extend);
 assert(!active && TIMER==0 && DMA1_CTL==0 && DMA2_CTL==0);
 music_set_mute(0);
 assert(!active);

 music_auto_event(time_extend);
 assert(active);
 music_auto_event(-1);
 assert(!active);
 music_auto_event(time_extend);
 assert(active);
 music_auto_event(0);
 assert(!active);

 music_set_auto(0);music_play(4);
 u32 manual_start=started;
 music_host_clock+=1024u;
 music_auto_event(time_extend);music_auto_event(-1);
 assert(active && music_cue(selected)==time_extend && started==manual_start);
 music_stop();
 puts("PASS automatic one-shot events retrigger the same cue and respect mute, invalid cues and disabled auto mode");
}

int main(void){
 assert(music_count()==SOURCE_MUSIC_COUNT&&!music_active());
 assert(strcmp(music_name(0),"SELECT BGM")==0);
 assert(strcmp(music_name(25),"REPLAY")==0);
 assert(strcmp(music_name(29),"SAND PARK")==0);
 assert(strcmp(music_name(-1),"UNKNOWN CUE")==0);
 for(int i=0;i<music_count();i++){
  const MusicTrack *t=&source_music_tracks[i];music_host_clock=0xfffff000u;music_play(i);
  assert(music_active()&&music_selected()==i&&music_cue(i)==129+i);
  assert(TIMER==0x0080fc00&&DMA1_CTL==0xb6400004&&DMA1_DST==0x040000a0);
#ifdef SOURCE_MENU_ARCADE_RIGHT_OFFSET
  if (music_cue(i)==160) {
   assert(MIX==0x120e && music_host_regs[0xd0/4]==0xb6400004 && music_host_regs[0xcc/4]==0x040000a4);
   assert(music_host_regs[0xc8/4]==(u32)(unsigned long)(source_music_pcm+SOURCE_MENU_ARCADE_RIGHT_OFFSET+32));
  } else
#endif
  assert(MIX==0x0306 && music_host_regs[0xd0/4]==0);
  assert(DMA1_SRC==(u32)(unsigned long)(source_music_pcm+t->offset+32));
  music_host_clock+=t->length*1024u-1;music_tick();assert(started==0xfffff000u);
  music_host_clock++;music_tick();assert(active&&started==music_host_clock);
  music_set_mute(1);assert(!music_active()&&TIMER==0&&DMA1_CTL==0&&music_host_regs[0xd0/4]==0&&MIX==2);
  music_play(i);assert(!music_active());music_set_mute(0);
 }
 music_select(1);assert(!music_active()&&music_selected()==1);music_play(1);music_select(2);assert(music_active()&&music_selected()==2);music_stop();assert(!music_active());
 music_play(-1);assert(!music_active());music_play(music_count());assert(!music_active());
 assert(!music_auto_enabled());music_auto_cue(0x81,1);assert(!music_active());
 music_set_auto(1);assert(music_auto_enabled());music_auto_cue(0x81,1);assert(active&&selected==0);
 u32 t0=started;music_host_clock+=100;music_auto_cue(0x81,1);assert(started==t0);
 music_set_mute(1);assert(!active);music_set_mute(0);assert(active&&selected==0);
 music_auto_cue(0x82,0);assert(active&&selected==1);music_host_clock+=source_music_tracks[1].length*1024u;music_tick();assert(!active);
 music_auto_cue(0x82,0);assert(!active);music_auto_cue(0x83,1);assert(active&&selected==2);
 music_host_clock+=source_music_tracks[2].length*1024u;music_tick();assert(active&&started==music_host_clock);
 music_auto_cue(0,1);assert(!active);music_set_auto(0);music_play(4);music_auto_cue(0x81,1);assert(active&&selected==4);music_stop();
 check_auto_events();
#ifdef SOURCE_MENU_ARCADE_LOOP
 assert(music_count()==32);
 assert(strcmp(music_name(30),"COURSE SELECT")==0&&strcmp(music_name(31),"COURSE SELECT")==0);
 assert(music_menu_cue()==160);music_set_auto(1);music_auto_cue(music_menu_cue(),1);assert(active&&selected==31);
 music_host_clock+=source_music_tracks[31].length*1024u;music_tick();
 assert(DMA1_SRC==(u32)(unsigned long)(source_music_pcm+source_music_tracks[31].offset+SOURCE_MENU_ARCADE_LOOP+32));
 #ifdef SOURCE_MENU_ARCADE_RIGHT_OFFSET
 assert(music_host_regs[0xc8/4]==(u32)(unsigned long)(source_music_pcm+SOURCE_MENU_ARCADE_RIGHT_OFFSET+SOURCE_MENU_ARCADE_LOOP+32));
#endif
 u32 loop_start=started;music_host_clock+=(source_music_tracks[31].length-SOURCE_MENU_ARCADE_LOOP)*1024u-1;music_tick();assert(started==loop_start);
 music_host_clock++;music_tick();assert(started==music_host_clock);
 music_next_menu_source();assert(music_menu_cue()==159&&active&&selected==30&&music_host_regs[0xd0/4]==0);
 music_host_clock+=source_music_tracks[30].length*1024u;music_tick();assert(DMA1_SRC==(u32)(unsigned long)(source_music_pcm+source_music_tracks[30].offset+SOURCE_MENU_GENESIS_LOOP+32));
 music_next_menu_source();assert(music_menu_cue()==129&&active&&selected==0);music_next_menu_source();assert(music_menu_cue()==160&&active&&selected==31);
 music_set_mute(1);assert(!active);music_set_mute(0);assert(active&&selected==31);
 music_auto_cue(0,1);assert(!active);music_set_auto(0);
 puts("PASS Genesis/Model 1 menu source selection and exact aligned loop restart");
#endif
 puts("PASS automatic cue selection, one-shot completion, deduplication, looping, mute recovery, manual isolation");
 puts("PASS all PCM cue DMA setup, exact sample-rate reload, rollover, looping, mute and bounds checks");return 0;
}
