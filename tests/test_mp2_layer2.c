/* MPEG-1 Layer II: własny dekoder kontra ffmpeg mp2float.
   ffmpeg mp2 tylko koduje pliki testowe. Sonda i odtwarzacz zostają przy Layer III. */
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

static int reject_lsf(const char *dir) {
    char pcm[512], mp2[512], cmd[1200];
    uint8_t *bytes = NULL;
    float *pcm_out = (float *)0x1;
    size_t nbyte = 0, frames = 3;
    int sr = 9, ch = 9;
    snprintf(pcm, sizeof pcm, "%s/lsf.pcm", dir);
    snprintf(mp2, sizeof mp2, "%s/lsf.mp2", dir);
    if (write_pcm(pcm, 22050, 1, 1152 * 8) != 0) return -1;
    snprintf(cmd, sizeof cmd,
             "ffmpeg -hide_banner -nostdin -loglevel error -y -f s16le -ar 22050 -ac 1 -i '%s' "
             "-c:a mp2 -b:a 64000 -id3v2_version 0 -write_id3v1 0 '%s'",
             pcm, mp2);
    if (run(cmd) != 0) return -1;
    if (load_file(mp2, &bytes, &nbyte) != 0) return -1;
    if (sauti_mp3_decode_layer2(bytes, nbyte, &pcm_out, &frames, &sr, &ch) != -1 || pcm_out != NULL) {
        fprintf(stderr, "lsf: Layer II przyjął MPEG-2\n");
        free(pcm_out);
        free(bytes);
        return -1;
    }
    free(bytes);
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
    if (reject_lsf(dir) != 0) g_fail = 1;
    if (g_fail) {
        fprintf(stderr, "mp2 layer2: FAIL\n");
        return 1;
    }
    printf("mp2 layer2: PASS\n");
    return 0;
}
