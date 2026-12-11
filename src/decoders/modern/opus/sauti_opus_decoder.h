#ifndef SAUTI_OPUS_DECODER_H
#define SAUTI_OPUS_DECODER_H
/* Opus decoder core (RFC 6716): packet framing (TOC, frame counts, self-delimited packets of multistream) and the frame decoders (CELT; SILK and hybrid as they are added).  Works on
 * whole packets and returns 48 kHz interleaved float PCM; the container (Ogg, RFC 7845) is the business of maktabasauti_opus.c. */
#include <stddef.h>
#include <stdint.h>

typedef struct SautiOpusDecoder SautiOpusDecoder;

enum {SAUTI_OPUS_MODE_SILK=1,SAUTI_OPUS_MODE_HYBRID=2,SAUTI_OPUS_MODE_CELT=3};
enum {SAUTI_OPUS_BW_NB=1,SAUTI_OPUS_BW_MB=2,SAUTI_OPUS_BW_WB=3,SAUTI_OPUS_BW_SWB=4,SAUTI_OPUS_BW_FB=5};

typedef struct {
    uint8_t toc;
    int mode;              /* SAUTI_OPUS_MODE_* */
    int bandwidth;         /* SAUTI_OPUS_BW_* */
    int stereo;
    int frames;            /* 1..48 */
    int frame_samples;     /* samples (48 kHz) of one frame: 120, 240, 480, 960, 1920, 2880 */
    const uint8_t *frame[48];
    int16_t size[48];
    size_t payload_offset; /* bytes from the start of the packet to the first frame */
    size_t consumed;       /* bytes of the packet (for self-delimited packets: where the next one starts) */
} SautiOpusPacket;

/* Parses a packet.  self_delimited: the framing of the packets of a multistream (RFC 6716 appendix B) except the last.  1 on success, 0 when invalid. */
int sauti_opus_packet_parse(const uint8_t *data,size_t len,int self_delimited,SautiOpusPacket *out);
/* Samples (48 kHz, per channel) in the packet, 0 when invalid. */
unsigned sauti_opus_packet_samples(const uint8_t *data,size_t len);

/* channels: 1 or 2 channels of the output. */
#include "sauti_opus_range.h"
SautiOpusDecoder *sauti_opus_decoder_new(unsigned channels,const SautiOpusMem *mem);
void sauti_opus_decoder_free(SautiOpusDecoder *dec);
void sauti_opus_decoder_reset(SautiOpusDecoder *dec);

/* Decodes a parsed packet into `pcm` (room for pkt->frames * pkt->frame_samples * channels floats).  Returns the number of samples per channel, 0 on error (unsupported mode or invalid
 * data; the state is then undefined until the next reset).  A packet with a frame of 0 or 1 bytes (DTX) or `pkt == NULL` (lost packet, `lost_samples` of them) is concealed. */
int sauti_opus_decoder_decode(SautiOpusDecoder *dec,const SautiOpusPacket *pkt,float *pcm);
/* SILK LBRR of this packet as the previous (lost) frame; CELT conceals.  Same return as decode. */
int sauti_opus_decoder_decode_fec(SautiOpusDecoder *dec,const SautiOpusPacket *pkt,float *pcm);
int sauti_opus_decoder_conceal(SautiOpusDecoder *dec,int samples,float *pcm);
#endif
