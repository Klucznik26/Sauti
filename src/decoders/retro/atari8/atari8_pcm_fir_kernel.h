#ifndef ATARI8_PCM_FIR_KERNEL_H
#define ATARI8_PCM_FIR_KERNEL_H
/* Dot product of ATARI8_PCM_TAPS (256) floats; no alignment is required and
 * no state is changed. Both versions add in the same order, so the results
 * are equal bit for bit. The NASM version needs only SSE2. */
float sauti_pcm_fir(const float *samples,const float *coefficients);
static inline float atari8_pcm_fir_c(const float *samples,const float *coefficients)
{
    float sum[16]={0},quad[4];
    for (unsigned i=0;i<256u;i+=16u) for (unsigned k=0;k<16u;++k) {
        float product=samples[i+k]*coefficients[i+k];
        sum[k]+=product;
    }
    for (unsigned k=0;k<4u;++k) {
        float low=sum[k]+sum[k+4u],high=sum[k+8u]+sum[k+12u];
        quad[k]=low+high;
    }
    float even=quad[0]+quad[2],odd=quad[1]+quad[3];
    return even+odd;
}
#endif
