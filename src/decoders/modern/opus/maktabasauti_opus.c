/* MaktabaSauti module: Ogg Opus (RFC 7845) decoding to 48 kHz float PCM.  The Opus decoder itself (RFC 6716) is sauti_opus_decoder.c and friends; this file is the container: Ogg
 * pages (tolerant like libogg + opusfile: damaged or foreign pages are skipped), OpusHead / OpusTags, chained streams, pre-skip and end trimming from the granule positions, the output
 * gain of the header and seeking with the 80 ms pre-roll.  Seekable hosts still slurp at open. A host that reports input_flags without MAKTABASAUTI_INPUT_SEEKABLE is live: pages are pulled on demand, length is unknown, seek/reset return E_NOT_SEEKABLE, and E_WOULD_BLOCK is retryable. Demuxed Ogg bytes, consumed packet payloads and consumed Pkt rows are dropped so the live buffers stay O(page). */
#include "maktabasauti/maktabasauti_codec.h"
#include "sauti_opus_decoder.h"
#include <stddef.h>
#include <stdint.h>

#define O_MAX_FILE ((size_t)1 << 31)
#define O_MAX_PKT 2000000u
#define O_MAX_LINKS 256
#define O_MAX_PKT_BYTES (1275u * 255u + 4096u)
#define O_PREROLL_CELT 24000u       /* RFC 7845 asks for 80 ms; the energy prediction and the post-filter of CELT converge only to a few 1e-3 in that time, 500 ms gives the continuous result */
#define O_PREROLL_SILK 480000u      /* SILK keeps state much longer (cold starts were measured to need up to 1.3 s of 60 ms packets before the output is bit exact): 10 s, decoding runs at 200 - 1000 x real time */

typedef struct {
    size_t off;
    uint32_t len;
    int64_t granule;
    int has_g;
    uint32_t hole;           /* samples to conceal before this packet (granule gap); offset 28 */
    uint64_t start;          /* samples (48 kHz) before this packet within the link, from the TOC durations */
    uint32_t dur;            /* samples in the packet, 0 = invalid */
} Pkt;

typedef struct {
    size_t pkt0, npkt;       /* first packet after the headers is pkt0 + 2 */
    int channels, family, streams, coupled;
    uint8_t map[255];   /* RFC 7845: decoded stream order (Vorbis), 255 = silence */
    uint32_t preskip, input_rate;
    int32_t gain_q8;
    int missing_eos, holes;
    uint64_t total;          /* frames after the trimming */
    uint64_t dur_total;      /* samples of all packets */
    int64_t gp_start;        /* granule position before the first packet */
    char *vendor;
    char **cmt;
    int ncmt;
    uint32_t bitrate;
    int has_silk;            /* some packet is SILK or hybrid */
} Link;

typedef struct {
    const maktabasauti_host_t *host;
    uint8_t *file;
    size_t file_n;
    uint8_t *blob;
    size_t blob_n, blob_cap;
    Pkt *pkts;
    size_t pkt_n, pkt_cap;
    Link links[O_MAX_LINKS];
    int nlinks, link;
    SautiOpusMem mem;
    SautiOpusDecoder *dec;
    unsigned dec_channels;
    size_t pkt_i;            /* next packet to decode (index into pkts) */
    uint64_t out_pos;        /* frames delivered in this link */
    uint64_t skip_left;      /* samples still to discard: pre-skip and the part before a seek target */
    float *pcm;              /* decoded packet: up to 5760 samples */
    size_t pcm_n, pcm_i;
    float gain;
    maktabasauti_result_t pend;
    const char *err;
    SautiOpusDecoder **decs;
    float *pcm_ms;
    unsigned nstreams;
    unsigned fec_used;       /* hole remaining, or 0xFFFFFFFFu after the hole of the current packet */
    maktabasauti_reader_t *rd;
    int live, pull_eof;
    size_t demux_pos;
    int dx_expect_bos, dx_acc, dx_skipping;
    uint32_t dx_serial, dx_seq;
    int dx_nign;
    uint32_t dx_ign[16];
    size_t dx_acc_off, dx_acc_len;
    int dx_cut, dx_link;
    size_t file_cap;
    int downmix;             /* host option opus.downmix: fold >2ch to stereo after mix */
} Opus;

int32_t sauti_opus_ogg_probe_asm(const uint8_t *prefix, size_t n);
maktabasauti_result_t sauti_opus_ogg_read_asm(void *state, void *dst, size_t dst_frames, size_t *frames);
maktabasauti_result_t sauti_opus_ogg_seek_asm(void *state, uint64_t frame, uint32_t flags, uint64_t *actual);
maktabasauti_result_t sauti_opus_ogg_open_asm(const maktabasauti_codec_t *self, const maktabasauti_host_t *host, maktabasauti_reader_t *reader,
                                             maktabasauti_stream_info_t *info, void **state);
maktabasauti_result_t sauti_opus_ogg_reset_asm(void *state);
maktabasauti_result_t sauti_opus_ogg_flush_asm(void *state);
maktabasauti_result_t sauti_opus_ogg_get_tag_asm(const void *state, const char *key, char *buf, size_t cap, size_t *needed);
const char *sauti_opus_ogg_last_error_asm(const void *state);
maktabasauti_result_t sauti_opus_ogg_get_info_asm(const void *state, maktabasauti_stream_info_t *info);
void sauti_opus_ogg_close_asm(void *state);

_Static_assert(sizeof(Pkt) == 48, "Pkt");
_Static_assert(offsetof(Pkt, off) == 0, "P.off");
_Static_assert(offsetof(Pkt, len) == 8, "P.len");
_Static_assert(offsetof(Pkt, granule) == 16, "P.gran");
_Static_assert(offsetof(Pkt, has_g) == 24, "P.hasg");
_Static_assert(offsetof(Pkt, hole) == 28, "P.hole");
_Static_assert(offsetof(Pkt, start) == 32, "P.start");
_Static_assert(offsetof(Pkt, dur) == 40, "P.dur");
_Static_assert(sizeof(Link) == 368, "Link");
_Static_assert(offsetof(Link, pkt0) == 0, "L.pkt0");
_Static_assert(offsetof(Link, npkt) == 8, "L.npkt");
_Static_assert(offsetof(Link, channels) == 16, "L.ch");
_Static_assert(offsetof(Link, family) == 20, "L.fam");
_Static_assert(offsetof(Link, streams) == 24, "L.streams");
_Static_assert(offsetof(Link, coupled) == 28, "L.coupled");
_Static_assert(offsetof(Link, map) == 32, "L.map");
_Static_assert(offsetof(Link, preskip) == 288, "L.preskip");
_Static_assert(offsetof(Link, input_rate) == 292, "L.rate");
_Static_assert(offsetof(Link, gain_q8) == 296, "L.gain");
_Static_assert(offsetof(Link, missing_eos) == 300, "L.missing");
_Static_assert(offsetof(Link, holes) == 304, "L.holes");
_Static_assert(offsetof(Link, total) == 312, "L.total");
_Static_assert(offsetof(Link, dur_total) == 320, "L.durt");
_Static_assert(offsetof(Link, gp_start) == 328, "L.gp");
_Static_assert(offsetof(Link, vendor) == 336, "L.vendor");
_Static_assert(offsetof(Link, cmt) == 344, "L.cmt");
_Static_assert(offsetof(Link, ncmt) == 352, "L.ncmt");
_Static_assert(offsetof(Link, bitrate) == 356, "L.br");
_Static_assert(offsetof(Link, has_silk) == 360, "L.silk");
_Static_assert(offsetof(Opus, host) == 0, "o.host");
_Static_assert(offsetof(Opus, file) == 8, "o.file");
_Static_assert(offsetof(Opus, file_n) == 16, "o.file_n");
_Static_assert(offsetof(Opus, blob) == 24, "o.blob");
_Static_assert(offsetof(Opus, blob_n) == 32, "o.blob_n");
_Static_assert(offsetof(Opus, blob_cap) == 40, "o.blob_cap");
_Static_assert(offsetof(Opus, pkts) == 48, "o.pkts");
_Static_assert(offsetof(Opus, pkt_n) == 56, "o.pkt_n");
_Static_assert(offsetof(Opus, pkt_cap) == 64, "o.pkt_cap");
_Static_assert(offsetof(Opus, links) == 72, "o.links");
_Static_assert(offsetof(Opus, nlinks) == 94280, "o.nlinks");
_Static_assert(offsetof(Opus, link) == 94284, "o.link");
_Static_assert(offsetof(Opus, mem) == 94288, "o.mem");
_Static_assert(offsetof(Opus, dec) == 94312, "o.dec");
_Static_assert(offsetof(Opus, dec_channels) == 94320, "o.decch");
_Static_assert(offsetof(Opus, pkt_i) == 94328, "o.pkti");
_Static_assert(offsetof(Opus, out_pos) == 94336, "o.out");
_Static_assert(offsetof(Opus, skip_left) == 94344, "o.skip");
_Static_assert(offsetof(Opus, pcm) == 94352, "o.pcm");
_Static_assert(offsetof(Opus, pcm_n) == 94360, "o.pcmn");
_Static_assert(offsetof(Opus, pcm_i) == 94368, "o.pcmi");
_Static_assert(offsetof(Opus, gain) == 94376, "o.gain");
_Static_assert(offsetof(Opus, pend) == 94380, "o.pend");
_Static_assert(offsetof(Opus, err) == 94384, "o.err");
_Static_assert(offsetof(Opus, decs) == 94392, "o.decs");
_Static_assert(offsetof(Opus, pcm_ms) == 94400, "o.pcm_ms");
_Static_assert(offsetof(Opus, nstreams) == 94408, "o.nstreams");
_Static_assert(offsetof(Opus, fec_used) == 94412, "o.fec");
_Static_assert(offsetof(Opus, rd) == 94416, "o.rd");
_Static_assert(offsetof(Opus, live) == 94424, "o.live");
_Static_assert(offsetof(Opus, pull_eof) == 94428, "o.pulleof");
_Static_assert(offsetof(Opus, demux_pos) == 94432, "o.dxpos");
_Static_assert(offsetof(Opus, dx_expect_bos) == 94440, "o.dxexp");
_Static_assert(offsetof(Opus, dx_acc) == 94444, "o.dxacc");
_Static_assert(offsetof(Opus, dx_skipping) == 94448, "o.dxskip");
_Static_assert(offsetof(Opus, dx_serial) == 94452, "o.dxser");
_Static_assert(offsetof(Opus, dx_seq) == 94456, "o.dxseq");
_Static_assert(offsetof(Opus, dx_nign) == 94460, "o.dxnign");
_Static_assert(offsetof(Opus, dx_ign) == 94464, "o.dxign");
_Static_assert(offsetof(Opus, dx_acc_off) == 94528, "o.dxaccoff");
_Static_assert(offsetof(Opus, dx_acc_len) == 94536, "o.dxacclen");
_Static_assert(offsetof(Opus, dx_cut) == 94544, "o.dxcut");
_Static_assert(offsetof(Opus, dx_link) == 94548, "o.dxlink");
_Static_assert(offsetof(Opus, file_cap) == 94552, "o.filecap");
_Static_assert(offsetof(Opus, downmix) == 94560, "o.downmix");
_Static_assert(sizeof(Opus) == 94568, "Opus");
_Static_assert(offsetof(maktabasauti_host_t, user) == 8, "host.user");
_Static_assert(offsetof(maktabasauti_host_t, alloc) == 16, "host.alloc");
_Static_assert(offsetof(maktabasauti_host_t, realloc) == 24, "host.realloc");
_Static_assert(offsetof(maktabasauti_host_t, free) == 32, "host.free");
_Static_assert(offsetof(maktabasauti_host_t, read) == 40, "host.read");
_Static_assert(offsetof(maktabasauti_host_t, option) == 88, "host.option");
_Static_assert(offsetof(maktabasauti_host_t, input_flags) == 104, "host.flags");
_Static_assert(sizeof(maktabasauti_host_t) == 112, "host");
_Static_assert(sizeof(maktabasauti_stream_info_t) == 160, "info");
_Static_assert(offsetof(maktabasauti_stream_info_t, codec_name) == 64, "info.name");
_Static_assert(sizeof(SautiOpusPacket) == 520, "SautiOpusPacket");
_Static_assert(sizeof(SautiOpusMem) == 24, "SautiOpusMem");
_Static_assert(offsetof(SautiOpusMem, alloc) == 0, "mem.alloc");
_Static_assert(offsetof(SautiOpusMem, release) == 8, "mem.release");
_Static_assert(offsetof(SautiOpusMem, user) == 16, "mem.user");

static int32_t MAKTABASAUTI_CALL opus_probe(const maktabasauti_codec_t *self, const uint8_t *prefix, size_t n, const char *name_hint) {
    (void)self;
    (void)name_hint;
    return sauti_opus_ogg_probe_asm(prefix, n);
}

static maktabasauti_result_t MAKTABASAUTI_CALL opus_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *host, maktabasauti_reader_t *reader,
                                                        maktabasauti_stream_info_t *info, void **state) {
    return sauti_opus_ogg_open_asm(self, host, reader, info, state);
}

static maktabasauti_result_t MAKTABASAUTI_CALL opus_read(void *state, void *dst, size_t dst_frames, size_t *frames) {
    return sauti_opus_ogg_read_asm(state, dst, dst_frames, frames);
}

static maktabasauti_result_t MAKTABASAUTI_CALL opus_seek(void *state, uint64_t frame, uint32_t flags, uint64_t *actual) {
    return sauti_opus_ogg_seek_asm(state, frame, flags, actual);
}

static maktabasauti_result_t MAKTABASAUTI_CALL opus_reset(void *state) {
    return sauti_opus_ogg_reset_asm(state);
}

static maktabasauti_result_t MAKTABASAUTI_CALL opus_flush(void *state) {
    return sauti_opus_ogg_flush_asm(state);
}

static maktabasauti_result_t MAKTABASAUTI_CALL opus_get_tag(const void *state, const char *key, char *buf, size_t cap, size_t *needed) {
    return sauti_opus_ogg_get_tag_asm(state, key, buf, cap, needed);
}

static const char *MAKTABASAUTI_CALL opus_last_error(const void *state) {
    return sauti_opus_ogg_last_error_asm(state);
}

static maktabasauti_result_t MAKTABASAUTI_CALL opus_get_info(const void *state, maktabasauti_stream_info_t *info) {
    return sauti_opus_ogg_get_info_asm(state, info);
}

/* The player requests stereo downmix and keeps one width across links. */
unsigned sauti_opus_player_channels(const void *state) {
    const Opus *o = state;
    for (int i = 0; i < o->nlinks; i++)
        if (o->links[i].channels > 1) return 2;
    return 1;
}

uint64_t sauti_opus_player_length(const void *state) {
    const Opus *o = state;
    uint64_t total = 0;
    int count = o->nlinks;
    for (int i = 0; i < count; i++) {
        if (o->links[i].total > UINT64_MAX - total) return 0;
        total += o->links[i].total;
    }
    return total;
}

maktabasauti_result_t sauti_opus_ogg_end_link_asm(Opus *o);

int sauti_opus_player_seek(void *state, uint64_t frame) {
    Opus *o = state;
    int count = o->nlinks, index = 0;
    uint64_t actual = 0;
    while (index + 1 < count && frame >= o->links[index].total) {
        frame -= o->links[index].total;
        index++;
    }
    if (frame > o->links[index].total) return 0;
    if (index < o->link && sauti_opus_ogg_reset_asm(o) != MAKTABASAUTI_OK) return 0;
    while (o->link < index) {
        if (sauti_opus_ogg_end_link_asm(o) != MAKTABASAUTI_E_FORMAT_CHANGED) return 0;
    }
    return sauti_opus_ogg_seek_asm(o, frame, 0, &actual) == MAKTABASAUTI_OK;
}

static void MAKTABASAUTI_CALL opus_close(void *state) {
    sauti_opus_ogg_close_asm(state);
}

const maktabasauti_codec_t maktabasauti_opus_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "opus", "Ogg Opus (RFC 6716, RFC 7845)", "maktabasauti_opus",
    MAKTABASAUTI_CODEC_FLAG_STREAMING | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK | MAKTABASAUTI_CODEC_FLAG_HAS_TAGS, 0, NULL,
    opus_probe, opus_open, opus_read, opus_seek, opus_reset, opus_flush,
    opus_get_tag, opus_last_error, opus_get_info, opus_close, { NULL }, { NULL }
};
