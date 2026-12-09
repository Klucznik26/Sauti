#ifndef SAUTI_YM_FIR_H
#define SAUTI_YM_FIR_H
/* Shared original FIR design for the audit renderer and HQ decoder. */
#include <math.h>
#include <stddef.h>
enum { SAUTI_YM_RATIO=16, SAUTI_YM_TAPS=1025, SAUTI_YM_HALF=512, SAUTI_YM_HIGH_RATE=705600 };
extern double sauti_ym_fir_dot_asm(const double *,const float *,size_t);
static inline void sauti_ym_fir_coefficients(double *coeff){
 const double pi=3.1415926535897932384626433832795;
 const double fc=20000.0/SAUTI_YM_HIGH_RATE;
 double sum=0.0;
 for(unsigned i=0;i<SAUTI_YM_TAPS;i++){
  int k=(int)i-SAUTI_YM_HALF;
  double sinc=k?sin(2.0*pi*fc*k)/(pi*k):2.0*fc;
  double w=0.42-0.5*cos(2.0*pi*i/(SAUTI_YM_TAPS-1))
                 +0.08*cos(4.0*pi*i/(SAUTI_YM_TAPS-1));
  coeff[i]=sinc*w;sum+=coeff[i];
 }
 for(unsigned i=0;i<SAUTI_YM_TAPS;i++)coeff[i]/=sum;
}
#endif
