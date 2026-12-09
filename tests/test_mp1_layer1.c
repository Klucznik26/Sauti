/* Layer I MPEG-1, MPEG-2 i MPEG-2.5: własny dekoder kontra ffmpeg mp1float.
   Na tej maszynie nie ma kodera warstwy I, więc ramki składa ten test.
   Strumień ma dać ten sam PCM co odczyt jednorazowy. Free format jest tą
   samą ramką z bitrate_index 0; mp1float takiego pliku nie otwiera.
   Deemfaza: ta sama złożona ramka z emphasis 1 i 3 ma się zgadzać z filtrem
   dwuliniowym liczonym w teście. Emphasis 2 zostaje bit w bit. */
#include "sauti_mp3.h"

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>

enum { NFRAMES = 8 };

static int g_fail;

static int run(const char *cmd) {
    int st = system(cmd);
    if (st == -1 || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        fprintf(stderr, "polecenie nie powiodło się (%d): %s\n", st, cmd);
        return -1;
    }
    return 0;
}

static float *read_f32(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    float *p;
    long sz;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    sz = ftell(f);
    if (sz < 0 || (sz % 4) != 0) {
        fclose(f);
        return NULL;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    p = (float *)malloc((size_t)sz);
    if (!p) {
        fclose(f);
        return NULL;
    }
    if (fread(p, 1, (size_t)sz, f) != (size_t)sz) {
        free(p);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *n = (size_t)sz / 4u;
    return p;
}

static double max_abs(const float *a, const float *b, size_t n) {
    double m = 0.0;
    size_t i;
    for (i = 0; i < n; i++) {
        double d = fabs((double)a[i] - (double)b[i]);
        if (d > m) m = d;
    }
    return m;
}

static double peak_abs(const float *a, size_t n) {
    double m = 0.0;
    size_t i;
    for (i = 0; i < n; i++) {
        double d = fabs((double)a[i]);
        if (d > m) m = d;
    }
    return m;
}

static int read_all(SautiMp3Stream *s, float *dst, size_t frames, int ch, size_t chunk) {
    size_t got = 0;
    if (chunk == 0) return -1;
    while (got < frames) {
        size_t want = chunk;
        size_t n;
        if (want > frames - got) want = frames - got;
        n = sauti_mp3_read(s, dst + got * (size_t)ch, want);
        if (n == 0 || n > want) return -1;
        got += n;
    }
    return 0;
}

/* Ten sam PCM co jednorazowy odczyt, także po seek w środek ramki. */
static int check_stream(const char *name, const uint8_t *bytes, size_t nbyte, const float *ours, size_t frames, int ch) {
    int sr = 0, och = 0;
    uint64_t total = 0, mid;
    size_t samples, prefix;
    SautiMp3Stream *s;
    float *buf;
    float one[8];
    if (frames == 0 || ch < 1) return -1;
    s = sauti_mp3_open(bytes, nbyte, &sr, &och, &total);
    if (!s || total != frames || och != ch) {
        fprintf(stderr, "%s: strumień total %llu ramek %zu ch %d\n", name, (unsigned long long)total, frames, och);
        sauti_mp3_close(s);
        return -1;
    }
    samples = frames * (size_t)ch;
    buf = (float *)malloc(samples * sizeof(float));
    if (!buf) {
        sauti_mp3_close(s);
        return -1;
    }
    if (read_all(s, buf, frames, ch, 100) != 0 || sauti_mp3_read(s, one, 1) != 0 || memcmp(buf, ours, samples * sizeof(float)) != 0) {
        fprintf(stderr, "%s: strumień różni się od jednorazowego odczytu\n", name);
        free(buf);
        sauti_mp3_close(s);
        return -1;
    }
    if (sauti_mp3_seek(s, frames + 1) != 0 || !sauti_mp3_seek(s, 0)) {
        fprintf(stderr, "%s: seek za końcem albo na początek\n", name);
        free(buf);
        sauti_mp3_close(s);
        return -1;
    }
    if (read_all(s, buf, frames, ch, 577) != 0 || memcmp(buf, ours, samples * sizeof(float)) != 0) {
        fprintf(stderr, "%s: odczyt po seek(0) różni się\n", name);
        free(buf);
        sauti_mp3_close(s);
        return -1;
    }
    mid = (uint64_t)frames / 3u;
    prefix = 10;
    if (mid <= prefix) prefix = 0;
    if (!sauti_mp3_seek(s, 0) || (prefix && sauti_mp3_read(s, buf, prefix) != prefix) ||
        (prefix && memcmp(buf, ours, prefix * (size_t)ch * sizeof(float)) != 0) || !sauti_mp3_seek(s, mid)) {
        fprintf(stderr, "%s: seek do %llu\n", name, (unsigned long long)mid);
        free(buf);
        sauti_mp3_close(s);
        return -1;
    }
    if (read_all(s, buf, frames - (size_t)mid, ch, 50) != 0 ||
        memcmp(buf, ours + (size_t)mid * (size_t)ch, (frames - (size_t)mid) * (size_t)ch * sizeof(float)) != 0) {
        fprintf(stderr, "%s: ogon po seek różni się\n", name);
        free(buf);
        sauti_mp3_close(s);
        return -1;
    }
    if (!sauti_mp3_seek(s, frames) || sauti_mp3_read(s, one, 1) != 0) {
        fprintf(stderr, "%s: seek na koniec\n", name);
        free(buf);
        sauti_mp3_close(s);
        return -1;
    }
    free(buf);
    sauti_mp3_close(s);
    return 0;
}

static int kbps_of(int ver, int bri) {
    static const int m1[15] = {0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448};
    static const int m2[15] = {0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256};
    if (bri < 1 || bri > 14) return -1;
    return ver ? m2[bri] : m1[bri];
}

static int frame_bytes(int kbps, int rate, int pad) {
    return ((12 * kbps * 1000) / rate + pad) * 4;
}

static int channels_of(int mode) {
    return mode == 3 ? 1 : 2;
}

static int bound_of(int mode, int ext) {
    if (mode != 1) return 32;
    return (ext + 1) * 4;
}

typedef struct {
    uint8_t *p;
    size_t bit;
    size_t nbits;
} Bw;

static int bw_put(Bw *b, int n, unsigned v) {
    int i;
    if (n < 0 || b->bit + (size_t)n > b->nbits) return -1;
    for (i = n - 1; i >= 0; i--) {
        size_t pos = b->bit++;
        if ((v >> i) & 1u) b->p[pos >> 3] |= (uint8_t)(1u << (7 - (int)(pos & 7)));
    }
    return 0;
}

static void crc16_bit(uint16_t *c, unsigned bit) {
    unsigned hi = (*c >> 15) & 1u;
    *c = (uint16_t)(*c << 1);
    if (hi ^ (bit & 1u)) *c ^= 0x8005u;
}

static void crc16_byte(uint16_t *c, unsigned byte) {
    int b;
    for (b = 7; b >= 0; b--) crc16_bit(c, (byte >> b) & 1u);
}

static void write_crc(uint8_t *frame, int channels) {
    uint16_t c = 0xFFFFu;
    int prot = channels == 1 ? 128 : 256;
    int i;
    size_t bit0 = 48;
    crc16_byte(&c, frame[2]);
    crc16_byte(&c, frame[3]);
    for (i = 0; i < prot; i++) {
        size_t pos = bit0 + (size_t)i;
        unsigned bit = ((unsigned)frame[pos >> 3] >> (7 - (int)(pos & 7))) & 1u;
        crc16_bit(&c, bit);
    }
    frame[4] = (uint8_t)(c >> 8);
    frame[5] = (uint8_t)c;
}

static int audio_bits(const int nbit[2][32], int chs, int bound) {
    int sb, ch, bits = 0;
    for (sb = 0; sb < bound; sb++) {
        for (ch = 0; ch < chs; ch++) {
            bits += 4;
            if (nbit[ch][sb]) bits += 6 + 12 * nbit[ch][sb];
        }
    }
    for (sb = bound; sb < 32; sb++) {
        bits += 4;
        if (nbit[0][sb]) bits += 6 * chs + 12 * nbit[0][sb];
    }
    return bits;
}

static int trim_alloc(int nbit[2][32], int chs, int bound, int budget) {
    int guard = 0;
    while (audio_bits(nbit, chs, bound) > budget) {
        int sb, found = 0;
        if (++guard > 4096) return -1;
        for (sb = 31; sb >= 0; sb--) {
            if (sb < bound) {
                int ch;
                for (ch = chs - 1; ch >= 0; ch--) {
                    if (nbit[ch][sb] > 0) {
                        nbit[ch][sb] = nbit[ch][sb] > 2 ? 2 : 0;
                        found = 1;
                        break;
                    }
                }
            } else if (nbit[0][sb] > 0) {
                nbit[0][sb] = nbit[0][sb] > 2 ? 2 : 0;
                if (chs == 2) nbit[1][sb] = nbit[0][sb];
                found = 1;
            }
            if (found) break;
        }
        if (!found) return -1;
    }
    return 0;
}

static void fill_alloc(int nbit[2][32], int chs, int bound, int wide) {
    static const int mono_pat[] = {15, 10, 6, 2, 0};
    static const int ste_pat[] = {7, 4, 2, 0};
    const int *pat = (chs == 1 || wide) ? mono_pat : ste_pat;
    int npat = (chs == 1 || wide) ? 5 : 4;
    int sb, ch;
    for (sb = 0; sb < 32; sb++) {
        int nb = pat[sb % npat];
        if (sb < bound) {
            for (ch = 0; ch < chs; ch++) nbit[ch][sb] = (ch == 1 && nb > 2) ? nb - 2 : nb;
        } else {
            nbit[0][sb] = nb;
            if (chs == 2) nbit[1][sb] = nb;
        }
    }
}

static unsigned sample_code(int salt, int fr, int s, int sb, int ch, int nb) {
    unsigned span = (1u << nb) - 1u;
    unsigned x = (unsigned)(salt * 17 + fr * 131 + s * 19 + sb * 7 + ch * 23 + 3);
    return x % span;
}

static int put_header(uint8_t *p, int ver, int crc, int bri, int sri, int pad, int mode, int ext) {
    int id = ver == 0 ? 3 : ver == 1 ? 2 : 0;
    uint32_t w = (0x7FFu << 21) | ((uint32_t)id << 19) | (3u << 17);
    w |= (uint32_t)(crc ? 0u : 1u) << 16;
    w |= (uint32_t)bri << 12;
    w |= (uint32_t)sri << 10;
    w |= (uint32_t)pad << 9;
    w |= (uint32_t)mode << 6;
    w |= (uint32_t)ext << 4;
    w |= 1u << 2;
    p[0] = (uint8_t)(w >> 24);
    p[1] = (uint8_t)(w >> 16);
    p[2] = (uint8_t)(w >> 8);
    p[3] = (uint8_t)w;
    return 0;
}

static int write_frame(uint8_t *dst, int fb, const int nbit[2][32], int chs, int bound, int ver, int crc, int bri,
                       int sri, int pad, int mode, int ext, int fr, int salt) {
    Bw b;
    int sb, ch, s;
    memset(dst, 0, (size_t)fb);
    put_header(dst, ver, crc, bri, sri, pad, mode, ext);
    b.p = dst;
    b.bit = crc ? 48u : 32u;
    b.nbits = (size_t)fb * 8u;
    for (sb = 0; sb < bound; sb++) {
        for (ch = 0; ch < chs; ch++) {
            int nb = nbit[ch][sb];
            int idx = nb == 0 ? 0 : nb - 1;
            if (bw_put(&b, 4, (unsigned)idx) != 0) return -1;
        }
    }
    for (sb = bound; sb < 32; sb++) {
        int nb = nbit[0][sb];
        int idx = nb == 0 ? 0 : nb - 1;
        if (bw_put(&b, 4, (unsigned)idx) != 0) return -1;
    }
    for (sb = 0; sb < bound; sb++) {
        for (ch = 0; ch < chs; ch++) {
            unsigned scf;
            if (!nbit[ch][sb]) continue;
            scf = (unsigned)((3 + sb + 5 * ch + fr + salt) & 15);
            if (bw_put(&b, 6, scf) != 0) return -1;
        }
    }
    for (sb = bound; sb < 32; sb++) {
        if (!nbit[0][sb]) continue;
        for (ch = 0; ch < chs; ch++) {
            unsigned scf = (unsigned)((3 + sb + 5 * ch + fr + salt) & 15);
            if (bw_put(&b, 6, scf) != 0) return -1;
        }
    }
    for (s = 0; s < 12; s++) {
        for (sb = 0; sb < bound; sb++) {
            for (ch = 0; ch < chs; ch++) {
                int nb = nbit[ch][sb];
                if (!nb) continue;
                if (bw_put(&b, nb, sample_code(salt, fr, s, sb, ch, nb)) != 0) return -1;
            }
        }
        for (sb = bound; sb < 32; sb++) {
            int nb = nbit[0][sb];
            if (!nb) continue;
            if (bw_put(&b, nb, sample_code(salt, fr, s, sb, 0, nb)) != 0) return -1;
        }
    }
    if (crc) write_crc(dst, chs);
    return 0;
}

static int false_sync(const uint8_t *p, size_t n, size_t origin, int fb) {
    size_t i;
    for (i = 0; i + 4 <= n; i++) {
        uint32_t w;
        if (i >= origin && fb > 0 && ((i - origin) % (size_t)fb) == 0) continue;
        w = ((uint32_t)p[i] << 24) | ((uint32_t)p[i + 1] << 16) | ((uint32_t)p[i + 2] << 8) | p[i + 3];
        if ((w >> 21) == 0x7FFu) return 1;
    }
    return 0;
}

struct Cfg {
    const char *name;
    int ver;
    int rate;
    int sri;
    int mode;
    int ext;
    int kbps;
    int bri;
    int pad;
    int crc;
    int id3;
    int expect_fb;
};

static int build_file(const struct Cfg *c, int salt, int bad_alloc, uint8_t **out, size_t *nbyte) {
    int chs = channels_of(c->mode);
    int bound = bound_of(c->mode, c->ext);
    int fb = frame_bytes(c->kbps, c->rate, c->pad);
    int budget, fr, alive = 0;
    int nbit[2][32];
    size_t origin = c->id3 ? 10u : 0u;
    size_t total;
    uint8_t *buf;
    int sb;
    if (fb != c->expect_fb || kbps_of(c->ver, c->bri) != c->kbps) return -1;
    budget = fb * 8 - 32 - (c->crc ? 16 : 0);
    memset(nbit, 0, sizeof nbit);
    fill_alloc(nbit, chs, bound, c->mode == 1);
    if (trim_alloc(nbit, chs, bound, budget) != 0) return -1;
    for (sb = 0; sb < 32; sb++) {
        if (nbit[0][sb] || (chs == 2 && nbit[1][sb])) alive = 1;
    }
    if (!alive) return -1;
    total = origin + (size_t)fb * (size_t)NFRAMES;
    buf = (uint8_t *)calloc(total, 1u);
    if (!buf) return -1;
    if (c->id3) {
        buf[0] = 'I';
        buf[1] = 'D';
        buf[2] = '3';
        buf[3] = 3;
    }
    for (fr = 0; fr < NFRAMES; fr++) {
        if (write_frame(buf + origin + (size_t)fr * (size_t)fb, fb, nbit, chs, bound, c->ver, c->crc, c->bri, c->sri,
                        c->pad, c->mode, c->ext, fr, salt) != 0) {
            free(buf);
            return -1;
        }
    }
    if (bad_alloc) {
        size_t bit = c->crc ? 48u : 32u;
        uint8_t *a = buf + origin + (bit >> 3);
        *a = (uint8_t)((*a & 0x0Fu) | 0xF0u);
    } else if (false_sync(buf, total, origin, fb)) {
        free(buf);
        return 1;
    }
    *out = buf;
    *nbyte = total;
    return 0;
}

static int save_file(const char *path, const uint8_t *p, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    if (fwrite(p, 1, n, f) != n) {
        fclose(f);
        return -1;
    }
    fclose(f);
    return 0;
}

static int other_layers_reject(const char *name, const uint8_t *bytes, size_t nbyte) {
    float *rejected = (float *)0x1;
    size_t rf = 3;
    int rsr = 9, rch = 9;
    if (sauti_mp3_decode_layer3(bytes, nbyte, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
        fprintf(stderr, "%s: Layer III przyjął plik Layer I\n", name);
        free(rejected);
        return -1;
    }
    rejected = (float *)0x1;
    if (sauti_mp3_decode_layer2(bytes, nbyte, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
        fprintf(stderr, "%s: Layer II przyjął plik Layer I\n", name);
        free(rejected);
        return -1;
    }
    return 0;
}

static void force_free_bitrate(uint8_t *p, size_t origin, int fb, int nframes, int crc, int chs) {
    int fr;
    for (fr = 0; fr < nframes; fr++) {
        uint8_t *frame = p + origin + (size_t)fr * (size_t)fb;
        frame[2] = (uint8_t)(frame[2] & 0x0Fu);
        if (crc) write_crc(frame, chs);
    }
}

/* Ta sama treść z bitrate_index 0. mp1float takiego pliku nie otwiera. */
static int check_free_copy(const struct Cfg *c, const uint8_t *bytes, size_t nbyte, const float *ours, size_t frames, int ch) {
    uint8_t *copy;
    float *pcm = NULL;
    size_t nfr = 0;
    int sr = 0, och = 0, rc;
    size_t origin = c->id3 ? 10u : 0u;
    copy = (uint8_t *)malloc(nbyte);
    if (!copy) return -1;
    memcpy(copy, bytes, nbyte);
    force_free_bitrate(copy, origin, c->expect_fb, NFRAMES, c->crc, ch);
    rc = sauti_mp3_decode_layer1(copy, nbyte, &pcm, &nfr, &sr, &och);
    if (rc != 0 || !pcm || nfr != frames || sr != c->rate || och != ch ||
        memcmp(pcm, ours, frames * (size_t)ch * sizeof(float)) != 0) {
        fprintf(stderr, "%s: free format różni się od bitrate z tabeli\n", c->name);
        free(pcm);
        free(copy);
        return -1;
    }
    if (other_layers_reject(c->name, copy, nbyte) != 0 || check_stream(c->name, copy, nbyte, pcm, nfr, och) != 0) {
        free(pcm);
        free(copy);
        return -1;
    }
    free(pcm);
    free(copy);
    return 0;
}

static int one_cfg(const char *dir, const struct Cfg *c) {
    char mp1[512], ref[512], cmd[1200];
    uint8_t *bytes = NULL;
    float *ours = NULL, *theirs = NULL, *bad = NULL;
    size_t nbyte = 0, nref = 0, frames = 0, bad_frames = 0;
    int sr = 0, och = 0, bsr = 0, bch = 0, salt, built = 0, chs, rc;
    double d, side = 0.0;
    size_t i;
    chs = channels_of(c->mode);
    snprintf(mp1, sizeof mp1, "%s/%s.mp1", dir, c->name);
    snprintf(ref, sizeof ref, "%s/%s.f32", dir, c->name);
    for (salt = 1; salt <= 80; salt++) {
        int st = build_file(c, salt, 0, &bytes, &nbyte);
        if (st == 1) continue;
        if (st != 0) {
            fprintf(stderr, "%s: składanie ramki\n", c->name);
            return -1;
        }
        built = 1;
        break;
    }
    if (!built) {
        fprintf(stderr, "%s: fałszywy sync w każdej soli\n", c->name);
        return -1;
    }
    if (save_file(mp1, bytes, nbyte) != 0) {
        free(bytes);
        return -1;
    }
    if (other_layers_reject(c->name, bytes, nbyte) != 0) {
        free(bytes);
        return -1;
    }
    rc = sauti_mp3_decode_layer1(bytes, nbyte, &ours, &frames, &sr, &och);
    if (rc != 0 || !ours || sr != c->rate || och != chs || frames != (size_t)NFRAMES * 384u) {
        fprintf(stderr, "%s: dekoder zwrócił %d sr %d ch %d ramek %zu\n", c->name, rc, sr, och, frames);
        free(ours);
        free(bytes);
        return -1;
    }
    if (peak_abs(ours, frames * (size_t)chs) < 1e-3) {
        fprintf(stderr, "%s: cisza\n", c->name);
        free(ours);
        free(bytes);
        return -1;
    }
    if (chs == 2) {
        for (i = 0; i + 1 < frames * 2u; i += 2) {
            double dd = fabs((double)ours[i] - (double)ours[i + 1]);
            if (dd > side) side = dd;
        }
        if (side < 1e-4) {
            fprintf(stderr, "%s: kanały identyczne\n", c->name);
            free(ours);
            free(bytes);
            return -1;
        }
    }
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -f mp3 -c:a mp1float -i '%s' -f f32le '%s'", mp1, ref);
    if (run(cmd) != 0) {
        free(ours);
        free(bytes);
        return -1;
    }
    theirs = read_f32(ref, &nref);
    if (!theirs || nref != frames * (size_t)chs) {
        fprintf(stderr, "%s: wzorzec %zu, nasze %zu\n", c->name, nref, frames * (size_t)chs);
        free(theirs);
        free(ours);
        free(bytes);
        return -1;
    }
    d = max_abs(ours, theirs, nref);
    printf("  %s: %zu próbek/kanał, max abs %.3e\n", c->name, frames, d);
    if (d > 2e-4) {
        fprintf(stderr, "%s: powyżej progu\n", c->name);
        for (i = 0; i < 8 && i < nref; i++) fprintf(stderr, "  [%zu] %.8f %.8f\n", i, ours[i], theirs[i]);
        free(theirs);
        free(ours);
        free(bytes);
        return -1;
    }
    if (check_stream(c->name, bytes, nbyte, ours, frames, och) != 0) {
        free(theirs);
        free(ours);
        free(bytes);
        return -1;
    }
    if (check_free_copy(c, bytes, nbyte, ours, frames, och) != 0) {
        free(theirs);
        free(ours);
        free(bytes);
        return -1;
    }
    if (c->crc) {
        size_t origin = c->id3 ? 10u : 0u;
        bytes[origin + 6] ^= 0x80u;
        rc = sauti_mp3_decode_layer1(bytes, nbyte, &bad, &bad_frames, &bsr, &bch);
        if (rc != 0 || !bad || bad_frames != frames || bsr != sr || bch != och) {
            fprintf(stderr, "%s: zła CRC zmieniła długość albo odrzuciła plik\n", c->name);
            free(bad);
            free(theirs);
            free(ours);
            free(bytes);
            return -1;
        }
        d = max_abs(ours, bad, frames * (size_t)chs);
        if (d < 0.05) {
            fprintf(stderr, "%s: zła CRC prawie nie zmieniła PCM (%.3e)\n", c->name, d);
            free(bad);
            free(theirs);
            free(ours);
            free(bytes);
            return -1;
        }
        printf("  %s: odwrócony bit CRC, max abs %.3f, długość %zu\n", c->name, d, bad_frames);
        if (check_stream(c->name, bytes, nbyte, bad, bad_frames, bch) != 0) {
            free(bad);
            free(theirs);
            free(ours);
            free(bytes);
            return -1;
        }
        free(bad);
    }
    free(theirs);
    free(ours);
    free(bytes);
    return 0;
}

static int expect_reject(const char *name, const uint8_t *buf, size_t n) {
    float *pcm = (float *)0x1;
    size_t frames = 3;
    int sr = 9, ch = 9;
    if (sauti_mp3_decode_layer1(buf, n, &pcm, &frames, &sr, &ch) != -1 || pcm != NULL) {
        fprintf(stderr, "%s: miało być odrzucone\n", name);
        free(pcm);
        return -1;
    }
    return 0;
}

static int reject_cases(void) {
    uint8_t l2[64], l3[64], m25[4 * 64], freeb[128], tiny[3];
    struct Cfg bad = {"alloc15", 0, 48000, 1, 3, 0, 384, 12, 0, 0, 0, 384};
    uint8_t *bytes = NULL;
    size_t nbyte = 0;
    int salt, st = -1;
    memset(l2, 0, sizeof l2);
    l2[0] = 0xFF;
    l2[1] = 0xFD;
    l2[2] = 0x80;
    l2[3] = 0xC4;
    if (expect_reject("layer II", l2, sizeof l2) != 0) return -1;
    memset(l3, 0, sizeof l3);
    l3[0] = 0xFF;
    l3[1] = 0xFB;
    l3[2] = 0x90;
    l3[3] = 0x00;
    if (expect_reject("layer III", l3, sizeof l3) != 0) return -1;
    memset(m25, 0, sizeof m25);
    m25[0] = 0xFF;
    m25[1] = 0xEF;
    m25[2] = 0x90;
    m25[3] = 0xC4;
    if (expect_reject("wersja zastrzeżona", m25, sizeof m25) != 0) return -1;
    memset(freeb, 0, sizeof freeb);
    freeb[0] = 0xFF;
    freeb[1] = 0xFF;
    freeb[2] = 0x00;
    freeb[3] = 0xC4;
    if (expect_reject("sam nagłówek free format", freeb, sizeof freeb) != 0) return -1;
    {
        int sr = 0, ch = 0;
        uint64_t total = 1;
        SautiMp3Stream *s = sauti_mp3_open(freeb, sizeof freeb, &sr, &ch, &total);
        if (s) {
            fprintf(stderr, "sam nagłówek free format: strumień przyjął bufor\n");
            sauti_mp3_close(s);
            return -1;
        }
    }
    memset(tiny, 0, sizeof tiny);
    if (expect_reject("krótki bufor", tiny, sizeof tiny) != 0) return -1;
    for (salt = 1; salt <= 80; salt++) {
        st = build_file(&bad, salt, 1, &bytes, &nbyte);
        if (st == 1) continue;
        break;
    }
    if (st != 0 || !bytes) {
        fprintf(stderr, "alloc15: składanie\n");
        free(bytes);
        return -1;
    }
    if (expect_reject("alokacja 15", bytes, nbyte) != 0) {
        free(bytes);
        return -1;
    }
    free(bytes);
    printf("  odrzucenia: layer II, layer III, wersja zastrzeżona, sam nagłówek free format, alokacja 15\n");
    return 0;
}

/* Dwie ciche ramki free format. accept=0 gdy rozmiar jest ponad sufitem tabeli. */
static int quiet_pair(int ver, int sri, int rate, int pad, int fb, int accept) {
    size_t n = (size_t)fb * 2u;
    uint8_t *buf;
    float *pcm = NULL;
    size_t frames = 0;
    int sr = 0, ch = 0, rc;
    uint64_t total = 1;
    SautiMp3Stream *s;
    buf = (uint8_t *)calloc(n, 1u);
    if (!buf) return -1;
    put_header(buf, ver, 0, 0, sri, pad, 3, 0);
    put_header(buf + fb, ver, 0, 0, sri, pad, 3, 0);
    rc = sauti_mp3_decode_layer1(buf, n, &pcm, &frames, &sr, &ch);
    if (!accept) {
        int bad = rc != -1 || pcm != NULL;
        free(pcm);
        if (bad) {
            fprintf(stderr, "sufit v%d pad %d fb %d: przyjęte\n", ver, pad, fb);
            free(buf);
            return -1;
        }
        s = sauti_mp3_open(buf, n, &sr, &ch, &total);
        if (s) {
            fprintf(stderr, "sufit v%d pad %d fb %d: strumień przyjął\n", ver, pad, fb);
            sauti_mp3_close(s);
            free(buf);
            return -1;
        }
        free(buf);
        printf("  sufit v%d pad %d %d B: odrzucone\n", ver, pad, fb);
        return 0;
    }
    if (rc != 0 || !pcm || frames != 768u || sr != rate || ch != 1 || peak_abs(pcm, frames) != 0.0) {
        fprintf(stderr, "sufit v%d pad %d fb %d: rc %d sr %d ch %d ramki %zu\n", ver, pad, fb, rc, sr, ch, frames);
        free(pcm);
        free(buf);
        return -1;
    }
    if (check_stream("sufit", buf, n, pcm, frames, ch) != 0 || other_layers_reject("sufit", buf, n) != 0) {
        free(pcm);
        free(buf);
        return -1;
    }
    free(pcm);
    pcm = (float *)0x1;
    frames = 3;
    if (sauti_mp3_decode_layer1(buf, (size_t)fb, &pcm, &frames, &sr, &ch) != -1 || pcm != NULL) {
        fprintf(stderr, "sufit v%d: sama ramka została przyjęta\n", ver);
        free(pcm);
        free(buf);
        return -1;
    }
    s = sauti_mp3_open(buf, (size_t)fb, &sr, &ch, &total);
    if (s) {
        fprintf(stderr, "sufit v%d: strumień przyjął samą ramkę\n", ver);
        sauti_mp3_close(s);
        free(buf);
        return -1;
    }
    free(buf);
    printf("  sufit v%d pad %d %d B: dwie ramki, sama ramka odrzucona\n", ver, pad, fb);
    return 0;
}

static int free_ceilings(void) {
    static const int row[][6] = {
        {0, 1, 48000, 0, 448, 1}, {0, 1, 48000, 1, 452, 1}, {0, 1, 48000, 0, 452, 0},
        {1, 0, 22050, 0, 556, 1}, {1, 0, 22050, 1, 560, 1}, {1, 0, 22050, 0, 560, 0},
        {2, 2, 8000, 0, 1536, 1}, {2, 2, 8000, 1, 1540, 1}, {2, 2, 8000, 0, 1540, 0},
    };
    size_t i;
    for (i = 0; i < sizeof row / sizeof row[0]; i++) {
        if (quiet_pair(row[i][0], row[i][1], row[i][2], row[i][3], row[i][4], row[i][5]) != 0) return -1;
    }
    return 0;
}

static int sync_outside(const uint8_t *p, size_t n, const size_t *at, int nat) {
    size_t i;
    for (i = 0; i + 4 <= n; i++) {
        int k, skip = 0;
        uint32_t w;
        for (k = 0; k < nat; k++) {
            if (at[k] == i) {
                skip = 1;
                break;
            }
        }
        if (skip) continue;
        w = ((uint32_t)p[i] << 24) | ((uint32_t)p[i + 1] << 16) | ((uint32_t)p[i + 2] << 8) | p[i + 3];
        if ((w >> 21) == 0x7FFu) return 1;
    }
    return 0;
}

/* Naprzemienny padding. bri 0 i bri z tabeli mają tę samą treść. */
static int build_alt(int bri, int salt, uint8_t **out, size_t *nbyte) {
    int chs = 2, bound = 32, kbps = 384, rate = 48000;
    int fb0 = frame_bytes(kbps, rate, 0);
    int fb1 = frame_bytes(kbps, rate, 1);
    int nbit[2][32];
    int budget, fr, alive = 0, sb;
    size_t at[NFRAMES], total = 0, cursor = 0;
    uint8_t *buf;
    if (fb0 != 384 || fb1 != 388) return -1;
    budget = fb0 * 8 - 32;
    memset(nbit, 0, sizeof nbit);
    fill_alloc(nbit, chs, bound, 0);
    if (trim_alloc(nbit, chs, bound, budget) != 0) return -1;
    for (sb = 0; sb < 32; sb++) {
        if (nbit[0][sb] || nbit[1][sb]) alive = 1;
    }
    if (!alive) return -1;
    for (fr = 0; fr < NFRAMES; fr++) total += (size_t)((fr & 1) ? fb1 : fb0);
    buf = (uint8_t *)calloc(total, 1u);
    if (!buf) return -1;
    for (fr = 0; fr < NFRAMES; fr++) {
        int pad = fr & 1;
        int fb = pad ? fb1 : fb0;
        at[fr] = cursor;
        if (write_frame(buf + cursor, fb, nbit, chs, bound, 0, 0, bri, 1, pad, 0, 0, fr, salt) != 0) {
            free(buf);
            return -1;
        }
        cursor += (size_t)fb;
    }
    if (sync_outside(buf, total, at, NFRAMES)) {
        free(buf);
        return 1;
    }
    *out = buf;
    *nbyte = total;
    return 0;
}

static int free_alternating(const char *dir) {
    char mp1[512], ref[512], cmd[1200];
    uint8_t *listed = NULL, *freeb = NULL;
    float *ours = NULL, *theirs = NULL, *ff = NULL;
    size_t nlist = 0, nfree = 0, frames = 0, nref = 0, fframes = 0;
    int salt, st = -1, sr = 0, ch = 0, fsr = 0, fch = 0;
    double d;
    for (salt = 1; salt <= 80; salt++) {
        st = build_alt(12, salt, &listed, &nlist);
        if (st == 1) continue;
        break;
    }
    if (st != 0 || !listed) {
        fprintf(stderr, "falt: składanie\n");
        free(listed);
        return -1;
    }
    st = build_alt(0, salt, &freeb, &nfree);
    if (st != 0 || !freeb || nfree != nlist) {
        fprintf(stderr, "falt: składanie free format\n");
        free(listed);
        free(freeb);
        return -1;
    }
    if (sauti_mp3_decode_layer1(listed, nlist, &ours, &frames, &sr, &ch) != 0 || !ours || sr != 48000 || ch != 2 ||
        frames != (size_t)NFRAMES * 384u) {
        fprintf(stderr, "falt: bitrate z tabeli\n");
        free(ours);
        free(listed);
        free(freeb);
        return -1;
    }
    if (sauti_mp3_decode_layer1(freeb, nfree, &ff, &fframes, &fsr, &fch) != 0 || !ff || fframes != frames || fsr != sr ||
        fch != ch || memcmp(ff, ours, frames * 2u * sizeof(float)) != 0) {
        fprintf(stderr, "falt: free format różni się\n");
        free(ff);
        free(ours);
        free(listed);
        free(freeb);
        return -1;
    }
    snprintf(mp1, sizeof mp1, "%s/falt.mp1", dir);
    snprintf(ref, sizeof ref, "%s/falt.f32", dir);
    if (save_file(mp1, listed, nlist) != 0) {
        free(ff);
        free(ours);
        free(listed);
        free(freeb);
        return -1;
    }
    snprintf(cmd, sizeof cmd, "ffmpeg -hide_banner -nostdin -loglevel error -y -f mp3 -c:a mp1float -i '%s' -f f32le '%s'", mp1, ref);
    if (run(cmd) != 0) {
        free(ff);
        free(ours);
        free(listed);
        free(freeb);
        return -1;
    }
    theirs = read_f32(ref, &nref);
    if (!theirs || nref != frames * 2u) {
        fprintf(stderr, "falt: wzorzec\n");
        free(theirs);
        free(ff);
        free(ours);
        free(listed);
        free(freeb);
        return -1;
    }
    d = max_abs(ours, theirs, nref);
    printf("  falt: padding naprzemiennie, max abs %.3e\n", d);
    if (d > 2e-4 || check_stream("falt", listed, nlist, ours, frames, ch) != 0 ||
        check_stream("falt-free", freeb, nfree, ff, frames, ch) != 0 || other_layers_reject("falt-free", freeb, nfree) != 0) {
        fprintf(stderr, "falt: powyżej progu albo strumień\n");
        free(theirs);
        free(ff);
        free(ours);
        free(listed);
        free(freeb);
        return -1;
    }
    free(theirs);
    free(ff);
    free(ours);
    free(listed);
    free(freeb);
    return 0;
}

static void put_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint8_t *append_bytes(const uint8_t *a, size_t na, const uint8_t *b, size_t nb, size_t *nout) {
    uint8_t *p = (uint8_t *)malloc(na + nb);
    if (!p) return NULL;
    memcpy(p, a, na);
    if (nb) memcpy(p + na, b, nb);
    *nout = na + nb;
    return p;
}

static int pcm_matches_layer1(const char *name, const uint8_t *b, size_t n, const float *ref, size_t frames, int rate, int ch) {
    float *pcm = NULL;
    size_t got = 0;
    int sr = 0, och = 0;
    if (sauti_mp3_decode_layer1(b, n, &pcm, &got, &sr, &och) != 0 || !pcm || got != frames || sr != rate || och != ch ||
        memcmp(pcm, ref, frames * (size_t)ch * sizeof(float)) != 0 || check_stream(name, b, n, pcm, got, och) != 0) {
        fprintf(stderr, "%s: znacznik zmienił PCM\n", name);
        free(pcm);
        return -1;
    }
    free(pcm);
    return 0;
}

/* Cztery ciche ramki MPEG-1, 48 kHz, mono, 32 kb/s. Ramka na początku APEv2 nie wchodzi do PCM. */
static int trailing_tags(void) {
    enum { FB = 32, NFR = 4, SPF = 384 };
    const uint8_t hdr[4] = {0xFF, 0xFF, 0x14, 0xC0};
    uint8_t *plain, *tagged, *mid;
    uint8_t extra[FB + 32], id3[128];
    float *ref = NULL, *pcm = NULL;
    size_t nplain, ntag = 0, frames = 0, got = 0;
    int sr = 0, ch = 0, i;
    plain = (uint8_t *)calloc((size_t)FB * NFR, 1u);
    if (!plain) return -1;
    nplain = (size_t)FB * NFR;
    for (i = 0; i < NFR; i++) memcpy(plain + (size_t)i * FB, hdr, 4);
    if (sauti_mp3_decode_layer1(plain, nplain, &ref, &frames, &sr, &ch) != 0 || !ref || frames != (size_t)NFR * SPF ||
        sr != 48000 || ch != 1) {
        fprintf(stderr, "znaczniki: ciche ramki Layer I\n");
        free(ref);
        free(plain);
        return -1;
    }
    memset(id3, 0, sizeof id3);
    memcpy(id3, "TAG", 3);
    memcpy(id3 + 3, plain, FB);
    tagged = append_bytes(plain, nplain, id3, sizeof id3, &ntag);
    if (!tagged || pcm_matches_layer1("id3v1", tagged, ntag, ref, frames, sr, ch) != 0) {
        free(tagged);
        free(ref);
        free(plain);
        return -1;
    }
    free(tagged);
    memcpy(extra, plain, FB);
    memset(extra + FB, 0, 32);
    memcpy(extra + FB, "APETAGEX", 8);
    put_le32(extra + FB + 8, 2000u);
    put_le32(extra + FB + 12, (uint32_t)FB + 32u);
    put_le32(extra + FB + 16, 1u);
    tagged = append_bytes(plain, nplain, extra, sizeof extra, &ntag);
    if (!tagged || pcm_matches_layer1("ape", tagged, ntag, ref, frames, sr, ch) != 0) {
        free(tagged);
        free(ref);
        free(plain);
        return -1;
    }
    free(tagged);
    mid = append_bytes(plain, nplain, plain, FB, &ntag);
    tagged = mid ? append_bytes(mid, ntag, id3, sizeof id3, &ntag) : NULL;
    free(mid);
    if (!tagged || sauti_mp3_decode_layer1(tagged, ntag, &pcm, &got, &sr, &ch) != 0 || !pcm || got != frames + SPF ||
        memcmp(pcm, ref, frames * sizeof(float)) != 0 || check_stream("przed-tag", tagged, ntag, pcm, got, ch) != 0) {
        fprintf(stderr, "znaczniki: ramka przed TAG (Layer I)\n");
        free(pcm);
        free(tagged);
        free(ref);
        free(plain);
        return -1;
    }
    free(pcm);
    free(tagged);
    free(ref);
    free(plain);
    printf("  znaczniki końcowe: PCM bez zmian\n");
    return 0;
}

static void stamp_l1(uint8_t *p, int fb, int nframes, int emph) {
    int fr;
    for (fr = 0; fr < nframes; fr++) {
        uint8_t *h = p + (size_t)fr * (size_t)fb;
        h[3] = (uint8_t)((h[3] & 0xFCu) | (emph & 3));
    }
}

/* Ten sam filtr co dekoder: stan w double, próbka zapisana jako float. */
static void ref_emph(float *pcm, size_t frames, int ch, int sr, int mode) {
    double tz, tp, g, k, a0, b0, b1, a1;
    int c;
    if (mode == 1) {
        tz = 15e-6;
        tp = 50e-6;
        g = 1.0;
    } else {
        double w0 = 3000.0;
        tp = 1.0 / w0;
        tz = 1.0 / (w0 * sqrt(75.0));
        g = sqrt(75.0);
    }
    k = 2.0 * (double)sr;
    a0 = 1.0 + tp * k;
    b0 = g * (1.0 + tz * k) / a0;
    b1 = g * (1.0 - tz * k) / a0;
    a1 = (1.0 - tp * k) / a0;
    for (c = 0; c < ch; c++) {
        double x1 = 0.0, y1 = 0.0;
        size_t i;
        for (i = 0; i < frames; i++) {
            double x = (double)pcm[i * (size_t)ch + (size_t)c];
            double y = b0 * x + b1 * x1 - a1 * y1;
            pcm[i * (size_t)ch + (size_t)c] = (float)y;
            x1 = x;
            y1 = y;
        }
    }
}

static int emph_one_l1(const struct Cfg *c, int mode) {
    uint8_t *bytes = NULL, *copy = NULL;
    float *plain = NULL, *filt = NULL, *expect = NULL;
    size_t nbyte = 0, frames = 0, fframes = 0, samples;
    int sr = 0, ch = 0, salt, built = 0, fsr = 0, fch = 0;
    int chs = channels_of(c->mode);
    double d, moved;
    for (salt = 1; salt <= 80; salt++) {
        int st = build_file(c, salt, 0, &bytes, &nbyte);
        if (st == 1) continue;
        if (st != 0) return -1;
        built = 1;
        break;
    }
    if (!built) return -1;
    if (sauti_mp3_decode_layer1(bytes, nbyte, &plain, &frames, &sr, &ch) != 0 || !plain || sr != c->rate || ch != chs ||
        frames != (size_t)NFRAMES * 384u || peak_abs(plain, frames * (size_t)chs) < 1e-3) {
        fprintf(stderr, "%s: odczyt emphasis 0\n", c->name);
        free(plain);
        free(bytes);
        return -1;
    }
    samples = frames * (size_t)chs;
    copy = (uint8_t *)malloc(nbyte);
    expect = (float *)malloc(samples * sizeof(float));
    if (!copy || !expect) {
        free(expect);
        free(copy);
        free(plain);
        free(bytes);
        return -1;
    }
    memcpy(copy, bytes, nbyte);
    stamp_l1(copy, c->expect_fb, NFRAMES, mode);
    if (sauti_mp3_decode_layer1(copy, nbyte, &filt, &fframes, &fsr, &fch) != 0 || !filt || fframes != frames || fch != ch) {
        fprintf(stderr, "%s: odczyt emphasis %d\n", c->name, mode);
        free(filt);
        free(expect);
        free(copy);
        free(plain);
        free(bytes);
        return -1;
    }
    memcpy(expect, plain, samples * sizeof(float));
    ref_emph(expect, frames, ch, sr, mode);
    d = max_abs(filt, expect, samples);
    moved = max_abs(filt, plain, samples);
    printf("  deemfaza %s emphasis %d  max|d| %.3e  zmiana %.3e\n", c->name, mode, d, moved);
    if (!(d < 1e-5) || !(moved > 1e-3) || check_stream(c->name, copy, nbyte, filt, frames, ch) != 0) {
        fprintf(stderr, "%s: filtr emphasis %d\n", c->name, mode);
        free(filt);
        free(expect);
        free(copy);
        free(plain);
        free(bytes);
        return -1;
    }
    free(filt);
    free(expect);
    free(copy);
    free(plain);
    free(bytes);
    return 0;
}

static int emphasis_layer1(void) {
    struct Cfg c44 = {"e44", 0, 44100, 0, 0, 0, 384, 12, 0, 0, 0, 416};
    struct Cfg c8 = {"e8", 2, 8000, 2, 3, 0, 160, 10, 0, 0, 0, 960};
    uint8_t *bytes = NULL, *copy = NULL;
    float *plain = NULL, *same = NULL;
    size_t nbyte = 0, frames = 0, sframes = 0;
    int sr = 0, ch = 0, salt, built = 0, ssr = 0, sch = 0;
    if (emph_one_l1(&c44, 1) != 0 || emph_one_l1(&c44, 3) != 0 || emph_one_l1(&c8, 1) != 0 || emph_one_l1(&c8, 3) != 0)
        return -1;
    for (salt = 1; salt <= 80; salt++) {
        int st = build_file(&c44, salt, 0, &bytes, &nbyte);
        if (st == 1) continue;
        if (st != 0) return -1;
        built = 1;
        break;
    }
    if (!built) return -1;
    if (sauti_mp3_decode_layer1(bytes, nbyte, &plain, &frames, &sr, &ch) != 0 || !plain) {
        free(plain);
        free(bytes);
        return -1;
    }
    copy = (uint8_t *)malloc(nbyte);
    if (!copy) {
        free(plain);
        free(bytes);
        return -1;
    }
    memcpy(copy, bytes, nbyte);
    stamp_l1(copy, c44.expect_fb, NFRAMES, 2);
    if (sauti_mp3_decode_layer1(copy, nbyte, &same, &sframes, &ssr, &sch) != 0 || !same || sframes != frames ||
        memcmp(same, plain, frames * (size_t)ch * sizeof(float)) != 0) {
        fprintf(stderr, "e44: emphasis 2 ruszyło próbki\n");
        free(same);
        free(copy);
        free(plain);
        free(bytes);
        return -1;
    }
    free(same);
    free(copy);
    free(plain);
    free(bytes);
    return 0;
}

int main(void) {
    static const struct Cfg cfgs[] = {
        {"m48", 0, 48000, 1, 3, 0, 384, 12, 0, 0, 1, 384},
        {"s44", 0, 44100, 0, 0, 0, 384, 12, 0, 0, 0, 416},
        {"d48", 0, 48000, 1, 2, 0, 384, 12, 0, 0, 0, 384},
        {"j48b4", 0, 48000, 1, 1, 0, 384, 12, 0, 0, 0, 384},
        {"j44b8", 0, 44100, 0, 1, 1, 384, 12, 0, 0, 0, 416},
        {"j48b12", 0, 48000, 1, 1, 2, 384, 12, 0, 0, 0, 384},
        {"j32b16", 0, 32000, 2, 1, 3, 320, 10, 0, 0, 0, 480},
        {"l22", 1, 22050, 0, 3, 0, 256, 14, 0, 0, 0, 556},
        {"l16s", 1, 16000, 2, 0, 0, 128, 8, 0, 0, 0, 384},
        {"l24", 1, 24000, 1, 3, 0, 192, 12, 0, 0, 0, 384},
        {"l22j", 1, 22050, 0, 1, 1, 256, 14, 0, 0, 0, 556},
        {"pad", 0, 44100, 0, 3, 0, 128, 4, 1, 0, 0, 140},
        {"c48", 0, 48000, 1, 3, 0, 384, 12, 0, 1, 0, 384},
        {"c44s", 0, 44100, 0, 0, 0, 384, 12, 0, 1, 0, 416},
        {"c32j", 0, 32000, 2, 1, 3, 320, 10, 0, 1, 0, 480},
        {"c16", 1, 16000, 2, 3, 0, 128, 8, 0, 1, 0, 384},
        {"m11", 2, 11025, 0, 3, 0, 128, 8, 0, 0, 0, 556},
        {"s8", 2, 8000, 2, 0, 0, 160, 10, 0, 0, 0, 960},
        {"j12", 2, 12000, 1, 1, 2, 192, 12, 0, 0, 0, 768},
        {"c11", 2, 11025, 0, 3, 0, 96, 6, 0, 1, 0, 416},
        {"p8", 2, 8000, 2, 3, 0, 64, 4, 1, 0, 0, 388},
    };
    const char *dir = "/tmp/sauti-mp1-layer1";
    size_t i;
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "mkdir\n");
        return 1;
    }
    if (trailing_tags() != 0) return 1;
    if (emphasis_layer1() != 0) return 1;
    for (i = 0; i < sizeof cfgs / sizeof cfgs[0]; i++) {
        if (one_cfg(dir, &cfgs[i]) != 0) g_fail = 1;
    }
    if (reject_cases() != 0) g_fail = 1;
    if (free_ceilings() != 0) g_fail = 1;
    if (free_alternating(dir) != 0) g_fail = 1;
    if (g_fail) {
        fprintf(stderr, "mp1 layer1: FAIL\n");
        return 1;
    }
    printf("mp1 layer1: PASS\n");
    return 0;
}
