#include "sauti_opus_decoder.h"
#include "sauti_opus_celt.h"
#include "sauti_opus_silk.h"
#include <stddef.h>

struct SautiOpusDecoder {
    SautiOpusMem mem;
    int has_mem;
    unsigned channels;
    SautiOpusCelt *celt;
    SautiOpusSilk *silk;
    SautiSilkControl ctl;
    int mode,bandwidth,frame_size,stream_channels;
    int prev_mode,prev_redundancy;
    int16_t *pcm_silk;
    float *work;
};

_Static_assert(offsetof(struct SautiOpusDecoder,has_mem)==24,"has_mem");
_Static_assert(offsetof(struct SautiOpusDecoder,channels)==28,"channels");
_Static_assert(offsetof(struct SautiOpusDecoder,celt)==32,"celt");
_Static_assert(offsetof(struct SautiOpusDecoder,silk)==40,"silk");
_Static_assert(offsetof(struct SautiOpusDecoder,ctl)==48,"ctl");
_Static_assert(offsetof(struct SautiOpusDecoder,mode)==64,"mode");
_Static_assert(offsetof(struct SautiOpusDecoder,bandwidth)==68,"bandwidth");
_Static_assert(offsetof(struct SautiOpusDecoder,frame_size)==72,"frame_size");
_Static_assert(offsetof(struct SautiOpusDecoder,stream_channels)==76,"stream_channels");
_Static_assert(offsetof(struct SautiOpusDecoder,prev_mode)==80,"prev_mode");
_Static_assert(offsetof(struct SautiOpusDecoder,prev_redundancy)==84,"prev_redundancy");
_Static_assert(offsetof(struct SautiOpusDecoder,pcm_silk)==88,"pcm_silk");
_Static_assert(offsetof(struct SautiOpusDecoder,work)==96,"work");
_Static_assert(sizeof(struct SautiOpusDecoder)==104,"SautiOpusDecoder");
_Static_assert(offsetof(SautiOpusPacket,toc)==0,"pkt.toc");
_Static_assert(offsetof(SautiOpusPacket,mode)==4,"pkt.mode");
_Static_assert(offsetof(SautiOpusPacket,frame)==24,"pkt.frame");
_Static_assert(offsetof(SautiOpusPacket,size)==408,"pkt.size");
_Static_assert(offsetof(SautiOpusPacket,payload_offset)==504,"pkt.poff");
_Static_assert(offsetof(SautiOpusPacket,consumed)==512,"pkt.cons");
_Static_assert(sizeof(SautiOpusPacket)==520,"SautiOpusPacket");
_Static_assert(sizeof(SautiSilkControl)==16,"SautiSilkControl");

int sauti_opus_packet_parse_asm(const uint8_t *data,size_t len,int self_delimited,SautiOpusPacket *out);
unsigned sauti_opus_packet_samples_asm(const uint8_t *data,size_t len);
SautiOpusDecoder *sauti_opus_decoder_new_asm(unsigned channels,const SautiOpusMem *mem);
void sauti_opus_decoder_free_asm(SautiOpusDecoder *dec);
void sauti_opus_decoder_reset_asm(SautiOpusDecoder *dec);
int sauti_opus_decoder_decode_asm(SautiOpusDecoder *dec,const SautiOpusPacket *pkt,float *pcm);
int sauti_opus_decoder_decode_fec_asm(SautiOpusDecoder *dec,const SautiOpusPacket *pkt,float *pcm);
int sauti_opus_decoder_conceal_asm(SautiOpusDecoder *dec,int samples,float *pcm);

int sauti_opus_packet_parse(const uint8_t *data,size_t len,int self_delimited,SautiOpusPacket *out){
    return sauti_opus_packet_parse_asm(data,len,self_delimited,out);
}
unsigned sauti_opus_packet_samples(const uint8_t *data,size_t len){
    return sauti_opus_packet_samples_asm(data,len);
}
SautiOpusDecoder *sauti_opus_decoder_new(unsigned channels,const SautiOpusMem *mem){
    return sauti_opus_decoder_new_asm(channels,mem);
}
void sauti_opus_decoder_free(SautiOpusDecoder *dec){
    sauti_opus_decoder_free_asm(dec);
}
void sauti_opus_decoder_reset(SautiOpusDecoder *dec){
    sauti_opus_decoder_reset_asm(dec);
}
int sauti_opus_decoder_decode(SautiOpusDecoder *dec,const SautiOpusPacket *pkt,float *pcm){
    return sauti_opus_decoder_decode_asm(dec,pkt,pcm);
}
int sauti_opus_decoder_decode_fec(SautiOpusDecoder *dec,const SautiOpusPacket *pkt,float *pcm){
    return sauti_opus_decoder_decode_fec_asm(dec,pkt,pcm);
}
int sauti_opus_decoder_conceal(SautiOpusDecoder *dec,int samples,float *pcm){
    return sauti_opus_decoder_conceal_asm(dec,samples,pcm);
}
