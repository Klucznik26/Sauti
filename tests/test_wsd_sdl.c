/* Exercise the SDL float queue without requiring a physical audio device. */
#include "../platforms/linux/sauti_wsd_file.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>

static int check(unsigned rate, unsigned channels) {
    uint8_t file[2048 + 9600*8] = {0};
    float pcm[4096];
    SautiPcmInfo info;
    const SautiDecoderOps *ops = &wf_ops;
    memcpy(file,"1bit",4);
    file[44] = channels;
    unsigned hz = rate*32;
    for (unsigned i = 0; i < 4; i++) file[36+i] = (uint8_t)(hz >> (24-8*i));
    /* Opposite full-scale steps force both signs of FIR overshoot. */
    for (size_t i = 2048; i < sizeof file; i++)
        file[i] = ((i-2048)/channels/256)%2 ? 0xff : 0;
    FILE *f = tmpfile();
    size_t len = 2048+rate/10*4*channels;
    SautiDecoder decoder = {0};
    if (!f) return 1;
    if (fwrite(file,1,len,f) != len || fseek(f,0,SEEK_SET) ||
        !wf_open(&decoder,f,(long)len)) {
        fclose(f);
        return 1;
    }
    info = decoder.info;
    void *state = decoder.state;
    if (!ops->seek(state,info.total_frames-1) || ops->read(state,pcm,1) != 1 ||
        !ops->seek(state,0)) {
        ops->close(state);
        return 1;
    }
    SDL_AudioSpec want = {0}, actual;
    want.freq = info.sample_rate;
    want.channels = info.channels;
    want.format = AUDIO_F32SYS;
    want.samples = 1024;
    SDL_AudioDeviceID dev = SDL_OpenAudioDevice(NULL,0,&want,&actual,0);
    int failed = 1;
    if (!dev || actual.freq != (int)rate || actual.channels != channels ||
        actual.format != AUDIO_F32SYS) goto done;
    size_t frames = 0, n;
    int positive = 0, negative = 0;
    while ((n = ops->read(state,pcm,4096/channels))) {
        for (size_t i = 0; i < n*channels; i++) {
            if (!(pcm[i] >= -1.f && pcm[i] <= 1.f)) goto done;
            positive |= pcm[i] == 1.f;
            negative |= pcm[i] == -1.f;
        }
        if (SDL_QueueAudio(dev,pcm,(Uint32)(n*channels*sizeof(float)))) goto done;
        frames += n;
    }
    if (!positive || !negative) goto done;
    if (frames != rate/10 || SDL_GetQueuedAudioSize(dev) != frames*channels*sizeof(float)) goto done;
    SDL_PauseAudioDevice(dev,0);
    Uint32 start = SDL_GetTicks();
    while (SDL_GetQueuedAudioSize(dev) && SDL_GetTicks()-start < 3000) SDL_Delay(2);
    failed = SDL_GetQueuedAudioSize(dev) != 0;
    if (!failed) printf("PASS WSD SDL %u Hz %u ch %zu frames\n",rate,channels,frames);
done:
    if (dev) SDL_CloseAudioDevice(dev);
    ops->close(state);
    return failed;
}

/* Place a distinct final block beyond 4 GiB. A wrapped seek would
 * return the opposite polarity from the sparse region. */
static int check_large_file(void) {
    unsigned char header[2048] = {'1','b','i','t'};
    unsigned char tail[512];
    const int64_t end = INT64_C(4294967296) + 4096;
    SautiDecoder d = {0};
    float pcm[2];
    FILE *f = tmpfile();
    if (!f) return 1;
    header[8] = 0x10;
    header[23] = 128;
    header[24] = 1;
    header[27] = 128;
    header[37] = 0x2b;
    header[38] = 0x11;
    header[44] = 2;
    memset(tail,255,sizeof tail);
    if (fwrite(header,1,sizeof header,f) != sizeof header ||
        fseek(f,end-sizeof tail,SEEK_SET) ||
        fwrite(tail,1,sizeof tail,f) != sizeof tail ||
        fseek(f,0,SEEK_SET) || !wf_open(&d,f,end)) {
        fclose(f);
        return 1;
    }
    const SautiDecoderOps *ops = d.ops;
    uint64_t frames = (end-INT64_C(16777344))/8;
    /* Decode the same boundaries in memory with enough FIR context. */
    unsigned char small[2048+1024] = {0};
    memcpy(small,header,sizeof header);
    small[8] = 0;
    memcpy(small+sizeof small-sizeof tail,tail,sizeof tail);
    SautiPcmInfo info;
    float ref[256];
    void *mem = sauti_decoder_wsd_ops.open(small,sizeof small,&info);
    int ok = ops->read(d.state,pcm,1) == 1 && ftell(f) == 16777344L + 8192 &&
        pcm[0] < 0 && mem && sauti_decoder_wsd_ops.read(mem,ref,128) == 128 &&
        d.info.total_frames == frames &&
        ops->seek(d.state,frames-1) && ops->read(d.state,pcm,1) == 1 &&
        !memcmp(pcm,ref+254,sizeof pcm) && !ops->read(d.state,pcm,1) &&
        ops->seek(d.state,0) && ops->read(d.state,pcm,1) == 1 &&
        !memcmp(pcm,ref,sizeof pcm);
    sauti_decoder_wsd_ops.close(mem);
    ops->close(d.state);
    if (ok) puts("PASS WSD seek beyond 4 GiB");
    return !ok;
}

int main(void) {
    if (SDL_AudioInit("dummy")) return 1;
    int failed = check_large_file();
    for (unsigned c = 1; c <= 2; c++) {
        failed |= check(88200,c);
        failed |= check(96000,c);
    }
    if (failed) fprintf(stderr,"WSD SDL queue failed: %s\n",SDL_GetError());
    SDL_AudioQuit();
    return failed;
}
