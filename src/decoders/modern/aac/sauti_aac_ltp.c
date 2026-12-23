/* AAC LTP, see sauti_aac_ltp.h.  Written from ISO/IEC 14496-3 4.6.6. */
#include "sauti_aac_ltp.h"
#include "sauti_aac_bands.h"
#include "sauti_aac_imdct.h"
#include "sauti_aac_layout.h"
#include "sauti_aac_window.h"
#include <math.h>
#include <string.h>

/* ltp_coef gains (Table 4.xx of the standard) */
static const float ltp_gain[8]={0.570829f,0.696616f,0.813004f,0.911304f,0.984900f,1.067894f,1.194601f,1.369533f};

void sauti_aac_ltp_reset(SautiAacLtpState *state){memset(state,0,sizeof(*state));}

/* Forward MDCT as the folding of the 2048 samples into 1024 followed by a DCT-IV; the DCT-IV is taken from the IMDCT, whose output holds it in two quarters (y = 2/N sum v cos...). */
int sauti_aac_ltp_mdct(const float in[2048],float out[1024]){
    float u[1024],y[2048];
    for(unsigned m=0;m<512u;m++)u[m]=-in[1535u-m]-in[1536u+m];
    for(unsigned m=512u;m<1024u;m++)u[m]=in[m-512u]-in[1535u-m];
    if(!sauti_aac_imdct(u,1024u,y))return 0;
    for(unsigned m=0;m<512u;m++)out[m]=-512.0f*y[1535u-m];
    for(unsigned m=512u;m<1024u;m++)out[m]=512.0f*y[m-512u];
    return 1;
}
int sauti_aac_ltp_apply(const SautiAacLtpState *state,const SautiAacIcsInfo *ics,unsigned idx,unsigned previous_shape,const SautiAacTnsData *tns,float spectral[1024]){
    const uint16_t *offsets=NULL;unsigned bands=0;
    if(!state||!ics||!spectral||ics->window_sequence>3u||previous_shape>1u||ics->window_shape>1u||
       !sauti_aac_band_offsets(idx,0u,&offsets,&bands))return 0;
    if(!ics->ltp_present||ics->window_sequence==2u)return 1;
    if(ics->ltp_lag>2047u||ics->ltp_coef>7u||SAUTI_AAC_IDX_LAYOUT(idx)!=SAUTI_AAC_LAYOUT_1024)return 0;
    float weight[2048],pred[2048],freq[1024];
    if(!sauti_aac_window_long_weights(1024u,ics->window_sequence,previous_shape,ics->window_shape,weight))return 0;
    const unsigned lag=ics->ltp_lag,count=lag<1024u?lag+1024u:2048u;
    const float gain=ltp_gain[ics->ltp_coef];
    for(unsigned i=0;i<2048u;i++)pred[i]=(i<count?state->buf[i+2048u-lag]*gain:0.0f)*weight[i];
    if(!sauti_aac_ltp_mdct(pred,freq))return 0;
    if(tns && !sauti_aac_tns_analysis(tns,ics,idx,freq))return 0;
    const unsigned n=ics->max_sfb<40u?ics->max_sfb:40u;
    float next[1024];
    memcpy(next,spectral,sizeof next);
    for(unsigned sfb=0;sfb<n&&sfb<bands;sfb++)
        if(ics->ltp_used[sfb])
            for(unsigned k=offsets[sfb];k<offsets[sfb+1u];k++)next[k]+=freq[k];
    for(unsigned k=0;k<1024u;k++)if(!isfinite(next[k]))return 0;
    memcpy(spectral,next,sizeof next);
    return 1;
}
/* 256 windowed samples to 128 coefficients. Same folding as the long MDCT, at the short length. */
static int mdct_128(const float in[256],float out[128]){
    float u[128],y[256];
    for(unsigned m=0;m<64u;m++)u[m]=-in[191u-m]-in[192u+m];
    for(unsigned m=64u;m<128u;m++)u[m]=in[m-64u]-in[191u-m];
    if(!sauti_aac_imdct(u,128u,y))return 0;
    for(unsigned m=0;m<64u;m++)out[m]=-64.0f*y[191u-m];
    for(unsigned m=64u;m<128u;m++)out[m]=64.0f*y[m-64u];
    return 1;
}
int sauti_aac_ltp_apply_short(const SautiAacLtpState *state,const SautiAacIcsInfo *ics,const uint8_t used[8],const int8_t rel[8],unsigned idx,unsigned previous_shape,const SautiAacTnsData *tns,float spectral[1024]){
    const uint16_t *offsets=NULL;unsigned bands=0;
    if(!state||!ics||!used||!rel||!spectral||ics->window_sequence!=2u||ics->window_count!=8u||
       previous_shape>1u||ics->window_shape>1u||!sauti_aac_band_offsets(idx,1u,&offsets,&bands))return 0;
    if(!ics->ltp_present)return 1;
    if(ics->ltp_lag>2047u||ics->ltp_coef>7u||SAUTI_AAC_IDX_LAYOUT(idx)!=SAUTI_AAC_LAYOUT_1024)return 0;
    float prev_w[256],curr_w[256],predicted[1024],next[1024];
    if(!sauti_aac_window_generate(128u,previous_shape,prev_w)||!sauti_aac_window_generate(128u,ics->window_shape,curr_w))return 0;
    memset(predicted,0,sizeof predicted);
    const float gain=ltp_gain[ics->ltp_coef];
    const unsigned limit=ics->max_sfb<8u?ics->max_sfb:8u;
    for(unsigned w=0;w<8u;w++){
        float time[256],freq[128];
        int lag,start;
        const float *left;
        if(used[w]>1u)return 0;
        if(!used[w])continue;
        if(rel[w]<-8||rel[w]>7)return 0;
        /* 3072-sample history: the newest sample is buf[3071]. One short window is the 256 samples that end `lag` samples before that. */
        lag=(int)ics->ltp_lag+(int)rel[w];
        start=2816-lag;
        left=w==0u?prev_w:curr_w;
        for(unsigned i=0;i<256u;i++){
            int at=start+(int)i;
            float sample=at>=0&&at<3072?state->buf[at]*gain:0.0f;
            time[i]=sample*(i<128u?left[i]:curr_w[i]);
        }
        if(!mdct_128(time,freq))return 0;
        memcpy(predicted+(size_t)w*128u,freq,sizeof freq);
    }
    if(tns){
        SautiAacIcsInfo capped=*ics;
        if(capped.max_sfb>8u)capped.max_sfb=8u;
        if(!sauti_aac_tns_analysis(tns,&capped,idx,predicted))return 0;
    }
    memcpy(next,spectral,sizeof next);
    if(limit>bands)return 0;
    for(unsigned w=0;w<8u;w++){
        if(!used[w])continue;
        for(unsigned sfb=0;sfb<limit;sfb++)
            for(unsigned k=offsets[sfb];k<offsets[sfb+1u];k++){
                if(k>=128u)return 0;
                next[(size_t)w*128u+k]+=predicted[(size_t)w*128u+k];
            }
    }
    for(unsigned k=0;k<1024u;k++)if(!isfinite(next[k]))return 0;
    memcpy(spectral,next,sizeof next);
    return 1;
}
/* 240 windowed samples to 120 coefficients. Same folding as mdct_128. */
static int mdct_120(const float in[240],float out[120]){
    float u[120],y[240];
    for(unsigned m=0;m<60u;m++)u[m]=-in[179u-m]-in[180u+m];
    for(unsigned m=60u;m<120u;m++)u[m]=in[m-60u]-in[179u-m];
    if(!sauti_aac_imdct(u,120u,y))return 0;
    for(unsigned m=0;m<60u;m++)out[m]=-60.0f*y[179u-m];
    for(unsigned m=60u;m<120u;m++)out[m]=60.0f*y[m-60u];
    return 1;
}
/* The 960 history's newest sample is buf[3071]. One short window is the 240
 * samples that end `lag` samples before it, the same rule as the 256-sample
 * read on a 1024-line frame. */
int sauti_aac_ltp_apply_short_960(const SautiAacLtpState *state,const SautiAacIcsInfo *ics,const uint8_t used[8],const int8_t rel[8],unsigned idx,unsigned previous_shape,const SautiAacTnsData *tns,float spectral[1024]){
    const uint16_t *offsets=NULL;unsigned bands=0;
    if(!state||!ics||!used||!rel||!spectral||ics->window_sequence!=2u||ics->window_count!=8u||
       previous_shape>1u||ics->window_shape>1u||!sauti_aac_band_offsets(idx,1u,&offsets,&bands))return 0;
    if(!ics->ltp_present)return 1;
    if(ics->ltp_lag>2047u||ics->ltp_coef>7u||SAUTI_AAC_IDX_LAYOUT(idx)!=SAUTI_AAC_LAYOUT_960)return 0;
    float prev_w[240],curr_w[240],predicted[1024],next[1024];
    if(!sauti_aac_window_generate(120u,previous_shape,prev_w)||!sauti_aac_window_generate(120u,ics->window_shape,curr_w))return 0;
    memset(predicted,0,sizeof predicted);
    const float gain=ltp_gain[ics->ltp_coef];
    const unsigned limit=ics->max_sfb<8u?ics->max_sfb:8u;
    for(unsigned w=0;w<8u;w++){
        float time[240],freq[120];
        int lag,start;
        const float *left;
        if(used[w]>1u)return 0;
        if(!used[w])continue;
        if(rel[w]<-8||rel[w]>7)return 0;
        lag=(int)ics->ltp_lag+(int)rel[w];
        start=2832-lag;
        left=w==0u?prev_w:curr_w;
        for(unsigned i=0;i<240u;i++){
            int at=start+(int)i;
            float sample=at>=0&&at<3072?state->buf[at]*gain:0.0f;
            time[i]=sample*(i<120u?left[i]:curr_w[i]);
        }
        if(!mdct_120(time,freq))return 0;
        memcpy(predicted+(size_t)w*120u,freq,sizeof freq);
    }
    if(tns){
        SautiAacIcsInfo capped=*ics;
        if(capped.max_sfb>8u)capped.max_sfb=8u;
        if(!sauti_aac_tns_analysis(tns,&capped,idx,predicted))return 0;
    }
    memcpy(next,spectral,sizeof next);
    if(limit>bands)return 0;
    for(unsigned w=0;w<8u;w++){
        if(!used[w])continue;
        for(unsigned sfb=0;sfb<limit;sfb++)
            for(unsigned k=offsets[sfb];k<offsets[sfb+1u];k++){
                if(k>=120u)return 0;
                next[(size_t)w*120u+k]+=predicted[(size_t)w*120u+k];
            }
    }
    for(unsigned k=0;k<960u;k++)if(!isfinite(next[k]))return 0;
    memcpy(spectral,next,sizeof next);
    return 1;
}
void sauti_aac_ltp_update(SautiAacLtpState *state,const float pcm[1024],const float overlap[1024]){
    memmove(state->buf,state->buf+1024,1024*sizeof(float));
    memcpy(state->buf+1024,pcm,1024*sizeof(float));
    memcpy(state->buf+2048,overlap,1024*sizeof(float));
}
/* 1920-point window into 960 coefficients. Same folding as the 2048-point MDCT. */
static int mdct_960(const float in[1920],float out[960]){
    float u[960],y[1920];
    for(unsigned m=0;m<480u;m++)u[m]=-in[1439u-m]-in[1440u+m];
    for(unsigned m=480u;m<960u;m++)u[m]=in[m-480u]-in[1439u-m];
    if(!sauti_aac_imdct(u,960u,y))return 0;
    for(unsigned m=0;m<480u;m++)out[m]=-480.0f*y[1439u-m];
    for(unsigned m=480u;m<960u;m++)out[m]=480.0f*y[m-480u];
    return 1;
}
/* x_rec(0) is buf[2112], the start of the 960-sample overlap. 2112 previous samples
 * cover lag 2047: the oldest read is buf[2112-2047]. */
int sauti_aac_ltp_apply_960(const SautiAacLtpState *state,const SautiAacIcsInfo *ics,unsigned idx,unsigned previous_shape,const SautiAacTnsData *tns,float spectral[1024]){
    const uint16_t *offsets=NULL;unsigned bands=0;
    if(!state||!ics||!spectral||ics->window_sequence>3u||ics->window_sequence==2u||previous_shape>1u||ics->window_shape>1u||
       !sauti_aac_band_offsets(idx,0u,&offsets,&bands))return 0;
    if(!ics->ltp_present)return 1;
    if(ics->ltp_lag>2047u||ics->ltp_coef>7u||SAUTI_AAC_IDX_LAYOUT(idx)!=SAUTI_AAC_LAYOUT_960)return 0;
    float weight[1920],pred[1920],freq[1024];
    memset(freq,0,sizeof freq);
    if(!sauti_aac_window_long_weights(960u,ics->window_sequence,previous_shape,ics->window_shape,weight))return 0;
    const unsigned lag=ics->ltp_lag;
    const unsigned count=lag+960u<1920u?lag+960u:1920u;
    const float gain=ltp_gain[ics->ltp_coef];
    for(unsigned i=0;i<1920u;i++){
        const int at=2112+(int)i-(int)lag;
        const float sample=i<count&&at>=0&&at<3072?state->buf[at]*gain:0.0f;
        pred[i]=sample*weight[i];
    }
    if(!mdct_960(pred,freq))return 0;
    if(tns && !sauti_aac_tns_analysis(tns,ics,idx,freq))return 0;
    const unsigned n=ics->max_sfb<40u?ics->max_sfb:40u;
    float next[1024];
    memcpy(next,spectral,sizeof next);
    for(unsigned sfb=0;sfb<n&&sfb<bands;sfb++){
        if(!ics->ltp_used[sfb])continue;
        if(offsets[sfb+1u]>960u)return 0;
        for(unsigned k=offsets[sfb];k<offsets[sfb+1u];k++)next[k]+=freq[k];
    }
    for(unsigned k=0;k<960u;k++)if(!isfinite(next[k]))return 0;
    memcpy(spectral,next,sizeof next);
    return 1;
}
void sauti_aac_ltp_update_960(SautiAacLtpState *state,const float pcm[960],const float overlap[960]){
    memmove(state->buf,state->buf+960,1152u*sizeof(float));
    memcpy(state->buf+1152,pcm,960u*sizeof(float));
    memcpy(state->buf+2112,overlap,960u*sizeof(float));
}
