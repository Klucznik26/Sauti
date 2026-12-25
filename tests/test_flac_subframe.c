#include "subframe.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check(const uint8_t *p, size_t n, unsigned width, const int64_t *want, unsigned count) {
    int64_t out[32];
    for (size_t len = 0; len <= n; len++) {
        SautiFlacBits b = {p,len,0,0};
        int r = sauti_flac_subframe(&b,out,count,width);
        if (len < n) assert(r == FLAC_SHORT);
        else assert(!r && !memcmp(out,want,count*sizeof *out));
    }
}

int main(void) {
    check((uint8_t[]){0,0x80},2,8,(int64_t[]){-128,-128,-128},3);
    check((uint8_t[]){2,1,255,128},4,8,(int64_t[]){1,-1,-128},3);
    check((uint8_t[]){18,7,0,0x38},4,8,(int64_t[]){7,7,7,7},4);
    check((uint8_t[]){20,1,3,0,0x30},5,8,(int64_t[]){1,3,5,7},4);
    check((uint8_t[]){64,8,0x10,0x20,0x06},5,8,(int64_t[]){8,8,8},3);
    check((uint8_t[]){1,0xfe},2,8,(int64_t[]){-4,-4},2);
    int64_t samples[] = {INT64_C(4294967295),0,1};
    int32_t c[] = {1};
    assert(!sauti_flac_restore(samples,3,c,1,0,33));
    assert(samples[1] == INT64_C(4294967295));
    puts("PASS FLAC subframes");
}
