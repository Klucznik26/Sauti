/* Legacy SautiDecoderOps adapter over in-house MaktabaSauti Opus (Ogg + WebM).
 * Does not link libopus, libogg, or opusfile. */
#include "sauti_decoder_opus.h"
#include "maktabasauti/maktabasauti_codec.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern const maktabasauti_codec_t maktabasauti_opus_desc;
extern const maktabasauti_codec_t maktabasauti_opus_webm_desc;

unsigned sauti_opus_player_channels(const void *state);
uint64_t sauti_opus_player_length(const void *state);
int sauti_opus_player_seek(void *state, uint64_t frame);

typedef struct {
    maktabasauti_host_t host;
    const uint8_t *p;
    size_t n, pos;
    const maktabasauti_codec_t *codec;
    unsigned channels;
    unsigned link_channels;
    void *st;
} OpusDec;

static void *H_alloc(void *user, size_t n) { (void)user; return malloc(n ? n : 1u); }
static void H_free(void *user, void *p) { (void)user; free(p); }
static void *H_realloc(void *user, void *p, size_t n) { (void)user; return realloc(p, n ? n : 1u); }
static int64_t H_read(void *user, maktabasauti_reader_t *rd, void *buf, size_t n) {
    OpusDec *s = user; size_t k; (void)rd;
    if (s->pos >= s->n) return 0;
    k = s->n - s->pos; if (k > n) k = n;
    memcpy(buf, s->p + s->pos, k); s->pos += k; return (int64_t)k;
}
static int64_t H_seek(void *user, maktabasauti_reader_t *rd, int64_t off, int whence) {
    OpusDec *s = user; (void)rd; (void)whence;
    if (off < 0 || (size_t)off > s->n) return MAKTABASAUTI_E_OUT_OF_RANGE;
    s->pos = (size_t)off; return off;
}
static uint32_t H_flags(void *user, maktabasauti_reader_t *rd) {
    (void)user; (void)rd; return MAKTABASAUTI_INPUT_SEEKABLE;
}
static const char *H_option(void *user, const char *key) {
    (void)user;
    if (key && strcmp(key, "opus.downmix") == 0) return "stereo";
    return NULL;
}

static int find_bytes(const uint8_t *p, size_t n, const char *pat, size_t pn) {
    size_t i;
    if (n < pn) return 0;
    for (i = 0; i + pn <= n; i++) if (memcmp(p + i, pat, pn) == 0) return 1;
    return 0;
}

static int opus_probe(const uint8_t *p, size_t n) {
    if (!p || n < 16u) return 0;
    if (p[0] == 0x1Au && p[1] == 0x45u && p[2] == 0xDFu && p[3] == 0xA3u)
        return find_bytes(p, n < 4096u ? n : 4096u, "A_OPUS", 6);
    if (n < 36u || memcmp(p, "OggS", 4) != 0) return 0;
    return find_bytes(p, n < 4096u ? n : 4096u, "OpusHead", 8);
}

static const maktabasauti_codec_t *pick_codec(const uint8_t *p, size_t n) {
    int32_t ogg, webm;
    size_t cap = n < 4096u ? n : 4096u;
    ogg = maktabasauti_opus_desc.probe(&maktabasauti_opus_desc, p, cap, NULL);
    webm = maktabasauti_opus_webm_desc.probe(&maktabasauti_opus_webm_desc, p, cap, NULL);
    if (webm > ogg && webm > 0) return &maktabasauti_opus_webm_desc;
    if (ogg > 0) return &maktabasauti_opus_desc;
    return NULL;
}

static void *opus_open(const uint8_t *p, size_t n, SautiPcmInfo *info) {
    OpusDec *s;
    maktabasauti_stream_info_t si;
    maktabasauti_result_t r;
    if (!opus_probe(p, n) || !info) return NULL;
    s = (OpusDec *)calloc(1, sizeof *s);
    if (!s) return NULL;
    s->p = p; s->n = n;
    s->host.struct_size = sizeof s->host;
    s->host.user = s;
    s->host.alloc = H_alloc; s->host.realloc = H_realloc; s->host.free = H_free;
    s->host.read = H_read; s->host.seek = H_seek;
    s->host.option = H_option; s->host.input_flags = H_flags;
    s->codec = pick_codec(p, n);
    if (!s->codec) { free(s); return NULL; }
    memset(&si, 0, sizeof si);
    r = s->codec->open(s->codec, &s->host, NULL, &si, &s->st);
    if (r != MAKTABASAUTI_OK || !s->st || !si.sample_rate || !si.channels || si.channels > 32u) {
        if (s->st && s->codec->close) s->codec->close(s->st);
        free(s); return NULL;
    }
    info->sample_rate = si.sample_rate;
    s->link_channels = si.channels;
    s->channels = s->codec == &maktabasauti_opus_desc ? sauti_opus_player_channels(s->st) : si.channels;
    info->channels = s->channels;
    info->total_frames = si.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH ? 0u : si.total_frames;
    if (s->codec == &maktabasauti_opus_desc) info->total_frames = sauti_opus_player_length(s->st);
    return s;
}

static size_t opus_read(void *ctx, float *out, size_t frames) {
    OpusDec *s = ctx; size_t done = 0;
    maktabasauti_result_t r;
    if (!s || !s->st || !out || !frames) return 0;
    for (;;) {
        maktabasauti_stream_info_t next = {0};
        size_t k = 0;
        float *dst = out + done * s->channels;
        r = s->codec->read(s->st, dst, frames - done, &k);
        /* Expand backwards so unread mono samples survive the in-place copy. */
        if (s->channels == 2 && s->link_channels == 1) {
            for (size_t i = k; i > 0; i--) {
                float sample = dst[i - 1];
                dst[2*i - 2] = dst[2*i - 1] = sample;
            }
        }
        done += k;
        if (r == MAKTABASAUTI_OK && k && done < frames) continue;
        if (r != MAKTABASAUTI_E_FORMAT_CHANGED) return done;
        if (s->codec->get_info(s->st, &next) != MAKTABASAUTI_OK) return done;
        s->link_channels = next.channels;
        if (done == frames) return done;
    }
}

static int opus_seek(void *ctx, uint64_t frame) {
    OpusDec *s = ctx; uint64_t actual = 0;
    if (!s || !s->st || !s->codec->seek) return 0;
    if (s->codec == &maktabasauti_opus_desc) {
        if (!sauti_opus_player_seek(s->st, frame)) return 0;
        maktabasauti_stream_info_t current = {0};
        if (s->codec->get_info(s->st, &current) != MAKTABASAUTI_OK) return 0;
        s->link_channels = current.channels;
        return 1;
    }
    return s->codec->seek(s->st, frame, 0, &actual) == MAKTABASAUTI_OK;
}

static void opus_close(void *ctx) {
    OpusDec *s = ctx;
    if (!s) return;
    if (s->st && s->codec && s->codec->close) s->codec->close(s->st);
    free(s);
}

const SautiDecoderOps sauti_decoder_opus_ops = {
    "opus", opus_probe, opus_open, opus_read, opus_seek, opus_close
};
