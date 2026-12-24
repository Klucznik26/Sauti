#ifndef SAUTI_WSD_FILE_H
#define SAUTI_WSD_FILE_H
#include "sauti_decoder_wsd.h"
#include "maktabasauti/maktabasauti_codec.h"
#include <stdio.h>
#include <stdlib.h>

extern const maktabasauti_codec_t maktabasauti_wsd_desc;

typedef struct {
    FILE *file;
    long length;
    unsigned channels;
    maktabasauti_host_t host;
    void *state;
} WsdFile;

static void *wf_alloc(void *user, size_t n) { (void)user; return malloc(n); }
static void wf_free(void *user, void *p) { (void)user; free(p); }

static int64_t wf_read(void *user, maktabasauti_reader_t *rd, void *buf, size_t n) {
    WsdFile *w = user;
    (void)rd;
    size_t got = fread(buf,1,n,w->file);
    return got || !ferror(w->file) ? (int64_t)got : MAKTABASAUTI_E_IO;
}

static int64_t wf_size(void *user, maktabasauti_reader_t *rd) {
    (void)rd;
    return ((WsdFile *)user)->length;
}

static int64_t wf_seek(void *user, maktabasauti_reader_t *rd, int64_t off, int whence) {
    WsdFile *w = user;
    (void)rd;
    if (whence != SEEK_SET || off < 0 || off > w->length) return MAKTABASAUTI_E_OUT_OF_RANGE;
    return fseek(w->file,(long)off,SEEK_SET) ? MAKTABASAUTI_E_IO : off;
}

static uint32_t wf_flags(void *user, maktabasauti_reader_t *rd) {
    (void)user;
    (void)rd;
    return MAKTABASAUTI_INPUT_SEEKABLE;
}

static size_t wf_pcm(void *ctx, float *out, size_t frames) {
    WsdFile *w = ctx;
    size_t done = 0;
    while (done < frames) {
        size_t got = 0;
        maktabasauti_result_t r = maktabasauti_wsd_desc.read(w->state,out,frames-done,&got);
        /* FIR overshoot can exceed full scale. Limit only the SDL output,
         * preserving the floating-point codec output for other hosts. */
        for (size_t i = 0; i < got*w->channels; i++) {
            if (out[i] > 1.0f) out[i] = 1.0f;
            else if (out[i] < -1.0f) out[i] = -1.0f;
        }
        done += got;
        if (r != MAKTABASAUTI_OK || !got) break;
        out += got*w->channels;
    }
    return done;
}

static int wf_jump(void *ctx, uint64_t frame) {
    WsdFile *w = ctx;
    uint64_t actual;
    return maktabasauti_wsd_desc.seek(w->state,frame,0,&actual) == MAKTABASAUTI_OK;
}

static void wf_close(void *ctx) {
    WsdFile *w = ctx;
    maktabasauti_wsd_desc.close(w->state);
    fclose(w->file);
    free(w);
}

static const SautiDecoderOps wf_ops = {
    "wsd", NULL, NULL, wf_pcm, wf_jump, wf_close
};

/* Take ownership of f only on success. */
static int wf_open(SautiDecoder *d, FILE *f, long length) {
    WsdFile *w = calloc(1,sizeof *w);
    maktabasauti_stream_info_t info;
    if (!w) return 0;
    w->file = f;
    w->length = length;
    w->host.struct_size = sizeof w->host;
    w->host.user = w;
    w->host.alloc = wf_alloc;
    w->host.free = wf_free;
    w->host.read = wf_read;
    w->host.size = wf_size;
    w->host.seek = wf_seek;
    w->host.input_flags = wf_flags;
    if (maktabasauti_wsd_desc.open(&maktabasauti_wsd_desc,&w->host,NULL,&info,&w->state) != MAKTABASAUTI_OK) {
        free(w);
        return 0;
    }
    w->channels = info.channels;
    d->info.channels = info.channels;
    d->info.sample_rate = info.sample_rate;
    d->info.total_frames = info.total_frames;
    d->state = w;
    d->ops = &wf_ops;
    return 1;
}
#endif
