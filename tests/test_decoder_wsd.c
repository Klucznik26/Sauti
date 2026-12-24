#include "sauti_decoder_wsd.h"
#include "maktabasauti/maktabasauti_codec.h"
#include <stdlib.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void put32(uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (24-8*i));
}

extern const maktabasauti_codec_t maktabasauti_wsd_desc;
typedef struct { const uint8_t *p; size_t len, pos; int blocked; size_t chunk; } Input;
static int64_t pull(void *user, maktabasauti_reader_t *rd, void *buf, size_t n) {
    Input *in = user;
    (void)rd;
    if (in->pos == 143 && !in->blocked) { in->blocked = 1; return MAKTABASAUTI_E_WOULD_BLOCK; }
    if (n > in->chunk) n = in->chunk;
    if (in->pos >= in->len) return 0;
    if (n > in->len-in->pos) n = in->len-in->pos;
    memcpy(buf,in->p+in->pos,n);
    in->pos += n;
    return (int64_t)n;
}
static uint32_t flags(void *user, maktabasauti_reader_t *rd) {
    (void)user; (void)rd;
    return MAKTABASAUTI_INPUT_SEEKABLE;
}
static int64_t jump(void *user, maktabasauti_reader_t *rd, int64_t off, int whence) {
    Input *in = user;
    (void)rd;
    assert(!whence && off >= 0);
    in->pos = (size_t)off;
    return off;
}
static void *allocate(void *user, size_t n) { (void)user; return malloc(n); }
static void release(void *user, void *p) { (void)user; free(p); }

static void check_stream(const uint8_t *data, size_t len, const float *ref) {
    const maktabasauti_codec_t *codec = &maktabasauti_wsd_desc;
    Input in = {data,len,0,0,7};
    maktabasauti_host_t h = {0};
    maktabasauti_stream_info_t info;
    void *state = NULL;
    float out[128];
    size_t done = 0, got;
    h.struct_size = sizeof h;
    h.user = &in;
    h.read = pull;
    h.alloc = allocate;
    h.free = release;
    assert(codec->open(codec,&h,NULL,&info,&state) == MAKTABASAUTI_OK);
    assert(in.pos == 45 && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    assert(codec->reset(state) == MAKTABASAUTI_E_NOT_SEEKABLE);
    while (done < 64) {
        maktabasauti_result_t r = codec->read(state,out+2*done,64-done,&got);
        if (r == MAKTABASAUTI_E_WOULD_BLOCK) { assert(!got); continue; }
        assert(r == MAKTABASAUTI_OK);
        assert(got && got <= 64-done);
        done += got;
    }
    assert(codec->read(state,out,1,&got) == MAKTABASAUTI_EOF && !got);
    assert(in.blocked && !memcmp(out,ref,sizeof out));
    codec->close(state);
    in.pos = 0;
    h.seek = jump;
    h.input_flags = flags;
    assert(codec->open(codec,&h,NULL,&info,&state) == MAKTABASAUTI_OK);
    assert(in.pos == 45);
    assert(codec->read(state,out,1,&got) == MAKTABASAUTI_OK && got == 1);
    assert(!memcmp(out,ref,2*sizeof(float)));
    for (unsigned i = 0; i < 64; i++) {
        uint64_t actual;
        assert(codec->seek(state,i,0,&actual) == MAKTABASAUTI_OK && actual == i);
        assert(codec->read(state,out,1,&got) == MAKTABASAUTI_OK && got == 1);
        assert(!memcmp(out,ref+2*i,2*sizeof(float)));
    }
    uint64_t actual;
    assert(codec->seek(state,64,0,&actual) == MAKTABASAUTI_OK);
    assert(codec->read(state,out,1,&got) == MAKTABASAUTI_EOF && !got);
    assert(codec->seek(state,100,0,&actual) == MAKTABASAUTI_OK);
    assert(codec->read(state,out,1,&got) == MAKTABASAUTI_E_TRUNCATED && !got);
    assert(codec->reset(state) == MAKTABASAUTI_OK);
    assert(codec->read(state,out,1,&got) == MAKTABASAUTI_OK && got == 1);
    assert(!memcmp(out,ref,2*sizeof(float)));
    codec->close(state);
}

static void check_refills(void) {
    enum { frames = 4099, header = 128 };
    uint8_t file[header + frames*8] = {0};
    float reference[frames*2], block[2*1031];
    const maktabasauti_codec_t *codec = &maktabasauti_wsd_desc;
    Input in = {file,sizeof file,0,1,8192};
    maktabasauti_host_t h = {0};
    maktabasauti_stream_info_t info;
    void *state = NULL;
    SautiPcmInfo pcm;
    memcpy(file,"1bit",4);
    file[8] = 16;
    put32(file+20,128);
    put32(file+24,header);
    put32(file+36,2822400);
    file[44] = 2;
    uint32_t bits = 1;
    for (size_t i = header; i < sizeof file; i++) {
        bits = bits*1664525u + 1013904223u;
        file[i] = (uint8_t)(bits >> 24);
    }
    void *mem = sauti_decoder_wsd_ops.open(file,sizeof file,&pcm);
    assert(mem && sauti_decoder_wsd_ops.read(mem,reference,frames) == frames);
    sauti_decoder_wsd_ops.close(mem);
    h.struct_size = sizeof h;
    h.user = &in;
    h.read = pull;
    h.alloc = allocate;
    h.free = release;
    for (unsigned cut = 0; cut < 8; cut++) {
        in.pos = 0;
        in.len = sizeof file-cut;
        assert(codec->open(codec,&h,NULL,&info,&state) == MAKTABASAUTI_OK);
        size_t done = 0, got;
        maktabasauti_result_t r;
        while ((r = codec->read(state,block,1031,&got)) == MAKTABASAUTI_OK) {
            assert(got && got <= 1031 && done+got <= frames);
            if (!cut) assert(!memcmp(block,reference+2*done,2*got*sizeof(float)));
            done += got;
        }
        assert(!got && done == frames-(cut != 0));
        assert(r == (cut ? MAKTABASAUTI_E_TRUNCATED : MAKTABASAUTI_EOF));
        codec->close(state);
    }
}

/* Recover the FIR from single-bit changes in a balanced DSD pattern.
 * Check its time orientation and frequency response independently of the LUT. */
static void check_filter(unsigned hz, unsigned step) {
    uint8_t file[128 + 32*32] = {0};
    float pcm[32];
    SautiPcmInfo info;
    const double pi = acos(-1.0);
    double dc = 0, pass = 0, stop = 0, moment = 0;
    memcpy(file,"1bit",4);
    file[8] = 16;
    put32(file+20,128);
    put32(file+24,128);
    put32(file+36,hz*step*8);
    file[44] = 1;
    memset(file+128,0x55,32*step);
    void *state = sauti_decoder_wsd_ops.open(file,128+32*step,&info);
    assert(state && info.sample_rate == hz && info.total_frames == 32);
    for (unsigned bit = 0; bit < 192*step; bit++) {
        uint8_t *byte = file+128+step/2+bit/8;
        unsigned mask = 128u >> (bit%8);
        *byte ^= mask;
        assert(sauti_decoder_wsd_ops.seek(state,12));
        assert(sauti_decoder_wsd_ops.read(state,pcm,1) == 1);
        double weight = pcm[0] * ((*byte & mask) ? 0.5 : -0.5);
        *byte ^= mask;
        double x = bit + 0.5 - 96*step;
        dc += weight;
        moment += weight*x;
        pass += weight*cos(2*pi*20000*x/(hz*step*8));
        stop += weight*cos(pi*hz*x/(hz*step*8));
        if (bit == 96*step) assert(weight > 0.08/step);
    }
    assert(fabs(dc-1) < 1e-5 && fabs(moment) < 1e-4);
    assert(fabs(pass-1) < 0.001 && fabs(stop) < 0.001);
    sauti_decoder_wsd_ops.close(state);
}

int main(void) {
    uint8_t file[2048+512] = {0};
    const SautiDecoderOps *ops[] = {&sauti_decoder_wsd_ops};
    SautiDecoder d = {0};
    float pcm[128], part[32];
    memcpy(file,"1bit",4);
    file[8] = 0x10;
    put32(file+20,128);
    put32(file+24,2048);
    put32(file+36,2822400);
    file[44] = 2;
    for (unsigned i = 2048; i < sizeof file; i+=2) file[i] = 255;
    for (size_t n = 0; n < 2056; n++)
        assert(!sauti_legacy_decoder_open(&d,ops,1,file,n));
    assert(!sauti_legacy_decoder_open(&d,ops,1,file,sizeof file-1));
    assert(sauti_legacy_decoder_open(&d,ops,1,file,sizeof file));
    assert(d.info.channels == 2 && d.info.sample_rate == 88200 && d.info.total_frames == 64);
    assert(sauti_legacy_decoder_read(&d,pcm,65) == 64);
    for (int i = 12; i < 52; i++) {
        assert(fabsf(pcm[2*i]-1) < 1e-6f);
        assert(fabsf(pcm[2*i+1]+1) < 1e-6f);
    }
    check_stream(file,sizeof file,pcm);
    assert(!sauti_legacy_decoder_read(&d,part,1));
    assert(sauti_legacy_decoder_seek(&d,49));
    assert(!sauti_legacy_decoder_seek(&d,65));
    assert(sauti_legacy_decoder_read(&d,part,16) == 15);
    assert(!memcmp(part,pcm+98,30*sizeof(float)));
    sauti_legacy_decoder_close(&d);
    file[8] = 0;
    file[44] = 1;
    put32(file+24,0);
    put32(file+36,5644800);
    memset(file+2048,0x55,512);
    assert(sauti_legacy_decoder_open(&d,ops,1,file,sizeof file));
    assert(d.info.channels == 1 && d.info.total_frames == 64);
    assert(sauti_legacy_decoder_read(&d,pcm,64) == 64);
    for (int i = 12; i < 52; i++) assert(fabsf(pcm[i]) < 1e-6f);
    sauti_legacy_decoder_close(&d);
    check_refills();
    for (unsigned step = 4; step <= 32; step *= 2) {
        check_filter(88200,step);
        check_filter(96000,step);
    }
    puts("PASS WSD");
}
