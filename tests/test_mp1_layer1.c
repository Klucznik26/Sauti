/* Layer I MPEG-1 i MPEG-2: własny dekoder kontra ffmpeg mp1float.
   Na tej maszynie nie ma kodera warstwy I, więc ramki składa ten test.
   Sonda i odtwarzacz zostają przy Layer III. */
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

static int kbps_of(int mpeg2, int bri) {
    static const int m1[15] = {0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448};
    static const int m2[15] = {0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256};
    if (bri < 1 || bri > 14) return -1;
    return mpeg2 ? m2[bri] : m1[bri];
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

static int put_header(uint8_t *p, int mpeg2, int crc, int bri, int sri, int pad, int mode, int ext) {
    uint32_t w = (0x7FFu << 21) | ((uint32_t)(mpeg2 ? 2 : 3) << 19) | (3u << 17);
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

static int write_frame(uint8_t *dst, int fb, const int nbit[2][32], int chs, int bound, int mpeg2, int crc, int bri,
                       int sri, int pad, int mode, int ext, int fr, int salt) {
    Bw b;
    int sb, ch, s;
    memset(dst, 0, (size_t)fb);
    put_header(dst, mpeg2, crc, bri, sri, pad, mode, ext);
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
    int mpeg2;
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
    if (fb != c->expect_fb || kbps_of(c->mpeg2, c->bri) != c->kbps) return -1;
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
        if (write_frame(buf + origin + (size_t)fr * (size_t)fb, fb, nbit, chs, bound, c->mpeg2, c->crc, c->bri, c->sri,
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
    m25[1] = 0xE7;
    m25[2] = 0x90;
    m25[3] = 0xC0;
    if (expect_reject("MPEG-2.5", m25, sizeof m25) != 0) return -1;
    memset(freeb, 0, sizeof freeb);
    freeb[0] = 0xFF;
    freeb[1] = 0xFF;
    freeb[2] = 0x00;
    freeb[3] = 0xC4;
    if (expect_reject("free format", freeb, sizeof freeb) != 0) return -1;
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
    printf("  odrzucenia: layer II, layer III, MPEG-2.5, free format, alokacja 15\n");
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
    };
    const char *dir = "/tmp/sauti-mp1-layer1";
    size_t i;
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "mkdir\n");
        return 1;
    }
    for (i = 0; i < sizeof cfgs / sizeof cfgs[0]; i++) {
        if (one_cfg(dir, &cfgs[i]) != 0) g_fail = 1;
    }
    if (reject_cases() != 0) g_fail = 1;
    if (g_fail) {
        fprintf(stderr, "mp1 layer1: FAIL\n");
        return 1;
    }
    printf("mp1 layer1: PASS\n");
    return 0;
}
