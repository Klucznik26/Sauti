/* RMT adapter for the native MaktabaSauti codec interface.
 * No registration is performed here. Playback fidelity and feature support
 * remain limited by the internal RMT player. */
#include "maktabasauti/maktabasauti_codec.h"
#include "maktabasauti/maktabasauti_rmt_v2.h"
#include "atari8_rmt_stream.h"
#include "atari8_rmt_transport.h"
#include "atari8_sap_time.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    const maktabasauti_host_t *host;
    Atari8RmtStream *stream;
    unsigned channels;
    uint64_t seek_limit;
    bool text_latin1, text_atascii;
    bool explicit_song_line,has_selected_song,recovered_songs;
    uint8_t selected_song, selected_line;
    uint8_t song_lines[256];
    size_t song_count;
    maktabasauti_result_t terminal;
    const char *error;
} RmtCodec;

typedef struct {
    uint32_t rate, loops, start_line, subsong, fastplay,seek_seconds,duration_ms;
    bool explicit_seek_limit, explicit_duration, reported_limit;
    bool ntsc, explicit_clock, infinite, explicit_loops, explicit_rmt_loops, text_latin1, text_atascii;
    Atari8RmtWriteTiming timed_writes;
    bool explicit_start_line, explicit_subsong, skctl_init, init_frame, control_loop,auto_song_lines,legacy_song_lines;
    uint8_t song_lines[256];
    size_t song_count;
    Atari8RmtTuning tuning;
} RmtOptions;

static bool word_equal(const char *a, const char *b)
{
    while (*a && *b) {
        unsigned char c=(unsigned char)*a++;
        if (c>='A' && c<='Z') c=(unsigned char)(c-'A'+'a');
        if (c!=(unsigned char)*b++) return false;
    }
    return !*a && !*b;
}

static bool number(const char *text, uint32_t max, uint32_t *out)
{
    uint32_t value=0;
    if (!text || !*text) return false;
    for (;*text;++text) {
        unsigned digit;
        if (*text<'0' || *text>'9') return false;
        digit=(unsigned)(*text-'0');
        if (digit>max || value>(max-digit)/10u) return false;
        value=value*10u+digit;
    }
    *out=value;
    return true;
}

/* Keep syntactically valid indices distinguishable from malformed options,
 * even when a decimal value is too large to fit in uint32_t. */
static bool index_number(const char *text, uint32_t *out)
{
    uint32_t value=0;
    if (!text || !*text) return false;
    for (;*text;++text) {
        if (*text<'0' || *text>'9') return false;
        if (value<=255u) {
            value=value*10u+(unsigned)(*text-'0');
            if (value>255u) value=256u;
        }
    }
    *out=value;
    return true;
}

/* A caller-provided complete mapping avoids inferring entries from data. */
static bool song_line_map(const char *text, uint8_t lines[256], size_t *count)
{
    size_t n=0;
    if (!text || !*text) return false;
    for (;;) {
        unsigned value=0, digits=0;
        while (*text>='0' && *text<='9') {
            unsigned digit=(unsigned)(*text++-'0');
            if (value>(255u-digit)/10u) return false;
            value=value*10u+digit; ++digits;
        }
        if (!digits || n==256u) return false;
        lines[n++]=(uint8_t)value;
        if (!*text) break;
        if (*text++!=',' || !*text) return false;
    }
    *count=n;
    return true;
}

static bool utf8_valid(const uint8_t *text, size_t size)
{
    size_t i=0;
    while (i<size) {
        uint8_t first=text[i++];
        unsigned count;
        if (first<0x80u) continue;
        if (first>=0xc2u && first<=0xdfu) count=1;
        else if (first>=0xe0u && first<=0xefu) count=2;
        else if (first>=0xf0u && first<=0xf4u) count=3;
        else return false;
        if (size-i<count) return false;
        if ((first==0xe0u && text[i]<0xa0u) || (first==0xedu && text[i]>=0xa0u) ||
            (first==0xf0u && text[i]<0x90u) || (first==0xf4u && text[i]>=0x90u)) return false;
        for (unsigned j=0;j<count;++j)
            if ((text[i+j]&0xc0u)!=0x80u) return false;
        i+=count;
    }
    return true;
}

static int hex_digit(char c)
{
    if (c>='0' && c<='9') return c-'0';
    if (c>='a' && c<='f') return c-'a'+10;
    if (c>='A' && c<='F') return c-'A'+10;
    return -1;
}

static bool hex_table(const char *text, uint8_t *out, size_t bytes)
{
    if (strlen(text)!=bytes*2u) return false;
    for (size_t i=0;i<bytes;++i) {
        int hi=hex_digit(text[i*2u]), lo=hex_digit(text[i*2u+1u]);
        if (hi<0 || lo<0) return false;
        out[i]=(uint8_t)((unsigned)hi*16u+(unsigned)lo);
    }
    return true;
}

static bool prefix_equal(const char *text, const char *prefix)
{
    while (*prefix) {
        unsigned char c=(unsigned char)*text++;
        if (!c) return false;
        if (c>='A' && c<='Z') c=(unsigned char)(c-'A'+'a');
        if (c!=(unsigned char)*prefix++) return false;
    }
    return true;
}

static bool options(const maktabasauti_host_t *host, RmtOptions *out)
{
    const char *s;
    memset(out,0,sizeof(*out)); out->rate=48000; out->loops=1;
    if (!host->option) return true;
    s=host->option(host->user,"sample_rate");
    if (!s) s=host->option(host->user,"rmt.sample_rate");
    if (s && (!number(s,192000,&out->rate) || out->rate<8000u)) return false;
    s=host->option(host->user,"rmt.seek_limit_seconds");
    if (s) {
        if (!number(s,UINT32_MAX,&out->seek_seconds)) return false;
        out->explicit_seek_limit=true;
    }
    s=host->option(host->user,"rmt.fastplay");
    if (s && (!number(s,32767u,&out->fastplay) || !out->fastplay)) return false;
    s=host->option(host->user,"rmt.duration_ms");
    if (s && !number(s,UINT32_MAX,&out->duration_ms)) return false;
    out->explicit_duration=s!=NULL;
    s=host->option(host->user,"rmt.reported_limit");
    if (s && !word_equal(s,"on") && !word_equal(s,"off")) return false;
    out->reported_limit=s && word_equal(s,"on");
    s=host->option(host->user,"rmt.clock");
    if (s && !word_equal(s,"pal") && !word_equal(s,"ntsc")) return false;
    if (s) { out->ntsc=word_equal(s,"ntsc"); out->explicit_clock=true; }
    s=host->option(host->user,"rmt.pokey_init");
    if (s && !word_equal(s,"native") && !word_equal(s,"skctl64")) return false;
    out->skctl_init=s && word_equal(s,"skctl64");
    s=host->option(host->user,"rmt.init_frame");
    if (s && !word_equal(s,"on") && !word_equal(s,"off")) return false;
    out->init_frame=s && word_equal(s,"on");
    s=host->option(host->user,"rmt.write_timing");
    if (s) {
        if (word_equal(s,"staggered")) out->timed_writes=RMT_WRITES_STAGGERED;
        else if (word_equal(s,"staggered-40")) out->timed_writes=RMT_WRITES_40;
        else if (word_equal(s,"staggered-sk")) out->timed_writes=RMT_WRITES_SKCTL;
        else if (word_equal(s,"staggered-41")) out->timed_writes=RMT_WRITES_41;
        else if (!word_equal(s,"simultaneous")) return false;
    }
    s=host->option(host->user,"rmt.loop_basis");
    if (s && !word_equal(s,"sequence") && !word_equal(s,"control")) return false;
    if (s) out->control_loop=word_equal(s,"control");
    s=host->option(host->user,"rmt.command7");
    if (s && !word_equal(s,"classic") && !word_equal(s,"audctl")) return false;
    if (s && word_equal(s,"audctl")) out->tuning.present|=ATARI8_RMT_COMMAND7_AUDCTL;
    s=host->option(host->user,"rmt.linked_voice");
    if (s && !word_equal(s,"continue") && !word_equal(s,"hold")) return false;
    if (s && word_equal(s,"hold")) out->tuning.present|=ATARI8_RMT_HOLD_LINKED_VOICE;
    s=host->option(host->user,"rmt.linked_dac");
    if (s && !word_equal(s,"preserve") && !word_equal(s,"mute")) return false;
    if (s && word_equal(s,"mute")) out->tuning.present|=ATARI8_RMT_MUTE_LINKED_DAC;
    s=host->option(host->user,"rmt.linked_filter");
    if (s && !word_equal(s,"filter") && !word_equal(s,"linked")) return false;
    if (s && word_equal(s,"linked")) out->tuning.present|=ATARI8_RMT_LINKED_FILTER_PRIORITY;
    s=host->option(host->user,"rmt.filter_voice");
    if (s && !word_equal(s,"mute") && !word_equal(s,"preserve")) return false;
    if (s && word_equal(s,"preserve")) out->tuning.present|=ATARI8_RMT_PRESERVE_FILTER_VOICE;
    s=host->option(host->user,"rmt.start_line");
    if (s && !index_number(s,&out->start_line)) return false;
    out->explicit_start_line=s!=NULL;
    s=host->option(host->user,"rmt.subsong");
    if (s && !index_number(s,&out->subsong)) return false;
    out->explicit_subsong=s!=NULL;
    s=host->option(host->user,"rmt.subsong.lines");
    out->auto_song_lines=s && word_equal(s,"auto");
    out->legacy_song_lines=s && word_equal(s,"legacy");
    if (s && !out->auto_song_lines && !out->legacy_song_lines &&
        !song_line_map(s,out->song_lines,&out->song_count)) return false;
    s=host->option(host->user,"rmt.text_encoding");
    if (s && !word_equal(s,"utf8") && !word_equal(s,"latin1") && !word_equal(s,"atascii")) return false;
    if (s) out->text_latin1=word_equal(s,"latin1");
    if (s) out->text_atascii=word_equal(s,"atascii");
    s=host->option(host->user,"loop");
    if (s) {
        if (!word_equal(s,"on") && !word_equal(s,"off")) return false;
        out->infinite=word_equal(s,"on");
        out->explicit_loops=true;
    }
    s=host->option(host->user,"rmt.loops");
    if (s) {
        out->explicit_loops=true;
        out->explicit_rmt_loops=true;
        out->infinite=word_equal(s,"infinite");
        if (!out->infinite && !number(s,1000000,&out->loops)) return false;
    }
    if (out->explicit_duration && (out->infinite || out->explicit_rmt_loops || out->control_loop)) return false;
    const char *keys[]={"rmt.tuning.pure","rmt.tuning.bass_c","rmt.tuning.bass_e"};
    uint8_t *tables[]={out->tuning.pure,out->tuning.bass_c,out->tuning.bass_e};
    const unsigned flags[]={ATARI8_RMT_TUNING_PURE,ATARI8_RMT_TUNING_BASS_C,ATARI8_RMT_TUNING_BASS_E};
    for (unsigned i=0;i<3;++i) {
        s=host->option(host->user,keys[i]);
        if (s) {
            if (!hex_table(s,tables[i],61)) return false;
            out->tuning.present|=flags[i];
        }
    }
    s=host->option(host->user,"rmt.tuning.bass16");
    if (s) {
        uint8_t bytes[122];
        if (!hex_table(s,bytes,sizeof(bytes))) return false;
        for (unsigned i=0;i<61;++i)
            out->tuning.bass16[i]=(uint16_t)((unsigned)bytes[2u*i]|((unsigned)bytes[2u*i+1u]<<8));
        out->tuning.present|=ATARI8_RMT_TUNING_BASS16;
    }
    s=host->option(host->user,"rmt.tuning.dispatch");
    if (s) {
        if (!hex_table(s,out->tuning.dispatch,8)) return false;
        out->tuning.present|=ATARI8_RMT_TUNING_DISPATCH;
    }
    s=host->option(host->user,"rmt.tuning.fastclock");
    if (s) {
        if (!hex_table(s,&out->tuning.fast_distortion_mask,1)) return false;
        out->tuning.present|=ATARI8_RMT_FAST_DISTORTIONS;
    }
    s=host->option(host->user,"rmt.tuning.low_unmodulated");
    if (s) {
        if (!hex_table(s,&out->tuning.low_unmodulated_mask,1)) return false;
        out->tuning.present|=ATARI8_RMT_LOW_UNMODULATED;
    }
    s=host->option(host->user,"rmt.tuning.low_invalid_direct");
    if (s) {
        uint8_t bytes[9];
        if (!hex_table(s,bytes,sizeof(bytes))) return false;
        out->tuning.low_invalid_direct_mask=bytes[0];
        memcpy(out->tuning.low_invalid_direct,bytes+1u,8u);
        out->tuning.present|=ATARI8_RMT_LOW_INVALID_DIRECT;
    }
    s=host->option(host->user,"rmt.tuning.filter_odd");
    if (s) {
        if (!hex_table(s,&out->tuning.filter_odd_mask,1)) return false;
        out->tuning.present|=ATARI8_RMT_FILTER_ODD;
    }
    const char *per_keys[]={"rmt.tuning.dist0","rmt.tuning.dist2","rmt.tuning.dist4","rmt.tuning.dist6",
                            "rmt.tuning.dist8","rmt.tuning.dista","rmt.tuning.distc","rmt.tuning.diste"};
    for (unsigned i=0;i<8;++i) {
        s=host->option(host->user,per_keys[i]);
        if (s) {
            if (!hex_table(s,out->tuning.per_distortion[i],61)) return false;
            out->tuning.present|=ATARI8_RMT_TUNING_PER_DISTORTION;
            out->tuning.per_distortion_mask|=(uint8_t)(1u<<i);
        }
    }
    const char *odd_keys[]={"rmt.tuning.odd0","rmt.tuning.odd2","rmt.tuning.odd4","rmt.tuning.odd6",
                            "rmt.tuning.odd8","rmt.tuning.odda","rmt.tuning.oddc","rmt.tuning.odde"};
    for (unsigned i=0;i<8;++i) {
        s=host->option(host->user,odd_keys[i]);
        if (s) {
            if (!hex_table(s,out->tuning.odd_distortion[i],61)) return false;
            out->tuning.present|=ATARI8_RMT_TUNING_ODD_DISTORTION;
            out->tuning.odd_distortion_mask|=(uint8_t)(1u<<i);
        }
    }
    s=host->option(host->user,"rmt.tuning.audctl0");
    if (s) {
        if (!hex_table(s,out->tuning.distortion_audctl[0],8)) return false;
        out->tuning.present|=ATARI8_RMT_TUNING_AUDCTL_DISTORTION;
    }
    s=host->option(host->user,"rmt.tuning.audctl2");
    if (s) {
        if (!hex_table(s,out->tuning.distortion_audctl[1],8)) return false;
        out->tuning.present|=ATARI8_RMT_TUNING_AUDCTL_DISTORTION;
    }
    const char *per16_keys[]={"rmt.tuning.dist16_0","rmt.tuning.dist16_2","rmt.tuning.dist16_4","rmt.tuning.dist16_6",
                              "rmt.tuning.dist16_8","rmt.tuning.dist16_a","rmt.tuning.dist16_c","rmt.tuning.dist16_e"};
    for (unsigned i=0;i<8;++i) {
        s=host->option(host->user,per16_keys[i]);
        if (s) {
            uint8_t bytes[122];
            if (!hex_table(s,bytes,sizeof(bytes))) return false;
            for (unsigned n=0;n<61;++n)
                out->tuning.per_distortion16[i][n]=(uint16_t)((unsigned)bytes[2u*n]|((unsigned)bytes[2u*n+1u]<<8));
            out->tuning.present|=ATARI8_RMT_TUNING_PER_DISTORTION16;
            out->tuning.per_distortion16_mask|=(uint8_t)(1u<<i);
        }
    }
    const char *overflow_keys[]={"rmt.tuning.overflow0","rmt.tuning.overflow2","rmt.tuning.overflow4","rmt.tuning.overflow6",
                                "rmt.tuning.overflow8","rmt.tuning.overflowa","rmt.tuning.overflowc","rmt.tuning.overflowe"};
    for (unsigned i=0;i<8;++i) {
        s=host->option(host->user,overflow_keys[i]);
        if (s) {
            if (!hex_table(s,out->tuning.overflow[i],195u)) return false;
            out->tuning.present|=ATARI8_RMT_TUNING_OVERFLOW;
            out->tuning.overflow_mask|=(uint8_t)(1u<<i);
        }
    }
    s=host->option(host->user,"rmt.tuning.silent8");
    if (s) {
        if (!hex_table(s,out->tuning.silent8,8)) return false;
        out->tuning.present|=ATARI8_RMT_TUNING_SILENT8;
    }
    s=host->option(host->user,"rmt.tuning.silent16");
    if (s) {
        uint8_t bytes[17];
        if (!hex_table(s,bytes,sizeof(bytes))) return false;
        out->tuning.silent16_mask=bytes[0];
        for (unsigned i=0;i<8;++i)
            out->tuning.silent16[i]=(uint16_t)((unsigned)bytes[1u+2u*i]|((unsigned)bytes[2u+2u*i]<<8));
        out->tuning.present|=ATARI8_RMT_TUNING_SILENT16;
    }
    return atari8_rmt_tuning_valid(&out->tuning);
}

static maktabasauti_result_t map_result(Atari8RmtResult r)
{
    switch (r) {
    case ATARI8_RMT_OK: return MAKTABASAUTI_OK;
    case ATARI8_RMT_EOF: return MAKTABASAUTI_EOF;
    case ATARI8_RMT_BAD_FORMAT: return MAKTABASAUTI_E_CORRUPT_DATA;
    case ATARI8_RMT_UNSUPPORTED: return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    case ATARI8_RMT_RUNTIME: return MAKTABASAUTI_E_NO_MEMORY;
    case ATARI8_RMT_LIMIT: return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    }
    return MAKTABASAUTI_E_INTERNAL;
}

maktabasauti_result_t MAKTABASAUTI_CALL
maktabasauti_rmt_v2_visit_extensions(const uint8_t *data, size_t size,
    maktabasauti_rmt_v2_visitor_t visitor, void *user)
{
    Atari8RmtV2Inspection inspection;
    Atari8RmtV2Segment segment;
    size_t cursor=0;
    if (!data || !visitor) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    Atari8RmtResult r=atari8_rmt_v2_inspect(data,size,&inspection);
    if (r!=ATARI8_RMT_OK) return map_result(r);
    while ((r=atari8_rmt_v2_segment_next(&inspection,&cursor,&segment))==ATARI8_RMT_OK) {
        /* The validated four-byte tag immediately precedes the payload. */
        maktabasauti_result_t result=visitor(user,segment.data-4,
            (size_t)(segment.data-data),segment.data,segment.size);
        if (result!=MAKTABASAUTI_OK) return result;
    }
    return r==ATARI8_RMT_EOF ? MAKTABASAUTI_OK : map_result(r);
}

/* TIME records correspond to song numbers, but the draft does not define
 * how those numbers map to native RMT sequence lines. */
static bool metadata_song_time(const Atari8RmtInfo *info, uint32_t song, uint32_t *milliseconds)
{
    Atari8RmtV2Inspection inspection={0}; Atari8RmtV2Field field;
    size_t offset=0; uint32_t current=0;
    inspection.metadata=info->metadata; inspection.metadata_size=info->metadata_size;
    while (atari8_rmt_v2_metadata_next(&inspection,&offset,&field)==ATARI8_RMT_OK) {
        if (field.key_size!=4u || memcmp(field.key,"TIME",4u)) continue;
        if (current++==song) {
            Atari8SapTime time=atari8_sap_time_parse(field.value,field.value_size);
            if (time.status!=ATARI8_SAP_TIME_VALID) return false;
            *milliseconds=time.duration_ms; return true;
        }
    }
    return false;
}

static void *host_alloc(void *user, size_t size)
{
    const maktabasauti_host_t *host=user;
    return host->alloc(host->user,size);
}
static void host_free(void *user, void *ptr)
{
    const maktabasauti_host_t *host=user;
    host->free(host->user,ptr);
}

static int32_t MAKTABASAUTI_CALL rmt_probe(const maktabasauti_codec_t *self,
    const uint8_t *p, size_t n, const char *hint)
{
    (void)self; (void)hint;
    return p && n>=10u && p[0]==0xff && p[1]==0xff &&
           (!memcmp(p+6,"RMT4",4) || !memcmp(p+6,"RMT8",4)) ? 95 : 0;
}

static maktabasauti_result_t open_image(const maktabasauti_host_t *host,
    const uint8_t *data, size_t size, maktabasauti_stream_info_t *info, void **state)
{
    uint64_t length;
    RmtCodec *codec;
    Atari8RmtResult result;
    Atari8RmtAllocator allocator;
    RmtOptions config;
    if (!options(host,&config)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if ((config.explicit_start_line && config.start_line>255u) ||
        (config.explicit_subsong && config.subsong>255u))
        return MAKTABASAUTI_E_OUT_OF_RANGE;
    {
        Atari8RmtInfo module;
        result=atari8_rmt_parse(data,size,&module);
        if (result!=ATARI8_RMT_OK) return map_result(result);
        if ((config.song_count || config.auto_song_lines) && config.explicit_start_line)
            return MAKTABASAUTI_E_INVALID_ARGUMENT;
        /* Prefer the checked map for ordinary opening as well as explicit
         * auto. A failed first path must not forbid a playable prefix:
         * implicit discovery falls back to the existing partial selectors.
         * Explicit auto still requires successful complete-path inference. */
        if (config.auto_song_lines || (!config.song_count &&
            !config.explicit_start_line && !config.legacy_song_lines)) {
            Atari8RmtSubsongs recovered;
            result=atari8_rmt_subsongs_recover(&module,&recovered);
            if (result==ATARI8_RMT_OK) {
                config.song_count=recovered.count;
                memcpy(config.song_lines,recovered.start_lines,recovered.count);
                config.auto_song_lines=true;
            } else if (config.auto_song_lines) return map_result(result);
        }
        if (config.explicit_start_line && config.explicit_subsong &&
            !(module.version==2u && module.metadata))
            return MAKTABASAUTI_E_INVALID_ARGUMENT;
        /* Recovery above keeps a multi-song v2 map only when the structural
         * entry count equals SONGS. Otherwise an explicit line or an
         * explicit map is required; the metadata text has no line field. */
        if (module.metadata_song_count>1u && !config.explicit_start_line && !config.song_count)
            return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        if (config.explicit_start_line && config.explicit_subsong &&
            config.subsong>=module.metadata_song_count) return MAKTABASAUTI_E_OUT_OF_RANGE;
        if (config.song_count) {
            if (module.version==2u && module.metadata && config.song_count!=module.metadata_song_count)
                return MAKTABASAUTI_E_INVALID_ARGUMENT;
            if (!config.explicit_subsong && module.version==2u && module.metadata)
                config.subsong=module.metadata_default_song;
            if (config.subsong>=config.song_count) return MAKTABASAUTI_E_OUT_OF_RANGE;
            for (size_t i=0;i<config.song_count;++i) {
                size_t offset=(size_t)config.song_lines[i]*module.channels;
                if (offset>module.sequence_size || module.sequence_size-offset<4u)
                    return MAKTABASAUTI_E_OUT_OF_RANGE;
            }
            config.start_line=config.song_lines[config.subsong];
        }
        if (!config.explicit_clock) config.ntsc=module.metadata_ntsc;
        if (!config.song_count && !config.explicit_start_line && (!config.explicit_subsong || !config.subsong))
            config.start_line=(uint32_t)atari8_rmt_default_line(&module);
        if (config.explicit_start_line) {
            size_t offset=(size_t)config.start_line*module.channels;
            if (offset>module.sequence_size || module.sequence_size-offset<4u)
                return MAKTABASAUTI_E_OUT_OF_RANGE;
        }
        /* First entry uses a bounded placeholder check; other entries
         * use the full inference. */
        if (!config.song_count && config.explicit_subsong && !config.explicit_start_line && config.subsong!=0u) {
            size_t line;
            result=atari8_rmt_subsong_at(&module,config.subsong,&line);
            if (result==ATARI8_RMT_EOF) return MAKTABASAUTI_E_OUT_OF_RANGE;
            if (result!=ATARI8_RMT_OK) return map_result(result);
            config.start_line=(uint32_t)line;
        }
    }
    codec=host->alloc(host->user,sizeof(*codec));
    if (!codec) return MAKTABASAUTI_E_NO_MEMORY;
    memset(codec,0,sizeof(*codec)); codec->host=host; codec->text_latin1=config.text_latin1;
    codec->text_atascii=config.text_atascii;
    codec->explicit_song_line=config.explicit_start_line && config.explicit_subsong;
    codec->has_selected_song=!config.explicit_start_line || config.explicit_subsong || config.song_count!=0;
    codec->song_count=config.song_count;codec->recovered_songs=config.auto_song_lines;
    memcpy(codec->song_lines,config.song_lines,config.song_count);
    codec->selected_song=(uint8_t)config.subsong; codec->selected_line=(uint8_t)config.start_line;
    allocator=(Atari8RmtAllocator){(void *)host,host_alloc,host_free};
    result=atari8_rmt_stream_open_alloc(&codec->stream,data,size,config.start_line,config.rate,config.ntsc,&allocator);
    if (result!=ATARI8_RMT_OK) { host->free(host->user,codec); return map_result(result); }
    codec->seek_limit=config.explicit_seek_limit ? (uint64_t)config.seek_seconds*config.rate : UINT64_MAX;
    atari8_rmt_stream_set_seek_limit(codec->stream,codec->seek_limit);
    if (config.fastplay) {
        result=atari8_rmt_stream_set_fastplay(codec->stream,(uint16_t)config.fastplay);
        if (result!=ATARI8_RMT_OK) { atari8_rmt_stream_close(codec->stream); host->free(host->user,codec); return map_result(result); }
    }
    if (config.skctl_init || config.init_frame) {
        result=atari8_rmt_stream_set_startup(codec->stream,config.skctl_init,config.init_frame);
        if (result!=ATARI8_RMT_OK) { atari8_rmt_stream_close(codec->stream); host->free(host->user,codec); return map_result(result); }
    }
    if (config.timed_writes) {
        result=atari8_rmt_stream_set_write_timing(codec->stream,config.timed_writes);
        if (result!=ATARI8_RMT_OK) { atari8_rmt_stream_close(codec->stream); host->free(host->user,codec); return map_result(result); }
    }
    if (config.tuning.present) {
        result=atari8_rmt_stream_set_tuning(codec->stream,&config.tuning);
        if (result!=ATARI8_RMT_OK) {
            atari8_rmt_stream_close(codec->stream); host->free(host->user,codec);
            return map_result(result);
        }
    }
    /* One scheduler cycle is a practical default, not an audio-tail claim.
     * If analysis cannot establish a length, playback may still have a
     * valid prefix; let decoding report a later error when it is reached. */
    const Atari8RmtInfo *module_info=atari8_rmt_stream_info(codec->stream);
    uint32_t selected_duration;
    bool metadata_duration=!config.infinite && !config.explicit_rmt_loops && !config.control_loop;
    if (config.explicit_duration)
        result=atari8_rmt_stream_set_duration(codec->stream,config.duration_ms);
    else if (metadata_duration && ((config.explicit_start_line && config.explicit_subsong) || config.song_count) &&
        module_info->version==2u && module_info->metadata &&
        metadata_song_time(module_info,config.subsong,&selected_duration))
        result=atari8_rmt_stream_set_duration(codec->stream,selected_duration);
    else if (metadata_duration && !config.start_line && module_info->has_duration &&
        module_info->metadata_song_count<=1u)
        result=atari8_rmt_stream_set_duration(codec->stream,module_info->duration_ms);
    else if (config.infinite) result=ATARI8_RMT_OK;
    else if (config.control_loop)
        result=atari8_rmt_stream_set_control_cycle_limit(codec->stream,config.loops,1000000);
    else {
        result=atari8_rmt_stream_set_cycle_limit(codec->stream,config.loops,100000);
        if (result==ATARI8_RMT_OK && config.reported_limit && !config.explicit_loops &&
            config.auto_song_lines && config.song_count)
            (void)atari8_rmt_stream_try_reported_limit(codec->stream);
    }
    if (result!=ATARI8_RMT_OK &&
        (config.explicit_loops || config.control_loop || (result!=ATARI8_RMT_LIMIT &&
         result!=ATARI8_RMT_BAD_FORMAT && result!=ATARI8_RMT_UNSUPPORTED))) {
        atari8_rmt_stream_close(codec->stream); host->free(host->user,codec);
        return map_result(result);
    }
    codec->channels=atari8_rmt_stream_info(codec->stream)->channels==8u ? 2u : 1u;
    memset(info,0,sizeof(*info)); info->struct_size=sizeof(*info);
    info->sample_rate=config.rate; info->channels=codec->channels;
    info->channel_mask=codec->channels==1u ? MAKTABASAUTI_LAYOUT_MONO : MAKTABASAUTI_LAYOUT_STEREO;
    info->native_format=MAKTABASAUTI_FORMAT_S16; info->bits_per_sample=16;
    info->total_frames=atari8_rmt_stream_length(codec->stream,&length) ? length : MAKTABASAUTI_UNKNOWN_LENGTH;
    info->flags=MAKTABASAUTI_STREAM_SEEKABLE;
    memcpy(info->codec_name,"rmt-experimental",17);
    memcpy(info->container_name,"rmt",4);
    *state=codec;
    return MAKTABASAUTI_OK;
}

/* Embedded v1 modules retain absolute pointers. Only the caller knows the
 * boundaries from the original driver. Never scan song data for signatures. */
static maktabasauti_result_t MAKTABASAUTI_CALL rmt_open(const maktabasauti_codec_t *self,
    const maktabasauti_host_t *host, maktabasauti_reader_t *reader,
    maktabasauti_stream_info_t *info, void **state)
{
    const uint8_t *data=NULL;
    size_t size=0;
    maktabasauti_result_t mapped;
    (void)self;
    if (!host || !host->alloc || !host->free || !host->map || !info || !state)
        return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *state=NULL;
    mapped=host->map(host->user,reader,&data,&size);
    if (mapped!=MAKTABASAUTI_OK) return mapped;
    if (!rmt_probe(NULL,data,size,NULL)) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    const char *range=host->option ? host->option(host->user,"rmt.module_range") : NULL;
    if (!range) return open_image(host,data,size,info,state);
    unsigned first=0,last=0;
    if (strlen(range)!=9u || range[4]!='-') return MAKTABASAUTI_E_INVALID_ARGUMENT;
    for (unsigned i=0;i<4u;++i) {
        int a=hex_digit(range[i]), b=hex_digit(range[i+5u]);
        if (a<0 || b<0) return MAKTABASAUTI_E_INVALID_ARGUMENT;
        first=first*16u+(unsigned)a;
        last=last*16u+(unsigned)b;
    }
    unsigned base=data[2]+256u*data[3], end=data[4]+256u*data[5];
    /* A map can identify the entire music segment. Keep the original file
     * so normal parsing still validates and exposes the optional names. */
    if (size>=22u && data[13]<=2u && first==base && last==end)
        return open_image(host,data,size,info,state);
    /* Only a single packed v1 segment can be sliced into smaller images. */
    if (size<22u || end<base || size!=end-base+7u || data[13]!=1u)
        return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (first<base || last>end || first>last || last-first<15u)
        return MAKTABASAUTI_E_OUT_OF_RANGE;
    const uint8_t *member=data+6u+(first-base);
    if (member[7]!=1u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    size_t bytes=last-first+7u;
    uint8_t *image=host->alloc(host->user,bytes);
    if (!image) return MAKTABASAUTI_E_NO_MEMORY;
    image[0]=image[1]=0xff;
    image[2]=(uint8_t)first; image[3]=(uint8_t)(first>>8);
    image[4]=(uint8_t)last; image[5]=(uint8_t)(last>>8);
    memcpy(image+6,member,bytes-6u);
    mapped=open_image(host,image,bytes,info,state);
    host->free(host->user,image);
    return mapped;
}

#ifdef SAUTI_RMT_ROW_EXTERNAL
extern void sauti_rmt_mono_s16(void *dst,int16_t (*src)[2],size_t frames);
#else
static void sauti_rmt_mono_s16(void *dst,int16_t (*src)[2],size_t frames)
{
    uint8_t *out=dst;
    for (size_t i=0;i<frames;++i)
        memcpy(out+i*sizeof(int16_t),&src[i][0],sizeof(int16_t));
}
#endif

static maktabasauti_result_t MAKTABASAUTI_CALL rmt_read(void *state, void *dst,
    size_t capacity, size_t *frames)
{
    RmtCodec *codec=state;
    uint8_t *out=dst;
    int16_t block[128][2];
    if (frames) *frames=0;
    if (!codec || !frames || (capacity && !dst)) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (capacity>SIZE_MAX/(codec->channels*sizeof(int16_t))) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (!capacity) return MAKTABASAUTI_OK;
    if (codec->terminal!=MAKTABASAUTI_OK) return codec->terminal;
    while (*frames<capacity) {
        size_t got=0, request=capacity-*frames;
        if (request>128u) request=128u;
        Atari8RmtResult r=atari8_rmt_stream_read(codec->stream,block,request,&got);
        if (codec->channels==2u) memcpy(out+*frames*sizeof(block[0]),block,got*sizeof(block[0]));
        else sauti_rmt_mono_s16(out+*frames*sizeof(int16_t),block,got);
        *frames+=got;
        if (r!=ATARI8_RMT_OK) {
            codec->terminal=map_result(r);
            codec->error=r==ATARI8_RMT_EOF ? NULL : "RMT playback failed";
            if (r==ATARI8_RMT_EOF && *frames) return MAKTABASAUTI_OK;
            return codec->terminal;
        }
    }
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t seek_impl(void *state, uint64_t frame, uint32_t flags,
    uint64_t *actual, int (*cancel)(void *), void *user)
{
    RmtCodec *codec=state;
    uint64_t length;
    Atari8RmtResult result;
    if (!codec || !actual || (flags!=MAKTABASAUTI_SEEK_EXACT && flags!=MAKTABASAUTI_SEEK_APPROX))
        return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (atari8_rmt_stream_length(codec->stream,&length) && frame>length)
        return MAKTABASAUTI_E_OUT_OF_RANGE;
    /* The host keeps OUT_OF_RANGE non-sticky; a policy rejection must not
     * poison an otherwise healthy stream or overwrite its terminal error. */
    if (frame>codec->seek_limit) return MAKTABASAUTI_E_OUT_OF_RANGE;
    result=atari8_rmt_stream_seek_interruptible(codec->stream,frame,cancel,user);
    if (cancel && result==ATARI8_RMT_LIMIT) return MAKTABASAUTI_E_OUT_OF_RANGE;
    /* Stream seek is transactional: a failed replay leaves the old player
     * usable, including any terminal status already associated with it. */
    if (result!=ATARI8_RMT_OK) {
        codec->error="RMT seek failed";
        return map_result(result);
    }
    codec->terminal=MAKTABASAUTI_OK; codec->error=NULL; *actual=frame;
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL rmt_seek(void *state,
    uint64_t frame, uint32_t flags, uint64_t *actual)
{
    return seek_impl(state,frame,flags,actual,NULL,NULL);
}

int atari8_rmt_codec_seek_interruptible(void *state, uint64_t frame,
    int (*cancel)(void *), void *user)
{
    uint64_t actual;
    return seek_impl(state,frame,MAKTABASAUTI_SEEK_EXACT,&actual,cancel,user)==MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL rmt_reset(void *state)
{
    uint64_t actual;
    return rmt_seek(state,0,MAKTABASAUTI_SEEK_EXACT,&actual);
}
static const char *MAKTABASAUTI_CALL rmt_error(const void *state)
{
    return state ? ((const RmtCodec *)state)->error : NULL;
}

/* Preserve the strict count API while exposing the contiguous prefix which
 * the existing indexed selector can resolve before an ambiguous entry. */
static void subsong_discovery(const RmtCodec *codec,const Atari8RmtInfo *info,
    unsigned *count,const char **status)
{
    if (codec->song_count) { *count=(unsigned)codec->song_count; *status=codec->recovered_songs ? "recovered" : "complete"; return; }
    Atari8RmtSubsongs songs;
    Atari8RmtResult r=atari8_rmt_subsongs(info,&songs);
    if (r==ATARI8_RMT_OK) { *count=(unsigned)songs.count; *status="complete"; return; }
    if (r==ATARI8_RMT_UNSUPPORTED) { *count=0; *status="unsupported"; return; }
    unsigned low=0,high=256;
    while (low<high) {
        unsigned middle=low+(high-low)/2; size_t line;
        r=atari8_rmt_subsong_at(info,middle,&line);
        if (r==ATARI8_RMT_OK) low=middle+1; else high=middle;
    }
    *count=low; *status="partial";
}

static maktabasauti_result_t MAKTABASAUTI_CALL rmt_tag(const void *state,
    const char *key, char *buffer, size_t capacity, size_t *needed)
{
    const RmtCodec *codec=state;
    const Atari8RmtInfo *info;
    Atari8RmtText text={0};
    char integer_text[24];
    bool atascii=false, metadata_key=false;
    if (!codec || !key) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    info=atari8_rmt_stream_info(codec->stream);
    if (word_equal(key,"rmt.control.intro_ticks") || word_equal(key,"rmt.control.loop_ticks")) {
        Atari8RmtControlCycle cycle;
        if (!atari8_rmt_stream_control_cycle(codec->stream,&cycle)) return MAKTABASAUTI_E_OUT_OF_RANGE;
        uint64_t value=word_equal(key,"rmt.control.intro_ticks") ? cycle.intro_ticks : cycle.loop_ticks;
        int n=snprintf(integer_text,sizeof(integer_text),"%llu",(unsigned long long)value);
        if (n<0 || (size_t)n>=sizeof(integer_text)) return MAKTABASAUTI_E_INTERNAL;
        text.data=(const uint8_t *)integer_text; text.size=(size_t)n; metadata_key=true;
    } else if (word_equal(key,"rmt.declared_song_count") || word_equal(key,"rmt.default_song")) {
        if (info->version!=2u || !info->metadata) return MAKTABASAUTI_E_OUT_OF_RANGE;
        if (word_equal(key,"rmt.declared_song_count") && !info->metadata_has_song_count)
            return MAKTABASAUTI_E_OUT_OF_RANGE;
        unsigned value=word_equal(key,"rmt.declared_song_count") ? info->metadata_song_count : info->metadata_default_song;
        int n=snprintf(integer_text,sizeof(integer_text),"%u",value);
        if (n<0 || (size_t)n>=sizeof(integer_text)) return MAKTABASAUTI_E_INTERNAL;
        text.data=(const uint8_t *)integer_text; text.size=(size_t)n; metadata_key=true;
    } else if (prefix_equal(key,"rmt.song.")) {
        const char *p=key+9; uint32_t index=0,seen=0; size_t offset=0;
        Atari8RmtV2Inspection inspection={0}; Atari8RmtV2Field field;
        if (info->version!=2u || !info->metadata || *p<'0' || *p>'9') return MAKTABASAUTI_E_OUT_OF_RANGE;
        do {
            unsigned digit=(unsigned)(*p++-'0');
            if (index>(255u-digit)/10u) return MAKTABASAUTI_E_OUT_OF_RANGE;
            index=index*10u+digit;
        } while (*p>='0' && *p<='9');
        if (*p++!='.' || !word_equal(p,"time") || index>=info->metadata_song_count)
            return MAKTABASAUTI_E_OUT_OF_RANGE;
        inspection.metadata=info->metadata; inspection.metadata_size=info->metadata_size;
        for (;;) {
            Atari8RmtResult r=atari8_rmt_v2_metadata_next(&inspection,&offset,&field);
            if (r==ATARI8_RMT_EOF) return MAKTABASAUTI_E_OUT_OF_RANGE;
            if (r!=ATARI8_RMT_OK) return map_result(r);
            if (field.key_size==4u && !memcmp(field.key,"TIME",4u) && seen++==index) {
                text.data=field.value; text.size=field.value_size; break;
            }
        }
    } else if (word_equal(key,"rmt.subsong.selected") || word_equal(key,"rmt.subsong.start_line")) {
        bool selected=word_equal(key,"rmt.subsong.selected");
        if (selected && !codec->has_selected_song) return MAKTABASAUTI_E_OUT_OF_RANGE;
        unsigned value=selected ? codec->selected_song : codec->selected_line;
        int n=snprintf(integer_text,sizeof(integer_text),"%u",value);
        if (n<0 || (size_t)n>=sizeof(integer_text)) return MAKTABASAUTI_E_INTERNAL;
        text.data=(const uint8_t *)integer_text; text.size=(size_t)n; metadata_key=true;
    } else if (word_equal(key,"rmt.subsong.known_count") || word_equal(key,"rmt.subsong.discovery")) {
        unsigned count; const char *status;
        subsong_discovery(codec,info,&count,&status);
        int n=snprintf(integer_text,sizeof(integer_text),"%s",status);
        if (word_equal(key,"rmt.subsong.known_count")) n=snprintf(integer_text,sizeof(integer_text),"%u",count);
        if (n<0 || (size_t)n>=sizeof(integer_text)) return MAKTABASAUTI_E_INTERNAL;
        text.data=(const uint8_t *)integer_text; text.size=(size_t)n; metadata_key=true;
    } else if (word_equal(key,"rmt.subsong.count") || prefix_equal(key,"rmt.subsong.")) {
        unsigned value;
        if (word_equal(key,"rmt.subsong.count")) {
            if (codec->song_count) value=(unsigned)codec->song_count;
            else {
                Atari8RmtSubsongs songs;
                Atari8RmtResult r=atari8_rmt_subsongs(info,&songs);
                if (r!=ATARI8_RMT_OK) return map_result(r);
                value=(unsigned)songs.count;
            }
        }
        else {
            const char *p=key+12;
            unsigned index=0;
            size_t line;
            if (*p<'0' || *p>'9') return MAKTABASAUTI_E_OUT_OF_RANGE;
            do {
                index=index*10u+(unsigned)(*p++-'0');
                if (index>255u) return MAKTABASAUTI_E_OUT_OF_RANGE;
            } while (*p>='0' && *p<='9');
            bool time_ms, time_loop;
            if (*p++!='.') return MAKTABASAUTI_E_OUT_OF_RANGE;
            time_ms=word_equal(p,"time_ms");
            time_loop=word_equal(p,"time_loop");
            if (!word_equal(p,"start_line") && !time_ms && !time_loop)
                return MAKTABASAUTI_E_OUT_OF_RANGE;
            /* A declared count establishes invalid indices even when the
             * mapping of valid song numbers to sequence lines is unknown. */
            if (info->version==2u && info->metadata && index>=info->metadata_song_count)
                return MAKTABASAUTI_E_OUT_OF_RANGE;
            if (codec->song_count) {
                if (index>=codec->song_count) return MAKTABASAUTI_E_OUT_OF_RANGE;
                line=codec->song_lines[index];
            } else if (codec->explicit_song_line && index==codec->selected_song)
                line=codec->selected_line;
            else {
                Atari8RmtResult r=atari8_rmt_subsong_at(info,index,&line);
                if (r==ATARI8_RMT_EOF) return MAKTABASAUTI_E_OUT_OF_RANGE;
                if (r!=ATARI8_RMT_OK) return map_result(r);
            }
            if (time_ms || time_loop) {
                Atari8RmtSongTime song_time;
                Atari8RmtResult timed=atari8_rmt_song_time(info,line,&song_time);
                if (timed!=ATARI8_RMT_OK) return map_result(timed);
                value=time_ms ? song_time.duration_ms : (song_time.loops ? 1u : 0u);
            } else value=(unsigned)line;
        }
        int n=snprintf(integer_text,sizeof(integer_text),"%u",value);
        if (n<0 || (size_t)n>=sizeof(integer_text)) return MAKTABASAUTI_E_INTERNAL;
        text.data=(const uint8_t *)integer_text; text.size=(size_t)n;
        metadata_key=true;
    } else if (word_equal(key,"title")) {
        text.data=info->name; text.size=info->name_size;
    } else if (word_equal(key,"artist") || word_equal(key,"author")) {
        text.data=info->author; text.size=info->author_size;
    } else if (word_equal(key,"date")) {
        text.data=info->date; text.size=info->date_size;
    } else if (prefix_equal(key,"rmt.metadata.")) {
        const char *p=key+13;
        uint32_t index=0;
        size_t offset=0;
        Atari8RmtV2Inspection inspection={0};
        Atari8RmtV2Field field;
        if (info->version!=2u || !info->metadata || *p<'0' || *p>'9')
            return MAKTABASAUTI_E_OUT_OF_RANGE;
        do {
            unsigned digit=(unsigned)(*p++-'0');
            if (index>(65535u-digit)/10u) return MAKTABASAUTI_E_OUT_OF_RANGE;
            index=index*10u+digit;
        } while (*p>='0' && *p<='9');
        if (*p++!='.' || (!word_equal(p,"key") && !word_equal(p,"value")))
            return MAKTABASAUTI_E_OUT_OF_RANGE;
        metadata_key=word_equal(p,"key");
        inspection.metadata=info->metadata; inspection.metadata_size=info->metadata_size;
        for (uint32_t i=0;i<=index;++i) {
            Atari8RmtResult r=atari8_rmt_v2_metadata_next(&inspection,&offset,&field);
            if (r==ATARI8_RMT_EOF) return MAKTABASAUTI_E_OUT_OF_RANGE;
            if (r!=ATARI8_RMT_OK) return map_result(r);
        }
        text.data=metadata_key ? field.key : field.value;
        text.size=metadata_key ? field.key_size : field.value_size;
    } else if (prefix_equal(key,"instrument.")) {
        uint32_t index;
        Atari8RmtResult r;
        if (!number(key+11,63,&index) || index>=info->instrument_count)
            return MAKTABASAUTI_E_OUT_OF_RANGE;
        r=atari8_rmt_instrument_name(info,index,&text);
        if (r!=ATARI8_RMT_OK) return map_result(r);
    } else return MAKTABASAUTI_E_OUT_OF_RANGE;
    if (!text.data) return MAKTABASAUTI_E_OUT_OF_RANGE;
    atascii=(info->version==2u && !metadata_key && !prefix_equal(key,"instrument.")) ||
            (info->version!=2u && codec->text_atascii);
    if (atascii) {
        size_t bytes=0;
        for (size_t i=0;i<text.size;++i) {
            uint32_t scalar=0;
            if (!atari8_rmt_atascii_scalar(text.data[i],&scalar))
                return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
            bytes+=scalar<0x80u ? 1u : (scalar<0x800u ? 2u : (scalar<0x10000u ? 3u : 4u));
        }
        if (needed) *needed=bytes+1u;
        if (!buffer || capacity<bytes+1u) return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
        size_t out=0;
        for (size_t i=0;i<text.size;++i) {
            uint32_t scalar=0;
            (void)atari8_rmt_atascii_scalar(text.data[i],&scalar);
            if (scalar<0x80u) buffer[out++]=(char)scalar;
            else if (scalar<0x800u) {
                buffer[out++]=(char)(0xc0u|(scalar>>6));
                buffer[out++]=(char)(0x80u|(scalar&0x3fu));
            } else if (scalar<0x10000u) {
                buffer[out++]=(char)(0xe0u|(scalar>>12));
                buffer[out++]=(char)(0x80u|((scalar>>6)&0x3fu));
                buffer[out++]=(char)(0x80u|(scalar&0x3fu));
            } else {
                buffer[out++]=(char)(0xf0u|(scalar>>18));
                buffer[out++]=(char)(0x80u|((scalar>>12)&0x3fu));
                buffer[out++]=(char)(0x80u|((scalar>>6)&0x3fu));
                buffer[out++]=(char)(0x80u|(scalar&0x3fu));
            }
        }
        buffer[out]='\0';
        return MAKTABASAUTI_OK;
    }
    /* RMT v1 does not declare an encoding: UTF-8 validation is the default;
     * Latin-1 and ATASCII are explicit choices, never automatic detection. */
    size_t bytes=text.size;
    if (codec->text_latin1) {
        for (size_t i=0;i<text.size;++i) if (text.data[i]>=0x80u) ++bytes;
    } else if (!utf8_valid(text.data,text.size)) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    if (needed) *needed=bytes+1u;
    if (!buffer || capacity<bytes+1u) return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
    if (codec->text_latin1) {
        size_t j=0;
        for (size_t i=0;i<text.size;++i) {
            uint8_t c=text.data[i];
            if (c<0x80u) buffer[j++]=(char)c;
            else { buffer[j++]=(char)(0xc0u|(c>>6)); buffer[j++]=(char)(0x80u|(c&0x3fu)); }
        }
    } else memcpy(buffer,text.data,text.size);
    buffer[bytes]='\0';
    return MAKTABASAUTI_OK;
}
static void MAKTABASAUTI_CALL rmt_close(void *state)
{
    RmtCodec *codec=state;
    if (codec) {
        const maktabasauti_host_t *host=codec->host;
        atari8_rmt_stream_close(codec->stream);
        host->free(host->user,codec);
    }
}

/* Keep historical lookup identifiers for compatibility. Flags indicate release status. */
const maktabasauti_codec_t maktabasauti_rmt_desc={
    sizeof(maktabasauti_codec_t),MAKTABASAUTI_ABI_VERSION,"atari-rmt-experimental",
    "Raster Music Tracker (RMT)","maktabasauti_rmt",
    MAKTABASAUTI_CODEC_FLAG_NEEDS_FULL_BUFFER|MAKTABASAUTI_CODEC_FLAG_HAS_SEEK|MAKTABASAUTI_CODEC_FLAG_HAS_TAGS,0u,NULL,
    rmt_probe,rmt_open,rmt_read,rmt_seek,rmt_reset,NULL,rmt_tag,rmt_error,NULL,rmt_close,
    {NULL},{NULL}
};

const maktabasauti_codec_t *maktabasauti_rmt_codec(void) { return &maktabasauti_rmt_desc; }
