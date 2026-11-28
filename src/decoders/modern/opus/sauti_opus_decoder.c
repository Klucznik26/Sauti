#include "sauti_opus_decoder.h"
#include "sauti_opus_celt.h"
#include "sauti_opus_silk.h"
#include <stdlib.h>
#include <string.h>
#ifdef SAUTI_OPUS_DEBUG
#include <stdio.h>
#include <stdlib.h>
#endif

struct SautiOpusDecoder {
    SautiOpusMem mem;
    int has_mem;
    unsigned channels;
    SautiOpusCelt *celt;
    SautiOpusSilk *silk;
    SautiSilkControl ctl;
    int mode,bandwidth,frame_size,stream_channels;   /* of the packet being decoded */
    int prev_mode,prev_redundancy;
    int16_t *pcm_silk;                               /* 5760 samples x channels */
    float *work;                                     /* transition + redundant audio: 2 x 240 x channels */
};

static int parse_size(const uint8_t *data,size_t len,int16_t *size){
    if(len<1){*size=-1;return -1;}
    if(data[0]<252){*size=data[0];return 1;}
    if(len<2){*size=-1;return -1;}
    *size=(int16_t)(4*data[1]+data[0]);
    return 2;
}

int sauti_opus_packet_parse(const uint8_t *data,size_t len,int self_delimited,SautiOpusPacket *out){
    const uint8_t *data0=data;
    int count,cbr=0;
    int32_t pad=0;
    size_t last_size;
    int16_t size[48];
    if(len==0)return 0;
    memset(out,0,sizeof(*out));
    uint8_t toc=*data++;
    int cfg=toc>>3;
    out->toc=toc;
    out->stereo=(toc>>2)&1;
    if(cfg<12){
        out->mode=SAUTI_OPUS_MODE_SILK;
        out->bandwidth=cfg<4?SAUTI_OPUS_BW_NB:cfg<8?SAUTI_OPUS_BW_MB:SAUTI_OPUS_BW_WB;
        static const int dur[4]={480,960,1920,2880};
        out->frame_samples=dur[cfg&3];
    }else if(cfg<16){
        out->mode=SAUTI_OPUS_MODE_HYBRID;
        out->bandwidth=cfg<14?SAUTI_OPUS_BW_SWB:SAUTI_OPUS_BW_FB;
        out->frame_samples=(cfg&1)?960:480;
    }else{
        out->mode=SAUTI_OPUS_MODE_CELT;
        int b=(cfg-16)>>2;
        out->bandwidth=b==0?SAUTI_OPUS_BW_NB:b==1?SAUTI_OPUS_BW_WB:b==2?SAUTI_OPUS_BW_SWB:SAUTI_OPUS_BW_FB;
        out->frame_samples=120<<(cfg&3);
    }
    len--;
    last_size=len;
    switch(toc&3){
    case 0:
        count=1;
        break;
    case 1:
        count=2;
        cbr=1;
        if(!self_delimited){
            if(len&1)return 0;
            last_size=len/2;
            size[0]=(int16_t)last_size;
        }
        break;
    case 2:{
        count=2;
        int bytes=parse_size(data,len,&size[0]);
        if(bytes<0)return 0;
        len-=(size_t)bytes;
        if(size[0]<0||(size_t)size[0]>len)return 0;
        data+=bytes;
        last_size=len-(size_t)size[0];
        break;}
    default:{
        if(len<1)return 0;
        uint8_t ch=*data++;
        count=ch&0x3F;
        if(count<=0||out->frame_samples*count>5760)return 0;
        len--;
        if(ch&0x40){
            int p;
            do{
                if(len==0)return 0;
                p=*data++;
                len--;
                int tmp=p==255?254:p;
                if((size_t)tmp>len)return 0;
                len-=(size_t)tmp;
                pad+=tmp;
            }while(p==255);
        }
        cbr=!(ch&0x80);
        if(!cbr){
            last_size=len;
            for(int i=0;i<count-1;++i){
                int bytes=parse_size(data,len,&size[i]);
                if(bytes<0)return 0;
                len-=(size_t)bytes;
                if(size[i]<0||(size_t)size[i]>len)return 0;
                data+=bytes;
                if((size_t)bytes+(size_t)size[i]>last_size)return 0;
                last_size-=(size_t)bytes+(size_t)size[i];
            }
        }else if(!self_delimited){
            last_size=len/(size_t)count;
            if(last_size*(size_t)count!=len)return 0;
            for(int i=0;i<count-1;++i)size[i]=(int16_t)last_size;
        }
        break;}
    }
    if(self_delimited){
        int bytes=parse_size(data,len,&size[count-1]);
        if(bytes<0)return 0;
        len-=(size_t)bytes;
        if(size[count-1]<0||(size_t)size[count-1]>len)return 0;
        data+=bytes;
        if(cbr){
            if((size_t)size[count-1]*(size_t)count>len)return 0;
            for(int i=0;i<count-1;++i)size[i]=size[count-1];
        }else if((size_t)bytes+(size_t)size[count-1]>last_size)return 0;
    }else{
        if(last_size>1275)return 0;
        size[count-1]=(int16_t)last_size;
    }
    out->payload_offset=(size_t)(data-data0);
    out->frames=count;
    for(int i=0;i<count;++i){
        out->frame[i]=data;
        out->size[i]=size[i];
        data+=size[i];
    }
    out->consumed=(size_t)(data-data0)+(size_t)pad;
    return 1;
}

unsigned sauti_opus_packet_samples(const uint8_t *data,size_t len){
    SautiOpusPacket p;
    if(!sauti_opus_packet_parse(data,len,0,&p))return 0;
    return (unsigned)(p.frames*p.frame_samples);
}

SautiOpusDecoder *sauti_opus_decoder_new(unsigned channels,const SautiOpusMem *mem){
    if(channels<1||channels>2)return NULL;
    SautiOpusDecoder *d=sauti_opus_mem_zalloc(mem,sizeof(*d));
    if(!d)return NULL;
    if(mem){d->mem=*mem;d->has_mem=1;}
    d->channels=channels;
    d->celt=sauti_opus_celt_new(channels,mem);
    d->silk=sauti_opus_silk_new(mem);
    d->pcm_silk=sauti_opus_mem_zalloc(mem,sizeof(int16_t)*5760u*channels);
    d->work=sauti_opus_mem_zalloc(mem,sizeof(float)*2u*240u*channels);
    if(!d->celt||!d->silk||!d->pcm_silk||!d->work){sauti_opus_decoder_free(d);return NULL;}
    sauti_opus_decoder_reset(d);
    return d;
}

void sauti_opus_decoder_free(SautiOpusDecoder *dec){
    if(!dec)return;
    SautiOpusMem m=dec->mem;
    int hm=dec->has_mem;
    const SautiOpusMem *am=hm?&m:NULL;
    sauti_opus_celt_free(dec->celt);
    sauti_opus_silk_free(dec->silk);
    sauti_opus_mem_free(am,dec->pcm_silk);
    sauti_opus_mem_free(am,dec->work);
    sauti_opus_mem_free(am,dec);
}

void sauti_opus_decoder_reset(SautiOpusDecoder *dec){
    sauti_opus_celt_reset(dec->celt);
    sauti_opus_silk_reset(dec->silk);
    dec->prev_mode=0;
    dec->prev_redundancy=0;
    dec->mode=0;
    dec->bandwidth=SAUTI_OPUS_BW_FB;
    dec->frame_size=120;
    dec->stream_channels=(int)dec->channels;
    memset(&dec->ctl,0,sizeof(dec->ctl));
    dec->ctl.channels_api=(int)dec->channels;
    dec->ctl.channels_internal=(int)dec->channels;
    dec->ctl.internal_rate_hz=16000;
}

static int celt_end_band(int bandwidth){
    switch(bandwidth){
    case SAUTI_OPUS_BW_NB:return 13;
    case SAUTI_OPUS_BW_MB:
    case SAUTI_OPUS_BW_WB:return 17;
    case SAUTI_OPUS_BW_SWB:return 19;
    default:return 21;
    }
}

/* equal-power cross fade over `overlap` samples: the squared window of the CELT overlap weights in2 */
static void smooth_fade(const float *in1,const float *in2,float *out,int overlap,int channels,const float *window){
    for(int c=0;c<channels;++c)for(int i=0;i<overlap;++i){
        float w=window[i]*window[i];
        out[i*channels+c]=w*in2[i*channels+c]+(1.f-w)*in1[i*channels+c];
    }
}

static int celt_lm(int samples){int lm=0;while((120<<lm)<samples)++lm;return lm;}

/* One frame of a packet, or a lost / DTX frame when data is NULL: the logic of the reference opus_decode_frame().  Returns the samples per channel, <0 on error. */
static int decode_frame(SautiOpusDecoder *st,const uint8_t *data,int len,float *pcm,int frame_size,int decode_fec){
    const int F20=960,F10=480,F5=240,F2_5=120,channels=(int)st->channels;
    int audiosize,mode,bandwidth,transition=0,start_band,redundancy=0,redundancy_bytes=0,celt_to_silk=0,end_band;
    float *pcm_transition=NULL,*redundant_audio=NULL;
    SautiOpusRange rd;
    memset(&rd,0,sizeof rd);
    if(frame_size<F2_5)return -1;
    if(frame_size>5760)frame_size=5760;
    if(len<=1){
        data=NULL;
        frame_size=frame_size<st->frame_size?frame_size:st->frame_size;
    }
    if(data){
        audiosize=st->frame_size;
        mode=st->mode;
        bandwidth=st->bandwidth;
        sauti_opus_range_init(&rd,data,(uint32_t)len);
    }else{
        audiosize=frame_size;
        mode=st->prev_redundancy?SAUTI_OPUS_MODE_CELT:st->prev_mode;
        bandwidth=0;
        if(mode==0){
            memset(pcm,0,sizeof(float)*(size_t)audiosize*(size_t)channels);
            return audiosize;
        }
        if(audiosize>F20){
            int left=audiosize;
            do{
                int n=left<F20?left:F20,ret=decode_frame(st,NULL,0,pcm,n,0);
                if(ret<0)return ret;
                pcm+=(size_t)ret*(size_t)channels;
                left-=ret;
            }while(left>0);
            return frame_size;
        }else if(audiosize<F20){
            if(audiosize>F10)audiosize=F10;
            else if(mode!=SAUTI_OPUS_MODE_SILK&&audiosize>F5&&audiosize<F10)audiosize=F5;
        }
    }
    if(data&&st->prev_mode>0&&((mode==SAUTI_OPUS_MODE_CELT&&st->prev_mode!=SAUTI_OPUS_MODE_CELT&&!st->prev_redundancy)||(mode!=SAUTI_OPUS_MODE_CELT&&st->prev_mode==SAUTI_OPUS_MODE_CELT))){
        transition=1;
        pcm_transition=st->work;
        if(mode==SAUTI_OPUS_MODE_CELT&&decode_frame(st,NULL,0,pcm_transition,audiosize<F5?audiosize:F5,0)<0)return -1;
#ifdef SAUTI_OPUS_DEBUG
        if(mode==SAUTI_OPUS_MODE_CELT&&getenv("OPUSDBG")){double sx=0;for(int q=0;q<(audiosize<F5?audiosize:F5)*channels;q++)sx+=pcm_transition[q]*(q%97+1);fprintf(stderr,"TR celt sum=%.6f first=%.6f\n",sx,pcm_transition[0]);}
#endif
    }
    if(audiosize>frame_size)return -1;
    frame_size=audiosize;
    if(mode!=SAUTI_OPUS_MODE_CELT){
        int lost_flag,decoded=0;
        int16_t *pcm_ptr=st->pcm_silk;
        if(st->prev_mode==SAUTI_OPUS_MODE_CELT)sauti_opus_silk_reset(st->silk);
        st->ctl.payload_ms=1000*audiosize/48000;
        if(st->ctl.payload_ms<10)st->ctl.payload_ms=10;
        if(data){
            st->ctl.channels_internal=st->stream_channels;
            if(mode==SAUTI_OPUS_MODE_SILK)st->ctl.internal_rate_hz=bandwidth==SAUTI_OPUS_BW_NB?8000:bandwidth==SAUTI_OPUS_BW_MB?12000:16000;
            else st->ctl.internal_rate_hz=16000;
        }
        lost_flag=data==NULL?1:2*!!decode_fec;
        do{
            int silk_frame_size=0,ok=sauti_opus_silk_decode(st->silk,&st->ctl,lost_flag,decoded==0,&rd,pcm_ptr,&silk_frame_size);
            if(!ok){
                if(!lost_flag)return -1;
                silk_frame_size=frame_size;
                memset(pcm_ptr,0,sizeof(int16_t)*(size_t)frame_size*(size_t)channels);
            }
            pcm_ptr+=(size_t)silk_frame_size*(size_t)channels;
            decoded+=silk_frame_size;
        }while(decoded<frame_size);
    }
    start_band=0;
    if(!decode_fec&&mode!=SAUTI_OPUS_MODE_CELT&&data!=NULL&&sauti_opus_range_tell(&rd)+17+20*(mode==SAUTI_OPUS_MODE_HYBRID)<=8*len){
        redundancy=mode==SAUTI_OPUS_MODE_HYBRID?sauti_opus_range_bit_logp(&rd,12):1;
        if(redundancy){
            celt_to_silk=sauti_opus_range_bit_logp(&rd,1);
            redundancy_bytes=mode==SAUTI_OPUS_MODE_HYBRID?(int)sauti_opus_range_uint(&rd,256)+2:len-((sauti_opus_range_tell(&rd)+7)>>3);
            len-=redundancy_bytes;
            if(len*8<sauti_opus_range_tell(&rd)){
                len=0;
                redundancy_bytes=0;
                redundancy=0;
            }
            rd.storage-=(uint32_t)redundancy_bytes;
        }
    }
#ifdef SAUTI_OPUS_DEBUG
    if(getenv("OPUSDBG"))fprintf(stderr,"R mode=%d prev=%d red=%d c2s=%d redbytes=%d len=%d prevred=%d\n",mode,st->prev_mode,redundancy,celt_to_silk,redundancy_bytes,len,st->prev_redundancy);
#endif
    if(mode!=SAUTI_OPUS_MODE_CELT)start_band=17;
    if(redundancy)transition=0;
    if(transition&&mode!=SAUTI_OPUS_MODE_CELT&&decode_frame(st,NULL,0,pcm_transition,audiosize<F5?audiosize:F5,0)<0)return -1;
#ifdef SAUTI_OPUS_DEBUG
    if(transition&&mode!=SAUTI_OPUS_MODE_CELT&&getenv("OPUSDBG")){double sx=0;for(int q=0;q<(audiosize<F5?audiosize:F5)*channels;q++)sx+=pcm_transition[q]*(q%97+1);fprintf(stderr,"TR silkmode sum=%.6f first=%.6f\n",sx,pcm_transition[0]);}
#endif
    end_band=bandwidth?celt_end_band(bandwidth):21;
    if(redundancy)redundant_audio=st->work+(size_t)F5*(size_t)channels;
    if(redundancy&&celt_to_silk){
        SautiOpusRange r2;
        sauti_opus_range_init(&r2,data+len,(uint32_t)redundancy_bytes);
        if(!sauti_opus_celt_decode(st->celt,&r2,(size_t)redundancy_bytes,0,end_band,1,(unsigned)st->stream_channels,redundant_audio))return -1;
#ifdef SAUTI_OPUS_DEBUG
        if(getenv("OPUSDBG")){double sx=0;for(int q=0;q<F5*channels;q++)sx+=redundant_audio[q]*(q%97+1);fprintf(stderr,"RA c2s sum=%.6f first=%.6f %.6f end=%d\n",sx,redundant_audio[0],redundant_audio[2],end_band);}
#endif
    }
    if(mode!=SAUTI_OPUS_MODE_SILK){
        int lm=celt_lm(frame_size<F20?frame_size:F20),ok;
        if(mode!=st->prev_mode&&st->prev_mode>0&&!st->prev_redundancy)sauti_opus_celt_reset(st->celt);
        if(data&&!decode_fec)ok=sauti_opus_celt_decode(st->celt,&rd,(size_t)len,start_band,end_band,lm,(unsigned)st->stream_channels,pcm);
        else ok=sauti_opus_celt_conceal(st->celt,lm,pcm);
        if(!ok)return -1;
    }else{
        static const uint8_t silence[2]={0xFF,0xFF};
        memset(pcm,0,sizeof(float)*(size_t)frame_size*(size_t)channels);
        if(st->prev_mode==SAUTI_OPUS_MODE_HYBRID&&!(redundancy&&celt_to_silk&&st->prev_redundancy)){
            SautiOpusRange sr;
            float tmp[240*2];
            sauti_opus_range_init(&sr,silence,2);
            if(!sauti_opus_celt_decode(st->celt,&sr,2,0,end_band,0,(unsigned)st->stream_channels,tmp))return -1;
            for(int i=0;i<F2_5*channels;++i)pcm[i]+=tmp[i];
        }
    }
    if(mode!=SAUTI_OPUS_MODE_CELT)for(int i=0;i<frame_size*channels;++i)pcm[i]+=(1.f/32768.f)*(float)st->pcm_silk[i];
    {
        const float *window=sauti_opus_celt_window(st->celt);
        if(redundancy&&!celt_to_silk){
            SautiOpusRange r2;
            sauti_opus_celt_reset(st->celt);
            sauti_opus_range_init(&r2,data+len,(uint32_t)redundancy_bytes);
            if(!sauti_opus_celt_decode(st->celt,&r2,(size_t)redundancy_bytes,0,end_band,1,(unsigned)st->stream_channels,redundant_audio))return -1;
            smooth_fade(pcm+channels*(frame_size-F2_5),redundant_audio+channels*F2_5,pcm+channels*(frame_size-F2_5),F2_5,channels,window);
        }
        if(redundancy&&celt_to_silk&&(st->prev_mode!=SAUTI_OPUS_MODE_SILK||st->prev_redundancy)){
            for(int c=0;c<channels;++c)for(int i=0;i<F2_5;++i)pcm[channels*i+c]=redundant_audio[channels*i+c];
            smooth_fade(redundant_audio+channels*F2_5,pcm+channels*F2_5,pcm+channels*F2_5,F2_5,channels,window);
        }
        if(transition){
            if(audiosize>=F5){
                for(int i=0;i<channels*F2_5;++i)pcm[i]=pcm_transition[i];
                smooth_fade(pcm_transition+channels*F2_5,pcm+channels*F2_5,pcm+channels*F2_5,F2_5,channels,window);
            }else smooth_fade(pcm_transition,pcm,pcm,F2_5,channels,window);
        }
    }
    st->prev_mode=mode;
    st->prev_redundancy=redundancy&&!celt_to_silk;
    return audiosize;
}

int sauti_opus_decoder_conceal(SautiOpusDecoder *dec,int samples,float *pcm){
    int count=0;
    if(samples<=0||samples%120)return 0;
    do{
        int ret=decode_frame(dec,NULL,0,pcm+(size_t)count*dec->channels,samples-count,0);
        if(ret<0)return 0;
        count+=ret;
    }while(count<samples);
    return count;
}

int sauti_opus_decoder_decode(SautiOpusDecoder *dec,const SautiOpusPacket *pkt,float *pcm){
    int total=0;
    dec->mode=pkt->mode;
    dec->bandwidth=pkt->bandwidth;
    dec->frame_size=pkt->frame_samples;
    dec->stream_channels=pkt->stereo?2:1;
    for(int f=0;f<pkt->frames;++f){
        int ret=decode_frame(dec,pkt->frame[f],pkt->size[f],pcm+(size_t)total*dec->channels,pkt->frames*pkt->frame_samples-total,0);
        if(ret<0)return 0;
        total+=ret;
    }
    return total;
}
