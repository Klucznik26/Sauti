/* MaktabaSauti: most do starszych dekoderow Sauti (SautiDecoderOps) jako moduly kodekow.  Starsze dekodery maja interfejs "cala pamiec" (open(dane, dlugosc)), wiec te
 * opakowania sa oznaczone MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER: host wczytuje cale wejscie (host->map) i probuje je przy kazdym otwarciu.  Dekodowanie jest to samo co w starym
 * API (wynik PCM bit w bit); strumieniowe moduly zastapia opakowania etapami (docs/MAKTABASAUTI_API.md, etap 2).  W wydaniu NIE ma opakowan opartych o FFmpeg ani o inne
 * zewnetrzne biblioteki (opus, wavpack, libxmp, libarchive): to osobne moduly, gdy beda niezalezne.  Rejestr domyslny jest stala. */
#include "mks_internal.h"
#include "sauti_decoder.h"
#include "sauti_decoder_wav.h"
#include "sauti_decoder_voc.h"
#include "sauti_decoder_aiff.h"
#include "sauti_decoder_aac_native.h"
#include "sauti_decoder_midi.h"
#include "sauti_decoder_flac.h"
#include "sauti_decoder_avr.h"
#include "sauti_decoder_wsd.h"
#include "sauti_decoder_dvsm.h"
#include "sauti_decoder_dtm.h"
#include "sauti_decoder_ym.h"
#include "sauti_decoder_ymt.h"
#include "sauti_ym_lha_native.h"
#include "sauti_decoder_mp3.h"
#include <string.h>

typedef struct {
    const SautiDecoderOps *ops;
    const char *codec, *container, *profile;
    unsigned lossless;
} legacy_meta_t;

typedef struct {
    const legacy_meta_t *meta;
    const maktabasauti_host_t *host;
    void *state;
    SautiPcmInfo info;
    uint8_t *ym_owned; /* host-owned expanded YM; outlives the legacy decoder */
    const SautiDecoderOps *ops; /* decoder actually opened: the codec's own, or the MIX1/YMT decoder chosen after LHA expansion */
    const char *profile;        /* codec profile reported in stream info (MIX1/YMT1/YMT2 for the sample-based YM sub-formats) */
} legacy_state_t;

static uint64_t default_mask(uint32_t channels) {
    switch (channels) {
    case 1: return MAKTABASAUTI_LAYOUT_MONO;
    case 2: return MAKTABASAUTI_LAYOUT_STEREO;
    case 6: return MAKTABASAUTI_LAYOUT_5_1;
    case 8: return MAKTABASAUTI_LAYOUT_7_1;
    default: return 0;                                  /* nie zgadujemy rozmieszczenia, gdy zrodlo go nie podaje */
    }
}

static void copy_name(char *dst, size_t cap, const char *src) {
    size_t n = src ? strlen(src) : 0u;
    if (n >= cap) n = cap - 1u;
    if (n) memcpy(dst, src, n);
    dst[n] = '\0';
}

static int32_t MAKTABASAUTI_CALL legacy_probe(const maktabasauti_codec_t *self, const uint8_t *prefix, size_t n, const char *hint) {
    const legacy_meta_t *m = (const legacy_meta_t *)self->user_data;
    (void)hint;
    if (!prefix || n == 0u) return 0;
    if(m->ops==&sauti_decoder_ym_ops && n>=21u && prefix[20]==0 &&
       (!memcmp(prefix+2,"-lh5-",5)||!memcmp(prefix+2,"-lh0-",5)))return 50;
    if(m->ops==&sauti_decoder_ym_ops&&sauti_decoder_ymt_ops.probe(prefix,n))return 50;     /* surowe MIX1/YMT1/YMT2 (te w LHA wykrywa powyzszy prefiks) */
    return m->ops->probe(prefix, n) ? 50 : 0;           /* remis rozstrzyga kolejnosc w rejestrze, jak w starym API */
}

static maktabasauti_result_t MAKTABASAUTI_CALL legacy_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *host, maktabasauti_reader_t *reader,
                                                           maktabasauti_stream_info_t *info, void **state) {
    const legacy_meta_t *m = (const legacy_meta_t *)self->user_data;
    const uint8_t *data = NULL;
    size_t size = 0;
    legacy_state_t *s;
    maktabasauti_result_t r;
    SautiPcmInfo pcm;
    *state = NULL;
    r = host->map(host->user, reader, &data, &size);
    if (r != MAKTABASAUTI_OK) return r;
    memset(&pcm, 0, sizeof pcm);
    s = (legacy_state_t *)host->alloc(host->user, sizeof *s);
    if (!s) return MAKTABASAUTI_E_NO_MEMORY;
    memset(s, 0, sizeof *s);
    s->meta = m;
    s->host = host;
    s->ops = m->ops;
    s->profile = m->profile;
    if(m->ops==&sauti_decoder_ym_ops){
        size_t raw=0;
        int lha=sauti_ym_lha_size(data,size,&raw);
        if(lha<0){host->free(host->user,s);return MAKTABASAUTI_E_CORRUPT_DATA;}
        if(lha==1){
            s->ym_owned=host->alloc(host->user,raw);
            if(!s->ym_owned){host->free(host->user,s);return MAKTABASAUTI_E_NO_MEMORY;}
            if(sauti_ym_lha_decode(data,size,s->ym_owned,raw)!=1){
                host->free(host->user,s->ym_owned);host->free(host->user,s);return MAKTABASAUTI_E_CORRUPT_DATA;
            }
            data=s->ym_owned;size=raw;
        }
    }
    if (m->ops == &sauti_decoder_ym_ops && sauti_decoder_ymt_ops.probe(data, size)) s->ops = &sauti_decoder_ymt_ops;     /* MIX1 / YMT1 / YMT2 (raw or just expanded from LHA) */
    s->state = s->ops->open(data, size, &pcm);
    if (!s->state) { if(s->ym_owned)host->free(host->user,s->ym_owned);host->free(host->user, s); return MAKTABASAUTI_E_UNSUPPORTED_FEATURE; }   /* starszy dekoder nie podaje przyczyny */
    if (pcm.sample_rate == 0 || pcm.channels == 0 || pcm.channels > 32) {                      /* te same kontrole co w starym rejestrze */
        s->ops->close(s->state);
        if(s->ym_owned)host->free(host->user,s->ym_owned);
        host->free(host->user, s);
        return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    }
    s->info = pcm;
    if (s->ops == &sauti_decoder_ymt_ops) { SautiDecoder d = { s->ops, s->state, pcm }; s->profile = sauti_decoder_ymt_variant(&d); }
    info->sample_rate = pcm.sample_rate;
    info->channels = pcm.channels;
    info->channel_mask = default_mask(pcm.channels);
    info->native_format = MAKTABASAUTI_FORMAT_F32;       /* starsze dekodery oddaja float */
    info->bits_per_sample = 0;
    info->total_frames = pcm.total_frames ? pcm.total_frames : MAKTABASAUTI_UNKNOWN_LENGTH;
    info->flags = MAKTABASAUTI_STREAM_SEEKABLE | (m->lossless ? MAKTABASAUTI_STREAM_LOSSLESS : 0u);
    copy_name(info->codec_name, sizeof info->codec_name, m->codec);
    copy_name(info->codec_profile, sizeof info->codec_profile, s->profile);
    copy_name(info->container_name, sizeof info->container_name, m->container);
    *state = s;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL legacy_read(void *state, void *dst, size_t dst_frames, size_t *frames) {
    legacy_state_t *s = (legacy_state_t *)state;
    size_t got = s->ops->read(s->state, (float *)dst, dst_frames);
    if (got > dst_frames) got = 0;                       /* te same kontrole co w starym API */
    *frames = got;
    return got ? MAKTABASAUTI_OK : MAKTABASAUTI_EOF;
}

static maktabasauti_result_t MAKTABASAUTI_CALL legacy_seek(void *state, uint64_t frame, uint32_t flags, uint64_t *actual) {
    legacy_state_t *s = (legacy_state_t *)state;
    (void)flags;
    if (s->info.total_frames && frame > s->info.total_frames) return MAKTABASAUTI_E_OUT_OF_RANGE;
    if (!s->ops->seek(s->state, frame)) return MAKTABASAUTI_E_NOT_SEEKABLE;   /* starszy dekoder nie podaje przyczyny: przewijanie nie powiodlo sie (np. budzet pracy MIDI), stan bez zmian */
    *actual = frame;                                     /* starsze dekodery przewijaja dokladnie */
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL legacy_reset(void *state) {
    legacy_state_t *s = (legacy_state_t *)state;
    return s->ops->seek(s->state, 0) ? MAKTABASAUTI_OK : MAKTABASAUTI_E_NOT_SEEKABLE;
}

static void MAKTABASAUTI_CALL legacy_close(void *state) {
    legacy_state_t *s = (legacy_state_t *)state;
    const maktabasauti_host_t *host;
    if (!s) return;
    host = s->host;
    s->ops->close(s->state);
    if(s->ym_owned)host->free(host->user,s->ym_owned);
    host->free(host->user, s);
}

/* Text conversion at the public API boundary; synthesis stays unchanged.
 * YM has no charset marker. Preserve valid UTF-8; otherwise use the same
 * Atari ST Latin subset as DVSM, substituting '?' for unmapped bytes. */
static int ym_key(const char *key,const char *want) {
    for (; *want; ++key,++want) {
        unsigned c=(unsigned char)*key;
        if ((c>='A'&&c<='Z'?c+32u:c)!=(unsigned char)*want) return 0;
    }
    return !*key;
}
static int ym_utf8(const unsigned char *p) {
    while (*p) {
        unsigned c=*p++, n, v, min;
        if(c<0x80u) continue;
        if(c>=0xc2u&&c<=0xdfu){n=1;v=c&31u;min=0x80u;}
        else if(c>=0xe0u&&c<=0xefu){n=2;v=c&15u;min=0x800u;}
        else if(c>=0xf0u&&c<=0xf4u){n=3;v=c&7u;min=0x10000u;}
        else return 0;
        while(n--){if((*p&0xc0u)!=0x80u)return 0;v=(v<<6)|(*p++&63u);}
        if(v<min||v>0x10ffffu||(v>=0xd800u&&v<=0xdfffu))return 0;
    }
    return 1;
}
static maktabasauti_result_t MAKTABASAUTI_CALL legacy_ym_tag(const void *state,const char *key,char *buf,size_t cap,size_t *needed) {
    static const uint16_t latin[38]={0x00C7,0x00FC,0x00E9,0x00E2,0x00E4,0x00E0,0x00E5,0x00E7,0x00EA,0x00EB,0x00E8,0x00EF,0x00EE,0x00EC,0x00C4,0x00C5,0x00C9,0x00E6,0x00C6,
        0x00F4,0x00F6,0x00F2,0x00FB,0x00F9,0x00FF,0x00D6,0x00DC,0x00A2,0x00A3,0x00A5,0x00DF,0x0192,0x00E1,0x00ED,0x00F3,0x00FA,0x00F1,0x00D1};
    const legacy_state_t *s=state;
    unsigned index;
    if(!needed)return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *needed=0;
    if(!s||!key||!*key||(!buf&&cap))return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if(ym_key(key,"title"))index=0;
    else if(ym_key(key,"artist")||ym_key(key,"author"))index=1;
    else if(ym_key(key,"comment"))index=2;
    else return MAKTABASAUTI_E_OUT_OF_RANGE;
    SautiDecoder d={s->ops,s->state,s->info};
    const unsigned char *p=(const unsigned char *)(s->ops==&sauti_decoder_ymt_ops?sauti_decoder_ymt_text(&d,index):sauti_decoder_ym_text(&d,index));
    if(!p||!*p)return MAKTABASAUTI_E_OUT_OF_RANGE;
    if(ym_utf8(p)){
        *needed=strlen((const char *)p)+1u;
        if(cap<*needed)return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
        memcpy(buf,p,*needed);
        return MAKTABASAUTI_OK;
    }
    size_t n=1;
    for(const unsigned char *q=p;*q;++q){
        size_t add=(*q>=0x80u&&*q<0xa6u)?2u:1u;
        if(n>SIZE_MAX-add)return MAKTABASAUTI_E_OUT_OF_RANGE;
        n+=add;
    }
    *needed=n;
    if(cap<n)return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
    size_t at=0;
    for(;*p;++p){
        unsigned c=*p;
        if(c>=0x80u&&c<0xa6u){unsigned u=latin[c-0x80u];buf[at++]=(char)(0xc0u|(u>>6));buf[at++]=(char)(0x80u|(u&63u));}
        else buf[at++]=c<0x80u?(char)c:'?';
    }
    buf[at]=0;
    return MAKTABASAUTI_OK;
}

#define LEGACY(id, symbol, ename, descr, module, codec, container, profile, lossless, flags)                                                                           \
    static const legacy_meta_t meta_##id = { &symbol, codec, container, profile, lossless };                                                                            \
    static const maktabasauti_codec_t codec_##id = {                                                                                                                    \
        sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, ename, descr, module,                                                                                   \
        (flags) | MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK, 0u, &meta_##id,                                                                \
        legacy_probe, legacy_open, legacy_read, legacy_seek, legacy_reset, NULL, NULL, NULL, NULL, legacy_close, { NULL }, { NULL } }

/* kolejnosc jak w odtwarzaczu: przy remisie wygrywa wczesniejszy */
LEGACY(wsd, sauti_decoder_wsd_ops, "wsd", "Wideband Single-bit Data", "maktabasauti_legacy", "dsd", "wsd", "", 0, MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL);
LEGACY(midi,   sauti_decoder_midi_ops,              "midi-basic-synth",             "MIDI (basic synthesiser)",             "maktabasauti_legacy", "midi",   "midi",  "",         0, MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL);
LEGACY(dtm,    sauti_decoder_dtm_ops,               "atari-falcon-digital-tracker", "Atari Falcon Digital Tracker",         "maktabasauti_dvs",    "dtm",    "dtm",   "",         0, 0u);
static const legacy_meta_t meta_ym={&sauti_decoder_ym_ops,"ym","ym","",0};
static const maktabasauti_codec_t codec_ym={
    sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,"atari-ym2149-experimental","Atari YM2149 music (experimental)","maktabasauti_legacy",
    MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL|MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|MAKTABASAUTI_CODEC_FLAG_HAS_TAGS,0u,&meta_ym,
    legacy_probe,legacy_open,legacy_read,legacy_seek,legacy_reset,NULL,legacy_ym_tag,NULL,NULL,legacy_close,{NULL},{NULL}
};
LEGACY(mp3,    sauti_decoder_mp3_ops,               "mp3",                          "MPEG audio layers I, II and III",      "maktabasauti_legacy", "mp3",    "mp3",   "",         0, 0u);

extern const maktabasauti_codec_t maktabasauti_aac_adts_desc;
extern const maktabasauti_codec_t maktabasauti_aac_loas_desc;
extern const maktabasauti_codec_t maktabasauti_aac_adif_desc;
extern const maktabasauti_codec_t maktabasauti_aac_mp4_desc;
extern const maktabasauti_codec_t maktabasauti_pcm_wav_desc;     /* WAV i AIFF: moduly strumieniowe (src/decoders/modern/maktabasauti_pcm.c) */
extern const maktabasauti_codec_t maktabasauti_pcm_aiff_desc;
extern const maktabasauti_codec_t maktabasauti_pcm_rawulaw_desc;  /* G.711 bez naglowka (.ul / .al): ten sam modul, opcje raw.rate / raw.channels */
extern const maktabasauti_codec_t maktabasauti_pcm_rawalaw_desc;
extern const maktabasauti_codec_t maktabasauti_g7111_g192_desc;
extern const maktabasauti_codec_t maktabasauti_g7111_raw_desc;   /* ITU-T G.711.1: src/decoders/modern/maktabasauti_g7111.c */
extern const maktabasauti_codec_t maktabasauti_g726_wav_desc;     /* ADPCM G.726 (WAV, AU, surowy): src/decoders/modern/maktabasauti_g726.c */
extern const maktabasauti_codec_t maktabasauti_g726_au_desc;
extern const maktabasauti_codec_t maktabasauti_g726_raw_desc;
extern const maktabasauti_codec_t maktabasauti_pcm_au_desc;      /* AU (Sun/NeXT): PCM i G.711 w tym samym module */
extern const maktabasauti_codec_t maktabasauti_flac_desc;        /* FLAC: modul strumieniowy (src/decoders/modern/maktabasauti_flac.c, dr_flac z wywolaniami zwrotnymi) */
extern const maktabasauti_codec_t maktabasauti_voc_desc;         /* VOC: modul strumieniowy (src/decoders/retro/pc/maktabasauti_voc.c) */
extern const maktabasauti_codec_t maktabasauti_dvs_avr_desc;    /* AVR i DVSM: moduly strumieniowe (src/decoders/retro/atari/maktabasauti_dvs.c); DTM zostaje adapterem z calym buforem (format modulowy) */
extern const maktabasauti_codec_t maktabasauti_dvs_dvsm_desc;
extern const maktabasauti_codec_t maktabasauti_alac_desc;         /* ALAC (Apple Lossless) w MP4 / M4A: modul indeksowany (src/decoders/modern/maktabasauti_alac.c) */
extern const maktabasauti_codec_t maktabasauti_adpcm_desc;       /* ADPCM (MS, IMA, IMA4) w WAV / AIFF-C: modul (src/decoders/modern/maktabasauti_adpcm.c) */
extern const maktabasauti_codec_t maktabasauti_tta_desc;          /* The True Audio (TTA 1.x): modul strumieniowy (src/decoders/modern/maktabasauti_tta.c) */
extern const maktabasauti_codec_t maktabasauti_mpc_desc;          /* Musepack SV7: modul strumieniowy (src/decoders/modern/maktabasauti_mpc.c) */
extern const maktabasauti_codec_t maktabasauti_vorbis_desc;       /* Ogg Vorbis I: modul strumieniowy (src/decoders/modern/maktabasauti_vorbis.c) */
extern const maktabasauti_codec_t maktabasauti_opus_desc;         /* Ogg Opus: modul (src/decoders/modern/opus/maktabasauti_opus.c) */
extern const maktabasauti_codec_t maktabasauti_opus_webm_desc;    /* Opus in WebM/Matroska (A_OPUS) */
extern const maktabasauti_codec_t maktabasauti_svx_desc;          /* Amiga IFF 8SVX: modul strumieniowy (src/decoders/retro/amiga/maktabasauti_svx.c) */
extern const maktabasauti_codec_t maktabasauti_16sv_desc;         /* Amiga IFF 16SV: modul strumieniowy (src/decoders/retro/amiga/maktabasauti_16sv.c) */
extern const maktabasauti_codec_t maktabasauti_maud_desc;         /* Amiga IFF MAUD: modul strumieniowy (src/decoders/retro/amiga/maktabasauti_maud.c) */
extern const maktabasauti_codec_t maktabasauti_samp_desc;         /* Amiga IFF SAMP: modul strumieniowy (src/decoders/retro/amiga/maktabasauti_samp.c) */
extern const maktabasauti_codec_t maktabasauti_mod_desc;          /* Amiga MOD: replay ProTracker / SoundTracker (src/decoders/retro/amiga/maktabasauti_mod.c) */
extern const maktabasauti_codec_t maktabasauti_mod_wow_desc;      /* Mod's Grave: ten sam replay, rozszerzenie .wow */
extern const maktabasauti_codec_t maktabasauti_rmt_desc;          /* RMT v1: experimental Atari 8-bit replay */
extern const maktabasauti_codec_t maktabasauti_sap_desc;          /* SAP B/C/D/S/R: experimental Atari 8-bit replay */
extern const maktabasauti_codec_t maktabasauti_lzss_custom_desc;   /* Custom offset/length/minimum, bounded streaming. */
extern const maktabasauti_codec_t maktabasauti_lz8_desc,maktabasauti_lz12_desc,maktabasauti_lz16_desc; /* The same, by file extension. */
extern const maktabasauti_codec_t maktabasauti_lzss_stream_desc;   /* Bounded streaming LZSS8/12/16. */
extern const maktabasauti_codec_t maktabasauti_lzss_pokey_desc;    /* Explicit LZSS16 profile and clock only. */
extern const maktabasauti_codec_t maktabasauti_vgm_pokey_desc;     /* Experimental single-POKEY VGM. */
extern const maktabasauti_codec_t maktabasauti_mpt_desc;           /* Explicit native MPT/MPD profile. */
extern const maktabasauti_codec_t maktabasauti_mpt_plain_desc,maktabasauti_mpd_plain_desc; /* Atari Music ProTracker files, no options needed. */
extern const maktabasauti_codec_t maktabasauti_md1_plain_desc,maktabasauti_md2_plain_desc; /* The same with samples: only mpt.samples is needed. */
extern const maktabasauti_codec_t maktabasauti_cmc_desc;           /* Atari Chaos Music Composer: CMC, CM3, CMS, CMR, DMC. */
extern const maktabasauti_codec_t maktabasauti_cmc_plain_desc,maktabasauti_cm3_plain_desc,maktabasauti_cms_plain_desc,
    maktabasauti_cmr_plain_desc,maktabasauti_dmc_plain_desc;       /* The same, by file extension. */
static const maktabasauti_codec_t *const legacy_ptrs[] = {
    &maktabasauti_cmc_desc,
    &maktabasauti_cmc_plain_desc, &maktabasauti_cm3_plain_desc, &maktabasauti_cms_plain_desc,
    &maktabasauti_cmr_plain_desc, &maktabasauti_dmc_plain_desc,
    &maktabasauti_vgm_pokey_desc,
    &maktabasauti_mpt_desc,
    &maktabasauti_mpt_plain_desc,
    &maktabasauti_mpd_plain_desc,
    &maktabasauti_md1_plain_desc,
    &maktabasauti_md2_plain_desc,
    &maktabasauti_lzss_pokey_desc,
    &maktabasauti_lzss_stream_desc,
    &maktabasauti_lz8_desc,
    &maktabasauti_lz12_desc,
    &maktabasauti_lz16_desc,
    &maktabasauti_lzss_custom_desc,
    &maktabasauti_pcm_wav_desc, &maktabasauti_voc_desc, &maktabasauti_pcm_aiff_desc, &maktabasauti_pcm_au_desc, &maktabasauti_aac_adts_desc /* ADTS: modul strumieniowy (src/decoders/modern/aac/maktabasauti_aac_adts.c) */, &maktabasauti_aac_mp4_desc /* MP4: modul indeksowany */, &maktabasauti_aac_loas_desc /* LOAS: modul strumieniowy */, &maktabasauti_aac_adif_desc /* ADIF: modul strumieniowy */, &maktabasauti_alac_desc, &maktabasauti_tta_desc, &maktabasauti_adpcm_desc, &maktabasauti_mpc_desc,
    &maktabasauti_pcm_rawulaw_desc, &maktabasauti_pcm_rawalaw_desc, &maktabasauti_g726_wav_desc, &maktabasauti_g726_au_desc, &maktabasauti_g726_raw_desc, &maktabasauti_g7111_raw_desc, &maktabasauti_g7111_g192_desc, &maktabasauti_vorbis_desc, &maktabasauti_opus_desc, &maktabasauti_opus_webm_desc, &codec_wsd, &codec_midi, &maktabasauti_flac_desc, &maktabasauti_dvs_avr_desc, &maktabasauti_dvs_dvsm_desc, &maktabasauti_svx_desc, &maktabasauti_16sv_desc, &maktabasauti_maud_desc, &maktabasauti_samp_desc, &maktabasauti_mod_desc, &maktabasauti_mod_wow_desc, &maktabasauti_rmt_desc, &maktabasauti_sap_desc, &codec_dtm, &codec_ym, &codec_mp3
};

const maktabasauti_codec_t *const *mks_legacy_codecs(size_t *count) {
    if (count) *count = MKS_ARRAY_SIZE(legacy_ptrs);
    return legacy_ptrs;
}

/* rejestr domyslny: stala, bez zapisu w czasie dzialania */
const maktabasauti_registry_t mks_default_registry_object = {
    { NULL, NULL, NULL, NULL }, legacy_ptrs, MKS_ARRAY_SIZE(legacy_ptrs), MKS_ARRAY_SIZE(legacy_ptrs), 1
};
