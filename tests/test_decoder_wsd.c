#include "sauti_decoder_wsd.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void put32(uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (24-8*i));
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
    for (int i = 4; i < 60; i++) {
        assert(fabsf(pcm[2*i]-1) < 1e-6f);
        assert(fabsf(pcm[2*i+1]+1) < 1e-6f);
    }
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
    for (int i = 4; i < 60; i++) assert(fabsf(pcm[i]) < 1e-6f);
    sauti_legacy_decoder_close(&d);
    puts("PASS WSD");
}
