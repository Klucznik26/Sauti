/* Standalone MIX1/YMT1/YMT2 -> WAV16 mono 44100 renderer (audit tool; accepts raw or LHA-packed input). */
#include "sauti_decoder_ymt.h"
#include "sauti_ym_lha_native.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void le(unsigned char *p, uint32_t v, int n) { for (int i = 0; i < n; i++) p[i] = (unsigned char)(v >> (8 * i)); }
int main(int argc, char **argv) {
    FILE *f; uint8_t *in, *raw = NULL; long n; size_t rawn = 0;
    SautiPcmInfo info; void *st; float *buf; unsigned char hdr[44]; uint64_t frames = 0; size_t got;
    if (argc != 3) { fprintf(stderr, "usage: %s in.ym out.wav\n", argv[0]); return 2; }
    f = fopen(argv[1], "rb"); if (!f) return 2;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    in = (uint8_t *)malloc((size_t)n); if (!in || fread(in, 1, (size_t)n, f) != (size_t)n) return 2; fclose(f);
    {   int r = sauti_ym_lha_size(in, (size_t)n, &rawn);
        if (r < 0) { fprintf(stderr, "bad LHA\n"); return 1; }
        if (r == 1) { raw = (uint8_t *)malloc(rawn); if (!raw || sauti_ym_lha_decode(in, (size_t)n, raw, rawn) != 1) { fprintf(stderr, "LHA decode failed\n"); return 1; } }
        else { raw = in; rawn = (size_t)n; }
    }
    st = sauti_decoder_ymt_ops.open(raw, rawn, &info);
    if (!st) { fprintf(stderr, "not a MIX1/YMT file or invalid\n"); return 1; }
    {   SautiDecoder d = { &sauti_decoder_ymt_ops, st, info };
        if (getenv("SAUTI_YMT_COMPAT") && !sauti_decoder_ymt_set_stsound_compat(&d, 1)) return 1;
        if (getenv("SAUTI_YMT_HOLD")) (void)sauti_decoder_ymt_set_interpolation(&d, 0);
        info = d.info; }
    buf = (float *)malloc(4096 * sizeof *buf);
    f = fopen(argv[2], "wb"); if (!f) return 2;
    memset(hdr, 0, sizeof hdr); fwrite(hdr, 1, sizeof hdr, f);
    while ((got = sauti_decoder_ymt_ops.read(st, buf, 4096)) > 0) {
        for (size_t i = 0; i < got; i++) { float v = buf[i] * 32768.0f; int16_t s = v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (int16_t)v; unsigned char b[2] = { (unsigned char)s, (unsigned char)(s >> 8) }; fwrite(b, 1, 2, f); }
        frames += got;
    }
    memcpy(hdr, "RIFF", 4); le(hdr + 4, (uint32_t)(36 + frames * 2), 4); memcpy(hdr + 8, "WAVEfmt ", 8); le(hdr + 16, 16, 4); le(hdr + 20, 1, 2); le(hdr + 22, 1, 2);
    le(hdr + 24, info.sample_rate, 4); le(hdr + 28, info.sample_rate * 2, 4); le(hdr + 32, 2, 2); le(hdr + 34, 16, 2); memcpy(hdr + 36, "data", 4); le(hdr + 40, (uint32_t)(frames * 2), 4);
    fseek(f, 0, SEEK_SET); fwrite(hdr, 1, sizeof hdr, f); fclose(f);
    fprintf(stderr, "%s: %llu frames, %u Hz\n", sauti_decoder_ymt_variant(&(SautiDecoder){ &sauti_decoder_ymt_ops, st, info }), (unsigned long long)frames, info.sample_rate);
    sauti_decoder_ymt_ops.close(st); return 0;
}
