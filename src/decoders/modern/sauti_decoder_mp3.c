#include "sauti_decoder_mp3.h"
#include "sauti_mp3.h"

#include <string.h>

/* Warstwy I, II i III. Bity warstwy 00 (w tym ADTS) odpadają. */
static int mpeg_audio_at(const uint8_t *p) {
    uint32_t w = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    int id, layer;
    if ((w >> 21) != 0x7FFu) return 0;
    layer = (int)((w >> 17) & 3u);
    if (layer == 0) return 0;
    id = (int)((w >> 19) & 3u);
    if (id == 1) return 0;
    if (((w >> 10) & 3u) == 3u) return 0;
    if (((w >> 12) & 0xFu) == 15u) return 0;
    return 1;
}

/* Atari 8-bit load files (RMT, MPT, CMC...) start with FF FF, which is also a
 * Layer I header. They are told apart by their segments: each one names its
 * first and last address, and together they fill the file exactly. A probe sees
 * only the beginning of a long file, so mp3_open() probes the whole again. */
static int atari_load_file(const uint8_t *data, size_t length) {
    size_t at = 2;
    if (length < 6 || data[0] != 0xFF || data[1] != 0xFF) return 0;
    while (length - at >= 4) {
        unsigned first = data[at] | (unsigned)data[at + 1] << 8, last = data[at + 2] | (unsigned)data[at + 3] << 8;
        if (first == 0xFFFFu) { at += 2; continue; }
        if (last < first || (size_t)(last - first) + 1 > length - at - 4) return 0;
        at += (size_t)(last - first) + 5;
    }
    return at == length;
}

static int mp3_probe(const uint8_t *data, size_t length) {
    if (!data || length < 3) return 0;
    if (length >= 12 && memcmp(data, "RIFF", 4) == 0 && memcmp(data + 8, "WAVE", 4) == 0) return 0;
    if (length >= 4 && memcmp(data, "OggS", 4) == 0) return 0;
    if (memcmp(data, "ID3", 3) == 0) return 1;
    if (length >= 4 && mpeg_audio_at(data)) return !atari_load_file(data, length);
    return 0;
}

static void *mp3_open(const uint8_t *data, size_t length, SautiPcmInfo *info) {
    int sr = 0, ch = 0;
    uint64_t frames = 0;
    SautiMp3Stream *s;
    if (!data || !info || !mp3_probe(data, length)) return NULL;
    s = sauti_mp3_open(data, length, &sr, &ch, &frames);
    if (!s || frames == 0 || ch < 1) {
        sauti_mp3_close(s);
        return NULL;
    }
    info->sample_rate = (uint32_t)sr;
    info->channels = (uint32_t)ch;
    info->total_frames = frames;
    return s;
}

static size_t mp3_read(void *ctx, float *out, size_t frames) {
    return sauti_mp3_read((SautiMp3Stream *)ctx, out, frames);
}

static int mp3_seek(void *ctx, uint64_t frame) {
    return sauti_mp3_seek((SautiMp3Stream *)ctx, frame);
}

static void mp3_close(void *ctx) {
    sauti_mp3_close((SautiMp3Stream *)ctx);
}

const SautiDecoderOps sauti_decoder_mp3_ops = {
    "mp3", mp3_probe, mp3_open, mp3_read, mp3_seek, mp3_close
};
