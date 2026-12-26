#include <stdint.h>
#include <stddef.h>

void sauti_rmt_pcm_f32(const int16_t *src,float *dst,size_t samples) {
    for (size_t i=0;i<samples;++i) dst[i]=(float)src[i]*(1.0f/32768.0f);
}
