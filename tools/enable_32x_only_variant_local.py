from pathlib import Path
root=Path(__file__).resolve().parents[1]
h=root/'src/track.h';s=h.read_text()
a='''enum { TRACK_SET_CUSTOM, TRACK_SET_ORIGINAL, TRACK_SET_VRD };
#define TRACK_VRD_FIRST 6
#define TRACK_VRD_COUNT 5
#ifdef WITH_VRD_32X_TRACKS
#define TRACK_SET_COUNT 3
#define TRACK_COUNT (TRACK_VRD_FIRST + TRACK_VRD_COUNT)
'''
b='''enum { TRACK_SET_CUSTOM=0, TRACK_SET_ORIGINAL=1,
#ifdef WITH_VR_ORIGINAL_TRACKS
    TRACK_SET_VRD=2
#else
    TRACK_SET_VRD=1
#endif
};
#ifdef WITH_VR_ORIGINAL_TRACKS
#define TRACK_VRD_FIRST 6
#else
#define TRACK_VRD_FIRST 3
#endif
#define TRACK_VRD_COUNT 5
#ifdef WITH_VRD_32X_TRACKS
#define TRACK_SET_COUNT (TRACK_SET_VRD + 1)
#define TRACK_COUNT (TRACK_VRD_FIRST + TRACK_VRD_COUNT)
'''
assert a in s
h.write_text(s.replace(a,b))
p=root/'src/main.c';s=p.read_text()
a='''#ifdef WITH_VR_ORIGINAL_TRACKS
        if (p & (KEY_L | KEY_R)) {'''
b='''#if defined(WITH_VR_ORIGINAL_TRACKS) || defined(WITH_VRD_32X_TRACKS)
        if (p & (KEY_L | KEY_R)) {'''
assert a in s
s=s.replace(a,b)
a='''#ifdef WITH_VR_ORIGINAL_TRACKS
        hud_text(10, 31, "L", 0, PAL_YELLOW);'''
b='''#if defined(WITH_VR_ORIGINAL_TRACKS) || defined(WITH_VRD_32X_TRACKS)
        hud_text(10, 31, "L", 0, PAL_YELLOW);'''
assert a in s
s=s.replace(a,b)
p.write_text(s)
print('Enabled optional 32X-only track set without unsafe Genesis asset stubs.')
