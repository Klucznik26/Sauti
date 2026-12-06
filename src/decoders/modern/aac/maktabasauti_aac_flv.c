/* Native AAC in FLV v1. Wire format: Adobe Flash Video File Format 10.1,
 * Annex E.2--E.4.2 (https://ossrs.io/lts/en-us/assets/files/flv_v10_1-5244d3059e5425eb03a15eb24537bd59.pdf).
 * Sequence headers carry ASC, raw tags carry access units. Audio parameters
 * come from ASC, not the legacy FLV SoundRate/SoundType fields. Video and script
 * data are skipped without allocating their payloads. Audio is decoded in tag
 * order; timestamps do not insert silence or synchronize video. Like MKV/TS,
 * this is a bounded one-pass input followed by an in-memory AU index, not RTMP.
 */
#include "maktabasauti_aac_aulist.h"

typedef struct { dec_t *d; size_t bytes; } flv_reader_t;

/* A strict timeline is opt-in: the default remains extraction in tag order.
 * Check against the cumulative rational AAC clock, never rounded per-frame
 * durations (which would accumulate drift at e.g. 44.1 kHz). */
typedef struct { unsigned rate, samples; uint32_t first; } flv_clock_t;
static int flv_clock_setup(const SautiAacMp4Info *mi, flv_clock_t *clock) {
    clock->rate = mi->sample_rate;
    clock->samples = mi->aot == 23u || mi->aot == 39u
        ? (mi->frame480 ? 480u : 512u) : (mi->frame480 ? 960u : 1024u);
    if (mi->aot == 42u) {
        SautiUsacConfig config;
        if (!mi->asc_len || sauti_usac_asc_parse(mi->asc, mi->asc_len, &config) != 1) return 0;
        clock->rate = config.sample_rate; clock->samples = config.out_frame_len;
    }
    return clock->rate && clock->samples;
}
static int flv_clock_check(flv_clock_t *clock, uint32_t stamp, size_t count) {
    if (!count) { clock->first = stamp; return 1; }
    /* Modulo subtraction also handles a 32-bit timestamp wrap. The AU limit
     * bounds elapsed audio far below a complete timestamp cycle. */
    const uint64_t elapsed = (uint32_t)(stamp - clock->first);
    const uint64_t expected = (uint64_t)count * clock->samples * 1000u / clock->rate;
    return elapsed > expected ? elapsed - expected <= 1u : expected - elapsed <= 1u;
}

static uint32_t flv_be24(const uint8_t *p) {
    return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}
static uint32_t flv_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | flv_be24(p + 1);
}
static maktabasauti_result_t flv_read(flv_reader_t *r, uint8_t *p, size_t n, int eof_ok) {
    size_t got = 0;
    if (n > AULIST_MAX_BYTES - r->bytes) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    while (got < n) {
        int64_t m = r->d->host->read(r->d->host->user, r->d->rd, p + got, n - got);
        if (m < 0) return (maktabasauti_result_t)m;
        if (!m) return !got && eof_ok ? MAKTABASAUTI_EOF : MAKTABASAUTI_E_TRUNCATED;
        if ((uint64_t)m > n - got) return MAKTABASAUTI_E_IO;
        got += (size_t)m; r->bytes += (size_t)m;
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t flv_skip(flv_reader_t *r, size_t n) {
    uint8_t buf[1024];
    if (n > AULIST_MAX_BYTES - r->bytes) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    while (n) {
        const size_t count = n < sizeof buf ? n : sizeof buf;
        maktabasauti_result_t result = flv_read(r, buf, count, 0);
        if (result != MAKTABASAUTI_OK) return result;
        n -= count;
    }
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t flv_prepare(dec_t *d) {
    flv_reader_t reader = { d, 0 };
    uint8_t header[11], previous[4], asc[256], saved_asc[256], au[FRAME_BUF_MAX];
    size_t asc_len = 0;
    flv_clock_t clock = { 0, 0, 0 };
    const char *timing = d->host->option ? d->host->option(d->host->user, "aac.flv.timestamps") : NULL;
    const int strict = timing && !strcmp(timing, "strict");
    aulist_t *list;
    if (timing && strcmp(timing, "strict") && strcmp(timing, "ignore")) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    maktabasauti_result_t result = flv_read(&reader, header, 9, 0);
    if (result != MAKTABASAUTI_OK) return result;
    if (memcmp(header, "FLV", 3) || header[3] != 1u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if ((header[4] & ~5u) || !(header[4] & 4u) || flv_be32(header + 5) < 9u) return MAKTABASAUTI_E_CORRUPT_DATA;
    if (flv_be32(header + 5) > (1u << 20)) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    result = flv_skip(&reader, flv_be32(header + 5) - 9u);
    if (result != MAKTABASAUTI_OK) return result;
    result = flv_read(&reader, previous, 4, 0);
    if (result != MAKTABASAUTI_OK) return result;
    if (flv_be32(previous)) return MAKTABASAUTI_E_CORRUPT_DATA;
    list = (aulist_t *)au_alloc(d, sizeof *list);
    if (!list) return MAKTABASAUTI_E_NO_MEMORY;
    memset(list, 0, sizeof *list); d->cptr = list;
    for (;;) {
        size_t size;
        result = flv_read(&reader, header, 11, 1);
        if (result == MAKTABASAUTI_EOF) break;
        if (result != MAKTABASAUTI_OK) goto bad;
        size = flv_be24(header + 1);
        if ((header[0] & 0xC0u) || flv_be24(header + 8)) { result = MAKTABASAUTI_E_CORRUPT_DATA; goto bad; }
        if ((header[0] & 31u) == 8u) {
            uint8_t audio[2];
            if (header[0] & 0x20u) { result = MAKTABASAUTI_E_UNSUPPORTED_FEATURE; goto bad; }
            if (size < 2u) { result = MAKTABASAUTI_E_CORRUPT_DATA; goto bad; }
            result = flv_read(&reader, audio, 2, 0);
            if (result != MAKTABASAUTI_OK) goto bad;
            if ((audio[0] >> 4) != 10u) { result = MAKTABASAUTI_E_UNSUPPORTED_FORMAT; goto bad; }
            if (audio[1] == 0u) {
                const size_t n = size - 2u;
                if (!n || n > sizeof asc) { result = MAKTABASAUTI_E_UNSUPPORTED_FEATURE; goto bad; }
                result = flv_read(&reader, asc, n, 0);
                if (result != MAKTABASAUTI_OK) goto bad;
                if (asc_len) {
                    if (asc_len != n || memcmp(asc, saved_asc, n)) { result = MAKTABASAUTI_E_UNSUPPORTED_FEATURE; goto bad; }
                } else {
                    /* AOT 7 in AAC tags is retained as a compatibility route.
                     * Adobe FLV v1 does not define a separate TwinVQ mapping. */
                    if (!sauti_aac_asc_info(asc, n, &list->mi)) { result = MAKTABASAUTI_E_UNSUPPORTED_FORMAT; goto bad; }
                    if (strict && !flv_clock_setup(&list->mi, &clock)) { result = MAKTABASAUTI_E_UNSUPPORTED_FEATURE; goto bad; }
                    memcpy(saved_asc, asc, n); asc_len = n;
                }
            } else if (audio[1] == 1u) {
                size_t offset;
                const size_t n = size - 2u;
                if (!asc_len || !n) { result = MAKTABASAUTI_E_CORRUPT_DATA; goto bad; }
                if (n > (list->mi.has_pce ? 49152u : 8184u) || list->count >= (1u << 20)) { result = MAKTABASAUTI_E_UNSUPPORTED_FEATURE; goto bad; }
                if (strict && !flv_clock_check(&clock, flv_be24(header + 4) | ((uint32_t)header[7] << 24), list->count)) {
                    result = MAKTABASAUTI_E_UNSUPPORTED_FEATURE; goto bad;
                }
                result = flv_read(&reader, au, n, 0);
                if (result != MAKTABASAUTI_OK) goto bad;
                offset = au_append(d, list, au, n);
                if (offset == (size_t)-1 || !au_add(d, list, offset, n)) { result = MAKTABASAUTI_E_NO_MEMORY; goto bad; }
            } else { result = MAKTABASAUTI_E_UNSUPPORTED_FEATURE; goto bad; }
        } else {
            result = flv_skip(&reader, size);
            if (result != MAKTABASAUTI_OK) goto bad;
        }
        result = flv_read(&reader, previous, 4, 0);
        if (result != MAKTABASAUTI_OK) goto bad;
        if (flv_be32(previous) != 11u + size) { result = MAKTABASAUTI_E_CORRUPT_DATA; goto bad; }
    }
    if (!asc_len || !list->count) { result = MAKTABASAUTI_E_UNSUPPORTED_FORMAT; goto bad; }
    d->seekable = 1; /* Virtual AU positions are seekable even if the input was not. */
    aac_au_setup(d, &list->mi);
    return MAKTABASAUTI_OK;
bad:
    au_release_list(d);
    return result;
}

const aac_container_t aac_flv_container = { "flv", au_fetch, au_resync, au_scan, NULL, NULL, au_release_list, flv_prepare, au_seek_to, au_position, NULL, 1 };

int aac_flv_probe(const uint8_t *p, size_t n) {
    return p && n >= 3u && !memcmp(p, "FLV", 3);
}
