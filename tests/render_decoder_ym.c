/* Standalone YM2/YM3/YM5/YM6 -> WAV16 audit renderer. Does not modify SDL playback. */
#include "sauti_decoder.h"
#include "sauti_decoder_ym.h"
#include "sauti_ym_archive.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int put16(FILE *f,uint32_t n){
 unsigned char x[2]={(unsigned char)n,(unsigned char)(n>>8)};
 return fwrite(x,1,2,f)==2;
}
static int put32(FILE *f,uint32_t n){
 return put16(f,n&65535u)&&put16(f,n>>16);
}
static int wav_header(FILE *out,uint32_t rate,uint16_t channels,uint32_t bytes){
 return fwrite("RIFF",1,4,out)==4&&put32(out,bytes+36)&&
        fwrite("WAVEfmt ",1,8,out)==8&&put32(out,16)&&
        put16(out,1)&&put16(out,channels)&&put32(out,rate)&&
        put32(out,rate*channels*2u)&&put16(out,channels*2u)&&
        put16(out,16)&&fwrite("data",1,4,out)==4&&put32(out,bytes);
}
#ifdef SAUTI_YM_AUDIT_16X
/* Audit-only, original centered Blackman-window sinc decimator.
 * Fixed 16:1 ratio, cutoff 20 kHz, 1025 symmetric taps. Zero padding at
 * the boundaries compensates group delay without altering WAV duration.
 * No intermediate PCM16 quantization; bounded streaming working memory. */
enum { AA_RATIO=16, AA_TAPS=1025, AA_HALF=512, AA_RATE=705600 };
extern double sauti_ym_fir_dot_asm(const double *,const float *,size_t);
typedef struct {
 double coeff[AA_TAPS];
 float ring[AA_TAPS*2],input[2048];
 size_t head,used,available;
 uint64_t remaining;
 int initialized;
} Aa;
static void aa_init(Aa *a,uint64_t total){
 const double pi=3.1415926535897932384626433832795;
 const double fc=20000.0/AA_RATE;
 double sum=0.0;
 memset(a,0,sizeof(*a));a->remaining=total;
 for(unsigned i=0;i<AA_TAPS;i++){
  int k=(int)i-AA_HALF;
  double sinc=k?sin(2.0*pi*fc*k)/(pi*k):2.0*fc;
  double w=0.42-0.5*cos(2.0*pi*i/(AA_TAPS-1))
                 +0.08*cos(4.0*pi*i/(AA_TAPS-1));
  a->coeff[i]=sinc*w;sum+=a->coeff[i];
 }
 for(unsigned i=0;i<AA_TAPS;i++)a->coeff[i]/=sum;
}
static int aa_push(Aa *a,SautiDecoder *d){
 float x=0.0f;
 if(a->used==a->available && a->remaining){
  size_t want=a->remaining<2048u?(size_t)a->remaining:2048u;
  size_t got=sauti_legacy_decoder_read(d,a->input,want);
  if(got!=want)return 0;
  a->remaining-=got;a->available=got;a->used=0;
 }
 if(a->used<a->available)x=a->input[a->used++];
 if(!isfinite(x))return 0;
 a->ring[a->head]=a->ring[a->head+AA_TAPS]=x;
 if(++a->head==AA_TAPS)a->head=0;
 return 1;
}
static size_t aa_read(Aa *a,SautiDecoder *d,float *out,size_t count){
 for(size_t n=0;n<count;n++){
  unsigned pushes=a->initialized?AA_RATIO:AA_HALF+1u;
  for(unsigned i=0;i<pushes;i++)if(!aa_push(a,d))return n;
  a->initialized=1;
  const float *x=a->ring+a->head;
  out[n]=(float)sauti_ym_fir_dot_asm(a->coeff,x,AA_TAPS);
 }
 return count;
}
#endif
int main(int argc,char **argv){
#ifdef SAUTI_YM_AUDIT_16X
 if(argc==2 && !strcmp(argv[1],"--self-test")){
  Aa aa;aa_init(&aa,0);
  const double pi=3.1415926535897932384626433832795;
  const unsigned frequencies[]={0,100,500,1000,10000,18000,22050,25000,31250,50000,125000};
  for(unsigned j=0;j<sizeof(frequencies)/sizeof(frequencies[0]);j++){
   double response=0.0;
   for(unsigned i=0;i<AA_TAPS;i++)
    response+=aa.coeff[i]*cos(2*pi*frequencies[j]*((int)i-AA_HALF)/AA_RATE);
   double magnitude=fabs(response);
   printf("FIR %u Hz: %.3f dB\n",frequencies[j],20*log10(fmax(magnitude,1e-20)));
   if(frequencies[j]<=18000u ? fabs(magnitude-1.0)>0.001 : magnitude>0.00032)return 1;
  }
  /* Verify the real convolution kernel, not just its coefficients. */
  float x[AA_TAPS];double expected=0.0;
  for(unsigned i=0;i<AA_TAPS;i++){
   x[i]=(float)((int)(i%83u)-41)/43.0f;
   expected+=aa.coeff[i]*(double)x[i];
  }
  if(sauti_ym_fir_dot_asm(aa.coeff,x,AA_TAPS)!=expected)return 1;
  puts("PASS: FIR scalar-order convolution, sampled passband and stopband checks");
  return 0;
 }
#endif
 if(argc!=3){fprintf(stderr,"usage: %s YM2-YM3-YM5-YM6-or-LHA output.wav\n",argv[0]);return 2;}
 int ok=0,created=0;
 uint8_t *bytes=NULL,*unpacked=NULL;FILE *out=NULL;
 SautiDecoder d={0};
 FILE *in=fopen(argv[1],"rb");
 if(!in){perror(argv[1]);return 1;}
 if(fseek(in,0,SEEK_END)!=0)goto done;
 long size=ftell(in);
 if(size<38||size>128L*1024L*1024L||fseek(in,0,SEEK_SET)!=0)goto done;
 bytes=malloc((size_t)size);
 if(!bytes||fread(bytes,1,(size_t)size,in)!=(size_t)size)goto done;
 fclose(in);in=NULL;
 size_t decoded_size=(size_t)size;
 int archive_result=sauti_ym_unpack_lha(bytes,(size_t)size,&unpacked,&decoded_size);
 if(archive_result<0){
   fprintf(stderr,"SAUTI YM: invalid or unsupported LHA archive\n");goto done;
 }
 if(archive_result==0)
   decoded_size=(size_t)size; /* Raw YM: unpack helper cleared out_size. */
 if(archive_result==1)
   fprintf(stderr,"SAUTI YM: LHA unpacked %ld -> %zu bytes\n",size,decoded_size);
 const SautiDecoderOps *ops[]={&sauti_decoder_ym_ops};
 if(!sauti_legacy_decoder_open(&d,ops,1,unpacked?unpacked:bytes,decoded_size)){
   fprintf(stderr,"YM2/YM3/YM5/YM6 unsupported or compressed: %s\n",argv[1]);goto done;
 }
 uint32_t output_rate=d.info.sample_rate;
 uint64_t output_frames=d.info.total_frames;
#ifdef SAUTI_YM_AUDIT_16X
 if(output_rate!=AA_RATE){fprintf(stderr,"unexpected audit input rate\n");goto done;}
 output_rate/=AA_RATIO;output_frames/=AA_RATIO;
 Aa aa;aa_init(&aa,d.info.total_frames);
#endif
 if(d.info.channels!=1||output_rate==0||
    output_frames==0||output_frames>(UINT32_MAX-36u)/2u){
   fprintf(stderr,"WAV size unsupported\n");goto done;
 }
 out=fopen(argv[2],"wb");
 if(out)created=1;
 if(!out){perror(argv[2]);goto done;}
 uint32_t pcm_bytes=(uint32_t)output_frames*2u;
 if(!wav_header(out,output_rate,1,pcm_bytes))goto done;
 uint64_t total=0,clipped=0;float peak=0.0f;float pcm[2048];int16_t samples[2048];
 while(total<output_frames){
  size_t want=(output_frames-total)<2048?
              (size_t)(output_frames-total):2048;
#ifdef SAUTI_YM_AUDIT_16X
  size_t got=aa_read(&aa,&d,pcm,want);
#else
  size_t got=sauti_legacy_decoder_read(&d,pcm,want);
#endif
  if(!got||got>want){fprintf(stderr,"decoder ended early\n");goto done;}
  for(size_t i=0;i<got;i++){
   float v=pcm[i];
   if(!isfinite(v)){fprintf(stderr,"non-finite PCM\n");goto done;}
   float magnitude=fabsf(v);
   if(magnitude>peak)peak=magnitude;
   if(magnitude>1.0f)++clipped;
   if(v>1.0f)v=1.0f;
   if(v< -1.0f)v=-1.0f;
   float scaled=v*32767.0f;
   samples[i]=(int16_t)lrintf(scaled);
  }
  for(size_t i=0;i<got;i++){
   if(!put16(out,(uint16_t)samples[i]))goto done;
  }
  total+=got;
 }
 fprintf(stderr,"SAUTI YM: %u Hz, mono, %llu samples, %.2f seconds\n",
 output_rate,(unsigned long long)total,(double)total/output_rate);
 fprintf(stderr,"SAUTI YM: pre-quantization peak=%.8f, clipped samples=%llu\n",(double)peak,(unsigned long long)clipped);
 ok=1;
done:
 if(in)fclose(in);
 if(out&&fclose(out)!=0)ok=0;
 if(!ok&&created)remove(argv[2]);
 sauti_legacy_decoder_close(&d);
 free(bytes);
 free(unpacked);
 return ok?0:1;
}
