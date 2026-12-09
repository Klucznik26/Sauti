/* Layer II MPEG-1 i MPEG-2: własny dekoder kontra ffmpeg mp2float.
   ffmpeg mp2 koduje pliki bez CRC i bez joint stereo. libtwolame dokłada CRC-16
   albo joint stereo (granica z mode_extension). Sonda i odtwarzacz zostają przy Layer III. */
#include "sauti_mp3.h"

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>

static int g_fail;

static int run(const char *cmd) {
    int st = system(cmd);
    if (st == -1 || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        fprintf(stderr, "polecenie nie powiodło się (%d): %s\n", st, cmd);
        return -1;
    }
    return 0;
}

static int write_pcm(const char *path, int rate, int ch, int n) {
    FILE *f = fopen(path, "wb");
    int i, c;
    if (!f) return -1;
    for (i = 0; i < n; i++) {
        for (c = 0; c < ch; c++) {
            double t = (double)i / (double)rate;
            double s = 0.35 * sin(2.0 * 3.14159265358979323846 * (440.0 + 110.0 * c) * t);
            s += 0.18 * sin(2.0 * 3.14159265358979323846 * (3500.0 + 700.0 * c) * t);
            if (i % (180 + 40 * c) == 0) s += 0.85;
            if (s > 1.0) s = 1.0;
            if (s < -1.0) s = -1.0;
            {
                int v = (int)lrint(s * 28000.0);
                int16_t s16 = (int16_t)v;
                if (fwrite(&s16, 2, 1, f) != 1) {
                    fclose(f);
                    return -1;
                }
            }
        }
    }
    fclose(f);
    return 0;
}

/* Dwa kanały o rozjechanych pasmach. libtwolame wtedy stawia bound 16. */
static int write_wide(const char *path, int rate, int n) {
    FILE *f = fopen(path, "wb");
    int i, c;
    if (!f) return -1;
    for (i = 0; i < n; i++) {
        for (c = 0; c < 2; c++) {
            double t = (double)i / (double)rate;
            double s = 0.40 * sin(2.0 * 3.14159265358979323846 * (200.0 + 900.0 * c) * t);
            s += (c == 0 ? 0.30 : -0.30) * sin(2.0 * 3.14159265358979323846 * 3000.0 * t);
            if (s > 1.0) s = 1.0;
            if (s < -1.0) s = -1.0;
            {
                int v = (int)lrint(s * 28000.0);
                int16_t s16 = (int16_t)v;
                if (fwrite(&s16, 2, 1, f) != 1) {
                    fclose(f);
                    return -1;
                }
            }
        }
    }
    fclose(f);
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

static int load_file(const char *path, uint8_t **out, size_t *n) {
    FILE *f = fopen(path, "rb");
    long sz;
    uint8_t *p;
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -1;
    }
    sz = ftell(f);
    if (sz < 0) {
        fclose(f);
        return -1;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    p = (uint8_t *)malloc((size_t)sz + 1u);
    if (!p) {
        fclose(f);
        return -1;
    }
    if (sz && fread(p, 1, (size_t)sz, f) != (size_t)sz) {
        free(p);
        fclose(f);
        return -1;
    }
    fclose(f);
    *out = p;
    *n = (size_t)sz;
    return 0;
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

static int one_cfg(const char *dir, const char *name, int rate, int ch, int bps) {
    char pcm[512], mp2[512], ref[512], cmd[1200];
    uint8_t *bytes = NULL;
    float *ours = NULL, *theirs = NULL, *rejected = (float *)0x1;
    size_t nbyte = 0, nref = 0, frames = 0, rf = 3;
    int sr = 0, och = 0, rsr = 9, rch = 9, rc, n;
    double d;
    n = rate * 4 / 10;
    if (n < 1152 * 8) n = 1152 * 8;
    snprintf(pcm, sizeof pcm, "%s/%s.pcm", dir, name);
    snprintf(mp2, sizeof mp2, "%s/%s.mp2", dir, name);
    snprintf(ref, sizeof ref, "%s/%s.f32", dir, name);
    if (write_pcm(pcm, rate, ch, n) != 0) {
        fprintf(stderr, "%s: zapis pcm\n", name);
        return -1;
    }
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -f s16le -ar %d -ac %d -i '%s' "
             "-c:a mp2 -b:a %d -id3v2_version 0 -write_id3v1 0 '%s'",
             rate, ch, pcm, bps, mp2);
    if (run(cmd) != 0) return -1;
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -c:a mp2float -i '%s' -f f32le '%s'",
             mp2, ref);
    if (run(cmd) != 0) return -1;
    if (load_file(mp2, &bytes, &nbyte) != 0) return -1;
    if (sauti_mp3_decode_layer3(bytes, nbyte, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
        fprintf(stderr, "%s: Layer III przyjął plik Layer II\n", name);
        free(rejected);
        free(bytes);
        return -1;
    }
    rc = sauti_mp3_decode_layer2(bytes, nbyte, &ours, &frames, &sr, &och);
    free(bytes);
    if (rc != 0 || !ours || sr != rate || och != ch) {
        fprintf(stderr, "%s: dekoder zwrócił %d sr %d ch %d\n", name, rc, sr, och);
        free(ours);
        return -1;
    }
    theirs = read_f32(ref, &nref);
    if (!theirs) {
        fprintf(stderr, "%s: brak wzorca\n", name);
        free(ours);
        return -1;
    }
    if (nref != frames * (size_t)ch) {
        fprintf(stderr, "%s: długość nasza %zu wzorzec %zu\n", name, frames * (size_t)ch, nref);
        free(ours);
        free(theirs);
        return -1;
    }
    d = max_abs(ours, theirs, nref);
    printf("%s %d Hz %d ch %d b/s  próbek %zu  max abs %.3e\n", name, rate, ch, bps, frames, d);
    if (!(d < 2e-4)) {
        fprintf(stderr, "FAIL %s\n", name);
        free(ours);
        free(theirs);
        return -1;
    }
    free(ours);
    free(theirs);
    return 0;
}

/* Długość ramki Layer II albo -1. *has_crc = 1, gdy bit ochrony jest zgaszony. */
static int l2_frame_bytes(const uint8_t *p, size_t n, int *has_crc) {
    static const int br_m1[16] = {0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 0};
    static const int br_m2[16] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
    static const int srs[2][3] = {{44100, 48000, 32000}, {22050, 24000, 16000}};
    uint32_t w;
    int id, ver, bri, sr, kbps, pad, bytes;
    if (n < 4) return -1;
    w = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    if ((w >> 21) != 0x7FFu || ((w >> 17) & 3u) != 2u) return -1;
    id = (int)((w >> 19) & 3u);
    if (id == 3) ver = 0;
    else if (id == 2) ver = 1;
    else return -1;
    bri = (int)((w >> 12) & 0xFu);
    sr = (int)((w >> 10) & 3u);
    if (bri == 0 || bri == 15 || sr > 2) return -1;
    kbps = ver ? br_m2[bri] : br_m1[bri];
    pad = (int)((w >> 9) & 1u);
    bytes = (144 * kbps * 1000) / srs[ver][sr] + pad;
    if (bytes < 4) return -1;
    if (has_crc) *has_crc = ((w >> 16) & 1u) == 0;
    return bytes;
}

static int count_l2(const uint8_t *b, size_t n) {
    size_t off = 0;
    int nfr = 0;
    while (off + 4 <= n) {
        int fb = l2_frame_bytes(b + off, n - off, NULL);
        if (fb < 6 || off + (size_t)fb > n) break;
        off += (size_t)fb;
        nfr++;
    }
    return nfr;
}

/* Odwraca jeden bit słowa CRC ramki which. which musi mieć ochronę. */
static int flip_l2_crc(uint8_t *b, size_t n, int which) {
    size_t off = 0;
    int i = 0;
    while (off + 4 <= n) {
        int crc = 0;
        int fb = l2_frame_bytes(b + off, n - off, &crc);
        if (fb < 6 || off + (size_t)fb > n) return -1;
        if (i == which) {
            if (!crc) return -1;
            b[off + 4] ^= 1u;
            return i;
        }
        off += (size_t)fb;
        i++;
    }
    return -1;
}

static int tally_joint(const uint8_t *b, size_t n, int *joint, int extc[4]) {
    size_t off = 0;
    int nfr = 0;
    *joint = 0;
    extc[0] = extc[1] = extc[2] = extc[3] = 0;
    while (off + 4 <= n) {
        uint32_t w;
        int fb = l2_frame_bytes(b + off, n - off, NULL);
        int mode, mext;
        if (fb < 6 || off + (size_t)fb > n) break;
        w = ((uint32_t)b[off] << 24) | ((uint32_t)b[off + 1] << 16) | ((uint32_t)b[off + 2] << 8) | b[off + 3];
        mode = (int)((w >> 6) & 3u);
        mext = (int)((w >> 4) & 3u);
        if (mode == 1) {
            (*joint)++;
            extc[mext]++;
        }
        off += (size_t)fb;
        nfr++;
    }
    return nfr;
}

static int one_crc(const char *dir, const char *name, int rate, int ch, int bps, const char *mode_force) {
    char pcm[512], mp2[512], ref[512], cmd[1400];
    uint8_t *bytes = NULL, *badb = NULL;
    float *ours = NULL, *theirs = NULL, *bad = NULL, *rejected = (float *)0x1;
    size_t nbyte = 0, nref = 0, frames = 0, bad_frames = 0, i;
    int sr = 0, och = 0, rc, bsr = 0, bch = 0, n, nfr, which, rsr = 9, rch = 9;
    size_t rf = 3;
    double d, dbad;
    const char *mode = mode_force ? mode_force : (ch == 1 ? "mono" : "stereo");
    n = rate * 4 / 10;
    if (n < 1152 * 8) n = 1152 * 8;
    snprintf(pcm, sizeof pcm, "%s/%s.pcm", dir, name);
    snprintf(mp2, sizeof mp2, "%s/%s.mp2", dir, name);
    snprintf(ref, sizeof ref, "%s/%s.f32", dir, name);
    if (write_pcm(pcm, rate, ch, n) != 0) return -1;
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -f s16le -ar %d -ac %d -i '%s' "
             "-c:a libtwolame -b:a %d -error_protection 1 -mode %s "
             "-id3v2_version 0 -write_id3v1 0 '%s'",
             rate, ch, pcm, bps, mode, mp2);
    if (run(cmd) != 0) return -1;
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -c:a mp2float -i '%s' -f f32le '%s'",
             mp2, ref);
    if (run(cmd) != 0) return -1;
    if (load_file(mp2, &bytes, &nbyte) != 0) return -1;
    if (sauti_mp3_decode_layer3(bytes, nbyte, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
        fprintf(stderr, "%s: Layer III przyjął plik Layer II\n", name);
        free(rejected);
        free(bytes);
        return -1;
    }
    rc = sauti_mp3_decode_layer2(bytes, nbyte, &ours, &frames, &sr, &och);
    if (rc != 0 || !ours || sr != rate || och != ch) {
        fprintf(stderr, "%s: dekoder zwrócił %d sr %d ch %d\n", name, rc, sr, och);
        free(ours);
        free(bytes);
        return -1;
    }
    theirs = read_f32(ref, &nref);
    if (!theirs || nref != frames * (size_t)ch) {
        fprintf(stderr, "%s: długość nasza %zu wzorzec %zu\n", name, frames * (size_t)ch, nref);
        free(ours);
        free(theirs);
        free(bytes);
        return -1;
    }
    d = max_abs(ours, theirs, nref);
    printf("%s %d Hz %d ch %d b/s CRC  próbek %zu  max abs %.3e\n", name, rate, ch, bps, frames, d);
    if (!(d < 2e-4)) {
        fprintf(stderr, "FAIL %s\n", name);
        free(ours);
        free(theirs);
        free(bytes);
        return -1;
    }
    if (mode_force && strcmp(mode_force, "joint_stereo") == 0) {
        int joint = 0, extc[4];
        tally_joint(bytes, nbyte, &joint, extc);
        printf("%s: joint %d  ext %d/%d/%d/%d\n", name, joint, extc[0], extc[1], extc[2], extc[3]);
        if (joint < 1) {
            fprintf(stderr, "%s: enkoder nie dał joint stereo\n", name);
            free(ours);
            free(theirs);
            free(bytes);
            return -1;
        }
    }
    nfr = count_l2(bytes, nbyte);
    which = nfr / 2;
    if (which < 2) which = 2;
    if (which >= nfr - 1) which = nfr - 2;
    badb = (uint8_t *)malloc(nbyte);
    if (!badb || which < 2) {
        fprintf(stderr, "%s: brak ramki CRC do zepsucia (ramek %d)\n", name, nfr);
        free(badb);
        free(ours);
        free(theirs);
        free(bytes);
        return -1;
    }
    memcpy(badb, bytes, nbyte);
    if (flip_l2_crc(badb, nbyte, which) != which) {
        fprintf(stderr, "%s: brak ramki CRC do zepsucia (ramek %d)\n", name, nfr);
        free(badb);
        free(ours);
        free(theirs);
        free(bytes);
        return -1;
    }
    rc = sauti_mp3_decode_layer2(badb, nbyte, &bad, &bad_frames, &bsr, &bch);
    if (rc != 0 || !bad || bad_frames != frames || bsr != sr || bch != och) {
        fprintf(stderr, "%s: zła CRC zmieniła długość albo odrzuciła plik (%d, %zu)\n", name, rc, bad_frames);
        free(bad);
        free(badb);
        free(ours);
        free(theirs);
        free(bytes);
        return -1;
    }
    for (i = 0; i < nref; i++) {
        if (!isfinite((double)bad[i])) {
            fprintf(stderr, "%s: próbka %zu nie jest skończona\n", name, i);
            free(bad);
            free(badb);
            free(ours);
            free(theirs);
            free(bytes);
            return -1;
        }
    }
    dbad = max_abs(ours, bad, nref);
    printf("%s: bit CRC ramki %d zmienia PCM (max abs %.3e), długość %zu\n", name, which, dbad, bad_frames);
    if (!(dbad > 0.0)) {
        fprintf(stderr, "%s: zła CRC nie zmieniła PCM\n", name);
        free(bad);
        free(badb);
        free(ours);
        free(theirs);
        free(bytes);
        return -1;
    }
    free(bad);
    free(badb);
    free(ours);
    free(theirs);
    free(bytes);
    return 0;
}

/* Demuxer mp3 chce dwóch kolejnych nagłówków o tym samym mode (maska
   zostawia bitrate i mode_extension, mode musi się zgadzać). Inaczej
   pierwsza ramka znika tylko u ffmpeg i filtr startuje z innego stanu.
   Ścinamy takie prowadzące ramki, zanim oba dekodery zobaczą plik. */
static int drop_leading_mode_change(const char *path) {
    uint8_t *b = NULL;
    size_t n = 0, off = 0, prev_off = 0;
    int prev_mode = -1;
    FILE *f;
    if (load_file(path, &b, &n) != 0) return -1;
    while (off + 4 <= n) {
        uint32_t w;
        int fb = l2_frame_bytes(b + off, n - off, NULL);
        int mode;
        if (fb < 6 || off + (size_t)fb > n) break;
        w = ((uint32_t)b[off] << 24) | ((uint32_t)b[off + 1] << 16) | ((uint32_t)b[off + 2] << 8) | b[off + 3];
        mode = (int)((w >> 6) & 3u);
        if (prev_mode >= 0 && mode == prev_mode) {
            if (prev_off == 0) {
                free(b);
                return 0;
            }
            f = fopen(path, "wb");
            if (!f || fwrite(b + prev_off, 1, n - prev_off, f) != n - prev_off) {
                if (f) fclose(f);
                free(b);
                return -1;
            }
            fclose(f);
            free(b);
            return 0;
        }
        prev_mode = mode;
        prev_off = off;
        off += (size_t)fb;
    }
    free(b);
    return -1;
}
static int one_joint(const char *dir, const char *name, int rate, int bps, int wide, int need_ext) {
    char pcm[512], mp2[512], ref[512], cmd[1400];
    uint8_t *bytes = NULL;
    float *ours = NULL, *theirs = NULL, *rejected = (float *)0x1;
    size_t nbyte = 0, nref = 0, frames = 0, rf = 3;
    int sr = 0, och = 0, rc, n, rsr = 9, rch = 9, joint = 0, extc[4];
    double d;
    n = rate * 4 / 10;
    if (n < 1152 * 8) n = 1152 * 8;
    snprintf(pcm, sizeof pcm, "%s/%s.pcm", dir, name);
    snprintf(mp2, sizeof mp2, "%s/%s.mp2", dir, name);
    snprintf(ref, sizeof ref, "%s/%s.f32", dir, name);
    if ((wide ? write_wide(pcm, rate, n) : write_pcm(pcm, rate, 2, n)) != 0) return -1;
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -f s16le -ar %d -ac 2 -i '%s' "
             "-c:a libtwolame -b:a %d -mode joint_stereo -error_protection 0 "
             "-id3v2_version 0 -write_id3v1 0 '%s'",
             rate, pcm, bps, mp2);
    if (run(cmd) != 0) return -1;
    if (drop_leading_mode_change(mp2) != 0) {
        fprintf(stderr, "%s: brak dwóch kolejnych ramek o tym samym mode\n", name);
        return -1;
    }
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -c:a mp2float -i '%s' -f f32le '%s'",
             mp2, ref);
    if (run(cmd) != 0) return -1;
    if (load_file(mp2, &bytes, &nbyte) != 0) return -1;
    if (sauti_mp3_decode_layer3(bytes, nbyte, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
        fprintf(stderr, "%s: Layer III przyjął plik Layer II\n", name);
        free(rejected);
        free(bytes);
        return -1;
    }
    rc = sauti_mp3_decode_layer2(bytes, nbyte, &ours, &frames, &sr, &och);
    if (rc != 0 || !ours || sr != rate || och != 2) {
        fprintf(stderr, "%s: dekoder zwrócił %d sr %d ch %d\n", name, rc, sr, och);
        free(ours);
        free(bytes);
        return -1;
    }
    theirs = read_f32(ref, &nref);
    if (!theirs || nref != frames * 2u) {
        fprintf(stderr, "%s: długość nasza %zu wzorzec %zu\n", name, frames * 2u, nref);
        free(ours);
        free(theirs);
        free(bytes);
        return -1;
    }
    d = max_abs(ours, theirs, nref);
    tally_joint(bytes, nbyte, &joint, extc);
    printf("%s %d Hz 2 ch %d b/s joint  próbek %zu  max abs %.3e  joint %d  ext %d/%d/%d/%d\n",
           name, rate, bps, frames, d, joint, extc[0], extc[1], extc[2], extc[3]);
    if (!(d < 2e-4) || joint < 1 || (need_ext >= 0 && extc[need_ext] < 1)) {
        fprintf(stderr, "FAIL %s\n", name);
        free(ours);
        free(theirs);
        free(bytes);
        return -1;
    }
    free(ours);
    free(theirs);
    free(bytes);
    return 0;
}

/* Cztery ramki MPEG-2.5 Layer II w odstępie jak dla 22,05 kHz / 64 kb/s.
   Przyjęcie wersji 2.5 albo pomylenie jej z MPEG-2 dałoby ciszę zamiast -1. */
static int reject_mpeg25(void) {
    enum { FL = 417, NF = 4 };
    uint8_t buf[FL * NF];
    float *pcm = (float *)0x1;
    size_t frames = 3;
    int sr = 9, ch = 9, i;
    memset(buf, 0, sizeof buf);
    for (i = 0; i < NF; i++) {
        buf[i * FL + 0] = 0xFF;
        buf[i * FL + 1] = 0xE5;
        buf[i * FL + 2] = 0x80;
        buf[i * FL + 3] = 0xC0;
    }
    if (sauti_mp3_decode_layer2(buf, sizeof buf, &pcm, &frames, &sr, &ch) != -1 || pcm != NULL) {
        fprintf(stderr, "MPEG-2.5 Layer II nie został odrzucony\n");
        free(pcm);
        return -1;
    }
    return 0;
}

int main(void) {
    const char *dir = "/tmp/sauti-mp2-layer2";
    uint8_t junk[64];
    float *pcm = (float *)0x1;
    size_t frames = 3;
    int sr = 9, ch = 9;
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) return 1;
    memset(junk, 0, sizeof junk);
    junk[0] = 0xFF;
    junk[1] = 0xFB;
    junk[2] = 0x90;
    junk[3] = 0x00;
    if (sauti_mp3_decode_layer2(junk, sizeof junk, &pcm, &frames, &sr, &ch) != -1 || pcm != NULL) {
        fprintf(stderr, "nagłówek Layer III nie został odrzucony\n");
        free(pcm);
        return 1;
    }
    if (one_cfg(dir, "a48m64", 48000, 1, 64000) != 0) g_fail = 1;
    if (one_cfg(dir, "a48m128", 48000, 1, 128000) != 0) g_fail = 1;
    if (one_cfg(dir, "a48m32", 48000, 1, 32000) != 0) g_fail = 1;
    if (one_cfg(dir, "a48s128", 48000, 2, 128000) != 0) g_fail = 1;
    if (one_cfg(dir, "a48s192", 48000, 2, 192000) != 0) g_fail = 1;
    if (one_cfg(dir, "a48s384", 48000, 2, 384000) != 0) g_fail = 1;
    if (one_cfg(dir, "a48s64", 48000, 2, 64000) != 0) g_fail = 1;
    if (one_cfg(dir, "a44s128", 44100, 2, 128000) != 0) g_fail = 1;
    if (one_cfg(dir, "a44s192", 44100, 2, 192000) != 0) g_fail = 1;
    if (one_cfg(dir, "a44m96", 44100, 1, 96000) != 0) g_fail = 1;
    if (one_cfg(dir, "a44m32", 44100, 1, 32000) != 0) g_fail = 1;
    if (one_cfg(dir, "a32s160", 32000, 2, 160000) != 0) g_fail = 1;
    if (one_cfg(dir, "a32m64", 32000, 1, 64000) != 0) g_fail = 1;
    if (one_cfg(dir, "a32m32", 32000, 1, 32000) != 0) g_fail = 1;
    if (one_cfg(dir, "a32m48", 32000, 1, 48000) != 0) g_fail = 1;
    if (one_cfg(dir, "a32s96", 32000, 2, 96000) != 0) g_fail = 1;
    if (one_cfg(dir, "a32s192", 32000, 2, 192000) != 0) g_fail = 1;
    if (one_cfg(dir, "l22m64", 22050, 1, 64000) != 0) g_fail = 1;
    if (one_cfg(dir, "l22s80", 22050, 2, 80000) != 0) g_fail = 1;
    if (one_cfg(dir, "l24m32", 24000, 1, 32000) != 0) g_fail = 1;
    if (one_cfg(dir, "l16s48", 16000, 2, 48000) != 0) g_fail = 1;
    if (one_cfg(dir, "l16m16", 16000, 1, 16000) != 0) g_fail = 1;
    if (one_crc(dir, "p44m128", 44100, 1, 128000, NULL) != 0) g_fail = 1;
    if (one_crc(dir, "p44s192", 44100, 2, 192000, NULL) != 0) g_fail = 1;
    if (one_crc(dir, "p22m64", 22050, 1, 64000, NULL) != 0) g_fail = 1;
    if (one_crc(dir, "p16s48", 16000, 2, 48000, NULL) != 0) g_fail = 1;
    if (one_crc(dir, "p44js128", 44100, 2, 128000, "joint_stereo") != 0) g_fail = 1;
    if (one_joint(dir, "j44s128", 44100, 128000, 0, 0) != 0) g_fail = 1;
    if (one_joint(dir, "j44s192", 44100, 192000, 0, 2) != 0) g_fail = 1;
    if (one_joint(dir, "j32s96", 32000, 96000, 0, 1) != 0) g_fail = 1;
    if (one_joint(dir, "j48s64", 48000, 64000, 0, 0) != 0) g_fail = 1;
    if (one_joint(dir, "j22s80", 22050, 80000, 0, 0) != 0) g_fail = 1;
    if (one_joint(dir, "j24s96", 24000, 96000, 0, 1) != 0) g_fail = 1;
    if (one_joint(dir, "j32w160", 32000, 160000, 1, 3) != 0) g_fail = 1;
    if (reject_mpeg25() != 0) g_fail = 1;
    if (g_fail) {
        fprintf(stderr, "mp2 layer2: FAIL\n");
        return 1;
    }
    printf("mp2 layer2: PASS\n");
    return 0;
}
