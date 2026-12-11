/* C equivalent of sauti_opus_celt_state.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_range.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

#define NBANDS 21
#define SHORT_MDCT 120
#define OVERLAP 120
#define MAX_LM 3
#define DECODE_BUFFER 2048

typedef struct {float r,i;} Cx;
typedef struct {
    unsigned n4;
    float *trig;
    Cx *tw;
} MdctSize;

struct SautiOpusCelt {
    SautiOpusMem mem_alloc;
    int has_mem;
    unsigned channels;
    int start,end;
    uint32_t rng;
    int postfilter_period,postfilter_period_old,postfilter_tapset,postfilter_tapset_old;
    float postfilter_gain,postfilter_gain_old;
    float preemph_mem[2];
    int loss_duration,skip_plc,last_pitch_index,prefilter_and_fold;
    float old_band_e[2*NBANDS],old_log_e[2*NBANDS],old_log_e2[2*NBANDS],background_log_e[2*NBANDS];
    float window[OVERLAP];
    MdctSize mdct[MAX_LM+1];
    float mem[2][DECODE_BUFFER+OVERLAP];
    float lpc[2][24];
};

void sauti_opus_celt_decode_lost_asm(struct SautiOpusCelt *st,int N,int LM);
void sauti_opus_celt_deemph_asm(const float *x,float *pcm,int n,int cc,int c,float *mem);
void sauti_opus_celt_reset_asm(struct SautiOpusCelt *st);
void sauti_opus_celt_free_asm(struct SautiOpusCelt *st);

static int mdct_init(struct SautiOpusCelt *st,MdctSize *ms,unsigned n){
    const SautiOpusMem *am=st->has_mem?&st->mem_alloc:NULL;
    unsigned n4=n/4;
    ms->n4=n4;
    ms->trig=sauti_opus_mem_zalloc(am,sizeof(float)*(n/2));
    ms->tw=sauti_opus_mem_zalloc(am,sizeof(Cx)*n4);
    if(!ms->trig||!ms->tw)return 0;
    for(unsigned i=0;i<n/2;++i)ms->trig[i]=(float)cos(2*3.14159265358979323846*((double)i+0.125)/(double)n);
    for(unsigned k=0;k<n4;++k){
        double a=-2*3.14159265358979323846*(double)k/(double)n4;
        ms->tw[k].r=(float)cos(a);
        ms->tw[k].i=(float)sin(a);
    }
    return 1;
}

void sauti_opus_celt_reset_asm(struct SautiOpusCelt *st){
    unsigned ch=st->channels;
    memset(&st->rng,0,(size_t)((char*)st->window-(char*)&st->rng));
    memset(st->mem,0,sizeof(st->mem));
    memset(st->lpc,0,sizeof(st->lpc));
    for(int i=0;i<2*NBANDS;++i)st->old_log_e[i]=st->old_log_e2[i]=-28.f;
    st->channels=ch;
}

const float *sauti_opus_celt_window_asm(const struct SautiOpusCelt *st){
    return st->window;
}

int sauti_opus_celt_conceal_asm(struct SautiOpusCelt *st,int LM,float *pcm){
    int N=SHORT_MDCT<<LM,CC=(int)st->channels;
    float *out_syn[2];
    if(LM<0||LM>MAX_LM)return 0;
    for(int c=0;c<CC;++c)out_syn[c]=st->mem[c]+DECODE_BUFFER-N;
    sauti_opus_celt_decode_lost_asm(st,N,LM);
    for(int c=0;c<CC;++c)sauti_opus_celt_deemph_asm(out_syn[c],pcm,N,CC,c,&st->preemph_mem[c]);
    return 1;
}

struct SautiOpusCelt *sauti_opus_celt_new_asm(unsigned channels,const SautiOpusMem *mem){
    if(channels<1||channels>2)return NULL;
    struct SautiOpusCelt *st=sauti_opus_mem_zalloc(mem,sizeof(*st));
    if(!st)return NULL;
    if(mem){st->mem_alloc=*mem;st->has_mem=1;}
    st->channels=channels;
    for(int i=0;i<OVERLAP;++i){
        double s=sin(0.5*3.14159265358979323846*((double)i+.5)/OVERLAP);
        st->window[i]=(float)sin(0.5*3.14159265358979323846*s*s);
    }
    for(int shift=0;shift<=MAX_LM;++shift)if(!mdct_init(st,&st->mdct[shift],1920u>>shift)){sauti_opus_celt_free_asm(st);return NULL;}
    sauti_opus_celt_reset_asm(st);
    return st;
}

void sauti_opus_celt_free_asm(struct SautiOpusCelt *st){
    if(!st)return;
    const SautiOpusMem *am=st->has_mem?&st->mem_alloc:NULL;
    for(int i=0;i<=MAX_LM;++i){sauti_opus_mem_free(am,st->mdct[i].trig);sauti_opus_mem_free(am,st->mdct[i].tw);}
    sauti_opus_mem_free(am,st);
}
