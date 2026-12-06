/* Local test oracle, NOT linked into Sauti. Uses an external ISO MPEG-4 Audio
 * VM (mp4AudVm) to decode length-prefixed raw BSAC AUs. The VM's copyright
 * notices remain in its external sources. No reference code is copied here.
 * Usage: bsac_ref IN.aus RATE CHANNELS BLOCK TARGET OUT.spec OUT.pcm
 * TARGET=0 selects all layers; otherwise use the VM's kb/s/channel target.
 * Outputs: native double, channel-planar per AU; PCM in 16-bit sample units.
 * ASC must be checked by the caller: this driver accepts only raw AOT 22 AUs,
 * mono/stereo, 1024/960 samples, without external error-protection transport. */
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "allHandles.h"
#include "block.h"
#include "sam_dec.h"
#include "bitstream.h"
#include "tf_main.h"

/* Link wrappers observe only the VM's header reads, without editing its
 * source or feeding the native parser back into the oracle. */
static FILE *header_trace;
static int tracing_header;
extern long __real_sam_GetBits(int n);
extern int __real_sam_getUsedBits(void);
long __wrap_sam_GetBits(int n) {
    long value = __real_sam_GetBits(n);
    if (header_trace && tracing_header && n) fprintf(header_trace,"%d %ld\n",n,value);
    return value;
}
int __wrap_sam_getUsedBits(void) {
    int bits = __real_sam_getUsedBits();
    if (header_trace && tracing_header) {
        fprintf(header_trace,"END %d\n",bits);
        tracing_header = 0;
    }
    return bits;
}

extern int bsac_spectrum_trace_open(unsigned block);
extern int bsac_spectrum_trace_close(void);
extern int bsac_layer_trace_open(void);
extern int bsac_layer_trace_close(void);
extern int bsac_arith_trace_open(void);
extern void bsac_arith_trace_frame(int frame);
extern int bsac_arith_trace_close(void);

static int number(const char *text, int low, int high) {
    char *end;
    long value;
    errno = 0; value = strtol(text, &end, 10);
    if (errno || !*text || *end || value < low || value > high) return -1;
    return (int)value;
}
int main(int argc, char **argv) {
    static const int rates[] = {96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    int rate, channels, block, target, i, c, frame = 0, status = 1;
    unsigned windows[4] = {0,0,0,0};
    FILE *in = NULL, *spec_out = NULL, *pcm_out = NULL;
    double spectra[2][1024], overlap[2][2048] = {{0}}, pcm[1024];
    double *coef[2] = {spectra[0], spectra[1]};
    WINDOW_SHAPE previous[2] = {0,0};
    unsigned char au[2047], header[4];
    if (argc != 8) {
        fprintf(stderr, "usage: %s IN.aus RATE CHANNELS BLOCK TARGET OUT.spec OUT.pcm\n", argv[0]);
        return 2;
    }
    rate = number(argv[2], 7350, 96000); channels = number(argv[3], 1, 2);
    block = number(argv[4], 960, 1024); target = number(argv[5], 0, 79);
    for (i = 0; i < (int)(sizeof rates / sizeof rates[0]) && rates[i] != rate; i++) {}
    if (i == (int)(sizeof rates / sizeof rates[0]) || channels < 0 || (target < 0 || (target > 0 && target < 16)) || (block != 960 && block != 1024)) {
        fprintf(stderr, "unsupported rate, channel count, block size or target\n"); return 2;
    }
    /* Do not overwrite an input, or alias the two outputs by pathname. */
    if (!strcmp(argv[1], argv[6]) || !strcmp(argv[1], argv[7]) || !strcmp(argv[6], argv[7])) return 2;
    in = fopen(argv[1], "rb");
    if (!in) { perror(argv[1]); goto done; }
    spec_out = fopen(argv[6], "wb"); pcm_out = fopen(argv[7], "wb");
    if (!spec_out || !pcm_out) { perror("oracle output"); goto done; }
    if (getenv("BSAC_REF_HEADER_TRACE")) {
        header_trace = fopen(getenv("BSAC_REF_HEADER_TRACE"),"w");
        if (!header_trace) { perror("header trace"); goto done; }
    }
    if (bsac_arith_trace_open()) { perror("arithmetic trace"); goto done; }
    if (bsac_layer_trace_open()) { perror("layer trace"); goto done; }
    if (bsac_spectrum_trace_open(block)) { perror("spectrum trace"); goto done; }
    BsInit(0,0,0); sam_decode_init(rate, block);
    for (;;) {
        size_t got = fread(header, 1, 4, in);
        uint32_t length;
        HANDLE_BSBITBUFFER buffer;
        HANDLE_BSBITSTREAM stream;
        WINDOW_SEQUENCE sequence[2] = {0,0};
        WINDOW_SHAPE shape[2] = {0,0};
        int bits;
        if (!got && !ferror(in)) break;
        if (got != 4) { fprintf(stderr, "truncated AU length at frame %d\n", frame); goto done; }
        length = ((uint32_t)header[0]<<24) | ((uint32_t)header[1]<<16) | ((uint32_t)header[2]<<8) | header[3];
        if (length < 8 || length > sizeof au || fread(au,1,length,in) != length) {
            fprintf(stderr, "invalid or truncated AU at frame %d\n", frame); goto done;
        }
        if ((((unsigned)au[0]<<3) | (au[1]>>5)) != length) {
            fprintf(stderr, "BSAC frame length does not match AU at frame %d\n", frame); goto done;
        }
        memset(spectra,0,sizeof spectra);
        buffer = BsAllocBuffer((long)length*8+64);
        stream = BsOpenBufferWrite(buffer);
        for (i=0;i<(int)length;i++) BsPutBit(stream,au[i],8);
        BsClose(stream);
        stream = BsOpenBufferRead(buffer); BsManipulateSetNumByte(length,stream);
        bsac_arith_trace_frame(frame);
        tracing_header = 1;
        if (header_trace) fprintf(header_trace,"FRAME %d\n",frame);
        bits = sam_decode_frame(stream,target,coef,sequence,shape,channels);
        BsClose(stream); BsFreeBuffer(buffer);
        if (bits != (int)length*8 || sequence[0] < 0 || sequence[0] > 3 || shape[0] < 0 || shape[0] > 1) {
            fprintf(stderr,"invalid decode result at frame %d\n",frame); goto done;
        }
        windows[sequence[0]]++;
        for (c=0;c<channels;c++) {
            for (i=0;i<block;i++) if (!isfinite(spectra[c][i])) { fprintf(stderr,"nonfinite spectrum\n"); goto done; }
            if (fwrite(spectra[c],sizeof(double),block,spec_out) != (size_t)block) goto done;
            freq2buffer(spectra[c],pcm,overlap[c],sequence[c],block,block/2,block/8,shape[c],previous[c],OVERLAPPED_MODE,8);
            previous[c] = shape[c];
            for (i=0;i<block;i++) if (!isfinite(pcm[i])) { fprintf(stderr,"nonfinite PCM\n"); goto done; }
            if (fwrite(pcm,sizeof(double),block,pcm_out) != (size_t)block) goto done;
        }
        frame++;
    }
    if (!frame) { fprintf(stderr,"empty AU input\n"); goto done; }
    if (fflush(spec_out) || fflush(pcm_out)) goto done;
    fprintf(stderr,"frames %d windows [%u %u %u %u]\n",frame,windows[0],windows[1],windows[2],windows[3]);
    status = 0;
done:
    if (bsac_spectrum_trace_close()) status=1;
    if (bsac_layer_trace_close()) status=1;
    if (bsac_arith_trace_close()) status=1;
    if (header_trace && fclose(header_trace)) status=1;
    if (in && fclose(in)) status=1;
    if (spec_out && fclose(spec_out)) status=1;
    if (pcm_out && fclose(pcm_out)) status=1;
    return status;
}
