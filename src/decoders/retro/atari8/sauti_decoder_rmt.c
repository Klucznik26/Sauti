/* Player adapter for the existing MaktabaSauti RMT codec. The descriptor
 * owns subsong selection, duration policy, POKEY synthesis and checkpoints. */
#include "sauti_decoder_rmt.h"
#include "maktabasauti/maktabasauti_codec.h"
#include <stdlib.h>

extern const maktabasauti_codec_t maktabasauti_rmt_desc;
void sauti_rmt_pcm_f32(const int16_t *src,float *dst,size_t samples);

typedef struct {
    maktabasauti_host_t host;
    const uint8_t *data;
    size_t bytes;
    unsigned channels;
    void *state;
} RmtPlayer;

static void *MAKTABASAUTI_CALL allocate(void *user,size_t bytes) {
    (void)user;
    return malloc(bytes);
}
static void MAKTABASAUTI_CALL release(void *user,void *ptr) {
    (void)user;
    free(ptr);
}
static maktabasauti_result_t MAKTABASAUTI_CALL map_input(void *user,maktabasauti_reader_t *reader,
                                                       const uint8_t **data,size_t *size) {
    const RmtPlayer *player=user;
    (void)reader;
    *data=player->data;
    *size=player->bytes;
    return MAKTABASAUTI_OK;
}
static int probe(const uint8_t *data,size_t size) {
    return maktabasauti_rmt_desc.probe(&maktabasauti_rmt_desc,data,size,NULL)>0;
}
static void destroy(void *state) {
    RmtPlayer *player=state;
    if (!player) return;
    if (player->state) maktabasauti_rmt_desc.close(player->state);
    free(player);
}
static void *open_module(const uint8_t *data,size_t size,SautiPcmInfo *info) {
    maktabasauti_stream_info_t stream={0};
    if (!info || !probe(data,size)) return NULL;
    RmtPlayer *player=calloc(1,sizeof *player);
    if (!player) return NULL;
    player->data=data;
    player->bytes=size;
    player->host.struct_size=sizeof player->host;
    player->host.user=player;
    player->host.alloc=allocate;
    player->host.free=release;
    player->host.map=map_input;
    if (maktabasauti_rmt_desc.open(&maktabasauti_rmt_desc,&player->host,NULL,&stream,
                                  &player->state)!=MAKTABASAUTI_OK ||
        stream.native_format!=MAKTABASAUTI_FORMAT_S16 || stream.channels<1 || stream.channels>2) {
        destroy(player);
        return NULL;
    }
    player->channels=stream.channels;
    info->channels=stream.channels;
    info->sample_rate=stream.sample_rate;
    info->total_frames=stream.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH ? 0 : stream.total_frames;
    return player;
}
static size_t read_frames(void *state,float *out,size_t count) {
    RmtPlayer *player=state;
    int16_t samples[1024];
    size_t total=0;
    if (!player || !out || count>SIZE_MAX/sizeof(float)/player->channels) return 0;
    while (total<count) {
        size_t got=0,n=count-total;
        if (n>512) n=512;
        maktabasauti_result_t r=maktabasauti_rmt_desc.read(player->state,samples,n,&got);
        if (!got || got>n) break;
        sauti_rmt_pcm_f32(samples,out+total*player->channels,got*player->channels);
        total+=got;
        if (r!=MAKTABASAUTI_OK) break;
    }
    return total;
}
static int seek_frame(void *state,uint64_t frame) {
    RmtPlayer *player=state;
    uint64_t actual=0;
    return player && maktabasauti_rmt_desc.seek(player->state,frame,MAKTABASAUTI_SEEK_EXACT,&actual)
                     ==MAKTABASAUTI_OK && actual==frame;
}
const SautiDecoderOps sauti_decoder_rmt_ops={
    "rmt-experimental",probe,open_module,read_frames,seek_frame,destroy
};
