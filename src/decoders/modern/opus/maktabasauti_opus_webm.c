/* MaktabaSauti module: Opus in WebM / Matroska (EBML, CodecID A_OPUS).  CodecPrivate is OpusHead
 * (RFC 7845); CodecDelay is pre-skip in nanoseconds; DiscardPadding trims the end.  SimpleBlock /
 * Block payloads are Opus packets (Xiph / EBML / fixed lacing).  Fail-closed on ContentEncodings.
 * Seekable hosts slurp at open.  A host that reports input_flags without MAKTABASAUTI_INPUT_SEEKABLE
 * is live: clusters are pulled incrementally, total is UNKNOWN_LENGTH, seek/reset return
 * E_NOT_SEEKABLE, and WOULD_BLOCK is retryable.  Demuxed EBML bytes, consumed packet payloads
 * and consumed WPkt rows are dropped so the live buffers stay O(cluster).  SimpleTag Name+String comments (plus Info/Title
 * as TITLE) are exposed through get_tag like Ogg Vorbis comments.  The decoder core is
 * sauti_opus_decoder; this file is the container ABI (probe remaps, thin wrappers, desc table).
 * Kernels live in sauti_opus_webm.asm. */
#include "maktabasauti/maktabasauti_codec.h"
#include "sauti_opus_decoder.h"
#include <stddef.h>
#include <stdint.h>

typedef struct {
    size_t off;
    uint32_t len;
    uint32_t dur;
    uint64_t start;
} WPkt;

typedef struct {
    const maktabasauti_host_t *host;
    maktabasauti_reader_t *rd;
    uint8_t *file;
    size_t file_n, file_cap;
    uint8_t *blob;
    size_t blob_n, blob_cap;
    WPkt *pkts;
    size_t pkt_n, pkt_cap;
    int channels, family, streams, coupled;
    uint8_t map[255];
    uint32_t preskip, input_rate;
    int32_t gain_q8;
    uint32_t discard;
    uint64_t total, dur_total;
    int has_silk, downmix;
    SautiOpusMem mem;
    SautiOpusDecoder *dec;
    SautiOpusDecoder **decs;
    float *pcm, *pcm_ms;
    size_t pcm_n, pcm_i, pkt_i;
    uint64_t out_pos, skip_left;
    float gain;
    maktabasauti_result_t pend;
    const char *err;
    unsigned nstreams, dec_channels;
    uint64_t ts_scale, track_no;
    int encoded, have_track;
    int live, pull_eof;
    size_t demux_pos, done_pkts;
    char **cmt;
    int ncmt;
} Webm;

int32_t sauti_opus_webm_probe_asm(const uint8_t *prefix, size_t n);
maktabasauti_result_t sauti_opus_webm_open_asm(const maktabasauti_codec_t *self, const maktabasauti_host_t *host, maktabasauti_reader_t *reader,
                                              maktabasauti_stream_info_t *info, void **state);
maktabasauti_result_t sauti_opus_webm_read_asm(void *state, void *dst, size_t dst_frames, size_t *frames);
maktabasauti_result_t sauti_opus_webm_seek_asm(void *state, uint64_t frame, uint32_t flags, uint64_t *actual);
maktabasauti_result_t sauti_opus_webm_reset_asm(void *state);
maktabasauti_result_t sauti_opus_webm_flush_asm(void *state);
maktabasauti_result_t sauti_opus_webm_get_tag_asm(const void *state, const char *key, char *buf, size_t cap, size_t *needed);
const char *sauti_opus_webm_last_error_asm(const void *state);
maktabasauti_result_t sauti_opus_webm_get_info_asm(const void *state, maktabasauti_stream_info_t *info);
void sauti_opus_webm_close_asm(void *state);

_Static_assert(sizeof(WPkt) == 24, "WPkt");
_Static_assert(offsetof(WPkt, off) == 0, "W.off");
_Static_assert(offsetof(WPkt, len) == 8, "W.len");
_Static_assert(offsetof(WPkt, dur) == 12, "W.dur");
_Static_assert(offsetof(WPkt, start) == 16, "W.start");
_Static_assert(offsetof(Webm, host) == 0, "w.host");
_Static_assert(offsetof(Webm, rd) == 8, "w.rd");
_Static_assert(offsetof(Webm, file) == 16, "w.file");
_Static_assert(offsetof(Webm, file_n) == 24, "w.file_n");
_Static_assert(offsetof(Webm, file_cap) == 32, "w.file_cap");
_Static_assert(offsetof(Webm, blob) == 40, "w.blob");
_Static_assert(offsetof(Webm, blob_n) == 48, "w.blob_n");
_Static_assert(offsetof(Webm, blob_cap) == 56, "w.blob_cap");
_Static_assert(offsetof(Webm, pkts) == 64, "w.pkts");
_Static_assert(offsetof(Webm, pkt_n) == 72, "w.pkt_n");
_Static_assert(offsetof(Webm, pkt_cap) == 80, "w.pkt_cap");
_Static_assert(offsetof(Webm, channels) == 88, "w.ch");
_Static_assert(offsetof(Webm, family) == 92, "w.fam");
_Static_assert(offsetof(Webm, streams) == 96, "w.streams");
_Static_assert(offsetof(Webm, coupled) == 100, "w.coupled");
_Static_assert(offsetof(Webm, map) == 104, "w.map");
_Static_assert(offsetof(Webm, preskip) == 360, "w.preskip");
_Static_assert(offsetof(Webm, input_rate) == 364, "w.rate");
_Static_assert(offsetof(Webm, gain_q8) == 368, "w.gainq");
_Static_assert(offsetof(Webm, discard) == 372, "w.discard");
_Static_assert(offsetof(Webm, total) == 376, "w.total");
_Static_assert(offsetof(Webm, dur_total) == 384, "w.durt");
_Static_assert(offsetof(Webm, has_silk) == 392, "w.silk");
_Static_assert(offsetof(Webm, downmix) == 396, "w.downmix");
_Static_assert(offsetof(Webm, mem) == 400, "w.mem");
_Static_assert(offsetof(Webm, dec) == 424, "w.dec");
_Static_assert(offsetof(Webm, decs) == 432, "w.decs");
_Static_assert(offsetof(Webm, pcm) == 440, "w.pcm");
_Static_assert(offsetof(Webm, pcm_ms) == 448, "w.pcm_ms");
_Static_assert(offsetof(Webm, pcm_n) == 456, "w.pcmn");
_Static_assert(offsetof(Webm, pcm_i) == 464, "w.pcmi");
_Static_assert(offsetof(Webm, pkt_i) == 472, "w.pkti");
_Static_assert(offsetof(Webm, out_pos) == 480, "w.out");
_Static_assert(offsetof(Webm, skip_left) == 488, "w.skip");
_Static_assert(offsetof(Webm, gain) == 496, "w.gain");
_Static_assert(offsetof(Webm, pend) == 500, "w.pend");
_Static_assert(offsetof(Webm, err) == 504, "w.err");
_Static_assert(offsetof(Webm, nstreams) == 512, "w.nstreams");
_Static_assert(offsetof(Webm, dec_channels) == 516, "w.decch");
_Static_assert(offsetof(Webm, ts_scale) == 520, "w.ts");
_Static_assert(offsetof(Webm, track_no) == 528, "w.tno");
_Static_assert(offsetof(Webm, encoded) == 536, "w.enc");
_Static_assert(offsetof(Webm, have_track) == 540, "w.have");
_Static_assert(offsetof(Webm, live) == 544, "w.live");
_Static_assert(offsetof(Webm, pull_eof) == 548, "w.pull_eof");
_Static_assert(offsetof(Webm, demux_pos) == 552, "w.dxpos");
_Static_assert(offsetof(Webm, done_pkts) == 560, "w.done");
_Static_assert(offsetof(Webm, cmt) == 568, "w.cmt");
_Static_assert(offsetof(Webm, ncmt) == 576, "w.ncmt");
_Static_assert(sizeof(Webm) == 584, "Webm");

static int32_t MAKTABASAUTI_CALL webm_probe(const maktabasauti_codec_t *self, const uint8_t *prefix, size_t n, const char *name_hint) {
    (void)self;
    (void)name_hint;
    return sauti_opus_webm_probe_asm(prefix, n);
}

static maktabasauti_result_t MAKTABASAUTI_CALL webm_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *host, maktabasauti_reader_t *reader,
                                                       maktabasauti_stream_info_t *info, void **state) {
    return sauti_opus_webm_open_asm(self, host, reader, info, state);
}

static maktabasauti_result_t MAKTABASAUTI_CALL webm_read(void *state, void *dst, size_t dst_frames, size_t *frames) {
    return sauti_opus_webm_read_asm(state, dst, dst_frames, frames);
}

static maktabasauti_result_t MAKTABASAUTI_CALL webm_seek(void *state, uint64_t frame, uint32_t flags, uint64_t *actual) {
    return sauti_opus_webm_seek_asm(state, frame, flags, actual);
}

static maktabasauti_result_t MAKTABASAUTI_CALL webm_reset(void *state) {
    return sauti_opus_webm_reset_asm(state);
}

static maktabasauti_result_t MAKTABASAUTI_CALL webm_flush(void *state) {
    return sauti_opus_webm_flush_asm(state);
}

static maktabasauti_result_t MAKTABASAUTI_CALL webm_get_tag(const void *state, const char *key, char *buf, size_t cap, size_t *needed) {
    return sauti_opus_webm_get_tag_asm(state, key, buf, cap, needed);
}

static const char *MAKTABASAUTI_CALL webm_last_error(const void *state) {
    return sauti_opus_webm_last_error_asm(state);
}

static maktabasauti_result_t MAKTABASAUTI_CALL webm_get_info(const void *state, maktabasauti_stream_info_t *info) {
    return sauti_opus_webm_get_info_asm(state, info);
}

static void MAKTABASAUTI_CALL webm_close(void *state) {
    sauti_opus_webm_close_asm(state);
}

const maktabasauti_codec_t maktabasauti_opus_webm_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "opus-webm", "Opus in WebM/Matroska (RFC 6716, A_OPUS)", "maktabasauti_opus",
    MAKTABASAUTI_CODEC_FLAG_STREAMING | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK | MAKTABASAUTI_CODEC_FLAG_HAS_TAGS, 0, NULL,
    webm_probe, webm_open, webm_read, webm_seek, webm_reset, webm_flush,
    webm_get_tag, webm_last_error, webm_get_info, webm_close, { NULL }, { NULL }
};
