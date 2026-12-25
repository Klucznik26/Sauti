#include "frame.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Emit interleaved signed 32-bit little-endian PCM for a byte comparison. */
int main(int argc, char **argv) {
    assert(argc == 2);
    FILE *fp = fopen(argv[1],"rb");
    assert(fp && !fseek(fp,0,SEEK_END));
    long len = ftell(fp);
    assert(len >= 42);
    rewind(fp);
    uint8_t *p = malloc(len);
    assert(p && fread(p,1,len,fp) == (size_t)len);
    fclose(fp);
    assert(!memcmp(p,"fLaC",4));
    SautiFlacFormat fmt = {
        p[18]*4096u+p[19]*16u+(p[20]>>4), ((p[20]>>1)&7)+1,
        ((p[20]&1)*16+(p[21]>>4))+1, p[10]*256u+p[11], 0
    };
    int64_t *pcm = calloc(fmt.channels*fmt.max_block,sizeof *pcm);
    assert(pcm);
    size_t off = 4;
    int last;
    do {
        assert((size_t)len-off >= 4);
        last = p[off]&128;
        size_t size = p[off+1]*65536u+p[off+2]*256u+p[off+3];
        assert(size <= (size_t)len-off-4);
        off += size+4;
    } while (!last);
    unsigned frames = 0;
    while (off < (size_t)len) {
        SautiFlacFrame f;
        int r = sauti_flac_frame(p+off,len-off,&fmt,pcm,&f);
        if (r) {
            fprintf(stderr,"%s: error %d at %zu\n",argv[1],r,off);
            return 1;
        }
        for (unsigned i = 0; i < f.count; i++) {
            for (unsigned c = 0; c < fmt.channels; c++) {
                uint32_t v = (uint32_t)pcm[c*fmt.max_block+i] << (32-fmt.depth);
                for (unsigned j = 0; j < 4; j++) putchar((v >> (8*j))&255);
            }
        }
        size_t bytes = f.bytes;
        assert(sauti_flac_frame(p+off,bytes-1,&fmt,pcm,&f) == FLAC_SHORT);
        p[off+bytes-1] ^= 1;
        assert(sauti_flac_frame(p+off,bytes,&fmt,pcm,&f) == FLAC_INVALID);
        off += bytes;
        frames++;
    }
    assert(frames && !ferror(stdout));
    free(pcm);
    free(p);
    return 0;
}
