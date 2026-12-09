/* MIX1 / YMT1 / YMT2: exact oracles for step-1 and step-1/2 cases, interleaving, looping, mixing, seek/chunk invariance, malformed input. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sauti_decoder_ymt.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static uint8_t buf[1 << 16];
static size_t blen;
static void p8(unsigned v) { buf[blen++] = (uint8_t)v; }
static void p16(unsigned v) { p8(v >> 8); p8(v); }
static void p32(unsigned v) { p16(v >> 16); p16(v & 0xFFFF); }
static void ps(const char *s) { while (*s) p8((unsigned char)*s++); p8(0); }

static int lin;                                   /* 0: exact oracles use sample-and-hold; 1: the production default (linear) */
static SautiDecoder open_buf(int *ok) {
    SautiDecoder d = { &sauti_decoder_ymt_ops, 0, { 0, 0, 0 } };
    d.state = sauti_decoder_ymt_ops.open(buf, blen, &d.info);
    *ok = d.state != 0;
    if (d.state) CHECK(sauti_decoder_ymt_set_interpolation(&d, lin));
    return d;
}
static int opens(void) { int ok; SautiDecoder d = open_buf(&ok); if (ok) sauti_decoder_ymt_ops.close(d.state); return ok; }
static size_t read_all(SautiDecoder *d, float *out, size_t cap) {
    size_t n = 0, got;
    while (n < cap && (got = sauti_decoder_ymt_ops.read(d->state, out + n, cap - n > 997 ? 997 : cap - n)) > 0) n += got;
    return n;
}

/* MIX1 with the given blocks over `smp` (offset-binary unless sgn). */
typedef struct { unsigned start, len, rep, freq; } Blk;
static void build_mix(const Blk *b, unsigned nb, const uint8_t *smp, unsigned ssz, unsigned sgn) {
    blen = 0; memcpy(buf, "MIX1LeOnArD!", 12); blen = 12;
    p32(sgn); p32(ssz); p32(nb);
    for (unsigned i = 0; i < nb; i++) { p32(b[i].start); p32(b[i].len); p16(b[i].rep); p16(b[i].freq); }
    ps("Title"); ps("Author"); ps("Comment");
    memcpy(buf + blen, smp, ssz); blen += ssz;
}
/* YMT: one voice list per frame (nv voices, nf frames); ev = nf*nv*4 bytes frame-major; drums = list of byte arrays. */
static void build_ymt(int v2, unsigned nv, unsigned rate, unsigned nf, unsigned flags, unsigned shift, const uint8_t **dr, const unsigned *dsz, const unsigned *drep, unsigned nd, const uint8_t *ev) {
    blen = 0; memcpy(buf, v2 ? "YMT2LeOnArD!" : "YMT1LeOnArD!", 12); blen = 12;
    p16(nv); p16(rate); p32(nf); p32(0); p16(nd); p32(flags | (v2 ? shift << 28 : 0));
    ps("T"); ps("A"); ps("C");
    for (unsigned i = 0; i < nd; i++) { p16(dsz[i]); if (v2) { p16(drep[i]); p16(0); } memcpy(buf + blen, dr[i], dsz[i]); blen += dsz[i]; }
    if (flags & 1u) {                                           /* byte planes: plane = voice*4+byte, frame inner */
        for (unsigned pl = 0; pl < nv * 4; pl++) for (unsigned f = 0; f < nf; f++) p8(ev[((size_t)f * nv + pl / 4) * 4 + pl % 4]);
    } else { memcpy(buf + blen, ev, (size_t)nf * nv * 4); blen += (size_t)nf * nv * 4; }
}

static void mix_tests(void) {
    static float out[200000], one[200000];
    int ok;
    const uint8_t smp[8] = { 0x80, 0x90, 0x70, 0xFF, 0x00, 0x81, 0x7F, 0xA0 };
    {   /* step 1.0 (44100 Hz): one output sample per input sample; unsigned data -> signed */
        Blk b = { 0, 8, 1, 44100 };
        build_mix(&b, 1, smp, 8, 0);
        SautiDecoder d = open_buf(&ok); CHECK(ok);
        CHECK(d.info.sample_rate == 44100 && d.info.channels == 1 && d.info.total_frames == 8);
        CHECK(read_all(&d, out, 100) == 8);
        for (int i = 0; i < 8; i++) CHECK(out[i] == (float)(int8_t)(smp[i] ^ 0x80) / 128.0f);
        CHECK(!strcmp(sauti_decoder_ymt_text(&d, 0), "Title") && !strcmp(sauti_decoder_ymt_text(&d, 1), "Author") && !strcmp(sauti_decoder_ymt_text(&d, 2), "Comment"));
        CHECK(!strcmp(sauti_decoder_ymt_variant(&d), "MIX1"));
        sauti_decoder_ymt_ops.close(d.state);
    }
    {   /* signed flag leaves bytes as they are */
        Blk b = { 0, 8, 1, 44100 };
        build_mix(&b, 1, smp, 8, 1);
        SautiDecoder d = open_buf(&ok); CHECK(ok);
        CHECK(read_all(&d, out, 100) == 8);
        for (int i = 0; i < 8; i++) CHECK(out[i] == (float)(int8_t)smp[i] / 128.0f);
        sauti_decoder_ymt_ops.close(d.state);
    }
    {   /* step 1/2: every sample twice; repeats and several blocks; start offset into the sample buffer */
        Blk b[3] = { { 2, 3, 2, 22050 }, { 0, 2, 1, 44100 }, { 6, 2, 3, 11025 } };
        build_mix(b, 3, smp, 8, 1);
        SautiDecoder d = open_buf(&ok); CHECK(ok);
        size_t n = read_all(&d, out, 1000);
        CHECK(d.info.total_frames == 3 * 2 * 2 + 2 + 2 * 3 * 4 && n == d.info.total_frames);
        size_t at = 0;
        for (int r = 0; r < 2; r++) for (int k = 0; k < 3; k++) for (int h = 0; h < 2; h++) CHECK(out[at++] == (float)(int8_t)smp[2 + k] / 128.0f);
        for (int k = 0; k < 2; k++) CHECK(out[at++] == (float)(int8_t)smp[k] / 128.0f);
        for (int r = 0; r < 3; r++) for (int k = 0; k < 2; k++) for (int h = 0; h < 4; h++) CHECK(out[at++] == (float)(int8_t)smp[6 + k] / 128.0f);
        CHECK(at == n);
        sauti_decoder_ymt_ops.close(d.state);
    }
    {   /* a block with repeat count 0 plays ONCE, a zero-length block is skipped, repeat counts are not clamped */
        Blk b[4] = { { 0, 4, 0, 44100 }, { 0, 0, 5, 44100 }, { 0, 2, 100, 44100 }, { 4, 1, 1, 44100 } };
        build_mix(b, 4, smp, 8, 1);
        SautiDecoder d = open_buf(&ok); CHECK(ok);
        CHECK(d.info.total_frames == 4 + 2 * 100 + 1);
        CHECK(read_all(&d, out, 1000) == 205);
        for (int k = 0; k < 4; k++) CHECK(out[k] == (float)(int8_t)smp[k] / 128.0f);
        for (int r = 0; r < 100; r++) for (int k = 0; k < 2; k++) CHECK(out[4 + 2 * r + k] == (float)(int8_t)smp[k] / 128.0f);
        CHECK(out[204] == (float)(int8_t)smp[4] / 128.0f);
        sauti_decoder_ymt_ops.close(d.state);
    }
    {   /* fractional carry: seek anywhere gives the same samples as reading from the start; any chunking too */
        Blk b[3] = { { 0, 8, 7, 14700 }, { 3, 5, 3, 30000 }, { 1, 6, 32, 8000 } };
        build_mix(b, 3, smp, 8, 0);
        SautiDecoder d = open_buf(&ok); CHECK(ok);
        size_t n = read_all(&d, out, 200000);
        CHECK(n == d.info.total_frames && n > 100);
        for (uint64_t at = 0; at <= n; at += 1 + at / 3) {
            CHECK(sauti_decoder_ymt_ops.seek(d.state, at));
            size_t got = read_all(&d, one, 200000);
            CHECK(got == n - at && !memcmp(one, out + at, got * sizeof(float)));
        }
        CHECK(!sauti_decoder_ymt_ops.seek(d.state, n + 1));
        sauti_decoder_ymt_ops.close(d.state);
    }
    {   /* independent oracle for the fractional carry: plain per-sample simulation of the position (no closed form) */
        static const unsigned fr[3] = { 14700, 30000, 8000 };
        Blk b[3] = { { 0, 8, 7, fr[0] }, { 3, 5, 3, fr[1] }, { 1, 6, 0, fr[2] } };
        build_mix(b, 3, smp, 8, 1);
        SautiDecoder d = open_buf(&ok); CHECK(ok);
        size_t n = read_all(&d, out, 200000), at = 0;
        uint64_t pos = 0;
        for (int bi = 0; bi < 3; bi++) {
            uint64_t step = ((uint64_t)fr[bi] << 32) / 44100, len = (uint64_t)b[bi].len << 32;
            for (unsigned r = 0; r < (b[bi].rep ? b[bi].rep : 1u); r++) {
                while (pos < len) { CHECK(at < n && out[at] == (float)(int8_t)smp[b[bi].start + (pos >> 32)] / 128.0f); at++; pos += step; }
                pos &= 0xFFFFFFFFull;                       /* integer part dropped, fraction kept for the next repeat/block */
            }
        }
        CHECK(at == n && d.info.total_frames == n);
        sauti_decoder_ymt_ops.close(d.state);
    }
    {   /* malformed: block outside the samples, zero rate, no playable block, bad counts, missing text, short samples */
        Blk bad1 = { 6, 4, 1, 44100 }, bad2 = { 0, 4, 1, 0 }, none = { 0, 0, 1, 44100 }, ok1 = { 0, 8, 1, 44100 };
        build_mix(&bad1, 1, smp, 8, 0); CHECK(!opens());
        build_mix(&bad2, 1, smp, 8, 0); CHECK(!opens());
        build_mix(&none, 1, smp, 8, 0); CHECK(!opens());
        build_mix(&ok1, 1, smp, 8, 0); buf[23] = 0; CHECK(!opens());                     /* zero blocks */
        build_mix(&ok1, 1, smp, 8, 0); buf[20] = 0x7F; CHECK(!opens());                    /* huge block count */
        build_mix(&ok1, 1, smp, 8, 0); buf[19] = 0xFF; CHECK(!opens());                    /* sample size beyond the data */
        build_mix(&ok1, 1, smp, 8, 0); memcpy(buf + 4, "LeOnArD?", 8); CHECK(!opens());   /* bad mark */
        build_mix(&ok1, 1, smp, 8, 0); { size_t full = blen; for (blen = 0; blen < full; blen++) { SautiDecoder d = open_buf(&ok); if (ok) { CHECK(blen >= full); sauti_decoder_ymt_ops.close(d.state); } } blen = full; }
    }
}

static void ymt_tests(void) {
    static float out[200000], one[200000];
    int ok;
    const uint8_t dA[6] = { 0x80 + 10, 0x80 - 20, 0x80 + 30, 0x80, 0x80 + 63, 0x80 - 64 }, dB[3] = { 0x90, 0x70, 0x80 };
    const uint8_t *dr[2] = { dA, dB };
    const unsigned dsz[2] = { 6, 3 }, drep[2] = { 2, 3 };
    for (int v2 = 0; v2 <= 1; v2++) {
        {   /* one voice, 50 Hz (882 samples per tracker frame), rate 44100 -> step 1.0; volume 63 */
            uint8_t ev[2 * 4] = { 0, 63, 0xAC, 0x44, 0xFF, 63, 0xAC, 0x44 };          /* frame 0: start drum 0 at 44100 Hz; frame 1: no new note */
            build_ymt(v2, 1, 50, 2, 0, 0, dr, dsz, drep, 2, ev);
            SautiDecoder d = open_buf(&ok); CHECK(ok);
            CHECK(d.info.total_frames == 1764 && !strcmp(sauti_decoder_ymt_variant(&d), v2 ? "YMT2" : "YMT1") && !strcmp(sauti_decoder_ymt_text(&d, 1), "A"));
            CHECK(read_all(&d, out, 5000) == 1764);
            for (int i = 0; i < 6; i++) CHECK(out[i] == (float)(((int)dA[i] - 128) * 256 * 63 / 64) / 32768.0f);
            for (int i = 6; i < 1764; i++) CHECK(out[i] == 0.0f);                       /* no loop: the drum ended */
            sauti_decoder_ymt_ops.close(d.state);
        }
        {   /* loop bit: last `rep` bytes repeat (YMT1: whole sample, YMT2: rep field) */
            uint8_t ev[4] = { 1, 0x40 | 63, 0xAC, 0x44 };
            build_ymt(v2, 1, 50, 1, 0, 0, dr, dsz, drep, 2, ev);
            SautiDecoder d = open_buf(&ok); CHECK(ok);
            CHECK(read_all(&d, out, 5000) == 882);
            unsigned size = 3, rep = v2 ? 3 : 3;
            for (unsigned i = 0; i < 20; i++) CHECK(out[i] == (float)(((int)dB[i % size] - 128) * 256 * 63 / 64) / 32768.0f);
            (void)rep;
            sauti_decoder_ymt_ops.close(d.state);
        }
        {   /* partial loop (YMT2): drum 0 with rep 2 loops its last 2 bytes */
            uint8_t ev[4] = { 0, 0x40 | 63, 0xAC, 0x44 };
            build_ymt(v2, 1, 50, 1, 0, 0, dr, dsz, drep, 2, ev);
            SautiDecoder d = open_buf(&ok); CHECK(ok);
            CHECK(read_all(&d, out, 5000) == 882);
            if (v2) { for (int i = 6; i < 20; i++) CHECK(out[i] == out[4 + (i - 4) % 2]); }
            else { for (int i = 6; i < 20; i++) CHECK(out[i] == out[(i) % 6]); }
            sauti_decoder_ymt_ops.close(d.state);
        }
        if (v2) {   /* repeat length longer than the drum is clamped to the drum size (loops the whole drum) */
            const unsigned bigrep[2] = { 99, 99 };
            uint8_t ev[4] = { 1, 0x40 | 63, 0xAC, 0x44 };
            build_ymt(1, 1, 50, 1, 0, 0, dr, dsz, bigrep, 2, ev);
            SautiDecoder d = open_buf(&ok); CHECK(ok);
            CHECK(read_all(&d, out, 5000) == 882);
            for (unsigned i = 0; i < 20; i++) CHECK(out[i] == (float)(((int)dB[i % 3] - 128) * 256 * 63 / 64) / 32768.0f);
            sauti_decoder_ymt_ops.close(d.state);
        }
        {   /* silent frequency stops a LOOPING voice (the drum would otherwise play forever) */
            uint8_t ev[2 * 4] = { 1, 0x40 | 63, 0xAC, 0x44, 0xFF, 63, 0, 0 };
            build_ymt(v2, 1, 50, 2, 0, 0, dr, dsz, drep, 2, ev);
            SautiDecoder d = open_buf(&ok); CHECK(ok);
            CHECK(read_all(&d, out, 5000) == 1764);
            CHECK(out[881] != 0.0f || out[880] != 0.0f || out[879] != 0.0f);
            for (int i = 882; i < 1764; i++) CHECK(out[i] == 0.0f);
            sauti_decoder_ymt_ops.close(d.state);
        }
        {   /* the frame boundary follows floor(frame * 44100 / rate): 40 Hz -> 1102.5 samples per frame */
            uint8_t ev[2 * 4] = { 1, 0x40 | 63, 0xAC, 0x44, 0xFF, 0x40 | 32, 0xAC, 0x44 };
            build_ymt(v2, 1, 40, 2, 0, 0, dr, dsz, drep, 2, ev);
            SautiDecoder d = open_buf(&ok); CHECK(ok);
            CHECK(d.info.total_frames == 2205 && read_all(&d, out, 5000) == 2205);
            CHECK(out[1101] == (float)(((int)dB[1101 % 3] - 128) * 256 * 63 / 64) / 32768.0f);
            CHECK(out[1102] == (float)(((int)dB[1102 % 3] - 128) * 256 * 32 / 64) / 32768.0f);
            sauti_decoder_ymt_ops.close(d.state);
        }
        if (v2) {   /* a looping drum with repeat length 0 does not loop (and does not hang) */
            const unsigned zrep[2] = { 0, 0 };
            uint8_t ev[4] = { 0, 0x40 | 63, 0xAC, 0x44 };
            build_ymt(1, 1, 50, 1, 0, 0, dr, dsz, zrep, 2, ev);
            SautiDecoder d = open_buf(&ok); CHECK(ok);
            CHECK(read_all(&d, out, 5000) == 882);
            for (int i = 6; i < 882; i++) CHECK(out[i] == 0.0f);
            sauti_decoder_ymt_ops.close(d.state);
        }
        {   /* note 0xFF means "no note" even when the table has 256 drums; 17 voices are refused */
            static uint8_t d256[256][1]; const uint8_t *p256[256]; unsigned s256[256], r256[256];
            uint8_t ev[4] = { 0xFF, 63, 0xAC, 0x44 }, ev17[17 * 4] = { 0 };
            for (int i = 0; i < 256; i++) { d256[i][0] = 0xFF; p256[i] = d256[i]; s256[i] = 1; r256[i] = 1; }
            build_ymt(v2, 1, 50, 1, 0, 0, p256, s256, r256, 256, ev);
            SautiDecoder d = open_buf(&ok); CHECK(ok);
            CHECK(read_all(&d, out, 5000) == 882);
            for (int i = 0; i < 882; i++) CHECK(out[i] == 0.0f);
            sauti_decoder_ymt_ops.close(d.state);
            for (int i = 0; i < 17; i++) { ev17[i * 4] = 0xFF; ev17[i * 4 + 2] = 1; }
            build_ymt(v2, 17, 50, 1, 0, 0, dr, dsz, drep, 2, ev17); CHECK(!opens());
        }
        {   /* two voices: scale 256/2, sum of both, silent frequency stops a voice */
            uint8_t ev[2 * 2 * 4] = { 0, 63, 0xAC, 0x44, 1, 32, 0xAC, 0x44,   0xFF, 63, 0, 0, 0xFF, 32, 0xAC, 0x44 };
            build_ymt(v2, 2, 50, 2, 0, 0, dr, dsz, drep, 2, ev);
            SautiDecoder d = open_buf(&ok); CHECK(ok);
            CHECK(read_all(&d, out, 5000) == 1764);
            for (int i = 0; i < 3; i++) CHECK(out[i] == (float)((((int)dA[i] - 128) * 128 * 63) / 64 + (((int)dB[i] - 128) * 128 * 32) / 64) / 32768.0f);
            for (int i = 882; i < 1764; i++) CHECK(out[i] == 0.0f);                    /* voice 0 stopped (freq 0), voice 1 ended */
            sauti_decoder_ymt_ops.close(d.state);
        }
        {   /* interleaved layout gives the identical result */
            uint8_t ev[3 * 2 * 4] = { 0, 63, 0xAC, 0x44, 1, 40, 0x56, 0x22,   0xFF, 20, 0xAC, 0x44, 0xFF, 40, 0x56, 0x22,   1, 63, 0x30, 0x00, 0, 0x40 | 10, 0x80, 0x00 };
            build_ymt(v2, 2, 25, 3, 0, 0, dr, dsz, drep, 2, ev);
            SautiDecoder a = open_buf(&ok); CHECK(ok);
            size_t na = read_all(&a, out, 200000); CHECK(na == 3 * 1764);
            sauti_decoder_ymt_ops.close(a.state);
            build_ymt(v2, 2, 25, 3, 1, 0, dr, dsz, drep, 2, ev);
            SautiDecoder b = open_buf(&ok); CHECK(ok);
            size_t nb = read_all(&b, one, 200000); CHECK(nb == na && !memcmp(out, one, na * sizeof(float)));
            /* seek equivalence (state is path dependent: replayed from the start) */
            for (uint64_t at = 0; at <= nb; at += 1 + at / 2 + 7) { CHECK(sauti_decoder_ymt_ops.seek(b.state, at)); size_t g = read_all(&b, one, 200000); CHECK(g == nb - at && !memcmp(one, out + at, g * sizeof(float))); }
            CHECK(!sauti_decoder_ymt_ops.seek(b.state, nb + 1));
            sauti_decoder_ymt_ops.close(b.state);
        }
        if (v2) {   /* frequency shift: bits 28..31 of the flags scale the rate (22050 << 1 = 44100) */
            uint8_t ev[4] = { 0, 63, 0x56, 0x22 };
            build_ymt(1, 1, 50, 1, 0, 1, dr, dsz, drep, 2, ev);
            SautiDecoder d = open_buf(&ok); CHECK(ok);
            CHECK(read_all(&d, out, 5000) == 882);
            for (int i = 0; i < 6; i++) CHECK(out[i] == (float)(((int)dA[i] - 128) * 256 * 63 / 64) / 32768.0f);
            sauti_decoder_ymt_ops.close(d.state);
        }
        {   /* out-of-range note index is ignored (no start, no crash); non-integral frame length keeps the exact total */
            uint8_t ev[2 * 4] = { 77, 63, 0xAC, 0x44, 0xFE, 63, 0xAC, 0x44 };
            build_ymt(v2, 1, 60, 2, 0, 0, dr, dsz, drep, 2, ev);
            SautiDecoder d = open_buf(&ok); CHECK(ok);
            CHECK(d.info.total_frames == 2ull * 44100 / 60 && read_all(&d, out, 5000) == 1470);
            for (int i = 0; i < 1470; i++) CHECK(out[i] == 0.0f);
            sauti_decoder_ymt_ops.close(d.state);
        }
    }
    {   /* malformed */
        uint8_t ev[4] = { 0, 63, 0xAC, 0x44 };
        build_ymt(0, 1, 50, 1, 0, 0, dr, dsz, drep, 2, ev);
        size_t full = blen;
        for (blen = 0; blen < full; blen++) { SautiDecoder d = open_buf(&ok); if (ok) { CHECK(blen >= full); sauti_decoder_ymt_ops.close(d.state); } }
        blen = full;
        buf[13] = 0; buf[12] = 0; CHECK(!opens());                                     /* zero voices */
        build_ymt(0, 1, 50, 1, 0, 0, dr, dsz, drep, 2, ev); buf[12] = 0x01; CHECK(!opens());    /* 257+ voices */
        build_ymt(0, 1, 50, 1, 0, 0, dr, dsz, drep, 2, ev); buf[15] = 0; buf[14] = 0; CHECK(!opens());   /* zero player rate */
        build_ymt(0, 1, 50, 1, 0, 0, dr, dsz, drep, 2, ev); buf[16] = 0x7F; CHECK(!opens());    /* absurd frame count */
        build_ymt(0, 1, 50, 1, 0, 0, dr, dsz, drep, 2, ev); buf[19] = 0; buf[18] = 0; buf[17] = 0; buf[16] = 0; CHECK(!opens());   /* zero frames */
        build_ymt(0, 1, 50, 1, 0, 0, dr, dsz, drep, 2, ev); buf[25] = 200; CHECK(!opens());     /* drum table larger than the file */
    }
}


/* linear interpolation (the production default): exact integer oracle written independently of the decoder */
static void linear_tests(void) {
    static float out[4000];
    int ok;
    const uint8_t smp[6] = { 0x80, 0xA0, 0x60, 0xFF, 0x00, 0x90 };
    lin = 1;
    {   /* MIX1, step 1/2, signed data: between neighbours the midpoint, the last sample of the block has no neighbour (held) */
        Blk b = { 0, 6, 1, 22050 };
        build_mix(&b, 1, smp, 6, 1);
        SautiDecoder d = open_buf(&ok); CHECK(ok);
        CHECK(read_all(&d, out, 100) == 12);
        for (int k = 0; k < 6; k++) {
            int a = (int8_t)smp[k] * 256, nb = k + 1 < 6 ? (int8_t)smp[k + 1] * 256 : a;
            CHECK(out[2 * k] == (float)a / 32768.0f);
            CHECK(out[2 * k + 1] == (float)(a + (((nb - a) * 2048) >> 12)) / 32768.0f);
        }
        sauti_decoder_ymt_ops.close(d.state);
    }
    {   /* MIX1, step 1/4 and unsigned data: quarter positions, floor rounding of negative differences */
        Blk b = { 0, 6, 1, 11025 };
        build_mix(&b, 1, smp, 6, 0);
        SautiDecoder d = open_buf(&ok); CHECK(ok);
        CHECK(read_all(&d, out, 100) == 24);
        for (int k = 0; k < 6; k++) for (int q = 0; q < 4; q++) {
            int a = (int8_t)(smp[k] ^ 0x80) * 256, nb = k + 1 < 6 ? (int8_t)(smp[k + 1] ^ 0x80) * 256 : a;
            CHECK(out[4 * k + q] == (float)(a + (((nb - a) * (q * 1024)) >> 12)) / 32768.0f);
        }
        sauti_decoder_ymt_ops.close(d.state);
    }
    {   /* YMT, step 1/4: the volume table (truncating division) is applied before interpolation; 2 voices -> scale 128 */
        const uint8_t dA[5] = { 0x80 + 10, 0x80 - 21, 0x80 + 33, 0x80 - 1, 0x80 + 60 };
        const uint8_t *dr[1] = { dA };
        const unsigned dsz[1] = { 5 }, drep[1] = { 5 };
        uint8_t ev[2 * 4] = { 0, 45, 0x2B, 0x11, 0xFF, 0, 0, 0 };
        build_ymt(1, 2, 50, 1, 0, 0, dr, dsz, drep, 1, ev);
        SautiDecoder d = open_buf(&ok); CHECK(ok);
        CHECK(read_all(&d, out, 2000) == 882);
        for (int k = 0; k < 5; k++) for (int q = 0; q < 4; q++) {
            int a = (((int)dA[k] - 128) * 128 * 45) / 64, nb = k + 1 < 5 ? (((int)dA[k + 1] - 128) * 128 * 45) / 64 : a;
            CHECK(out[4 * k + q] == (float)(a + (((nb - a) * (q * 16384)) >> 16)) / 32768.0f);
        }
        sauti_decoder_ymt_ops.close(d.state);
    }
    {   /* regression (found by fuzz_ymt): a full-scale difference between neighbours times a large fraction overflowed 32 bits in the interpolation */
        const uint8_t dX[3] = { 0x00, 0xFF, 0x00 };
        const uint8_t *dr[1] = { dX };
        const unsigned dsz[1] = { 3 }, drep[1] = { 3 };
        uint8_t ev[4] = { 0, 63, 0x81, 0x33 };                                  /* 33075 Hz: step 0.75 */
        build_ymt(1, 1, 50, 1, 0, 0, dr, dsz, drep, 1, ev);
        SautiDecoder d = open_buf(&ok); CHECK(ok);
        CHECK(read_all(&d, out, 2000) == 882);
        for (int i = 0; i < 4; i++) {
            long long pos = (long long)i * 33075 * 65536 / 44100;
            int idx = (int)(pos >> 16), a = (((int)dX[idx] - 128) * 256 * 63) / 64, nb = idx + 1 < 3 ? (((int)dX[idx + 1] - 128) * 256 * 63) / 64 : a;
            int want = a + (int)((((long long)(nb - a)) * (pos & 0xFFFF)) >> 16);
            CHECK(out[i] == (float)want / 32768.0f);
        }
        sauti_decoder_ymt_ops.close(d.state);
    }
    lin = 0;
}


/* without any call the decoder interpolates linearly (the documented default) */
static void default_mode_test(void) {
    static float out[100];
    const uint8_t smp[2] = { 0x00, 0x40 };
    Blk b = { 0, 2, 1, 22050 };
    SautiPcmInfo info; void *st;
    build_mix(&b, 1, smp, 2, 1);
    st = sauti_decoder_ymt_ops.open(buf, blen, &info);
    CHECK(st && sauti_decoder_ymt_ops.read(st, out, 100) == 4);
    CHECK(out[0] == 0.0f && out[1] == (float)(64 * 256 / 2) / 32768.0f && out[2] == (float)(64 * 256) / 32768.0f && out[3] == out[2]);
    sauti_decoder_ymt_ops.close(st);
}

/* ST-Sound compatibility mode: independent integer simulation with ST-Sound's fixed-point arithmetic (12-bit MIX1 positions, 16-bit tracker positions) */
static void compat_tests(void) {
    static float out[40000];
    int ok;
    const uint8_t smp[10] = { 0x80, 0xA3, 0x5C, 0xFF, 0x01, 0x91, 0x7E, 0xA0, 0x10, 0xE0 };
    lin = 1;
    {   /* MIX1: freq 7825 -> step (7825<<12)/44100 = 726 (exact would be 726.7), two blocks, repeats, fraction kept across blocks */
        Blk b[2] = { { 0, 10, 4, 7825 }, { 3, 6, 3, 7825 } };
        build_mix(b, 2, smp, 10, 0);
        SautiDecoder d = open_buf(&ok); CHECK(ok);
        CHECK(sauti_decoder_ymt_ops.read(d.state, out, 37) == 37);                                         /* switching the model restarts at frame 0 */
        CHECK(sauti_decoder_ymt_set_stsound_compat(&d, 1));
        size_t n = read_all(&d, out, 40000), at = 0;
        uint32_t pos = 0;
        for (int bi = 0; bi < 2; bi++) for (unsigned r = 0; r < b[bi].rep; r++) {
            uint32_t len = b[bi].len << 12, step = (7825u << 12) / 44100u;
            for (;;) {
                unsigned idx = pos >> 12;
                int sa = (int8_t)(smp[b[bi].start + idx] ^ 0x80) * 256, sb = idx + 1 < b[bi].len ? (int8_t)(smp[b[bi].start + idx + 1] ^ 0x80) * 256 : sa;
                sa += ((sb - sa) * (int)(pos & 0xFFF)) >> 12;
                CHECK(at < n && out[at] == (float)sa / 32768.0f); at++;
                pos += step;
                if (pos >= len) { pos &= 0xFFF; break; }
            }
        }
        CHECK(at == n && d.info.total_frames == n);
        CHECK(sauti_decoder_ymt_set_stsound_compat(&d, 0) && d.info.total_frames != n);                  /* exact steps give a different length */
        CHECK(sauti_decoder_ymt_set_stsound_compat(&d, 1) && d.info.total_frames == n);
        sauti_decoder_ymt_ops.close(d.state);
    }
    {   /* YMT: freq 1000 -> step (1000<<16)/44100 = 1486 in Q16; 40 Hz -> 1102 samples per frame (not 1102.5) */
        const uint8_t dA[10] = { 0x80 + 10, 0x80 - 21, 0x80 + 33, 0x80 - 1, 0x80 + 60, 0x80 - 64, 0x80 + 5, 0x80, 0x80 + 1, 0x80 - 9 };
        const uint8_t *dr[1] = { dA };
        const unsigned dsz[1] = { 10 }, drep[1] = { 4 };
        uint8_t ev[3 * 4] = { 0, 0x40 | 50, 0x03, 0xE8, 0xFF, 0x40 | 20, 0x03, 0xE8, 0xFF, 0x40 | 33, 0x03, 0xE8 };
        build_ymt(1, 1, 40, 3, 0, 0, dr, dsz, drep, 1, ev);
        SautiDecoder d = open_buf(&ok); CHECK(ok);
        CHECK(d.info.total_frames == 3307);
        CHECK(sauti_decoder_ymt_set_stsound_compat(&d, 1) && d.info.total_frames == 3306);
        size_t n = read_all(&d, out, 40000);
        CHECK(n == 3306);
        uint32_t pos = 0; unsigned vol = 50;
        for (size_t i = 0; i < n; i++) {
            if (i == 1102) vol = 20;
            if (i == 2204) vol = 33;                         /* integer 1102 samples per frame: the third frame starts at 2204, not 2205 */
            unsigned idx = pos >> 16;
            int a = (((int)dA[idx] - 128) * 256 * (int)vol) / 64, nb = idx + 1 < 10 ? (((int)dA[idx + 1] - 128) * 256 * (int)vol) / 64 : a;
            a += ((nb - a) * (int)(pos & 0xFFFF)) >> 16;
            CHECK(out[i] == (float)a / 32768.0f);
            pos += (1000u << 16) / 44100u;
            if (pos >= (10u << 16)) pos -= 4u << 16;
        }
        sauti_decoder_ymt_ops.close(d.state);
    }
    lin = 0;
}

/* deterministic mutation fuzz over both families: must never crash, over-read or hang */
static void fuzz(void) {
    static float out[20000];
    uint64_t s = 0x1234567ull;
    const uint8_t smp[8] = { 0x80, 0x90, 0x70, 0xFF, 0x00, 0x81, 0x7F, 0xA0 };
    const uint8_t dA[6] = { 1, 2, 3, 4, 5, 6 };
    const uint8_t *dr[1] = { dA };
    const unsigned dsz[1] = { 6 }, drep[1] = { 3 };
    uint8_t ev[3 * 2 * 4] = { 0, 63, 0xAC, 0x44, 0, 40, 0x56, 0x22, 0xFF, 20, 0xAC, 0x44, 0xFF, 40, 0x56, 0x22, 0, 0x7F, 0x30, 0x00, 0, 0x40 | 10, 0x80, 0x00 };
    Blk b[2] = { { 0, 8, 3, 14700 }, { 2, 4, 9, 30000 } };
    uint8_t base[3][2048]; size_t bl[3];
    build_mix(b, 2, smp, 8, 0); memcpy(base[0], buf, blen); bl[0] = blen;
    build_ymt(0, 2, 25, 3, 0, 0, dr, dsz, drep, 1, ev); memcpy(base[1], buf, blen); bl[1] = blen;
    build_ymt(1, 2, 25, 3, 1, 2, dr, dsz, drep, 1, ev); memcpy(base[2], buf, blen); bl[2] = blen;
    unsigned accepted = 0, rejected = 0;
    for (int it = 0; it < 30000; it++) {
        int w = it % 3;
        memcpy(buf, base[w], bl[w]); blen = bl[w];
        for (int m = 0; m < 1 + it % 4; m++) { s = s * 6364136223846793005ull + 1442695040888963407ull; size_t at = (size_t)(s >> 33) % blen; if (at < 12 && (it & 1)) at += 12; buf[at] = (uint8_t)(s >> 20); }
        if (it % 7 == 0) { s = s * 6364136223846793005ull + 1; blen = 12 + (size_t)(s >> 33) % (blen - 12); }
        int ok; SautiDecoder d = open_buf(&ok);
        if (!ok) { rejected++; continue; }
        accepted++;
        size_t n = 0, got;
        while (n < 200000 && (got = sauti_decoder_ymt_ops.read(d.state, out, 20000)) > 0) n += got;
        if (d.info.total_frames <= 200000) CHECK(n == d.info.total_frames);
        (void)sauti_decoder_ymt_ops.seek(d.state, d.info.total_frames / 2);
        (void)sauti_decoder_ymt_ops.read(d.state, out, 100);
        sauti_decoder_ymt_ops.close(d.state);
    }
    printf("ymt fuzz: %u accepted, %u rejected\n", accepted, rejected);
    CHECK(accepted > 1000 && rejected > 1000);
}

int main(void) {
    static const uint8_t prefix[12] = { 'Y', 'M', 'T', '2', 'L', 'e', 'O', 'n', 'A', 'r', 'D', '!' };
    CHECK(sauti_decoder_ymt_ops.probe(prefix, 12) && !sauti_decoder_ymt_ops.probe(prefix, 11) && !sauti_decoder_ymt_ops.probe((const uint8_t *)"YM6!LeOnArD!", 12));
    CHECK(sauti_decoder_ymt_ops.probe((const uint8_t *)"MIX1LeOnArD!", 12) && sauti_decoder_ymt_ops.probe((const uint8_t *)"YMT1LeOnArD!", 12) && !sauti_decoder_ymt_ops.probe((const uint8_t *)"YMT3LeOnArD!", 12));
    mix_tests();
    ymt_tests();
    linear_tests();
    compat_tests();
    default_mode_test();
    lin = 1;
    fuzz();
    if (fails) { printf("FAIL: %d\n", fails); return 1; }
    printf("PASS: MIX1/YMT1/YMT2 decoder\n");
    return 0;
}
