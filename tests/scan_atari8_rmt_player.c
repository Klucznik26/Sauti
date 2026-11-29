/* Bounded local RMT player diagnostic; no third-party files are bundled. */
#include "../src/decoders/retro/atari8/atari8_rmt_player.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    FILE *file;
    long size;
    uint8_t *data;
    Atari8RmtPlayer *player;
    unsigned long seconds;
    char *end;
    int16_t frame[2];
    uint64_t frames=0,nonzero=0;
    Atari8RmtResult result;
    if (argc!=3 || !*argv[2] || *argv[2]=='-') return 2;
    errno=0; seconds=strtoul(argv[2],&end,10);
    if (errno || *end || !seconds || seconds>300) return 2;
    file=fopen(argv[1],"rb");
    if (!file) return 2;
    if (fseek(file,0,SEEK_END) || (size=ftell(file))<=0 ||
        size>8L*1024*1024 || fseek(file,0,SEEK_SET)) { fclose(file); return 2; }
    data=malloc((size_t)size); player=malloc(sizeof(*player));
    if (!data || !player) { fclose(file); free(data); free(player); return 2; }
    bool ok=fread(data,1,(size_t)size,file)==(size_t)size;
    if (fclose(file)) ok=false;
    if (!ok) { free(data); free(player); return 2; }
    result=atari8_rmt_player_open(player,data,(size_t)size,0,48000,false);
    if (result!=ATARI8_RMT_OK) {
        fprintf(stderr,"open status=%d\n",(int)result);
        free(data); free(player); return 1;
    }
    while (frames<(uint64_t)seconds*48000u) {
        result=atari8_rmt_player_next(player,frame);
        if (result!=ATARI8_RMT_OK) break;
        nonzero+=(frame[0]!=0 || frame[1]!=0);
        ++frames;
    }
    printf("status=%d frames=%" PRIu64 " nonzero=%" PRIu64
           " pattern=%zu row=%u\n",(int)result,frames,nonzero,
           player->song.sequence_line,player->song.pattern_row);
    if (result!=ATARI8_RMT_OK && !player->remaining_ticks) {
        Atari8RmtSong song=player->song;
        Atari8RmtSongRow row;
        if (atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK) {
            for (unsigned ch=0;ch<row.channels;++ch) {
                Atari8RmtInstrument inst;
                const Atari8RmtRow *event=&row.channel[ch];
                if (!event->has_event) continue;
                printf("next channel=%u type=%d note=%u instrument=%u volume=%u\n",
                       ch,(int)event->event.type,event->event.note,event->event.instrument,
                       event->event.volume);
                if (event->event.type==ATARI8_RMT_NOTE &&
                    atari8_rmt_instrument(&song.info,event->event.instrument,&inst)==ATARI8_RMT_OK &&
                    inst.data) {
                    Atari8RmtEnvelopeCursor cursor;
                    Atari8RmtEnvelopeStep step;
                    printf("instrument audctl=%02x delay=%u vibrato=%u table=%02x slide=%02x\n",
                           inst.audctl,inst.delay,inst.vibrato,inst.table_control,inst.volume_slide);
                    if (atari8_rmt_envelope_init(&cursor,&inst)==ATARI8_RMT_OK &&
                        atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK)
                        printf("first command=%u distortion=%u filter=%u portamento=%u\n",
                               step.command,step.distortion,(unsigned)step.filter,(unsigned)step.portamento);
                }
            }
        }
    }
    for (unsigned ch=0;ch<player->song.info.channels;++ch) {
        if (!player->active[ch]) continue;
        Atari8RmtEnvelopeCursor probe=player->voice[ch].envelope;
        Atari8RmtEnvelopeStep step;
        if (atari8_rmt_envelope_next(&probe,&step)==ATARI8_RMT_OK)
            printf("channel=%u note=%u audctl=%02x command=%u distortion=%u filter=%u portamento=%u\n",
                   ch,player->voice[ch].note,player->voice[ch].envelope.instrument.audctl,
                   step.command,step.distortion,(unsigned)step.filter,(unsigned)step.portamento);
    }
    free(data); free(player);
    return result==ATARI8_RMT_OK ? 0 : 1;
}
