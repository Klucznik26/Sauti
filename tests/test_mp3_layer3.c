/* Layer III (MPEG-1/2/2.5): własny dekoder kontra ffmpeg mp3float.
   libmp3lame i lame tylko kodują pliki testowe. minimp3 nie jest linkowany.
   lame -p dokłada CRC-16. Zła suma ma zmienić PCM i zostawić długość.
   --freeformat porównujemy ze zwykłym plikiem LAME o tym samym bitrate. */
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

/* Ten sam PCM co jednorazowy odczyt: porcje nie na granicy ramki, seek(0),
   seek w przód od środka próbki i odrzucenie pozycji za końcem. */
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
    uint64_t total = 0;
    uint64_t mid;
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

static void diagnose(const float *a, const float *b, size_t na, size_t nb) {
    size_t n = na < nb ? na : nb;
    size_t i;
    double ea = 0.0, eb = 0.0;
    int shown = 0;
    for (i = 0; i < n; i++) {
        ea += (double)a[i] * (double)a[i];
        eb += (double)b[i] * (double)b[i];
        if (shown < 6 && fabs((double)a[i] - (double)b[i]) > 0.05) {
            fprintf(stderr, "  próbka %zu nasza %.8g wzorzec %.8g\n", i, (double)a[i], (double)b[i]);
            shown++;
        }
    }
    fprintf(stderr, "  energia nasza/wzorzec %.6g / %.6g\n", ea, eb);
}

static int one_cfg(const char *dir, const char *name, int rate, int ch, const char *enc, int lsf, int xing) {
    char pcm[512], mp3[512], ref[512], cmd[1200];
    uint8_t *bytes = NULL;
    float *ours = NULL, *theirs = NULL;
    size_t nbyte = 0, nref = 0, nours, frames = 0;
    int sr = 0, och = 0, rc;
    double d;
    int n = rate * 4 / 10;
    if (lsf && n < 576 * 12) n = 576 * 12;
    snprintf(pcm, sizeof pcm, "%s/%s.pcm", dir, name);
    snprintf(mp3, sizeof mp3, "%s/%s.mp3", dir, name);
    snprintf(ref, sizeof ref, "%s/%s.f32", dir, name);
    if (write_pcm(pcm, rate, ch, n) != 0) {
        fprintf(stderr, "%s: zapis pcm\n", name);
        return -1;
    }
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -f s16le -ar %d -ac %d -i '%s' "
             "-c:a libmp3lame %s -write_xing %d -id3v2_version 0 -write_id3v1 0 '%s'",
             rate, ch, pcm, enc, xing ? 1 : 0, mp3);
    if (run(cmd) != 0) return -1;
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -c:a mp3float -i '%s' -f f32le '%s'",
             mp3, ref);
    if (run(cmd) != 0) return -1;
    if (load_file(mp3, &bytes, &nbyte) != 0) return -1;
    rc = (lsf ? sauti_mp3_decode_layer3 : sauti_mp3_decode_mpeg1)(bytes, nbyte, &ours, &frames, &sr, &och);
    if (lsf) {
        float *rejected = (float *)0x1;
        size_t rf = 3;
        int rsr = 9, rch = 9;
        if (sauti_mp3_decode_mpeg1(bytes, nbyte, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
            fprintf(stderr, "%s: MPEG-1 przyjął ramkę LSF\n", name);
            free(rejected);
            free(bytes);
            free(ours);
            return -1;
        }
    }
    if (rc == 0 && ours && check_stream(name, bytes, nbyte, ours, frames, och) != 0) {
        free(bytes);
        free(ours);
        return -1;
    }
    free(bytes);
    if (rc != 0 || !ours) {
        fprintf(stderr, "%s: dekoder zwrócił %d\n", name, rc);
        free(ours);
        return -1;
    }
    theirs = read_f32(ref, &nref);
    if (!theirs) {
        free(ours);
        return -1;
    }
    nours = frames * (size_t)och;
    d = max_abs(ours, theirs, nours < nref ? nours : nref);
    printf("%s %d Hz %d kanał(y) %s: nasze %zu wzorzec %zu max|d| %.3e sr %d ch %d\n",
           name, rate, ch, enc, nours, nref, d, sr, och);
    if (nours != nref || sr != rate || och != ch || d > 2.0e-4) {
        fprintf(stderr, "FAIL %s\n", name);
        diagnose(ours, theirs, nours, nref);
        g_fail++;
        free(ours);
        free(theirs);
        return -1;
    }
    free(ours);
    free(theirs);
    return 0;
}

static size_t skip_id3v2(const uint8_t *p, size_t n) {
    size_t sz, total;
    if (n < 10 || p[0] != 'I' || p[1] != 'D' || p[2] != '3') return 0;
    if ((p[6] | p[7] | p[8] | p[9]) & 0x80) return 0;
    sz = ((size_t)(p[6] & 0x7f) << 21) | ((size_t)(p[7] & 0x7f) << 14) | ((size_t)(p[8] & 0x7f) << 7) | (size_t)(p[9] & 0x7f);
    total = 10u + sz + ((p[5] & 0x10) ? 10u : 0u);
    if (total > n) return 0;
    return total;
}

static int hdr_len(const uint8_t *p, size_t n, int *crc) {
    static const int br1[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
    static const int br2[16] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
    static const int sr1[3] = {44100, 48000, 32000};
    static const int sr2[3] = {22050, 24000, 16000};
    static const int sr25[3] = {11025, 12000, 8000};
    uint32_t w;
    int ver, bri, sri, kbps, sr, mul, fl;
    if (n < 4) return -1;
    w = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    if ((w >> 21) != 0x7FFu || ((w >> 17) & 3u) != 1u) return -1;
    ver = (int)((w >> 19) & 3u);
    bri = (int)((w >> 12) & 15u);
    sri = (int)((w >> 10) & 3u);
    if (ver == 1 || bri == 0 || bri == 15 || sri > 2) return -1;
    if (ver == 3) {
        kbps = br1[bri];
        sr = sr1[sri];
        mul = 144000;
    } else if (ver == 2) {
        kbps = br2[bri];
        sr = sr2[sri];
        mul = 72000;
    } else {
        kbps = br2[bri];
        sr = sr25[sri];
        mul = 72000;
    }
    fl = mul * kbps / sr + (int)((w >> 9) & 1u);
    if (fl < 4) return -1;
    if (crc) *crc = ((w >> 16) & 1u) == 0;
    return fl;
}

/* Pierwsza ramka potwierdzona następną. Potem krok o długość ramki. */
static int count_frames(const uint8_t *b, size_t n, size_t *first) {
    size_t off = skip_id3v2(b, n);
    int count = 0;
    int fl;
    while (off + 8 <= n) {
        fl = hdr_len(b + off, n - off, NULL);
        if (fl >= 6 && off + (size_t)fl + 4 <= n && hdr_len(b + off + (size_t)fl, n - off - (size_t)fl, NULL) > 0) break;
        off++;
    }
    if (off + 8 > n) return -1;
    *first = off;
    while (off + 4 <= n) {
        fl = hdr_len(b + off, n - off, NULL);
        if (fl < 6 || off + (size_t)fl > n) break;
        count++;
        off += (size_t)fl;
    }
    return count;
}

static int flip_frame_crc(uint8_t *b, size_t n, int which) {
    size_t off = 0;
    int count = count_frames(b, n, &off);
    int i, fl, crc;
    if (count < 4 || which < 1 || which >= count - 1) return -1;
    for (i = 0; i < which; i++) {
        fl = hdr_len(b + off, n - off, &crc);
        if (fl < 6) return -1;
        off += (size_t)fl;
    }
    fl = hdr_len(b + off, n - off, &crc);
    if (fl < 6 || !crc) return -1;
    b[off + 4] ^= 0x01u;
    return which;
}

static int one_crc(const char *dir, const char *name, int rate, int ch, int kbps, int lsf) {
    char pcm[512], wav[512], mp3[512], ref[512], cmd[1600];
    uint8_t *bytes = NULL, *badb = NULL;
    float *ours = NULL, *theirs = NULL, *bad = NULL;
    size_t nbyte = 0, nref = 0, nours, frames = 0, bad_frames = 0, i;
    int sr = 0, och = 0, rc, bsr = 0, bch = 0, nfr, which;
    double d, dbad;
    int n = rate * 4 / 10;
    if (lsf && n < 576 * 12) n = 576 * 12;
    snprintf(pcm, sizeof pcm, "%s/%s.pcm", dir, name);
    snprintf(wav, sizeof wav, "%s/%s.wav", dir, name);
    snprintf(mp3, sizeof mp3, "%s/%s.mp3", dir, name);
    snprintf(ref, sizeof ref, "%s/%s.f32", dir, name);
    if (write_pcm(pcm, rate, ch, n) != 0) return -1;
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -f s16le -ar %d -ac %d -i '%s' -f wav '%s'",
             rate, ch, pcm, wav);
    if (run(cmd) != 0) return -1;
    snprintf(cmd, sizeof cmd,
             "/usr/bin/lame --quiet --noreplaygain --nohist -p -q 0 -b %d '%s' '%s'",
             kbps, wav, mp3);
    if (run(cmd) != 0) return -1;
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -c:a mp3float -i '%s' -f f32le '%s'",
             mp3, ref);
    if (run(cmd) != 0) return -1;
    if (load_file(mp3, &bytes, &nbyte) != 0) return -1;
    rc = (lsf ? sauti_mp3_decode_layer3 : sauti_mp3_decode_mpeg1)(bytes, nbyte, &ours, &frames, &sr, &och);
    if (lsf) {
        float *rejected = (float *)0x1;
        size_t rf = 3;
        int rsr = 9, rch = 9;
        if (sauti_mp3_decode_mpeg1(bytes, nbyte, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
            fprintf(stderr, "%s: MPEG-1 przyjął ramkę LSF\n", name);
            free(rejected);
            free(bytes);
            free(ours);
            return -1;
        }
    }
    if (rc == 0 && ours && check_stream(name, bytes, nbyte, ours, frames, och) != 0) {
        free(bytes);
        free(ours);
        return -1;
    }
    if (rc != 0 || !ours) {
        fprintf(stderr, "%s: dekoder zwrócił %d\n", name, rc);
        free(bytes);
        free(ours);
        return -1;
    }
    theirs = read_f32(ref, &nref);
    if (!theirs) {
        free(bytes);
        free(ours);
        return -1;
    }
    nours = frames * (size_t)och;
    d = max_abs(ours, theirs, nours < nref ? nours : nref);
    printf("%s %d Hz %d kanał(y) lame -p %dk: nasze %zu wzorzec %zu max|d| %.3e sr %d ch %d\n",
           name, rate, ch, kbps, nours, nref, d, sr, och);
    if (nours != nref || sr != rate || och != ch || d > 2.0e-4) {
        fprintf(stderr, "FAIL %s\n", name);
        diagnose(ours, theirs, nours, nref);
        free(bytes);
        free(ours);
        free(theirs);
        return -1;
    }
    badb = (uint8_t *)malloc(nbyte);
    if (!badb) {
        free(bytes);
        free(ours);
        free(theirs);
        return -1;
    }
    memcpy(badb, bytes, nbyte);
    nfr = count_frames(badb, nbyte, &i);
    which = nfr / 2;
    if (which < 2) which = 2;
    if (flip_frame_crc(badb, nbyte, which) != which) {
        fprintf(stderr, "%s: brak ramki CRC do zepsucia (ramek %d)\n", name, nfr);
        free(badb);
        free(bytes);
        free(ours);
        free(theirs);
        return -1;
    }
    rc = (lsf ? sauti_mp3_decode_layer3 : sauti_mp3_decode_mpeg1)(badb, nbyte, &bad, &bad_frames, &bsr, &bch);
    if (rc != 0 || !bad || bad_frames != frames || bsr != sr || bch != och) {
        fprintf(stderr, "%s: zła CRC zmieniła długość albo odrzuciła plik (%d, %zu)\n", name, rc, bad_frames);
        free(bad);
        free(badb);
        free(bytes);
        free(ours);
        free(theirs);
        return -1;
    }
    for (i = 0; i < nours; i++) {
        if (!isfinite((double)bad[i])) {
            fprintf(stderr, "%s: próbka %zu nie jest skończona\n", name, i);
            free(bad);
            free(badb);
            free(bytes);
            free(ours);
            free(theirs);
            return -1;
        }
    }
    dbad = max_abs(ours, bad, nours);
    if (dbad == 0.0 || check_stream(name, badb, nbyte, bad, bad_frames, bch) != 0) {
        fprintf(stderr, "%s: zła CRC nie zmieniła PCM albo strumień się rozjechał\n", name);
        free(bad);
        free(badb);
        free(bytes);
        free(ours);
        free(theirs);
        return -1;
    }
    printf("%s: bit CRC ramki %d zmienia PCM (max|d| %.3e), długość %zu\n", name, which, dbad, bad_frames);
    free(bad);
    free(badb);
    free(bytes);
    free(ours);
    free(theirs);
    return 0;
}

/* Ten sam sygnał, zwykły LAME i --freeformat. ffmpeg nie otwiera free format. */
static int one_free(const char *dir, const char *name, int rate, int ch, int kbps, int lsf) {
    char pcm[512], wav[512], plain[512], fr[512], ref[512], cmd[1600];
    uint8_t *plain_b = NULL, *free_b = NULL;
    float *plain_pcm = NULL, *free_pcm = NULL, *theirs = NULL;
    size_t nb_plain = 0, nb_free = 0, nref = 0, nplain = 0, nfree = 0, frames_p = 0, frames_f = 0, at;
    int sr_p = 0, ch_p = 0, sr_f = 0, ch_f = 0, rc;
    double d_ref, d_free;
    uint32_t w;
    int n = rate * 4 / 10;
    if (lsf && n < 576 * 12) n = 576 * 12;
    snprintf(pcm, sizeof pcm, "%s/%s.pcm", dir, name);
    snprintf(wav, sizeof wav, "%s/%s.wav", dir, name);
    snprintf(plain, sizeof plain, "%s/%s-n.mp3", dir, name);
    snprintf(fr, sizeof fr, "%s/%s-f.mp3", dir, name);
    snprintf(ref, sizeof ref, "%s/%s.f32", dir, name);
    if (write_pcm(pcm, rate, ch, n) != 0) return -1;
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -f s16le -ar %d -ac %d -i '%s' -f wav '%s'",
             rate, ch, pcm, wav);
    if (run(cmd) != 0) return -1;
    snprintf(cmd, sizeof cmd, "/usr/bin/lame --quiet --noreplaygain --nohist -b %d '%s' '%s'", kbps, wav, plain);
    if (run(cmd) != 0) return -1;
    snprintf(cmd, sizeof cmd, "/usr/bin/lame --quiet --noreplaygain --nohist --freeformat -b %d '%s' '%s'", kbps, wav, fr);
    if (run(cmd) != 0) return -1;
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -c:a mp3float -i '%s' -f f32le '%s'",
             plain, ref);
    if (run(cmd) != 0) return -1;
    if (load_file(plain, &plain_b, &nb_plain) != 0 || load_file(fr, &free_b, &nb_free) != 0) {
        free(plain_b);
        free(free_b);
        return -1;
    }
    at = skip_id3v2(free_b, nb_free);
    if (at + 4 > nb_free) {
        free(plain_b);
        free(free_b);
        return -1;
    }
    w = ((uint32_t)free_b[at] << 24) | ((uint32_t)free_b[at + 1] << 16) | ((uint32_t)free_b[at + 2] << 8) | free_b[at + 3];
    if ((w >> 21) != 0x7FFu || ((w >> 12) & 15u) != 0) {
        fprintf(stderr, "%s: plik free format nie ma bitrate_index 0\n", name);
        free(plain_b);
        free(free_b);
        return -1;
    }
    rc = (lsf ? sauti_mp3_decode_layer3 : sauti_mp3_decode_mpeg1)(plain_b, nb_plain, &plain_pcm, &frames_p, &sr_p, &ch_p);
    if (rc != 0 || !plain_pcm) {
        fprintf(stderr, "%s: zwykły plik zwrócił %d\n", name, rc);
        free(plain_pcm);
        free(plain_b);
        free(free_b);
        return -1;
    }
    rc = (lsf ? sauti_mp3_decode_layer3 : sauti_mp3_decode_mpeg1)(free_b, nb_free, &free_pcm, &frames_f, &sr_f, &ch_f);
    if (lsf) {
        float *rejected = (float *)0x1;
        size_t rf = 3;
        int rsr = 9, rch = 9;
        if (sauti_mp3_decode_mpeg1(free_b, nb_free, &rejected, &rf, &rsr, &rch) != -1 || rejected != NULL) {
            fprintf(stderr, "%s: MPEG-1 przyjął wolny LSF\n", name);
            free(rejected);
            free(plain_pcm);
            free(free_pcm);
            free(plain_b);
            free(free_b);
            return -1;
        }
    }
    if (rc != 0 || !free_pcm) {
        fprintf(stderr, "%s: free format zwrócił %d\n", name, rc);
        free(plain_pcm);
        free(free_pcm);
        free(plain_b);
        free(free_b);
        return -1;
    }
    if (check_stream(name, free_b, nb_free, free_pcm, frames_f, ch_f) != 0) {
        free(plain_pcm);
        free(free_pcm);
        free(plain_b);
        free(free_b);
        return -1;
    }
    theirs = read_f32(ref, &nref);
    if (!theirs) {
        free(plain_pcm);
        free(free_pcm);
        free(plain_b);
        free(free_b);
        return -1;
    }
    nplain = frames_p * (size_t)ch_p;
    nfree = frames_f * (size_t)ch_f;
    d_ref = max_abs(plain_pcm, theirs, nplain < nref ? nplain : nref);
    d_free = max_abs(free_pcm, plain_pcm, nfree < nplain ? nfree : nplain);
    printf("%s %d Hz %d kanał(y) free %dk: zwykły %zu wzorzec %zu max|d| %.3e; free %zu max|d| do zwykłego %.3e\n",
           name, rate, ch, kbps, nplain, nref, d_ref, nfree, d_free);
    if (nplain != nref || sr_p != rate || ch_p != ch || d_ref > 2.0e-4 || nfree != nplain || sr_f != rate || ch_f != ch || d_free > 2.0e-4) {
        fprintf(stderr, "FAIL %s\n", name);
        diagnose(free_pcm, plain_pcm, nfree, nplain);
        free(theirs);
        free(plain_pcm);
        free(free_pcm);
        free(plain_b);
        free(free_b);
        return -1;
    }
    free(theirs);
    free(plain_pcm);
    free(free_pcm);
    free(plain_b);
    free(free_b);
    return 0;
}

int main(void) {
    const char *dir = "/tmp/sauti-mp3-layer3";
    uint8_t junk[64];
    uint8_t mpeg2[8] = {0xFF, 0xE3, 0x18, 0xC4, 0, 0, 0, 0};
    float *pcm = (float *)0x1;
    size_t frames = 7;
    int sr = 1, ch = 1;
    memset(junk, 0x11, sizeof junk);
    if (mkdir(dir, 0700) != 0 && errno != EEXIST) {
        perror("mkdir");
        return 1;
    }
    if (sauti_mp3_decode_mpeg1(junk, sizeof junk, &pcm, &frames, &sr, &ch) != -1 || pcm != NULL) {
        fprintf(stderr, "FAIL: śmieci nie zostały odrzucone\n");
        free(pcm);
        return 1;
    }
    pcm = (float *)0x1;
    if (sauti_mp3_decode_mpeg1(mpeg2, sizeof mpeg2, &pcm, &frames, &sr, &ch) != -1 || pcm != NULL) {
        fprintf(stderr, "FAIL: MPEG-2 nie został odrzucony\n");
        free(pcm);
        return 1;
    }
    if (one_cfg(dir, "m441", 44100, 1, "-b:a 128k", 0, 0) != 0) return 1;
    if (one_cfg(dir, "s441js0", 44100, 2, "-b:a 128k -joint_stereo 0", 0, 0) != 0) return 1;
    if (one_cfg(dir, "s441js", 44100, 2, "-b:a 128k -joint_stereo 1", 0, 0) != 0) return 1;
    if (one_cfg(dir, "s48", 48000, 2, "-b:a 160k -joint_stereo 0", 0, 0) != 0) return 1;
    if (one_cfg(dir, "m32", 32000, 1, "-b:a 96k", 0, 0) != 0) return 1;
    if (one_cfg(dir, "s441lo", 44100, 2, "-b:a 64k -joint_stereo 1", 0, 0) != 0) return 1;
    if (one_cfg(dir, "s32", 32000, 2, "-b:a 128k -joint_stereo 1", 0, 0) != 0) return 1;
    if (one_cfg(dir, "m22", 22050, 1, "-b:a 64k", 1, 0) != 0) return 1;
    if (one_cfg(dir, "s22js0", 22050, 2, "-b:a 96k -joint_stereo 0", 1, 0) != 0) return 1;
    if (one_cfg(dir, "s22js", 22050, 2, "-b:a 64k -joint_stereo 1", 1, 0) != 0) return 1;
    if (one_cfg(dir, "s24", 24000, 2, "-b:a 80k -joint_stereo 0", 1, 0) != 0) return 1;
    if (one_cfg(dir, "m16", 16000, 1, "-b:a 64k", 1, 0) != 0) return 1;
    if (one_cfg(dir, "s16", 16000, 2, "-b:a 48k -joint_stereo 1", 1, 0) != 0) return 1;
    if (one_cfg(dir, "m11", 11025, 1, "-b:a 32k", 1, 0) != 0) return 1;
    if (one_cfg(dir, "s12", 12000, 2, "-b:a 40k -joint_stereo 0", 1, 0) != 0) return 1;
    if (one_cfg(dir, "m8", 8000, 1, "-b:a 24k", 1, 0) != 0) return 1;
    if (one_cfg(dir, "s8", 8000, 2, "-b:a 32k -joint_stereo 1", 1, 0) != 0) return 1;
    if (one_cfg(dir, "g441", 44100, 1, "-b:a 128k", 0, 1) != 0) return 1;
    if (one_cfg(dir, "g441js", 44100, 2, "-b:a 128k -joint_stereo 1", 0, 1) != 0) return 1;
    if (one_cfg(dir, "g22", 22050, 1, "-b:a 64k", 1, 1) != 0) return 1;
    if (one_cfg(dir, "g8", 8000, 2, "-b:a 32k -joint_stereo 1", 1, 1) != 0) return 1;
    if (one_crc(dir, "c441", 44100, 1, 128, 0) != 0) return 1;
    if (one_crc(dir, "c441s", 44100, 2, 128, 0) != 0) return 1;
    if (one_crc(dir, "c22", 22050, 1, 64, 1) != 0) return 1;
    {
        uint8_t fr[2000];
        float *pcm = (float *)0x1;
        size_t frames = 3;
        int sr = 1, ch = 1;
        memset(fr, 0, sizeof fr);
        fr[0] = 0xFF;
        fr[1] = 0xFB;
        if (sauti_mp3_decode_layer3(fr, sizeof fr, &pcm, &frames, &sr, &ch) != -1 || pcm != NULL) {
            fprintf(stderr, "FAIL: sam nagłówek free format został przyjęty\n");
            free(pcm);
            return 1;
        }
    }
    if (one_free(dir, "f441", 44100, 1, 128, 0) != 0) return 1;
    if (one_free(dir, "f441s", 44100, 2, 128, 0) != 0) return 1;
    if (one_free(dir, "f22", 22050, 1, 64, 1) != 0) return 1;
    if (g_fail) return 1;
    printf("mp3 layer3: PASS\n");
    return 0;
}
