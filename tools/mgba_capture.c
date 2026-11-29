/* Controller-only libmGBA capture bridge. Build against the installed headers.
 * No guest writes, save loads, cheats, or injected emulator states are exposed.
 * stdin: run FRAMES KEYS TAG, read ADDRESS WIDTH COUNT, quit
 * TAG '-' drains without saving; other tags save stereo PCM WAV + RGB PPM.
 */
#define _POSIX_C_SOURCE 200809L
#include <mgba/core/blip_buf.h>
#include <mgba/core/core.h>
#include <mgba/core/log.h>
#include <mgba/core/version.h>

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { AUDIO_CHUNK = 4096 };
static unsigned errors, game_errors, warnings;

static void capture_log(struct mLogger *logger, int category,
                        enum mLogLevel level, const char *format, va_list args) {
    (void) logger;
    if (level & (mLOG_FATAL | mLOG_ERROR)) ++errors;
    if (level & mLOG_GAME_ERROR) ++game_errors;
    if (level & mLOG_WARN) ++warnings;
    if (level & (mLOG_FATAL | mLOG_ERROR | mLOG_GAME_ERROR | mLOG_WARN)) {
        fprintf(stderr, "mGBA[%s/%d]: ", mLogCategoryName(category), level);
        vfprintf(stderr, format, args);
        fputc('\n', stderr);
    }
}

static void fail(const char *what) {
    fprintf(stderr, "%s%s%s\n", what, errno ? ": " : "", errno ? strerror(errno) : "");
    exit(2);
}

static void le16(FILE *f, uint16_t value) {
    fputc(value & 255, f);
    fputc(value >> 8, f);
}

static void le32(FILE *f, uint32_t value) {
    le16(f, value & 65535);
    le16(f, value >> 16);
}

static void wave_header(FILE *f, uint32_t rate, uint32_t frames) {
    if (fseek(f, 0, SEEK_SET)) fail("WAV seek failed");
    fwrite("RIFF", 1, 4, f); le32(f, 36 + frames * 4);
    fwrite("WAVEfmt ", 1, 8, f); le32(f, 16);
    le16(f, 1); le16(f, 2); le32(f, rate); le32(f, rate * 4);
    le16(f, 4); le16(f, 16);
    fwrite("data", 1, 4, f); le32(f, frames * 4);
}

static void path_for(char *path, size_t size, const char *out,
                     const char *tag, const char *extension) {
    if (!*tag) fail("Empty capture tag");
    for (const unsigned char *p = (const unsigned char *) tag; *p; ++p) {
        if (!isalnum(*p) && *p != '-' && *p != '_') fail("Invalid capture tag");
    }
    if (snprintf(path, size, "%s/%s.%s", out, tag, extension) >= (int) size)
        fail("Capture path too long");
}

static void picture(const char *path, const color_t *pixels,
                    unsigned width, unsigned height) {
    FILE *f = fopen(path, "wb");
    if (!f) fail("Cannot create PPM");
    fprintf(f, "P6\n%u %u\n255\n", width, height);
    for (size_t i = 0; i < (size_t) width * height; ++i) {
        color_t pixel = pixels[i];
        fputc(pixel & 255, f);
        fputc((pixel >> 8) & 255, f);
        fputc((pixel >> 16) & 255, f);
    }
    if (ferror(f) || fclose(f)) fail("PPM write failed");
}

int main(int argc, char **argv) {
    if (argc != 4) {
        fprintf(stderr, "Usage: %s ROM OUTPUT_DIRECTORY SAMPLE_RATE\n", argv[0]);
        return 2;
    }
    unsigned rate = (unsigned) strtoul(argv[3], NULL, 10);
    if (rate < 8000 || rate > 96000 || sizeof(color_t) != 4)
        fail("Require 8-96 kHz PCM and a 32-bit-color mGBA build");
    struct mLogger logger = { .log = capture_log, .filter = NULL };
    mLogSetDefaultLogger(&logger);
    struct mCore *core = mCoreFind(argv[1]);
    if (!core || !core->init(core)) fail("Cannot initialize mGBA core");
    mCoreInitConfig(core, NULL);
    mCoreConfigSetDefaultIntValue(&core->config, "skipBios", 1);
    mCoreConfigSetDefaultIntValue(&core->config, "useBios", 0);
    mCoreConfigSetDefaultIntValue(&core->config, "idleOptimization", 0);
    mCoreConfigSetDefaultIntValue(&core->config, "volume", 256);
    mCoreConfigSetDefaultIntValue(&core->config, "mute", 0);
    /* Map core->opts as well as platform config. Calling only loadConfig
     * leaves the host mixer at zero volume. Do not load a user's config. */
    mCoreLoadForeignConfig(core, &core->config);
    unsigned width, height;
    core->desiredVideoDimensions(core, &width, &height);
    if (width != 240 || height != 160) fail("Require a GBA cartridge");
    color_t *pixels = calloc((size_t) width * height, sizeof(*pixels));
    if (!pixels) fail("Video allocation failed");
    core->setVideoBuffer(core, pixels, width);
    core->setAudioBufferSize(core, AUDIO_CHUNK);
    if (!mCoreLoadFile(core, argv[1])) fail("Cannot load cartridge");
    /* Deliberately do not autoload a user's SRAM or emulator state. */
    core->reset(core);
    struct blip_t *left = core->getAudioChannel(core, 0);
    struct blip_t *right = core->getAudioChannel(core, 1);
    if (!left || !right) fail("mGBA did not expose stereo audio buffers");
    blip_set_rates(left, core->frequency(core), rate);
    blip_set_rates(right, core->frequency(core), rate);
    printf("{\"kind\":\"ready\",\"emulator\":\"mGBA\",\"version\":\"%s\","
           "\"sample_rate\":%u,\"frequency\":%d,\"frame_cycles\":%d,"
           "\"width\":%u,\"height\":%u,\"host_volume\":%d,\"host_mute\":%s,"
           "\"controller_only\":true,"
           "\"guest_writes\":false,\"save_autoload\":false}\n",
           projectVersion, rate, core->frequency(core), core->frameCycles(core), width, height,
           core->opts.volume, core->opts.mute ? "true" : "false");
    fflush(stdout);

    char line[512];
    while (fgets(line, sizeof(line), stdin)) {
        unsigned frames, keys, bits, count;
        uint32_t address;
        char tag[100], extra;
        if (!strcmp(line, "quit\n")) break;
        if (sscanf(line, "read %" SCNx32 " %u %u %c", &address, &bits, &count, &extra) == 3) {
            if ((bits != 8 && bits != 32) || count > 128 || !count)
                fail("Invalid read-only memory query");
            printf("{\"kind\":\"read\",\"values\":[");
            for (unsigned i = 0; i < count; ++i) {
                uint32_t value = bits == 8 ? core->busRead8(core, address + i)
                                          : core->busRead32(core, address + i * 4);
                printf("%s%" PRIu32, i ? "," : "", value);
            }
            puts("]}");
        } else if (sscanf(line, "run %u %u %99s %c", &frames, &keys, tag, &extra) == 3) {
            if (frames > 60000 || keys > 1023) fail("Invalid controller segment");
            char path[4096];
            FILE *wav = NULL;
            if (strcmp(tag, "-")) {
                path_for(path, sizeof(path), argv[2], tag, "wav");
                wav = fopen(path, "wb");
                if (!wav) fail("Cannot create WAV");
                wave_header(wav, rate, 0);
            }
            uint32_t samples = 0;
            uint32_t before = core->frameCounter(core);
            core->setKeys(core, keys);
            for (unsigned frame = 0; frame < frames; ++frame) {
                core->runFrame(core);
                int available = blip_samples_avail(left);
                if (available != blip_samples_avail(right))
                    fail("Left/right PCM buffer lengths diverged");
                while (available > 0) {
                    short pcm[AUDIO_CHUNK * 2];
                    int chunk = available < AUDIO_CHUNK ? available : AUDIO_CHUNK;
                    int l = blip_read_samples(left, pcm, chunk, 1);
                    int r = blip_read_samples(right, pcm + 1, chunk, 1);
                    if (l != chunk || r != chunk) fail("Incomplete PCM drain");
                    if (wav) {
                        for (int i = 0; i < chunk * 2; ++i) le16(wav, (uint16_t) pcm[i]);
                    }
                    samples += (uint32_t) chunk;
                    available -= chunk;
                }
            }
            if (wav) {
                wave_header(wav, rate, samples);
                if (ferror(wav) || fclose(wav)) fail("WAV write failed");
                path_for(path, sizeof(path), argv[2], tag, "ppm");
                picture(path, pixels, width, height);
            }
            printf("{\"kind\":\"run\",\"video_frames\":%u,\"keys\":%u,"
                   "\"frame_before\":%" PRIu32 ",\"frame_after\":%" PRIu32 ","
                   "\"pcm_frames\":%" PRIu32 ",\"errors\":%u,"
                   "\"game_errors\":%u,\"warnings\":%u}\n",
                   frames, keys, before, core->frameCounter(core), samples,
                   errors, game_errors, warnings);
        } else fail("Unknown capture command");
        fflush(stdout);
    }
    core->deinit(core);
    free(pixels);
    mLogSetDefaultLogger(NULL);
    return 0;
}
