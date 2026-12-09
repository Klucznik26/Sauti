/* Layer II MPEG-1, MPEG-2 i MPEG-2.5: własny dekoder kontra ffmpeg mp2float.
   ffmpeg mp2 koduje pliki bez CRC i bez joint stereo. libtwolame dokłada CRC-16,
   joint stereo (granica z mode_extension) albo dual channel. MPEG-2.5 składa
   ten test.
   Strumień ma dać ten sam PCM co odczyt jednorazowy. Free format to ta sama
   ramka z bitrate_index 0, gdy bitrate z listy leży na tej samej tablicy:
   B.2a przy 48 kHz od 56 kb/s na kanał, B.2b przy 44,1 i 32 kHz od 96 kb/s
   na kanał, B.1 w MPEG-2 i 2.5. mp2float free format nie otwiera.
   Deemfaza: ton z mp2, emphasis ustawione w teście, stosunek RMS do modułu
   transmitancji dwuliniowej.
   Wielokanałowy MPEG-1: złożone ramki 13818-3, bez kodera. Procedura 3
   z zerowym rozszerzeniem ma być bit w bit ze stereo. */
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

static int check_free_l2(const char *name, const uint8_t *bytes, size_t nbyte, const float *ours, size_t frames, int ch);

/* Niższy bitrate z listy idzie przez B.2c albo B.2d. Free format ich nie używa,
   więc wyzerowanie indeksu nie jest tą samą ramką. */
static int l2_free_same_table(int rate, int ch, int bps) {
    int per;
    if (ch <= 0) return 0;
    if (rate < 32000) return 1;
    per = bps / ch;
    if (rate == 48000) return per >= 56000;
    if (rate == 44100 || rate == 32000) return per >= 96000;
    return 0;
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
    if (rc != 0 || !ours || sr != rate || och != ch) {
        fprintf(stderr, "%s: dekoder zwrócił %d sr %d ch %d\n", name, rc, sr, och);
        free(ours);
        free(bytes);
        return -1;
    }
    theirs = read_f32(ref, &nref);
    if (!theirs) {
        fprintf(stderr, "%s: brak wzorca\n", name);
        free(ours);
        free(bytes);
        return -1;
    }
    if (nref != frames * (size_t)ch) {
        fprintf(stderr, "%s: długość nasza %zu wzorzec %zu\n", name, frames * (size_t)ch, nref);
        free(ours);
        free(theirs);
        free(bytes);
        return -1;
    }
    d = max_abs(ours, theirs, nref);
    printf("%s %d Hz %d ch %d b/s  próbek %zu  max abs %.3e\n", name, rate, ch, bps, frames, d);
    if (!(d < 2e-4)) {
        fprintf(stderr, "FAIL %s\n", name);
        free(ours);
        free(theirs);
        free(bytes);
        return -1;
    }
    if (check_stream(name, bytes, nbyte, ours, frames, och) != 0) {
        free(ours);
        free(theirs);
        free(bytes);
        return -1;
    }
    if (l2_free_same_table(rate, ch, bps) && check_free_l2(name, bytes, nbyte, ours, frames, och) != 0) {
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

/* Zeruje bitrate_index, idąc długością policzoną jeszcze ze starego nagłówka. */
static int force_free_l2(uint8_t *b, size_t n) {
    size_t off = 0;
    int nfr = 0;
    while (off + 4 <= n) {
        int fb = l2_frame_bytes(b + off, n - off, NULL);
        if (fb < 4 || off + (size_t)fb > n) break;
        b[off + 2] = (uint8_t)(b[off + 2] & 0x0Fu);
        off += (size_t)fb;
        nfr++;
    }
    return nfr > 1 ? 0 : -1;
}

static int check_free_l2(const char *name, const uint8_t *bytes, size_t nbyte, const float *ours, size_t frames, int ch) {
    uint8_t *copy;
    float *pcm = NULL, *rejected;
    size_t nfr = 0, rf = 3;
    int sr = 0, och = 0, rsr = 9, rch = 9, rc;
    copy = (uint8_t *)malloc(nbyte);
    if (!copy) return -1;
    memcpy(copy, bytes, nbyte);
    if (force_free_l2(copy, nbyte) != 0) {
        fprintf(stderr, "%s: free format nie znalazł dwóch ramek\n", name);
        free(copy);
        return -1;
    }
    rc = sauti_mp3_decode_layer2(copy, nbyte, &pcm, &nfr, &sr, &och);
    if (rc != 0 || !pcm || nfr != frames || och != ch || memcmp(pcm, ours, frames * (size_t)ch * sizeof(float)) != 0) {
        fprintf(stderr, "%s: free format różni się od bitrate z tabeli\n", name);
        free(pcm);
        free(copy);
        return -1;
    }
    if (check_stream(name, copy, nbyte, pcm, nfr, och) != 0) {
        free(pcm);
        free(copy);
        return -1;
    }
    rejected = (float *)0x1;
    if (sauti_mp3_decode_layer3(copy, nbyte, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
        fprintf(stderr, "%s: Layer III przyjął free format Layer II\n", name);
        free(rejected);
        free(pcm);
        free(copy);
        return -1;
    }
    rejected = (float *)0x1;
    if (sauti_mp3_decode_layer1(copy, nbyte, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
        fprintf(stderr, "%s: Layer I przyjął free format Layer II\n", name);
        free(rejected);
        free(pcm);
        free(copy);
        return -1;
    }
    free(pcm);
    free(copy);
    return 0;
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
    if (check_stream(name, bytes, nbyte, ours, frames, och) != 0 ||
        check_stream(name, badb, nbyte, bad, bad_frames, bch) != 0) {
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
    if (check_stream(name, bytes, nbyte, ours, frames, och) != 0) {
        free(ours);
        free(theirs);
        free(bytes);
        return -1;
    }
    if (l2_free_same_table(rate, 2, bps) && check_free_l2(name, bytes, nbyte, ours, frames, och) != 0) {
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

/* mode 2: dwa niezależne kanały, ta sama składnia co stereo (granica = sblimit). */
static int count_dual(const uint8_t *b, size_t n) {
    size_t off = 0;
    int nfr = 0, dual = 0;
    while (off + 4 <= n) {
        uint32_t w;
        int fb = l2_frame_bytes(b + off, n - off, NULL);
        if (fb < 6 || off + (size_t)fb > n) break;
        w = ((uint32_t)b[off] << 24) | ((uint32_t)b[off + 1] << 16) | ((uint32_t)b[off + 2] << 8) | b[off + 3];
        if (((w >> 6) & 3u) == 2u) dual++;
        off += (size_t)fb;
        nfr++;
    }
    return dual == nfr && nfr > 1 ? nfr : -1;
}

static int one_dual(const char *dir, const char *name, int rate, int bps) {
    char pcm[512], mp2[512], ref[512], cmd[1400];
    uint8_t *bytes = NULL;
    float *ours = NULL, *theirs = NULL, *rejected = (float *)0x1;
    size_t nbyte = 0, nref = 0, frames = 0, rf = 3, i;
    int sr = 0, och = 0, rc, n, rsr = 9, rch = 9, ndual;
    double d, side = 0.0;
    n = rate * 4 / 10;
    if (n < 1152 * 8) n = 1152 * 8;
    snprintf(pcm, sizeof pcm, "%s/%s.pcm", dir, name);
    snprintf(mp2, sizeof mp2, "%s/%s.mp2", dir, name);
    snprintf(ref, sizeof ref, "%s/%s.f32", dir, name);
    if (write_pcm(pcm, rate, 2, n) != 0) return -1;
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -f s16le -ar %d -ac 2 -i '%s' "
             "-c:a libtwolame -b:a %d -mode dual_channel -error_protection 0 "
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
    ndual = count_dual(bytes, nbyte);
    if (ndual < 0) {
        fprintf(stderr, "%s: enkoder nie dał dual channel\n", name);
        free(bytes);
        return -1;
    }
    if (sauti_mp3_decode_layer3(bytes, nbyte, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
        fprintf(stderr, "%s: Layer III przyjął plik Layer II\n", name);
        free(rejected);
        free(bytes);
        return -1;
    }
    rejected = (float *)0x1;
    if (sauti_mp3_decode_layer1(bytes, nbyte, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
        fprintf(stderr, "%s: Layer I przyjął plik Layer II\n", name);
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
    for (i = 0; i + 1 < nref; i += 2) {
        double dd = fabs((double)ours[i] - (double)ours[i + 1]);
        if (dd > side) side = dd;
    }
    printf("%s %d Hz 2 ch %d b/s dual  próbek %zu  max abs %.3e  ramek %d\n", name, rate, bps, frames, d, ndual);
    if (!(d < 2e-4) || side < 1e-4) {
        fprintf(stderr, "FAIL %s (kanały %.3e)\n", name, side);
        free(ours);
        free(theirs);
        free(bytes);
        return -1;
    }
    if (check_stream(name, bytes, nbyte, ours, frames, och) != 0 ||
        (l2_free_same_table(rate, 2, bps) && check_free_l2(name, bytes, nbyte, ours, frames, och) != 0)) {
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

/* MPEG-2.5 nie ma kodera. Ramki idą tablicą 13818-3 B.1, tą samą co MPEG-2. */
enum { M25_FRAMES = 6, M25_SB = 30 };

typedef struct {
    uint8_t *p;
    size_t bit;
    size_t nbits;
} M25w;

static int m25_put(M25w *b, int n, unsigned v) {
    int i;
    if (n < 0 || b->bit + (size_t)n > b->nbits) return -1;
    for (i = n - 1; i >= 0; i--) {
        size_t pos = b->bit++;
        if ((v >> i) & 1u) b->p[pos >> 3] |= (uint8_t)(1u << (7 - (int)(pos & 7)));
    }
    return 0;
}

static int m25_width(int need) {
    int nb = 0;
    while ((1 << nb) < need) {
        nb++;
        if (nb > 16) return -1;
    }
    return nb;
}

static int m25_nbal(int sb) {
    if (sb < 4) return 4;
    if (sb < 11) return 3;
    if (sb < M25_SB) return 2;
    return 0;
}

static int m25_levels(int sb, int idx) {
    static const int c6[] = {3, 5, 7, 9, 15, 31, 63, 127, 255, 511, 1023, 2047, 4095, 8191, 16383};
    static const int c5[] = {3, 5, 9, 15, 31, 63, 127};
    static const int c7[] = {3, 5, 9};
    if (idx <= 0) return 0;
    if (sb < 4) return idx <= 15 ? c6[idx - 1] : -1;
    if (sb < 11) return idx <= 7 ? c5[idx - 1] : -1;
    if (sb < M25_SB) return idx <= 3 ? c7[idx - 1] : -1;
    return -1;
}

static int m25_code_bits(int nlevels) {
    if (nlevels == 3 || nlevels == 5 || nlevels == 9) return m25_width(nlevels * nlevels * nlevels);
    return m25_width(nlevels);
}

static int m25_scf_bits(int si) {
    if (si == 2) return 6;
    if (si == 1 || si == 3) return 12;
    return 18;
}

static void m25_crc_bit(uint16_t *c, unsigned bit) {
    unsigned hi = (*c >> 15) & 1u;
    *c = (uint16_t)(*c << 1);
    if (hi ^ (bit & 1u)) *c ^= 0x8005u;
}

static void m25_crc(uint8_t *frame, size_t bit0, size_t bit1) {
    uint16_t c = 0xFFFFu;
    size_t pos;
    int b;
    for (b = 7; b >= 0; b--) m25_crc_bit(&c, ((unsigned)frame[2] >> b) & 1u);
    for (b = 7; b >= 0; b--) m25_crc_bit(&c, ((unsigned)frame[3] >> b) & 1u);
    for (pos = bit0; pos < bit1; pos++) {
        unsigned bit = ((unsigned)frame[pos >> 3] >> (7 - (int)(pos & 7))) & 1u;
        m25_crc_bit(&c, bit);
    }
    frame[4] = (uint8_t)(c >> 8);
    frame[5] = (uint8_t)c;
}

static const int M25_PAT_SB[] = {0, 1, 4, 11, 12};
static const int M25_PAT_IDX[] = {1, 5, 2, 1, 3};
static const int M25_PAT_SI[] = {0, 2, 1, 0, 3};

static void m25_fill(int idx[2][32], int si[2][32], int chs, int bound) {
    int i, ch;
    memset(idx, 0, sizeof(int) * 2u * 32u);
    memset(si, 0, sizeof(int) * 2u * 32u);
    for (i = 0; i < 5; i++) {
        int sb = M25_PAT_SB[i];
        if (sb < bound) {
            for (ch = 0; ch < chs; ch++) {
                idx[ch][sb] = M25_PAT_IDX[i];
                si[ch][sb] = M25_PAT_SI[i];
            }
        } else {
            idx[0][sb] = M25_PAT_IDX[i];
            for (ch = 0; ch < chs; ch++) si[ch][sb] = M25_PAT_SI[i];
        }
    }
}

static int m25_audio_bits(const int idx[2][32], const int si[2][32], int chs, int bound) {
    int sb, ch, bits = 0;
    for (sb = 0; sb < bound; sb++)
        for (ch = 0; ch < chs; ch++) bits += m25_nbal(sb);
    for (sb = bound; sb < M25_SB; sb++) bits += m25_nbal(sb);
    for (sb = 0; sb < M25_SB; sb++) {
        for (ch = 0; ch < chs; ch++) {
            int nl = m25_levels(sb, sb < bound ? idx[ch][sb] : idx[0][sb]);
            if (nl <= 0) continue;
            bits += 2 + m25_scf_bits(si[ch][sb]);
        }
    }
    for (sb = 0; sb < bound; sb++) {
        for (ch = 0; ch < chs; ch++) {
            int nl = m25_levels(sb, idx[ch][sb]);
            int nb, per;
            if (nl <= 0) continue;
            nb = m25_code_bits(nl);
            per = (nl == 3 || nl == 5 || nl == 9) ? nb : nb * 3;
            bits += 12 * per;
        }
    }
    for (sb = bound; sb < M25_SB; sb++) {
        int nl = m25_levels(sb, idx[0][sb]);
        int nb, per;
        if (nl <= 0) continue;
        nb = m25_code_bits(nl);
        per = (nl == 3 || nl == 5 || nl == 9) ? nb : nb * 3;
        bits += 12 * per;
    }
    return bits;
}

static unsigned m25_samp(int salt, int fr, int gr, int k, int sb, int ch, int nlevels) {
    unsigned x = (unsigned)(1 + salt * 17 + fr * 13 + gr * 5 + k * 3 + sb * 7 + ch * 11);
    return x % (unsigned)nlevels;
}

static int m25_put_scf(M25w *b, int si, int sb, int ch, int fr) {
    unsigned a = (unsigned)((2 + sb + 5 * ch + fr) & 15);
    unsigned c = (unsigned)((4 + sb + 3 * ch + fr) & 15);
    unsigned d = (unsigned)((7 + sb + ch + fr) & 15);
    if (si == 2) return m25_put(b, 6, a);
    if (si == 1 || si == 3) {
        if (m25_put(b, 6, a) != 0) return -1;
        return m25_put(b, 6, d);
    }
    if (m25_put(b, 6, a) != 0) return -1;
    if (m25_put(b, 6, c) != 0) return -1;
    return m25_put(b, 6, d);
}

static int m25_put_samples(M25w *b, int nlevels, int salt, int fr, int gr, int sb, int ch) {
    int k, bits;
    if (nlevels == 3 || nlevels == 5 || nlevels == 9) {
        unsigned s0 = m25_samp(salt, fr, gr, 0, sb, ch, nlevels);
        unsigned s1 = m25_samp(salt, fr, gr, 1, sb, ch, nlevels);
        unsigned s2 = m25_samp(salt, fr, gr, 2, sb, ch, nlevels);
        unsigned code = s0 + (unsigned)nlevels * (s1 + (unsigned)nlevels * s2);
        return m25_put(b, m25_code_bits(nlevels), code);
    }
    bits = m25_code_bits(nlevels);
    for (k = 0; k < 3; k++) {
        if (m25_put(b, bits, m25_samp(salt, fr, gr, k, sb, ch, nlevels)) != 0) return -1;
    }
    return 0;
}

static int m25_frame(uint8_t *dst, int fb, const int idx[2][32], const int si[2][32], int chs, int bound, int crc,
                     int bri, int sri, int pad, int mode, int ext, int fr, int salt) {
    M25w b;
    int sb, ch, gr;
    size_t scfsi_end;
    uint32_t w = (0x7FFu << 21) | (2u << 17);
    memset(dst, 0, (size_t)fb);
    w |= (uint32_t)(crc ? 0u : 1u) << 16;
    w |= (uint32_t)bri << 12;
    w |= (uint32_t)sri << 10;
    w |= (uint32_t)pad << 9;
    w |= (uint32_t)mode << 6;
    w |= (uint32_t)ext << 4;
    w |= 1u << 2;
    dst[0] = (uint8_t)(w >> 24);
    dst[1] = (uint8_t)(w >> 16);
    dst[2] = (uint8_t)(w >> 8);
    dst[3] = (uint8_t)w;
    b.p = dst;
    b.bit = crc ? 48u : 32u;
    b.nbits = (size_t)fb * 8u;
    for (sb = 0; sb < bound; sb++) {
        for (ch = 0; ch < chs; ch++) {
            if (m25_put(&b, m25_nbal(sb), (unsigned)idx[ch][sb]) != 0) return -1;
        }
    }
    for (sb = bound; sb < M25_SB; sb++) {
        if (m25_put(&b, m25_nbal(sb), (unsigned)idx[0][sb]) != 0) return -1;
    }
    for (sb = 0; sb < M25_SB; sb++) {
        for (ch = 0; ch < chs; ch++) {
            int nl = m25_levels(sb, sb < bound ? idx[ch][sb] : idx[0][sb]);
            if (nl <= 0) continue;
            if (m25_put(&b, 2, (unsigned)si[ch][sb]) != 0) return -1;
        }
    }
    scfsi_end = b.bit;
    for (sb = 0; sb < M25_SB; sb++) {
        for (ch = 0; ch < chs; ch++) {
            int nl = m25_levels(sb, sb < bound ? idx[ch][sb] : idx[0][sb]);
            if (nl <= 0) continue;
            if (m25_put_scf(&b, si[ch][sb], sb, ch, fr) != 0) return -1;
        }
    }
    for (gr = 0; gr < 12; gr++) {
        for (sb = 0; sb < bound; sb++) {
            for (ch = 0; ch < chs; ch++) {
                int nl = m25_levels(sb, idx[ch][sb]);
                if (nl <= 0) continue;
                if (m25_put_samples(&b, nl, salt, fr, gr, sb, ch) != 0) return -1;
            }
        }
        for (sb = bound; sb < M25_SB; sb++) {
            int nl = m25_levels(sb, idx[0][sb]);
            if (nl <= 0) continue;
            if (m25_put_samples(&b, nl, salt, fr, gr, sb, 0) != 0) return -1;
        }
    }
    if (crc) m25_crc(dst, 48u, scfsi_end);
    return 0;
}

static int m25_false_sync(const uint8_t *p, size_t n, int fb) {
    size_t i;
    for (i = 0; i + 4 <= n; i++) {
        uint32_t w;
        if (fb > 0 && (i % (size_t)fb) == 0) continue;
        w = ((uint32_t)p[i] << 24) | ((uint32_t)p[i + 1] << 16) | ((uint32_t)p[i + 2] << 8) | p[i + 3];
        if ((w >> 21) == 0x7FFu) return 1;
    }
    return 0;
}

static int one_m25(const char *dir, const char *name, int rate, int sri, int mode, int ext, int kbps, int bri, int pad,
                   int crc) {
    char mp2[512], ref[512], cmd[1200];
    int chs = mode == 3 ? 1 : 2;
    int bound = mode == 1 ? (ext + 1) * 4 : M25_SB;
    int fb = 144 * kbps * 1000 / rate + pad;
    int idx[2][32], si[2][32], salt, fr, rc, sr = 0, och = 0, bsr = 0, bch = 0;
    int budget, alive = 0, sb;
    size_t nbyte, frames = 0, nref = 0, bad_frames = 0, i;
    uint8_t *buf = NULL;
    float *ours = NULL, *theirs = NULL, *bad = NULL, *rejected = (float *)0x1;
    size_t rf = 3;
    int rsr = 9, rch = 9;
    double d, side = 0.0;
    m25_fill(idx, si, chs, bound);
    for (sb = 0; sb < M25_SB; sb++) {
        if (m25_levels(sb, idx[0][sb]) > 0 || (chs == 2 && m25_levels(sb, idx[1][sb]) > 0)) alive = 1;
    }
    budget = fb * 8 - 32 - (crc ? 16 : 0);
    if (!alive || bound > M25_SB || m25_audio_bits(idx, si, chs, bound) > budget) {
        fprintf(stderr, "%s: alokacja nie mieści się w ramce\n", name);
        return -1;
    }
    nbyte = (size_t)fb * (size_t)M25_FRAMES;
    for (salt = 1; salt <= 80; salt++) {
        int sync = 0;
        free(buf);
        buf = (uint8_t *)calloc(nbyte, 1u);
        if (!buf) return -1;
        for (fr = 0; fr < M25_FRAMES; fr++) {
            if (m25_frame(buf + (size_t)fr * (size_t)fb, fb, idx, si, chs, bound, crc, bri, sri, pad, mode, ext, fr,
                          salt) != 0) {
                free(buf);
                return -1;
            }
        }
        sync = m25_false_sync(buf, nbyte, fb);
        if (!sync) break;
    }
    if (salt > 80) {
        fprintf(stderr, "%s: fałszywy sync\n", name);
        free(buf);
        return -1;
    }
    snprintf(mp2, sizeof mp2, "%s/%s.mp2", dir, name);
    snprintf(ref, sizeof ref, "%s/%s.f32", dir, name);
    {
        FILE *f = fopen(mp2, "wb");
        if (!f || fwrite(buf, 1, nbyte, f) != nbyte) {
            if (f) fclose(f);
            free(buf);
            return -1;
        }
        fclose(f);
    }
    rejected = (float *)0x1;
    if (sauti_mp3_decode_layer3(buf, nbyte, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
        fprintf(stderr, "%s: Layer III przyjął MPEG-2.5 Layer II\n", name);
        free(rejected);
        free(buf);
        return -1;
    }
    rejected = (float *)0x1;
    if (sauti_mp3_decode_layer1(buf, nbyte, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
        fprintf(stderr, "%s: Layer I przyjął MPEG-2.5 Layer II\n", name);
        free(rejected);
        free(buf);
        return -1;
    }
    rc = sauti_mp3_decode_layer2(buf, nbyte, &ours, &frames, &sr, &och);
    if (rc != 0 || !ours || sr != rate || och != chs || frames != (size_t)M25_FRAMES * 1152u) {
        fprintf(stderr, "%s: dekoder zwrócił %d sr %d ch %d ramek %zu\n", name, rc, sr, och, frames);
        free(ours);
        free(buf);
        return -1;
    }
    if (chs == 2) {
        for (i = 0; i + 1 < frames * 2u; i += 2) {
            double dd = fabs((double)ours[i] - (double)ours[i + 1]);
            if (dd > side) side = dd;
        }
        if (side < 1e-4) {
            fprintf(stderr, "%s: kanały identyczne\n", name);
            free(ours);
            free(buf);
            return -1;
        }
    }
    snprintf(cmd, sizeof cmd, "ffmpeg -hide_banner -nostdin -loglevel error -y -f mp3 -c:a mp2float -i '%s' -f f32le '%s'",
             mp2, ref);
    if (run(cmd) != 0) {
        free(ours);
        free(buf);
        return -1;
    }
    theirs = read_f32(ref, &nref);
    if (!theirs || nref != frames * (size_t)chs) {
        fprintf(stderr, "%s: wzorzec %zu, nasze %zu\n", name, nref, frames * (size_t)chs);
        free(theirs);
        free(ours);
        free(buf);
        return -1;
    }
    d = max_abs(ours, theirs, nref);
    printf("%s %d Hz %d ch %d b/s  próbek %zu  max abs %.3e\n", name, rate, chs, kbps * 1000, frames, d);
    if (!(d < 2e-4)) {
        fprintf(stderr, "FAIL %s\n", name);
        for (i = 0; i < 8 && i < nref; i++) fprintf(stderr, "  [%zu] %.8f %.8f\n", i, ours[i], theirs[i]);
        free(theirs);
        free(ours);
        free(buf);
        return -1;
    }
    if (check_stream(name, buf, nbyte, ours, frames, och) != 0) {
        free(theirs);
        free(ours);
        free(buf);
        return -1;
    }
    {
        uint8_t *freeb = (uint8_t *)calloc(nbyte, 1u);
        float *ff = NULL;
        size_t fframes = 0;
        int fsr = 0, fch = 0;
        if (!freeb) {
            free(theirs);
            free(ours);
            free(buf);
            return -1;
        }
        for (fr = 0; fr < M25_FRAMES; fr++) {
            if (m25_frame(freeb + (size_t)fr * (size_t)fb, fb, idx, si, chs, bound, crc, 0, sri, pad, mode, ext, fr,
                          salt) != 0) {
                fprintf(stderr, "%s: składanie free format\n", name);
                free(freeb);
                free(theirs);
                free(ours);
                free(buf);
                return -1;
            }
        }
        if (sauti_mp3_decode_layer2(freeb, nbyte, &ff, &fframes, &fsr, &fch) != 0 || !ff || fframes != frames ||
            fsr != sr || fch != och || memcmp(ff, ours, frames * (size_t)chs * sizeof(float)) != 0 ||
            check_stream(name, freeb, nbyte, ff, fframes, fch) != 0) {
            fprintf(stderr, "%s: free format różni się od bitrate z tabeli\n", name);
            free(ff);
            free(freeb);
            free(theirs);
            free(ours);
            free(buf);
            return -1;
        }
        free(ff);
        free(freeb);
    }
    if (crc) {
        buf[6] ^= 0x80u;
        rc = sauti_mp3_decode_layer2(buf, nbyte, &bad, &bad_frames, &bsr, &bch);
        if (rc != 0 || !bad || bad_frames != frames) {
            fprintf(stderr, "%s: zła CRC zmieniła długość albo odrzuciła plik\n", name);
            free(bad);
            free(theirs);
            free(ours);
            free(buf);
            return -1;
        }
        d = max_abs(ours, bad, frames * (size_t)chs);
        if (d < 0.05) {
            fprintf(stderr, "%s: zła CRC prawie nie zmieniła PCM (%.3e)\n", name, d);
            free(bad);
            free(theirs);
            free(ours);
            free(buf);
            return -1;
        }
        printf("%s: odwrócony bit CRC, max abs %.3f, długość %zu\n", name, d, bad_frames);
        if (check_stream(name, buf, nbyte, bad, bad_frames, bch) != 0) {
            free(bad);
            free(theirs);
            free(ours);
            free(buf);
            return -1;
        }
        free(bad);
    }
    free(theirs);
    free(ours);
    free(buf);
    return 0;
}

static void put_l2_hdr(uint8_t *p, int ver, int bri, int sri, int pad, int mode) {
    int id = ver == 0 ? 3 : ver == 1 ? 2 : 0;
    uint32_t w = (0x7FFu << 21) | ((uint32_t)id << 19) | (2u << 17) | (1u << 16);
    w |= (uint32_t)bri << 12;
    w |= (uint32_t)sri << 10;
    w |= (uint32_t)pad << 9;
    w |= (uint32_t)mode << 6;
    p[0] = (uint8_t)(w >> 24);
    p[1] = (uint8_t)(w >> 16);
    p[2] = (uint8_t)(w >> 8);
    p[3] = (uint8_t)w;
}

static int samples_quiet(const float *p, size_t n) {
    size_t i;
    for (i = 0; i < n; i++) {
        if (p[i] != 0.0f) return 0;
    }
    return 1;
}

/* Dwie ciche ramki. accept=0 gdy rozmiar jest ponad sufitem. */
static int quiet_l2(int ver, int sri, int rate, int pad, int fb, int accept) {
    size_t n = (size_t)fb * 2u;
    uint8_t *buf;
    float *pcm = NULL;
    size_t frames = 0;
    int sr = 0, ch = 0, rc;
    uint64_t total = 1;
    SautiMp3Stream *s;
    buf = (uint8_t *)calloc(n, 1u);
    if (!buf) return -1;
    put_l2_hdr(buf, ver, 0, sri, pad, 3);
    put_l2_hdr(buf + fb, ver, 0, sri, pad, 3);
    rc = sauti_mp3_decode_layer2(buf, n, &pcm, &frames, &sr, &ch);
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
    if (rc != 0 || !pcm || frames != 2304u || sr != rate || ch != 1 || !samples_quiet(pcm, frames)) {
        fprintf(stderr, "sufit v%d pad %d fb %d: rc %d sr %d ch %d ramki %zu\n", ver, pad, fb, rc, sr, ch, frames);
        free(pcm);
        free(buf);
        return -1;
    }
    if (check_stream("sufit", buf, n, pcm, frames, ch) != 0) {
        free(pcm);
        free(buf);
        return -1;
    }
    free(pcm);
    pcm = (float *)0x1;
    frames = 3;
    if (sauti_mp3_decode_layer2(buf, (size_t)fb, &pcm, &frames, &sr, &ch) != -1 || pcm != NULL) {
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

static int free_l2_ceilings(void) {
    static const int row[][6] = {
        {1, 0, 22050, 0, 1044, 1}, {1, 0, 22050, 1, 1045, 1}, {1, 0, 22050, 0, 1045, 0},
        {2, 2, 8000, 0, 2880, 1},  {2, 2, 8000, 1, 2881, 1},  {2, 2, 8000, 0, 2881, 0},
        {0, 1, 48000, 0, 1152, 1}, {0, 1, 48000, 1, 1153, 1}, {0, 1, 48000, 0, 1153, 0},
        {0, 0, 44100, 0, 1253, 1}, {0, 0, 44100, 1, 1254, 1}, {0, 0, 44100, 0, 1254, 0},
        {0, 2, 32000, 0, 1728, 1}, {0, 2, 32000, 1, 1729, 1}, {0, 2, 32000, 0, 1729, 0},
    };
    uint8_t lone[128];
    int sr = 0, ch = 0;
    uint64_t total = 1;
    float *pcm = (float *)0x1;
    size_t frames = 3;
    SautiMp3Stream *s;
    size_t i;
    for (i = 0; i < sizeof row / sizeof row[0]; i++) {
        if (quiet_l2(row[i][0], row[i][1], row[i][2], row[i][3], row[i][4], row[i][5]) != 0) return -1;
    }
    for (i = 0; i < 2; i++) {
        memset(lone, 0, sizeof lone);
        put_l2_hdr(lone, (int)i, 0, 0, 0, 3);
        pcm = (float *)0x1;
        frames = 3;
        if (sauti_mp3_decode_layer2(lone, sizeof lone, &pcm, &frames, &sr, &ch) != -1 || pcm != NULL) {
            fprintf(stderr, "sam nagłówek free format Layer II został przyjęty\n");
            free(pcm);
            return -1;
        }
        s = sauti_mp3_open(lone, sizeof lone, &sr, &ch, &total);
        if (s) {
            fprintf(stderr, "sam nagłówek free format Layer II: strumień przyjął\n");
            sauti_mp3_close(s);
            return -1;
        }
    }
    printf("  sam nagłówek free format Layer II: odrzucony\n");
    return 0;
}

static int l2_sync_outside(const uint8_t *p, size_t n, const size_t *at, int nat) {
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

/* Naprzemienny padding, 12 kHz mono 96 kb/s. bri 0 i bri z tabeli mają tę samą treść. */
static int build_l2_alt(int bri, int salt, uint8_t **out, size_t *nbyte) {
    int idx[2][32], si[2][32];
    int fb0 = 1152, fb1 = 1153, chs = 1, bound = M25_SB;
    int fr, budget;
    size_t at[M25_FRAMES], total = 0, cursor = 0;
    uint8_t *buf;
    m25_fill(idx, si, chs, bound);
    budget = fb0 * 8 - 32;
    if (m25_audio_bits(idx, si, chs, bound) > budget) return -1;
    for (fr = 0; fr < M25_FRAMES; fr++) total += (size_t)((fr & 1) ? fb1 : fb0);
    buf = (uint8_t *)calloc(total, 1u);
    if (!buf) return -1;
    for (fr = 0; fr < M25_FRAMES; fr++) {
        int pad = fr & 1;
        int fb = pad ? fb1 : fb0;
        at[fr] = cursor;
        if (m25_frame(buf + cursor, fb, idx, si, chs, bound, 0, bri, 1, pad, 3, 0, fr, salt) != 0) {
            free(buf);
            return -1;
        }
        cursor += (size_t)fb;
    }
    if (l2_sync_outside(buf, total, at, M25_FRAMES)) {
        free(buf);
        return 1;
    }
    *out = buf;
    *nbyte = total;
    return 0;
}

static int free_l2_alternating(const char *dir) {
    char mp2[512], ref[512], cmd[1400];
    uint8_t *listed = NULL, *freeb = NULL;
    float *ours = NULL, *theirs = NULL, *ff = NULL;
    size_t nlist = 0, nfree = 0, frames = 0, nref = 0, fframes = 0;
    int salt, st = -1, sr = 0, ch = 0, fsr = 0, fch = 0;
    double d;
    for (salt = 1; salt <= 80; salt++) {
        st = build_l2_alt(10, salt, &listed, &nlist);
        if (st == 1) continue;
        break;
    }
    if (st != 0 || !listed) {
        fprintf(stderr, "falt2: składanie\n");
        free(listed);
        return -1;
    }
    st = build_l2_alt(0, salt, &freeb, &nfree);
    if (st != 0 || !freeb || nfree != nlist) {
        fprintf(stderr, "falt2: składanie free format\n");
        free(listed);
        free(freeb);
        return -1;
    }
    if (sauti_mp3_decode_layer2(listed, nlist, &ours, &frames, &sr, &ch) != 0 || !ours || sr != 12000 || ch != 1 ||
        frames != (size_t)M25_FRAMES * 1152u) {
        fprintf(stderr, "falt2: bitrate z tabeli\n");
        free(ours);
        free(listed);
        free(freeb);
        return -1;
    }
    if (sauti_mp3_decode_layer2(freeb, nfree, &ff, &fframes, &fsr, &fch) != 0 || !ff || fframes != frames || fsr != sr ||
        fch != ch || memcmp(ff, ours, frames * sizeof(float)) != 0) {
        fprintf(stderr, "falt2: free format różni się\n");
        free(ff);
        free(ours);
        free(listed);
        free(freeb);
        return -1;
    }
    snprintf(mp2, sizeof mp2, "%s/falt2.mp2", dir);
    snprintf(ref, sizeof ref, "%s/falt2.f32", dir);
    {
        FILE *f = fopen(mp2, "wb");
        if (!f || fwrite(listed, 1, nlist, f) != nlist) {
            if (f) fclose(f);
            free(ff);
            free(ours);
            free(listed);
            free(freeb);
            return -1;
        }
        fclose(f);
    }
    snprintf(cmd, sizeof cmd, "ffmpeg -hide_banner -nostdin -loglevel error -y -f mp3 -c:a mp2float -i '%s' -f f32le '%s'",
             mp2, ref);
    if (run(cmd) != 0) {
        free(ff);
        free(ours);
        free(listed);
        free(freeb);
        return -1;
    }
    theirs = read_f32(ref, &nref);
    if (!theirs || nref != frames) {
        fprintf(stderr, "falt2: wzorzec\n");
        free(theirs);
        free(ff);
        free(ours);
        free(listed);
        free(freeb);
        return -1;
    }
    d = max_abs(ours, theirs, nref);
    printf("  falt2: padding naprzemiennie, max abs %.3e\n", d);
    if (!(d < 2e-4) || check_stream("falt2", listed, nlist, ours, frames, ch) != 0 ||
        check_stream("falt2-free", freeb, nfree, ff, frames, ch) != 0) {
        fprintf(stderr, "falt2: powyżej progu albo strumień\n");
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

static int pcm_matches_layer2(const char *name, const uint8_t *b, size_t n, const float *ref, size_t frames, int rate, int ch) {
    float *pcm = NULL;
    size_t got = 0;
    int sr = 0, och = 0;
    if (sauti_mp3_decode_layer2(b, n, &pcm, &got, &sr, &och) != 0 || !pcm || got != frames || sr != rate || och != ch ||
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
    enum { FB = 96, NFR = 4, SPF = 1152 };
    const uint8_t hdr[4] = {0xFF, 0xFD, 0x14, 0xC0};
    uint8_t *plain, *tagged, *mid;
    uint8_t extra[FB + 32], id3[128];
    float *ref = NULL, *pcm = NULL;
    size_t nplain, ntag = 0, frames = 0, got = 0;
    int sr = 0, ch = 0, i;
    plain = (uint8_t *)calloc((size_t)FB * NFR, 1u);
    if (!plain) return -1;
    nplain = (size_t)FB * NFR;
    for (i = 0; i < NFR; i++) memcpy(plain + (size_t)i * FB, hdr, 4);
    if (sauti_mp3_decode_layer2(plain, nplain, &ref, &frames, &sr, &ch) != 0 || !ref || frames != (size_t)NFR * SPF ||
        sr != 48000 || ch != 1) {
        fprintf(stderr, "znaczniki: ciche ramki Layer II\n");
        free(ref);
        free(plain);
        return -1;
    }
    memset(id3, 0, sizeof id3);
    memcpy(id3, "TAG", 3);
    memcpy(id3 + 3, plain, FB);
    tagged = append_bytes(plain, nplain, id3, sizeof id3, &ntag);
    if (!tagged || pcm_matches_layer2("id3v1", tagged, ntag, ref, frames, sr, ch) != 0) {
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
    if (!tagged || pcm_matches_layer2("ape", tagged, ntag, ref, frames, sr, ch) != 0) {
        free(tagged);
        free(ref);
        free(plain);
        return -1;
    }
    free(tagged);
    mid = append_bytes(plain, nplain, plain, FB, &ntag);
    tagged = mid ? append_bytes(mid, ntag, id3, sizeof id3, &ntag) : NULL;
    free(mid);
    if (!tagged || sauti_mp3_decode_layer2(tagged, ntag, &pcm, &got, &sr, &ch) != 0 || !pcm || got != frames + SPF ||
        memcmp(pcm, ref, frames * sizeof(float)) != 0 || check_stream("przed-tag", tagged, ntag, pcm, got, ch) != 0) {
        fprintf(stderr, "znaczniki: ramka przed TAG (Layer II)\n");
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

static int write_tone(const char *path, int rate, int ch, int n, double f0, double f1) {
    FILE *f = fopen(path, "wb");
    int i, c;
    if (!f) return -1;
    for (i = 0; i < n; i++) {
        for (c = 0; c < ch; c++) {
            double freq = c == 0 ? f0 : f1;
            double s = 0.45 * sin(2.0 * 3.14159265358979323846 * freq * (double)i / (double)rate);
            int16_t s16 = (int16_t)lrint(s * 32767.0);
            if (fwrite(&s16, 2, 1, f) != 1) {
                fclose(f);
                return -1;
            }
        }
    }
    fclose(f);
    return 0;
}

static int stamp_l2(uint8_t *b, size_t n, int emph) {
    size_t off = 0;
    int nfr = 0, started = 0;
    while (off + 4 <= n) {
        int crc = 0;
        int fb = l2_frame_bytes(b + off, n - off, &crc);
        if (fb < 4 || off + (size_t)fb > n) {
            if (started) break;
            off++;
            continue;
        }
        if (crc || (b[off + 3] & 3u) != 0) return -1;
        b[off + 3] = (uint8_t)((b[off + 3] & 0xFCu) | (emph & 3));
        off += (size_t)fb;
        nfr++;
        started = 1;
    }
    return nfr >= 4 ? nfr : -1;
}

static void l2_tau(int mode, double *tz, double *tp, double *g) {
    if (mode == 1) {
        *tz = 15e-6;
        *tp = 50e-6;
        *g = 1.0;
    } else {
        double w0 = 3000.0;
        *tp = 1.0 / w0;
        *tz = 1.0 / (w0 * sqrt(75.0));
        *g = sqrt(75.0);
    }
}

static double l2_bilinear_db(double fs, double f, double tz, double tp, double g) {
    double k = 2.0 * fs;
    double a0 = 1.0 + tp * k;
    double b0 = g * (1.0 + tz * k) / a0;
    double b1 = g * (1.0 - tz * k) / a0;
    double a1 = (1.0 - tp * k) / a0;
    double w = 2.0 * 3.14159265358979323846 * f / fs;
    double c = cos(w), s = sin(w);
    double br = b0 + b1 * c, bi = -b1 * s;
    double ar = 1.0 + a1 * c, ai = -a1 * s;
    return 20.0 * log10(sqrt((br * br + bi * bi) / (ar * ar + ai * ai)));
}

static double l2_rms(const float *p, size_t frames, int ch, int c, size_t a, size_t b) {
    double s = 0.0;
    size_t i, n = 0;
    if (b > frames) b = frames;
    for (i = a; i < b; i++) {
        double x = (double)p[i * (size_t)ch + (size_t)c];
        s += x * x;
        n++;
    }
    return n ? sqrt(s / (double)n) : 0.0;
}

static int l2_ratio(const char *name, const float *plain, const float *filt, size_t frames, int ch, int sr, double freq,
                    int c, int mode, double *worst) {
    size_t a = 1152u * 2u;
    size_t b = frames > 1152u ? frames - 1152u : 0u;
    double r0, r1, got, want, err, tz, tp, g;
    if (b < a + 1152u) {
        fprintf(stderr, "%s: za krótki ton (%zu)\n", name, frames);
        return -1;
    }
    r0 = l2_rms(plain, frames, ch, c, a, b);
    r1 = l2_rms(filt, frames, ch, c, a, b);
    if (r0 < 1e-3 || r1 < 1e-6) {
        fprintf(stderr, "%s: cichy ton %.3g %.3g\n", name, r0, r1);
        return -1;
    }
    l2_tau(mode, &tz, &tp, &g);
    got = 20.0 * log10(r1 / r0);
    want = l2_bilinear_db((double)sr, freq, tz, tp, g);
    err = fabs(got - want);
    printf("  deemfaza %s ch%d %.0f Hz emphasis %d  %.3f dB (moduł %.3f, różnica %+.4f)\n", name, c, freq, mode, got, want,
           got - want);
    if (err > *worst) *worst = err;
    return err < 0.05 ? 0 : -1;
}

static int one_emphasis_l2(const char *dir) {
    static const struct {
        const char *name;
        int rate;
        int ch;
        int bps;
        double f0, f1;
    } tones[] = {
        {"e441-1k", 44100, 1, 192000, 1000, 0},
        {"e441-8k", 44100, 1, 192000, 8000, 0},
        {"e22-1k", 22050, 1, 160000, 1000, 0},
        {"e441st", 44100, 2, 384000, 400, 4000},
    };
    double worst = 0.0;
    size_t ti;
    for (ti = 0; ti < sizeof tones / sizeof tones[0]; ti++) {
        char raw[512], mp2[512], cmd[1400];
        uint8_t *bytes = NULL, *copy = NULL;
        float *plain = NULL, *filt = NULL;
        size_t nbyte = 0, frames = 0, fframes = 0;
        int sr = 0, ch = 0, mode, n;
        n = tones[ti].rate / 2;
        if (n < 1152 * 8) n = 1152 * 8;
        snprintf(raw, sizeof raw, "%s/%s.s16", dir, tones[ti].name);
        snprintf(mp2, sizeof mp2, "%s/%s.mp2", dir, tones[ti].name);
        if (write_tone(raw, tones[ti].rate, tones[ti].ch, n, tones[ti].f0, tones[ti].f1) != 0) return -1;
        snprintf(cmd, sizeof cmd,
                 "ffmpeg -hide_banner -nostdin -loglevel error -y -f s16le -ar %d -ac %d -i '%s' "
                 "-c:a mp2 -b:a %d -id3v2_version 0 -write_id3v1 0 '%s'",
                 tones[ti].rate, tones[ti].ch, raw, tones[ti].bps, mp2);
        if (run(cmd) != 0) return -1;
        if (load_file(mp2, &bytes, &nbyte) != 0) return -1;
        if (sauti_mp3_decode_layer2(bytes, nbyte, &plain, &frames, &sr, &ch) != 0 || !plain || sr != tones[ti].rate ||
            ch != tones[ti].ch) {
            fprintf(stderr, "%s: odczyt emphasis 0\n", tones[ti].name);
            free(plain);
            free(bytes);
            return -1;
        }
        for (mode = 1; mode <= 3; mode += 2) {
            int fsr = 0, fch = 0;
            copy = (uint8_t *)malloc(nbyte);
            if (!copy) {
                free(plain);
                free(bytes);
                return -1;
            }
            memcpy(copy, bytes, nbyte);
            if (stamp_l2(copy, nbyte, mode) < 0) {
                fprintf(stderr, "%s: znacznik emphasis %d\n", tones[ti].name, mode);
                free(copy);
                free(plain);
                free(bytes);
                return -1;
            }
            if (sauti_mp3_decode_layer2(copy, nbyte, &filt, &fframes, &fsr, &fch) != 0 || !filt || fframes != frames ||
                fch != ch) {
                fprintf(stderr, "%s: odczyt emphasis %d\n", tones[ti].name, mode);
                free(filt);
                free(copy);
                free(plain);
                free(bytes);
                return -1;
            }
            if (l2_ratio(tones[ti].name, plain, filt, frames, ch, sr, tones[ti].f0, 0, mode, &worst) != 0 ||
                (tones[ti].ch == 2 &&
                 l2_ratio(tones[ti].name, plain, filt, frames, ch, sr, tones[ti].f1, 1, mode, &worst) != 0)) {
                free(filt);
                free(copy);
                free(plain);
                free(bytes);
                return -1;
            }
            if (strcmp(tones[ti].name, "e441-1k") == 0 && mode == 1 &&
                check_stream(tones[ti].name, copy, nbyte, filt, frames, ch) != 0) {
                free(filt);
                free(copy);
                free(plain);
                free(bytes);
                return -1;
            }
            free(filt);
            filt = NULL;
            free(copy);
        }
        copy = (uint8_t *)malloc(nbyte);
        if (!copy) {
            free(plain);
            free(bytes);
            return -1;
        }
        memcpy(copy, bytes, nbyte);
        {
            float *same = NULL;
            size_t sframes = 0;
            int ssr = 0, sch = 0;
            if (stamp_l2(copy, nbyte, 2) < 0 || sauti_mp3_decode_layer2(copy, nbyte, &same, &sframes, &ssr, &sch) != 0 ||
                !same || sframes != frames || memcmp(same, plain, frames * (size_t)ch * sizeof(float)) != 0) {
                fprintf(stderr, "%s: emphasis 2 ruszyło próbki\n", tones[ti].name);
                free(same);
                free(copy);
                free(plain);
                free(bytes);
                return -1;
            }
            free(same);
        }
        free(copy);
        free(plain);
        free(bytes);
    }
    printf("  deemfaza layer II: najgorsza różnica modułu %.4f dB\n", worst);
    return 0;
}

static void crc16_bit_t(uint16_t *c, unsigned bit) {
    unsigned hi = (*c >> 15) & 1u;
    *c = (uint16_t)(*c << 1);
    if (hi ^ (bit & 1u)) *c ^= 0x8005u;
}

typedef struct {
    uint8_t *p;
    size_t bit;
} Bw;

static void bw_put(Bw *b, unsigned v, int n) {
    int i;
    for (i = n - 1; i >= 0; i--) {
        if ((v >> i) & 1u) b->p[b->bit >> 3] = (uint8_t)(b->p[b->bit >> 3] | (uint8_t)(1u << (7 - (int)(b->bit & 7))));
        b->bit++;
    }
}

static int nbal_b2a(int sb) {
    if (sb < 11) return 4;
    if (sb < 23) return 3;
    return 2;
}

static void crc_range(uint16_t *c, const uint8_t *p, size_t bit, size_t n) {
    size_t i;
    for (i = 0; i < n; i++) {
        unsigned bitv = ((unsigned)p[(bit + i) >> 3] >> (7 - (int)((bit + i) & 7))) & 1u;
        crc16_bit_t(c, bitv);
    }
}

/* Ramka MPEG-1 Layer II 48 kHz 160 kb/s stereo, bez CRC, 480 B.
   Podpasmo 0 obu kanałów: indeks 1 (3 poziomy, kod grupowy 1), scfsi 2, skala 0.
   Nagłówek MC od MSB: ext, centre, surround, lfe, mix, dematrix, ml, fs, layer, copy, start. */
static int build_l2_mc(uint8_t *frame, unsigned hdr, int tbits, int nmch, int t2_on, size_t *crc_bit) {
    Bw b;
    uint16_t crc = 0xFFFFu;
    size_t hdr_at, crc_at, after, i;
    int sb, ch, gr;
    memset(frame, 0, 480);
    frame[0] = 0xFF;
    frame[1] = 0xFD;
    frame[2] = 0x94;
    frame[3] = 0x00;
    b.p = frame;
    b.bit = 32;
    for (sb = 0; sb < 27; sb++) {
        for (ch = 0; ch < 2; ch++) bw_put(&b, sb == 0 ? 1u : 0u, nbal_b2a(sb));
    }
    for (ch = 0; ch < 2; ch++) bw_put(&b, 2u, 2);
    for (ch = 0; ch < 2; ch++) bw_put(&b, 0u, 6);
    for (gr = 0; gr < 12; gr++) {
        for (ch = 0; ch < 2; ch++) bw_put(&b, 1u, 5);
    }
    hdr_at = b.bit;
    bw_put(&b, hdr, 16);
    crc_at = b.bit;
    bw_put(&b, 0u, 16);
    after = b.bit;
    bw_put(&b, 1u, 1);
    bw_put(&b, 0u, 1);
    bw_put(&b, 0u, 1);
    bw_put(&b, 0u, tbits);
    for (sb = 0; sb < 27; sb++) {
        for (ch = 0; ch < nmch; ch++) bw_put(&b, (t2_on && ch == 0 && sb == 0) ? 1u : 0u, nbal_b2a(sb));
    }
    if (t2_on) bw_put(&b, 2u, 2);
    crc_range(&crc, frame, hdr_at, 16);
    crc_range(&crc, frame, after, b.bit - after);
    for (i = 0; i < 16; i++) {
        size_t pos = crc_at + i;
        uint8_t mask = (uint8_t)(1u << (7 - (int)(pos & 7)));
        if ((crc >> (15 - i)) & 1u) frame[pos >> 3] = (uint8_t)(frame[pos >> 3] | mask);
    }
    if (t2_on) {
        bw_put(&b, 0u, 6);
        for (gr = 0; gr < 12; gr++) bw_put(&b, 1u, 5);
    }
    if (crc_bit) *crc_bit = crc_at;
    return b.bit <= 480u * 8u ? 0 : -1;
}

static int same_ch(const float *a, int ca, int ia, const float *b, int cb, int ib, size_t n) {
    size_t i;
    for (i = 0; i < n; i++) {
        float x = a[i * (size_t)ca + (size_t)ia];
        float y = b[i * (size_t)cb + (size_t)ib];
        if (memcmp(&x, &y, sizeof x) != 0) return 0;
    }
    return 1;
}

static int zero_ch(const float *a, int ca, int ia, size_t n) {
    size_t i;
    for (i = 0; i < n; i++)
        if (a[i * (size_t)ca + (size_t)ia] != 0.0f) return 0;
    return 1;
}

static double ch_peak(const float *a, int ca, int ia, size_t n) {
    double m = 0.0;
    size_t i;
    for (i = 0; i < n; i++) {
        double d = fabs((double)a[i * (size_t)ca + (size_t)ia]);
        if (d > m) m = d;
    }
    return m;
}

static double gain_err(const float *mc, int nch, int ic, const float *st, int ic_st, size_t n, double g) {
    double m = 0.0;
    size_t i;
    for (i = 0; i < n; i++) {
        double d = fabs((double)mc[i * (size_t)nch + (size_t)ic] - (double)st[i * 2u + (size_t)ic_st] * g);
        if (d > m) m = d;
    }
    return m;
}

static int take_pair(const uint8_t *frame, float **pcm, size_t *frames, int *sr, int *ch) {
    uint8_t buf[960];
    memcpy(buf, frame, 480);
    memcpy(buf + 480, frame, 480);
    return sauti_mp3_decode_layer2(buf, sizeof buf, pcm, frames, sr, ch);
}

static int layer2_mc(void) {
    uint8_t stereo[480], frame[480], bad[480];
    float *st = NULL, *pcm = NULL;
    size_t nst = 0, nfr = 0, crc_bit = 0;
    int sr = 0, ch = 0, ssr = 0, sch = 0;
    double s2, g0, g1, e0, e1, ec;
    const double tol = 1e-3;
    Bw b;
    memset(stereo, 0, sizeof stereo);
    stereo[0] = 0xFF;
    stereo[1] = 0xFD;
    stereo[2] = 0x94;
    stereo[3] = 0x00;
    b.p = stereo;
    b.bit = 32;
    {
        int sb, c, gr;
        for (sb = 0; sb < 27; sb++) {
            for (c = 0; c < 2; c++) bw_put(&b, sb == 0 ? 1u : 0u, nbal_b2a(sb));
        }
        for (c = 0; c < 2; c++) bw_put(&b, 2u, 2);
        for (c = 0; c < 2; c++) bw_put(&b, 0u, 6);
        for (gr = 0; gr < 12; gr++) {
            for (c = 0; c < 2; c++) bw_put(&b, 1u, 5);
        }
    }
    if (take_pair(stereo, &st, &nst, &ssr, &sch) != 0 || !st || nst != 2304 || ssr != 48000 || sch != 2 || ch_peak(st, 2, 0, nst) < 0.01) {
        fprintf(stderr, "mc: stereo bazowe\n");
        free(st);
        return -1;
    }
    /* 3/0 procedura 3: 0 01 00 0 0 11 000 0 0 0 0 */
    if (build_l2_mc(frame, 0x2180u, 2, 1, 0, NULL) != 0 || take_pair(frame, &pcm, &nfr, &sr, &ch) != 0 || !pcm || nfr != 2304 || ch != 3 ||
        !same_ch(pcm, 3, 0, st, 2, 0, nfr) || !same_ch(pcm, 3, 1, st, 2, 1, nfr) || !zero_ch(pcm, 3, 2, nfr)) {
        fprintf(stderr, "mc: 3/0 proc 3\n");
        free(pcm);
        free(st);
        return -1;
    }
    {
        uint8_t pair[960];
        memcpy(pair, frame, 480);
        memcpy(pair + 480, frame, 480);
        if (check_stream("mc30", pair, sizeof pair, pcm, nfr, ch) != 0) {
            free(pcm);
            free(st);
            return -1;
        }
    }
    free(pcm);
    pcm = NULL;
    printf("  mc 3/0 proc 3: L/R bit w bit, C = 0\n");
    /* 3/2 procedura 3: 0 01 10 0 0 11 000 0 0 0 0 */
    if (build_l2_mc(frame, 0x3180u, 3, 3, 0, NULL) != 0 || take_pair(frame, &pcm, &nfr, &sr, &ch) != 0 || !pcm || nfr != 2304 || ch != 5 ||
        !same_ch(pcm, 5, 0, st, 2, 0, nfr) || !same_ch(pcm, 5, 1, st, 2, 1, nfr) || !zero_ch(pcm, 5, 2, nfr) || !zero_ch(pcm, 5, 3, nfr) ||
        !zero_ch(pcm, 5, 4, nfr)) {
        fprintf(stderr, "mc: 3/2 proc 3\n");
        free(pcm);
        free(st);
        return -1;
    }
    {
        uint8_t pair[960];
        memcpy(pair, frame, 480);
        memcpy(pair + 480, frame, 480);
        if (check_stream("mc32", pair, sizeof pair, pcm, nfr, ch) != 0) {
            free(pcm);
            free(st);
            return -1;
        }
    }
    free(pcm);
    pcm = NULL;
    printf("  mc 3/2 proc 3: L/R bit w bit, C/LS/RS = 0\n");
    /* Procedura 0, T2 takie samo jak Lo i Ro: L i R mają być zerem. */
    if (build_l2_mc(frame, 0x2000u, 2, 1, 1, NULL) != 0 || take_pair(frame, &pcm, &nfr, &sr, &ch) != 0 || !pcm || nfr != 2304 || ch != 3 ||
        !zero_ch(pcm, 3, 0, nfr) || !zero_ch(pcm, 3, 1, nfr) || ch_peak(pcm, 3, 2, nfr) < 0.01) {
        fprintf(stderr, "mc: proc 0 odejmowanie\n");
        free(pcm);
        free(st);
        return -1;
    }
    s2 = sqrt(2.0);
    ec = gain_err(pcm, 3, 2, st, 0, nfr, s2 * (1.0 + s2));
    if (ec > tol) {
        fprintf(stderr, "mc: waga centrum %.3e\n", ec);
        free(pcm);
        free(st);
        return -1;
    }
    free(pcm);
    pcm = NULL;
    printf("  mc proc 0 T2=Lo: L/R = 0, C waga %.3e\n", ec);
    g0 = 1.0 + s2;
    if (build_l2_mc(frame, 0x2000u, 2, 1, 0, NULL) != 0 || take_pair(frame, &pcm, &nfr, &sr, &ch) != 0 || !pcm || ch != 3 || !zero_ch(pcm, 3, 2, nfr)) {
        fprintf(stderr, "mc: proc 0 bez T2\n");
        free(pcm);
        free(st);
        return -1;
    }
    e0 = gain_err(pcm, 3, 0, st, 0, nfr, g0);
    if (gain_err(pcm, 3, 1, st, 1, nfr, g0) > e0) e0 = gain_err(pcm, 3, 1, st, 1, nfr, g0);
    if (e0 > tol) {
        fprintf(stderr, "mc: proc 0 skala %.3e\n", e0);
        free(pcm);
        free(st);
        return -1;
    }
    free(pcm);
    pcm = NULL;
    g1 = 1.5 + 0.5 * s2;
    if (build_l2_mc(frame, 0x2080u, 2, 1, 0, NULL) != 0 || take_pair(frame, &pcm, &nfr, &sr, &ch) != 0 || !pcm || ch != 3 || !zero_ch(pcm, 3, 2, nfr)) {
        fprintf(stderr, "mc: proc 1 bez T2\n");
        free(pcm);
        free(st);
        return -1;
    }
    e1 = gain_err(pcm, 3, 0, st, 0, nfr, g1);
    if (gain_err(pcm, 3, 1, st, 1, nfr, g1) > e1) e1 = gain_err(pcm, 3, 1, st, 1, nfr, g1);
    if (e1 > tol) {
        fprintf(stderr, "mc: proc 1 skala %.3e\n", e1);
        free(pcm);
        free(st);
        return -1;
    }
    free(pcm);
    pcm = NULL;
    printf("  mc skala: proc 0 %.3e, proc 1 %.3e\n", e0, e1);
    if (build_l2_mc(bad, 0x2180u, 2, 1, 0, &crc_bit) != 0) {
        free(st);
        return -1;
    }
    bad[crc_bit >> 3] ^= (uint8_t)(1u << (7 - (int)(crc_bit & 7)));
    if (take_pair(bad, &pcm, &nfr, &sr, &ch) != 0 || !pcm || nfr != nst || ch != 2 || memcmp(pcm, st, nst * 2u * sizeof(float)) != 0) {
        fprintf(stderr, "mc: zła suma CRC\n");
        free(pcm);
        free(st);
        return -1;
    }
    free(pcm);
    free(st);
    printf("  mc zła suma: stereo bit w bit\n");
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
    if (trailing_tags() != 0) return 1;
    if (one_emphasis_l2(dir) != 0) return 1;
    if (layer2_mc() != 0) return 1;
    if (free_l2_ceilings() != 0) return 1;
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
    if (one_dual(dir, "d48s192", 48000, 192000) != 0) g_fail = 1;
    if (one_dual(dir, "d44s192", 44100, 192000) != 0) g_fail = 1;
    if (one_dual(dir, "d32s192", 32000, 192000) != 0) g_fail = 1;
    if (one_dual(dir, "d22s80", 22050, 80000) != 0) g_fail = 1;
    if (one_m25(dir, "m11", 11025, 0, 3, 0, 64, 8, 0, 0) != 0) g_fail = 1;
    if (one_m25(dir, "s8", 8000, 2, 0, 0, 160, 14, 0, 0) != 0) g_fail = 1;
    if (one_m25(dir, "d8", 8000, 2, 2, 0, 160, 14, 0, 0) != 0) g_fail = 1;
    if (one_m25(dir, "j12", 12000, 1, 1, 1, 128, 12, 0, 0) != 0) g_fail = 1;
    if (one_m25(dir, "p11", 11025, 0, 3, 0, 64, 8, 1, 0) != 0) g_fail = 1;
    if (one_m25(dir, "c12", 12000, 1, 3, 0, 96, 10, 0, 1) != 0) g_fail = 1;
    if (free_l2_alternating(dir) != 0) g_fail = 1;
    if (g_fail) {
        fprintf(stderr, "mp2 layer2: FAIL\n");
        return 1;
    }
    printf("mp2 layer2: PASS\n");
    return 0;
}
