#include "sauti_aac_scalable.h"
#include "sauti_aac_tables.h"
#include "sauti_aac_bands.h"
#include "sauti_aac_layout.h"
#include <aacdecoder_lib.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
_Static_assert(sizeof(INT_PCM)==2,"requires 16-bit FDK output");

typedef struct { unsigned pos; unsigned char data[512]; } Writer;
static void put(Writer *w,unsigned n,unsigned value){
    assert(w->pos+n<=sizeof(w->data)*8);
    while(n--){
        w->data[w->pos/8]|=((value>>n)&1u)<<(7-w->pos%8);
        ++w->pos;
    }
}

static void append_range(Writer *dst,const Writer *src,unsigned first,unsigned end){
    assert(first<=end && end<=src->pos);
    for(unsigned i=first;i<end;i++)put(dst,1,(src->data[i/8]>>(7-i%8))&1);
}
/* Split each channel into equal spectra. Four global_gain steps halve
 * amplitude. FDK sees the original one-layer AU, not the generated stack. */
static void check_layers(SautiAacScalableState *state,const Writer *src,
                         const SautiAacErScalableConfig *cfg,unsigned depth,
                         unsigned short_win,unsigned bands,const unsigned side[2],
                         const unsigned reverse[2],const unsigned filter[2],
                         const unsigned spectrum[2],float *pcm){
    unsigned channels=cfg->base.channels,count=1u<<depth;
    Writer base={0},ext={0};
    append_range(&base,src,0,side[0]);
    put(&ext,short_win?4:6,bands);
    if(channels==2)put(&ext,2,0); /* no new M/S bands */
    for(unsigned c=0;c<channels;c++){
        unsigned end=c+1<channels?side[c+1]:src->pos;
        append_range(&base,src,side[c],side[c]+2);
        unsigned start=side[c]+2;
        for(unsigned j=0;j<=cfg->rvlc;j++){
            unsigned at=j?reverse[c]:start;
            unsigned gain=0;
            assert(at>=start && at+8<=filter[c]);
            for(unsigned k=at;k<at+8;k++)gain=2*gain+((src->data[k/8]>>(7-k%8))&1);
            assert(gain>=4*depth);
            append_range(&base,src,start,at);
            append_range(&ext,src,start,at);
            put(&base,8,gain-4*depth);
            put(&ext,8,gain-4*depth);
            start=at+8;
        }
        append_range(&base,src,start,end);
        append_range(&ext,src,start,filter[c]);
        append_range(&ext,src,spectrum[c],end);
    }
    const uint8_t *au[8];
    size_t sizes[8];
    SautiAacErScalableConfig configs[8];
    for(unsigned i=0;i<count;i++){
        const Writer *unit=i?&ext:&base;
        au[i]=unit->data;
        sizes[i]=(unit->pos+7)/8;
        configs[i]=*cfg;
    }
    assert(sauti_aac_scalable_er_layers(state,au,sizes,count,configs,pcm,NULL)==1);
}

static SautiAacScalableSpan span(Writer *w){
    unsigned bytes=(w->pos+7)/8;
    if(w->pos%8)w->data[bytes-1]|=(1u<<(8-w->pos%8))-1;
    return (SautiAacScalableSpan){bytes?w->data:NULL,bytes,w->pos};
}
#ifdef ER_MUX
#include "er_scalable_mux.h"
#endif
/* Repeat epConfig 0 payloads under epConfig 1 to isolate the class ordering. */
static const unsigned ep1_cases[]={9,10,15,16,17,18,19,2,4};
enum { rate_ep0=24+sizeof ep1_cases/sizeof *ep1_cases, rate_ep1, last_ep0, last_ep1, case_count };
static const unsigned hz[]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};

static int check(unsigned rate,unsigned small,unsigned mode,unsigned tns,unsigned id,unsigned path){
    unsigned channels=mode?2:1, n=small?960:1024;
    UCHAR asc[]={160u+(rate>>1),((rate&1)<<7)|(channels<<3)|(small<<2)|1,0,0};
    unsigned ep1=id>=rate_ep0?(id==rate_ep1 || id==last_ep1):id>=20;
    unsigned last=id>=last_ep0;
    if(ep1)asc[3]=0x80;
    unsigned hcr=(path>=11 && path<=19) || path>=22;
    unsigned resilient=(path==3 || path==4 || path==6 || path==8 || path==10 || path==12 || path==14 || path==19 || path==21 || path==23);
    unsigned rvlc=(path>=5 && path<=8) || path==13 || path==14;
    if(hcr)asc[2]|=4;
    if(resilient)asc[2]|=0x10;
    if(rvlc)asc[2]|=8;
    UCHAR *ptr=asc;
    UINT len=sizeof asc;
    SautiAacScalableState st;
    SautiAacErScalableConfig cfg;
    assert((ep1?sauti_aac_scalable_ep1_config:sauti_aac_scalable_er_config)(asc,len,&cfg,NULL)==1);
    assert(cfg.vcb11==resilient && cfg.rvlc==rvlc && cfg.hcr==hcr);
    assert(sauti_aac_scalable_init(&st,channels,rate,0));
    SautiAacScalableState split=st;
    HANDLE_AACDECODER dec=aacDecoder_Open(TT_MP4_RAW,1);
    assert(dec);
    /* Disable additional lookahead, no post-hoc shift or gain fit. */
    assert(aacDecoder_SetParam(dec,AAC_CONCEAL_METHOD,0)==AAC_DEC_OK);
    assert(aacDecoder_SetParam(dec,AAC_PCM_LIMITER_ENABLE,0)==AAC_DEC_OK);
    AAC_DECODER_ERROR error=aacDecoder_ConfigRaw(dec,&ptr,&len);
    double signal=0,noise=0,peak=0,stack_noise=0,stack_peak=0;
    unsigned depth=!ep1 && (path<7 || path>10)?1+(id+mode+tns+rate+small)%3:0;
    unsigned frames=path==2?133:path>=7?18:rvlc?121:resilient?17:8;
#ifdef ER_MUX
    enum { max_frames=133 };
    static Writer units[max_frames];
    static float expected[max_frames*2048];
    assert(frames<=max_frames);
#endif
    for(unsigned frame=0;frame<frames && !error;frame++){
        Writer w={0};
        static const unsigned sequences[]={0,1,2,2,2,3,0,0};
        unsigned seq=0;
        if(path==1)seq=sequences[frame];
        if(path==2)seq=frame==1?1:frame>=2 && frame<130?2:frame==130?3:0;
        if(path==4)seq=frame==0?1:frame<16?2:3;
        if(path>=5 && path!=15 && path!=18)seq=frame==13?1:frame==14 || frame==15?2:frame==16?3:0;
        unsigned short_win=seq==2;
        unsigned bands=(path==18 || path==19)?3:path==17 && short_win?6:path==16?2:path==15?4:(path==2 && short_win)?3:1;
        unsigned quad_count=bands,tns_length=short_win?14:49;
        if(id>=rate_ep0){
            unsigned layout=SAUTI_AAC_IDX(rate,small?SAUTI_AAC_LAYOUT_960:SAUTI_AAC_LAYOUT_1024);
            const uint16_t *offsets;
            assert(sauti_aac_band_offsets(layout,short_win,&offsets,&tns_length));
            if(last)bands=tns_length;
            quad_count=(offsets[bands]-offsets[bands-1])/4;
        }
        unsigned windows=short_win?8:1,groups=1;
        put(&w,1,0); put(&w,2,seq); put(&w,1,path && (frame&1));
        put(&w,short_win?4:6,bands);
        if(short_win){
            unsigned grouping=path==17?(frame==14?0x55:0x2a):path==2?frame-2:frame==2?0:frame==3?0x55:0x7f;
            put(&w,7,grouping);
            for(unsigned i=0;i<7;i++)groups+=!(grouping&(1u<<i));
        }
        if(mode)put(&w,2,mode==2?2:mode==3?1:0);
        if(mode==3)for(unsigned g=0;g<groups*bands;g++)put(&w,1,(frame+g)&1);
        unsigned side[2],filter[2],spectrum[2],reverse[2]={0};
        for(unsigned c=0;c<channels;c++){
            side[c]=w.pos;
            unsigned use_tns=(tns>>c)&1u;
            put(&w,1,use_tns); put(&w,1,0);
            unsigned gain=180+(frame%8)-8*c-(bands>1?17:12)*short_win;
            /* Keep the synthetic input in range for the wider low-rate bands. */
            if(last)gain=(short_win?162:quad_count<=8?178:174)-6*c;
            else if(id>=rate_ep0 && quad_count>1)gain-=4;
            if(path==16)gain-=9;
            if(path==19)gain-=7;
            if(path==17 && short_win)gain-=12;
            unsigned intensity=path>=7 && path<=10 && c==1;
            int delta=rvlc && path<7?(int)frame-60:0;
            put(&w,8,gain-delta);
            for(unsigned g=0;g<groups;g++){
                if(last){
                    /* ZERO_HCB up to the final band, then one book 1 section. */
                    unsigned width=short_win?3:5,esc=(1u<<width)-1;
                    unsigned left=bands-1;
                    put(&w,4,0);
                    while(left>=esc){put(&w,width,esc);left-=esc;}
                    put(&w,width,left);
                    put(&w,4,1);put(&w,width,1);
                }else if(path==19){
                    put(&w,5,16);put(&w,5,11);put(&w,5,31);
                }else if(path==16){
                    put(&w,4,1);put(&w,short_win?3:5,1);
                    put(&w,4,5);put(&w,short_win?3:5,1);
                }else if(intensity){
                    put(&w,resilient?5:4,14+(frame&1));
                    put(&w,short_win?3:5,1);
                }else if(resilient){
                    unsigned book=(frame+g)%17;
                    put(&w,5,book?15+book:11);
                }else{
                    put(&w,4,1); put(&w,short_win?3:5,bands);
                }
            }
            unsigned longest=11;
            if(hcr && resilient){
                uint32_t code;
                uint8_t bits;
                assert(sauti_aac_standard_codeword(11,18,&code,&bits));
                longest=bits+2;
            }
            unsigned payload=path==15?24:longest*windows*(resilient?2:1);
            if(path==19)payload*=3;
            if(path==16)payload=33*windows;
            if(path==17 && short_win)payload=11*7*windows;
            if(path==18)payload=13;
            if(intensity && !rvlc){
                uint32_t code;
                uint8_t bits;
                assert(sauti_aac_standard_codeword(0,frame&2?59:61,&code,&bits));
                put(&w,bits,code);put(&w,groups-1,0);
            }else if(intensity){
                /* First group +/-1, zero for later groups, then the RVLC endpoint. */
                unsigned word=frame&2?5:7;
                put(&w,1,0);reverse[c]=w.pos;put(&w,8,gain);
                put(&w,short_win?11:9,groups+5);put(&w,1,0);
                put(&w,3,word);put(&w,groups-1,0);put(&w,3,word);
            }else if(rvlc){
                static const unsigned words[]={65,257,129,33,17,9,5,0,7,27,51,107,195,427,99};
                static const unsigned widths[]={7,9,8,6,5,4,3,1,3,5,6,7,8,9,7};
                int ix=delta<-7?0:delta>7?14:delta+7;
                unsigned mag=delta<0?-delta:delta;
                put(&w,1,0);reverse[c]=w.pos;put(&w,8,gain);
                put(&w,short_win?11:9,widths[ix]+groups-1);
                put(&w,1,mag>=7);
                unsigned ext=0,len_ext=0;
                if(mag>=7){
                    static const unsigned escape[]={2,0,6,2,14,31,15,13,61,29,25,24,120,
                        56,242,114,486,230,974,463,1950,1951,925,1848,7399,3698,14797};
                    static const unsigned lengths[]={2,2,3,3,4,5,5,5,6,6,6,6,7,7,8,8,9,
                        9,10,10,11,11,11,12,14,13,15};
                    unsigned e=mag-7;
                    ext=e<27?escape[e]:e<49?473482+e-27:236736+e-49;
                    len_ext=e<27?lengths[e]:e<49?20:19;
                    put(&w,8,len_ext);
                }
                if(hcr){put(&w,14,payload);put(&w,6,longest);}
                put(&w,widths[ix],words[ix]);
                put(&w,groups-1,0);
                if(mag>=7)put(&w,len_ext,ext);
            }else for(unsigned g=0;g<groups*(last?1:bands);g++){
                unsigned symbol=60;
                if(path==2 && short_win)symbol=((g+c)&1)?61:59;
                uint32_t code;
                uint8_t bits;
                assert(sauti_aac_standard_codeword(0,symbol,&code,&bits));
                put(&w,bits,code);
            }
            if(hcr && !rvlc){put(&w,14,payload);put(&w,6,longest);}
            filter[c]=w.pos;
            if(use_tns)for(unsigned i=0;i<windows;i++){
                put(&w,short_win?1:2,1); put(&w,1,0);
                put(&w,short_win?4:6,tns_length); put(&w,short_win?3:5,1);
                put(&w,2,0); put(&w,3,2-c);
            }
            spectrum[c]=w.pos;
            if(intensity)continue;
            if(path==19){
                /* Transmission priority 11, 31, 16. Give each band its
                 * own signs to detect swapping otherwise identical pairs. */
                static const unsigned order[]={1,2,0};
                uint32_t code;
                uint8_t bits;
                assert(sauti_aac_standard_codeword(11,18,&code,&bits));
                for(unsigned j=0;j<3;j++)for(unsigned pair=0;pair<2*windows;pair++){
                    put(&w,bits,code);
                    put(&w,2,(order[j]+pair+frame+c)&3);
                }
                continue;
            }
            if(path==18){
                /* One segment, three passes: left zero, right zero, inner quad. */
                put(&w,1,0);put(&w,11,0x7f8);put(&w,1,0);
                continue;
            }
            if(path==16 || (path==17 && short_win)){
                /* Book 5 pairs precede the lower frequency book 1 quads.
                 * The sixth short band has two stripes of four lines. */
                static const unsigned quads[]={0,2,6,8,18,20,24,26,54,56,60,62,72,74,78,80};
                unsigned pairs=path==16?2*windows:0;
                for(unsigned j=0;j<payload/11;j++){
                    unsigned symbol=j<pairs?((frame+j)%2?26:44):quads[(j+frame+c)%16];
                    uint32_t code;
                    uint8_t bits;
                    assert(sauti_aac_standard_codeword(j<pairs?5:1,symbol,&code,&bits) && bits==11);
                    put(&w,bits,code);
                }
                continue;
            }
            if(path==15){
                /* Two one-bit zero quads start segments of 11 and 13 bits.
                 * The next two words are 11111111000 read backwards. The
                 * last bit of word three is carried by segment two. */
                put(&w,11,255);put(&w,13,255);
                continue;
            }
            for(unsigned i=0;i<windows*quad_count;i++){
                /* Vary the spectral quads to expose grouped band ordering. */
                unsigned symbol=bands>1?(i*17+frame+c*11)%81:0;
                uint32_t code;
                uint8_t bits;
                if(resilient){
                    assert(sauti_aac_standard_codeword(11,18,&code,&bits));
                    for(unsigned pair=0;pair<2;pair++){
                        put(&w,bits,code); put(&w,2,3);
                    }
                    continue;
                }
                assert(sauti_aac_standard_codeword(1,symbol,&code,&bits));
                put(&w,bits,code);
            }
        }
        float separate[2048];
        if(ep1){
            Writer common={0},control={0},tns_bits={0},spectral={0};
            append_range(&common,&w,0,side[0]);
            for(unsigned c=0;c<channels;c++){
                append_range(&control,&w,side[c],filter[c]);
                append_range(&tns_bits,&w,filter[c],spectrum[c]);
                append_range(&spectral,&w,spectrum[c],c+1<channels?side[c+1]:w.pos);
            }
            SautiAacScalableClasses parts={span(&common),span(&control),span(&tns_bits),span(&spectral)};
            assert(sauti_aac_scalable_ep1_classes(&split,&parts,&cfg,separate,NULL)==1);
        }
        if(ep1 && channels==2){
            Writer joined={0};
            unsigned ranges[][2]={{0,filter[0]},{side[1],filter[1]},
                {filter[0],spectrum[0]},{filter[1],spectrum[1]},
                {spectrum[0],side[1]},{spectrum[1],w.pos}};
            for(unsigned i=0;i<6;i++)for(unsigned j=ranges[i][0];j<ranges[i][1];j++)
                put(&joined,1,(w.data[j/8]>>(7-j%8))&1);
            assert(joined.pos==w.pos);
            w=joined;
        }
        float pcm[2048];
        INT_PCM out[2048];
        ptr=w.data;
        UINT valid=len=(w.pos+7)/8;
        assert((ep1?sauti_aac_scalable_ep1_frame:sauti_aac_scalable_er_frame)(&st,ptr,len,&cfg,pcm,NULL)==1);
        if(ep1)assert(!memcmp(separate,pcm,n*channels*sizeof(float)));
        else if(depth)check_layers(&split,&w,&cfg,depth,short_win,bands,
                                   side,reverse,filter,spectrum,separate);
#ifdef ER_MUX
        units[frame]=w;
        for(unsigned i=0;i<n;i++)for(unsigned c=0;c<channels;c++)
            expected[(frame*n+i)*channels+c]=pcm[c*n+i];
#endif
        error=aacDecoder_Fill(dec,&ptr,&len,&valid);
        if(error)break;
        assert(!valid);
        error=aacDecoder_DecodeFrame(dec,out,2048,0);
        if(error)break;
        CStreamInfo *info=aacDecoder_GetStreamInfo(dec);
        assert(info->sampleRate==(int)hz[rate]);
        assert(info->epConfig==(int)ep1 && info->aot==20 && info->numChannels==(int)channels && info->frameSize==(int)n);
        for(unsigned i=0;i<n;i++)for(unsigned c=0;c<channels;c++){
            double x=pcm[c*n+i]*32768.0,y=out[i*channels+c],delta=x-y;
            assert(isfinite(x) && fabs(x)<32767);
            signal+=y*y;noise+=delta*delta;
            if(fabs(delta)>peak)peak=fabs(delta);
            if(depth){
                double sample=separate[c*n+i]*32768.0,diff=sample-y;
                assert(isfinite(sample) && fabs(sample)<32767);
                stack_noise+=diff*diff;
                if(fabs(diff)>stack_peak)stack_peak=fabs(diff);
            }
        }
    }
    aacDecoder_Close(dec);
#ifdef ER_MUX
    if(!error)for(int frag=0;frag<2;frag++)
        check_mux(units,frames,asc,hz[rate],channels,n,expected,frag);
#endif
    fprintf(stderr,"rate=%u n=%u mode=%u tns=%u path=%u error=%x peak=%.4f snr=%.2f frames=%u\n",
            rate,n,mode,tns,id,error,peak,10*log10(signal/noise),frames);
    if(depth)fprintf(stderr,"layers=%u path=%u peak=%.4f snr=%.2f frames=%u n=%u\n",
                     1u<<depth,id,stack_peak,10*log10(signal/stack_noise),frames,n);
    return error || signal<=0 || peak>3 || noise>signal*1e-7 ||
           stack_peak>3 || stack_noise>signal*1e-7;
}
int main(int argc,char **argv){
    int failed=0;
    unsigned first=0,end=case_count;
    if(argc>1){
        /* An optional single case makes long sanitizer runs reproducible. */
        if(argc!=2 || !*argv[1])return 2;
        for(const char *p=argv[1];*p;p++){
            if(*p<'0' || *p>'9')return 2;
            first=10*first+(*p-'0');
            if(first>=case_count)return 2;
        }
        end=first+1;
    }
    for(unsigned id=first;id<end;id++){
        unsigned path=id>=rate_ep0?1:id<24?id:ep1_cases[id-24];
        unsigned stereo_only=path>=7 && path<=10;
        for(unsigned r=id>=rate_ep0?0:3;r<=(id>=rate_ep0?12:4);r++)for(unsigned s=0;s<2;s++)
            for(unsigned m=stereo_only;m<4;m++)for(unsigned t=0;t<(m?4u:2u);t++)
                failed+=check(r,s,m,t,id,path);
    }
    return failed!=0;
}
