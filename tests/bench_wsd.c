/* One second of deterministic DSD bits per configuration. Compare memory and buffered file input. */
#define _POSIX_C_SOURCE 200809L
#include "sauti_decoder_wsd.h"
#include "maktabasauti/maktabasauti_codec.h"
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

extern const maktabasauti_codec_t maktabasauti_wsd_desc;

static int64_t pull(void *user, maktabasauti_reader_t *rd, void *dst, size_t count) {
    FILE *f = user;
    (void)rd;
    size_t n = fread(dst, 1, count, f);
    return ferror(f) ? MAKTABASAUTI_E_IO : (int64_t)n;
}

static void *allocate(void *user, size_t size) {
    (void)user;
    return malloc(size);
}

static void release(void *user, void *ptr) {
    (void)user;
    free(ptr);
}

static int file_run(const uint8_t *data, size_t size, const float *ref,
                    unsigned rate, unsigned ch, double *elapsed) {
    const maktabasauti_codec_t *codec = &maktabasauti_wsd_desc;
    maktabasauti_host_t host = {0};
    maktabasauti_stream_info_t info;
    void *state = NULL;
    float buf[2048];
    FILE *f = tmpfile();
    if (!f) return 1;
    int failed = 1;
    if (fwrite(data,1,size,f) != size || fseek(f,0,SEEK_SET)) goto finish;
    host.struct_size = sizeof host;
    host.user = f;
    host.alloc = allocate;
    host.free = release;
    host.read = pull;
    double start = now();
    if (codec->open(codec,&host,NULL,&info,&state) != MAKTABASAUTI_OK) goto finish;
    if (info.channels != ch || info.sample_rate != rate) goto finish;
    size_t done = 0, got;
    for (;;) {
        maktabasauti_result_t r = codec->read(state,buf,1024,&got);
        if (r == MAKTABASAUTI_EOF && !got) break;
        if (r || !got || got > 1024 || got > rate-done) goto finish;
        if (memcmp(buf,ref+done*ch,got*ch*sizeof(float))) goto finish;
        done += got;
    }
    *elapsed = 1000*(now()-start);
    failed = done != rate;
finish:
    if (state) codec->close(state);
    fclose(f);
    return failed;
}

static int measure(uint8_t *p, unsigned ch, unsigned rate, unsigned step) {
    const SautiDecoderOps *ops = &sauti_decoder_wsd_ops;
    unsigned hz = rate * step * 8;
    p[44] = ch;
    for (int j = 0; j < 4; j++) p[36+j] = (uint8_t)(hz >> (24-8*j));
    SautiPcmInfo info;
    float pcm[96000*2];
    double start = now();
    void *s = ops->open(p, 2048 + rate*step*ch, &info);
    double ready = now();
    if (!s) return 1;
    size_t n = 0, k;
    while (n < rate && (k = ops->read(s, pcm+n*ch, rate-n < 1024 ? rate-n : 1024))) n += k;
    double end = now();
    ops->close(s);
    if (n != rate || info.channels != ch || info.sample_rate != rate) return 1;
    double file_ms;
    if (file_run(p,2048+rate*step*ch,pcm,rate,ch,&file_ms)) return 1;
    printf("%u %u %.2f %.2f %.2f\n", ch, hz, 1000*(ready-start), 1000*(end-ready), file_ms);
    return 0;
}

int main(void) {
    size_t size = 2048 + 96000*64;
    uint8_t *p = calloc(1,size);
    if (!p) return 1;
    memcpy(p,"1bit",4);
    uint32_t x = 1;
    for (size_t i = 2048; i < size; i++) {
        x = x*1664525u + 1013904223u;
        p[i] = (uint8_t)(x >> 24);
    }
    puts("channels DSD_Hz open_ms memory_decode_ms file_open_decode_compare_ms");
    int failed = 0;
    for (unsigned ch = 1; ch <= 2; ch++)
        for (unsigned rate = 88200; rate <= 96000; rate += 7800)
            for (unsigned step = 4; step <= 32; step *= 2)
                failed |= measure(p,ch,rate,step);
    free(p);
    return failed;
}
