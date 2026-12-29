#include "atari8_rmt.h"
#include "atari8_sap_time.h"
#include <string.h>

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static bool in_segment(uint16_t base, size_t n, uint16_t address, size_t need)
{
    size_t off;
    if (address < base)
        return false;
    off = (size_t)(address - base);
    return off <= n && need <= n - off;
}

Atari8RmtResult atari8_rmt_parse(const uint8_t *data, size_t size,
                                 Atari8RmtInfo *info)
{
    Atari8RmtInfo x;
    uint16_t start, end, instruments, tracks_lo, tracks_hi, sequence;
    size_t first_size, first_end;
    if (!data || !info || size < 6u)
        return ATARI8_RMT_BAD_FORMAT;
    if (le16(data) != 0xffffu)
        return ATARI8_RMT_BAD_FORMAT;
    start = le16(data + 2u);
    end = le16(data + 4u);
    if (end < start)
        return ATARI8_RMT_BAD_FORMAT;
    first_size = (size_t)(end - start) + 1u;
    if (first_size > size - 6u || first_size < 16u)
        return ATARI8_RMT_BAD_FORMAT;
    first_end = 6u + first_size;
    const uint8_t *m = data + 6u;
    if (memcmp(m, "RMT4", 4u) && memcmp(m, "RMT8", 4u))
        return ATARI8_RMT_BAD_FORMAT;
    if (m[7]==2u && size>first_end) {
        Atari8RmtV2Inspection inspected;
        Atari8RmtV2Field field;
        Atari8RmtResult r=atari8_rmt_v2_inspect(data,size,&inspected);
        size_t cursor=0;
        enum { type_b=512u, init_address=1024u, player_address=2048u,
               type_b_group=type_b|init_address|player_address };
        unsigned seen=0;
        if (r!=ATARI8_RMT_OK) return r;
        /* Unknown extensions are ignorable; known replay data is not. */
        if (inspected.has_player || inspected.has_tuning) return ATARI8_RMT_UNSUPPORTED;
        x=inspected.module;
        x.metadata_song_count=1u;
        x.metadata=inspected.metadata;
        x.metadata_size=inspected.metadata_size;
        while ((r=atari8_rmt_v2_metadata_next(&inspected,&cursor,&field))==ATARI8_RMT_OK) {
            unsigned bit;
            if (field.key_size==4u && !memcmp(field.key,"NAME",4u)) bit=1u;
            else if (field.key_size==6u && !memcmp(field.key,"AUTHOR",6u)) bit=2u;
            else if (field.key_size==4u && !memcmp(field.key,"DATE",4u)) bit=4u;
            else if (field.key_size==5u && !memcmp(field.key,"SONGS",5u)) bit=8u;
            else if (field.key_size==7u && !memcmp(field.key,"DEFSONG",7u)) bit=16u;
            else if (field.key_size==4u && !memcmp(field.key,"TIME",4u)) bit=32u;
            else if (field.key_size==4u && !memcmp(field.key,"NTSC",4u)) bit=64u;
            else if (field.key_size==6u && !memcmp(field.key,"STEREO",6u)) bit=128u;
            else if (field.key_size==8u && !memcmp(field.key,"FASTPLAY",8u)) bit=256u;
            else if (field.key_size==4u && !memcmp(field.key,"TYPE",4u)) bit=type_b;
            else if (field.key_size==4u && !memcmp(field.key,"INIT",4u)) bit=init_address;
            else if (field.key_size==6u && !memcmp(field.key,"PLAYER",6u)) bit=player_address;
            else if (field.key_size==5u && (!memcmp(field.key,"MUSIC",5u) ||
                                           !memcmp(field.key,"COVOX",5u)))
                return ATARI8_RMT_UNSUPPORTED;
            else continue;
            /* Repeated descriptive fields do not affect replay. Preserve
             * all raw records, while exposing the first usable value. */
            if ((seen&bit) && bit<=4u) continue;
            /* TIME records are ordered by song. Store song zero here;
             * callers selecting another song can inspect the raw records. */
            if ((seen&bit) && bit==32u) continue;
            if (seen&bit) return ATARI8_RMT_BAD_FORMAT;
            seen|=bit;
            /* The RMX1 example includes SAP type B addresses as text.
             * With no PLR/TUN the music is a native RMT segment. Never
             * dereference or execute either address. */
            if (bit==type_b) {
                if (field.value_size!=1u || field.value[0]!='B') return ATARI8_RMT_UNSUPPORTED;
                continue;
            }
            if (bit==init_address || bit==player_address) {
                if (field.value_size!=4u) return ATARI8_RMT_UNSUPPORTED;
                for (size_t i=0;i<4u;++i) {
                    uint8_t c=field.value[i];
                    if (!(c>='0' && c<='9') && !(c>='A' && c<='F') && !(c>='a' && c<='f'))
                        return ATARI8_RMT_UNSUPPORTED;
                }
                continue;
            }
            if (bit==256u) {
                unsigned value=0;
                if (!field.value_size) return ATARI8_RMT_BAD_FORMAT;
                for (size_t i=0;i<field.value_size;++i) {
                    if (field.value[i]<'0' || field.value[i]>'9') return ATARI8_RMT_BAD_FORMAT;
                    unsigned digit=(unsigned)(field.value[i]-'0');
                    if (value>(32767u-digit)/10u) return ATARI8_RMT_BAD_FORMAT;
                    value=value*10u+digit;
                }
                if (!value || value>32767u) return ATARI8_RMT_BAD_FORMAT;
                x.metadata_fastplay=(uint16_t)value;
                continue;
            }
            if (bit==64u || bit==128u) {
                if (field.value_size) return ATARI8_RMT_BAD_FORMAT;
                if (bit==128u && x.channels!=8u) return ATARI8_RMT_BAD_FORMAT;
                if (bit==64u) x.metadata_ntsc=true;
                continue;
            }
            if (bit==8u || bit==16u) {
                unsigned value=0;
                if (!field.value_size || field.value_size>3u) return ATARI8_RMT_BAD_FORMAT;
                for (size_t i=0;i<field.value_size;++i) {
                    if (field.value[i]<'0' || field.value[i]>'9') return ATARI8_RMT_BAD_FORMAT;
                    value=value*10u+(unsigned)(field.value[i]-'0');
                }
                if ((bit==8u && (!value || value>256u)) || (bit==16u && value>255u))
                    return ATARI8_RMT_BAD_FORMAT;
                if (bit==8u) { x.metadata_song_count=(uint16_t)value; x.metadata_has_song_count=true; }
                else x.metadata_default_song=(uint8_t)value;
                continue;
            }
            if (bit==32u) {
                Atari8SapTime time=atari8_sap_time_parse(field.value,field.value_size);
                /* TIME describes presentation, not replay. Keep the raw
                 * record accessible and fall back to cycle analysis if its
                 * value is malformed. */
                if (time.status==ATARI8_SAP_TIME_VALID) {
                    x.has_duration=true; x.duration_ms=time.duration_ms; x.duration_loop=time.loop;
                }
                continue;
            }
            if (field.value_size<2u || field.value[0]!='"' ||
                field.value[field.value_size-1u]!='"') { seen&=~bit; continue; }
            /* Keep raw text even when a glyph has no Unicode mapping here:
             * unsupported presentation must not prevent audio playback. */
            bool quoted=true;
            for (size_t i=1u;i+1u<field.value_size;++i)
                if (field.value[i]=='"') quoted=false;
            if (!quoted) { seen&=~bit; continue; }
            if (bit==1u) { x.name=field.value+1u; x.name_size=field.value_size-2u; }
            else if (bit==2u) { x.author=field.value+1u; x.author_size=field.value_size-2u; }
            else { x.date=field.value+1u; x.date_size=field.value_size-2u; }
        }
        if (r!=ATARI8_RMT_EOF) return r;
        if ((seen&type_b_group) && (seen&type_b_group)!=type_b_group)
            return ATARI8_RMT_UNSUPPORTED;
        if (x.metadata_default_song>=x.metadata_song_count) return ATARI8_RMT_BAD_FORMAT;
        *info=x;
        return ATARI8_RMT_OK;
    }
    if (m[7] > 2u)
        return ATARI8_RMT_UNSUPPORTED;
    instruments = le16(m + 8u);
    tracks_lo = le16(m + 10u);
    tracks_hi = le16(m + 12u);
    sequence = le16(m + 14u);
    if (!in_segment(start, first_size, instruments, 0u) ||
        !in_segment(start, first_size, tracks_lo, 0u) ||
        !in_segment(start, first_size, tracks_hi, 0u) ||
        !in_segment(start, first_size, sequence, 1u) ||
        (size_t)(instruments - start) < 16u ||
        tracks_lo < instruments || tracks_hi < tracks_lo || sequence < tracks_hi)
        return ATARI8_RMT_BAD_FORMAT;
    size_t instrument_bytes = (size_t)(tracks_lo - instruments);
    size_t track_count = (size_t)(tracks_hi - tracks_lo);
    if ((instrument_bytes & 1u) || instrument_bytes > 128u ||
        track_count > 256u || (size_t)(sequence - tracks_hi) < track_count ||
        !in_segment(start, first_size, sequence,
                    (size_t)(end - sequence) + 1u))
        return ATARI8_RMT_BAD_FORMAT;
    memset(&x, 0, sizeof(x));
    x.segment = m;
    x.segment_size = first_size;
    x.load_address = start;
    x.end_address = end;
    x.instruments_address = instruments;
    x.tracks_lo_address = tracks_lo;
    x.tracks_hi_address = tracks_hi;
    x.sequence_address = sequence;
    x.channels = m[3] == '4' ? 4u : 8u;
    x.track_length = m[4] ? m[4] : 256u;
    x.song_speed = m[5];
    x.engine_speed = m[6];
    x.version = m[7];
    x.instrument_count = instrument_bytes / 2u;
    x.track_count = track_count;
    x.sequence_size = (size_t)(end - sequence) + 1u;
    /* A full RMT file may carry one names segment immediately afterwards.
     * It is metadata only, but its load header must still be well formed. */
    if (size != first_end) {
        size_t pos = first_end;
        if (size - pos >= 2u && le16(data + pos) == 0xffffu)
            pos += 2u;
        if (size - pos < 4u)
            return ATARI8_RMT_BAD_FORMAT;
        uint16_t names_start = le16(data + pos);
        uint16_t names_end = le16(data + pos + 2u);
        if (names_end < names_start)
            return ATARI8_RMT_BAD_FORMAT;
        size_t names_size = (size_t)(names_end - names_start) + 1u;
        if (names_size != size - pos - 4u || !names_size)
            return ATARI8_RMT_BAD_FORMAT;
        const uint8_t *names = data + pos + 4u;
        const uint8_t *zero = memchr(names, 0, names_size);
        if (!zero)
            return ATARI8_RMT_BAD_FORMAT;
        x.name = names;
        x.name_size = (size_t)(zero - names);
        x.names_size = names_size;
    }
    *info = x;
    return ATARI8_RMT_OK;
}

static bool next_load_segment(const uint8_t *data, size_t size, size_t *position,
                              uint16_t *start, uint16_t *end, const uint8_t **payload,
                              size_t *length)
{
    size_t pos=*position;
    if (size-pos>=2u && le16(data+pos)==0xffffu) pos+=2u;
    if (size-pos<4u) return false;
    uint16_t first=le16(data+pos), last=le16(data+pos+2u);
    if (last<first) return false;
    size_t n=(size_t)(last-first)+1u;
    if (n>size-pos-4u) return false;
    *start=first; *end=last; *payload=data+pos+4u; *length=n;
    *position=pos+4u+n;
    return true;
}

Atari8RmtResult atari8_rmt_v2_inspect(const uint8_t *data, size_t size,
                                      Atari8RmtV2Inspection *result)
{
    Atari8RmtV2Inspection x={0};
    uint16_t start,end;
    const uint8_t *payload,*zero;
    size_t n,pos,first_end;
    Atari8RmtResult r;
    if (!data || !result || size<22u || le16(data)!=0xffffu || data[13]!=2u)
        return ATARI8_RMT_BAD_FORMAT;
    start=le16(data+2u); end=le16(data+4u);
    if (end<start) return ATARI8_RMT_BAD_FORMAT;
    first_end=6u+(size_t)(end-start)+1u;
    if (first_end>size) return ATARI8_RMT_BAD_FORMAT;
    r=atari8_rmt_parse(data,first_end,&x.module);
    if (r!=ATARI8_RMT_OK) return r;
    if (first_end==size) { *result=x; return ATARI8_RMT_OK; }
    pos=first_end;
    if (!next_load_segment(data,size,&pos,&start,&end,&payload,&n) ||
        start!=0x2000u || end>=x.module.load_address || n<7u ||
        memcmp(payload,"RMX1\x9b",5u)) return ATARI8_RMT_BAD_FORMAT;
    zero=memchr(payload+5u,0,n-5u);
    if (!zero || zero[-1]!=0x9bu || zero+1u>=payload+n)
        return ATARI8_RMT_BAD_FORMAT;
    x.has_metadata=true; x.metadata=payload+5u; x.metadata_size=(size_t)(zero-x.metadata);
    x.display_address=(uint16_t)(0x2000u+(size_t)(zero-payload)+1u);
    if (!next_load_segment(data,size,&pos,&start,&end,&payload,&n) ||
        start!=0x02e0u || end!=0x02e1u || n!=2u || le16(payload)!=x.display_address)
        return ATARI8_RMT_BAD_FORMAT;
    x.extensions=data+pos;
    x.extensions_size=size-pos;
    size_t offset=0;
    Atari8RmtV2Segment segment;
    while ((r=atari8_rmt_v2_segment_next(&x,&offset,&segment))==ATARI8_RMT_OK) {
        x.has_player|=!memcmp(segment.type,"PLR",3u);
        x.has_tuning|=!memcmp(segment.type,"TUN",3u);
        ++x.additional_segments;
    }
    if (r!=ATARI8_RMT_EOF) return r;
    *result=x;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_v2_segment_next(const Atari8RmtV2Inspection *inspection,
                                           size_t *offset, Atari8RmtV2Segment *segment)
{
    Atari8RmtV2Segment out={0};
    uint16_t start,end;
    const uint8_t *payload;
    size_t pos,n;
    if (!inspection || !offset || !segment || *offset>inspection->extensions_size ||
        (!inspection->extensions && inspection->extensions_size)) return ATARI8_RMT_BAD_FORMAT;
    if (*offset==inspection->extensions_size) return ATARI8_RMT_EOF;
    pos=*offset;
    if (!next_load_segment(inspection->extensions,inspection->extensions_size,&pos,
                           &start,&end,&payload,&n) || start!=0xe000u || n<4u)
        return ATARI8_RMT_BAD_FORMAT;
    for (unsigned i=0;i<3u;++i)
        if (payload[i]<'A' || payload[i]>'Z') return ATARI8_RMT_BAD_FORMAT;
    /* The v2 draft reserves RMT for the first module segment. It cannot
     * be ignored as an unknown extension carrying another module. */
    if (!memcmp(payload,"RMT",3u)) return ATARI8_RMT_BAD_FORMAT;
    if (payload[3]<'0' || payload[3]>'9') return ATARI8_RMT_BAD_FORMAT;
    memcpy(out.type,payload,3u);
    out.version=payload[3]; out.data=payload+4u; out.size=n-4u;
    *segment=out; *offset=pos;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_v2_metadata_next(const Atari8RmtV2Inspection *inspection,
                                            size_t *offset, Atari8RmtV2Field *field)
{
    Atari8RmtV2Field x={0};
    size_t pos,end,value;
    const uint8_t *line;
    if (!inspection || !offset || !field || *offset>inspection->metadata_size ||
        (!inspection->metadata && inspection->metadata_size)) return ATARI8_RMT_BAD_FORMAT;
    if (*offset==inspection->metadata_size) return ATARI8_RMT_EOF;
    pos=*offset;
    line=inspection->metadata+pos;
    const uint8_t *delimiter=memchr(line,0x9b,inspection->metadata_size-pos);
    if (!delimiter) return ATARI8_RMT_BAD_FORMAT;
    end=(size_t)(delimiter-inspection->metadata);
    while (pos<end && (inspection->metadata[pos]==' ' || inspection->metadata[pos]=='\t')) ++pos;
    value=pos;
    while (value<end && inspection->metadata[value]!=' ' && inspection->metadata[value]!='\t') {
        uint8_t c=inspection->metadata[value];
        if (c<0x21u || c>0x7eu) return ATARI8_RMT_BAD_FORMAT;
        ++value;
    }
    if (value==pos) return ATARI8_RMT_BAD_FORMAT;
    x.key=inspection->metadata+pos; x.key_size=value-pos;
    while (value<end && (inspection->metadata[value]==' ' || inspection->metadata[value]=='\t')) ++value;
    x.value=inspection->metadata+value; x.value_size=end-value;
    *field=x; *offset=end+1u;
    return ATARI8_RMT_OK;
}

bool atari8_rmt_atascii_scalar(uint8_t byte, uint32_t *scalar)
{
    static const uint32_t graphics[27]={
        0x2665u,0x251cu,0x1fb87u,0x2518u,0x2524u,0x2510u,0x2571u,0x2572u,
        0x25e2u,0x2597u,0x25e3u,0x259du,0x2598u,0x1fb82u,0x2582u,0x2596u,
        0x2663u,0x250cu,0x2500u,0x253cu,0x2022u,0x2584u,0x258eu,0x252cu,
        0x2534u,0x258cu,0x2514u
    };
    uint8_t c=(uint8_t)(byte&0x7fu);
    /* These byte values are editor controls, even where the character
     * ROM has a graphic at the corresponding inverse-video position. */
    if (!scalar || (byte>=0x8bu && byte<=0x8fu) || c>=0x7du ||
        (c>=0x1bu && c<0x20u)) return false;
    if (c<0x1bu) *scalar=graphics[c];
    else if (c==0x60u) *scalar=0x2666u;
    else if (c==0x7bu) *scalar=0x2660u;
    else *scalar=c;
    return true;
}

static uint16_t track_address(const Atari8RmtInfo *info, size_t number)
{
    size_t lo = (size_t)(info->tracks_lo_address - info->load_address);
    size_t hi = (size_t)(info->tracks_hi_address - info->load_address);
    return (uint16_t)info->segment[lo + number] |
           ((uint16_t)info->segment[hi + number] << 8);
}

static Atari8RmtResult track_at(const Atari8RmtInfo *info, size_t number,
                                Atari8RmtTrack *track, bool playback)
{
    Atari8RmtTrack result = {0};
    uint16_t address;
    size_t limit;
    if (!info || !track || !info->segment || number >= info->track_count ||
        info->tracks_lo_address < info->load_address ||
        info->tracks_hi_address < info->load_address ||
        !in_segment(info->load_address, info->segment_size,
                    info->tracks_lo_address, info->track_count) ||
        !in_segment(info->load_address, info->segment_size,
                    info->tracks_hi_address, info->track_count))
        return ATARI8_RMT_BAD_FORMAT;
    address = track_address(info, number);
    if (!address) {
        *track = result;
        return ATARI8_RMT_OK;
    }
    if (address < info->load_address ||
        (size_t)(address - info->load_address) >= info->segment_size ||
        (size_t)address < (size_t)info->tracks_hi_address + info->track_count)
        return ATARI8_RMT_BAD_FORMAT;
    limit = (!playback && address < info->sequence_address) ? info->sequence_address :
            (size_t)info->load_address + info->segment_size;
    for (size_t n = 0; !playback && n < info->track_count; ++n) {
        uint16_t next = track_address(info, n);
        if (next > address && next < limit)
            limit = next;
    }
    result.data = info->segment + (address - info->load_address);
    result.size = limit - address;
    if (result.size > 256u)
        result.size = 256u;
    result.address = address;
    *track = result;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_track(const Atari8RmtInfo *info, size_t number,
                                 Atari8RmtTrack *track)
{
    return track_at(info,number,track,false);
}

Atari8RmtResult atari8_rmt_event(const Atari8RmtTrack *track, size_t *offset,
                                 Atari8RmtEvent *event)
{
    Atari8RmtEvent result = {0};
    uint8_t first, note, high;
    size_t pos;
    if (!track || !offset || !event || !track->data || *offset >= track->size)
        return ATARI8_RMT_BAD_FORMAT;
    pos = *offset;
    first = track->data[pos];
    note = first & 0x3fu;
    high = first >> 6;
    result.size = 1u;
    if (note <= 0x3du) {
        uint8_t second;
        if (track->size - pos < 2u)
            return ATARI8_RMT_BAD_FORMAT;
        second = track->data[pos + 1u];
        result.type = note == 0x3du ? ATARI8_RMT_VOLUME : ATARI8_RMT_NOTE;
        result.note = note;
        result.instrument = second >> 2;
        result.volume = (uint8_t)(high | ((second & 3u) << 2));
        result.size = 2u;
    } else if (note == 0x3eu) {
        result.type = ATARI8_RMT_PAUSE;
        result.value = high;
        if (!high) {
            if (track->size - pos < 2u)
                return ATARI8_RMT_BAD_FORMAT;
            result.value = track->data[pos + 1u];
            result.size = 2u;
            if (!result.value)
                result.type = ATARI8_RMT_TRACK_END;
        }
    } else if (high == 3u) {
        result.type = ATARI8_RMT_TRACK_END;
    } else {
        if (track->size - pos < 2u)
            return ATARI8_RMT_BAD_FORMAT;
        /* Note 63 tests bit 7 of the whole byte. $3f and $7f both set speed. */
        result.type = high == 2u ? ATARI8_RMT_JUMP : ATARI8_RMT_SPEED;
        result.value = track->data[pos + 1u];
        result.size = 2u;
        if (result.type == ATARI8_RMT_JUMP && result.value >= track->size)
            return ATARI8_RMT_BAD_FORMAT;
    }
    *event = result;
    *offset = pos + result.size;
    return ATARI8_RMT_OK;
}

void atari8_rmt_track_cursor_init(Atari8RmtTrackCursor *cursor,
                                  const Atari8RmtTrack *track)
{
    if (!cursor)
        return;
    memset(cursor, 0, sizeof(*cursor));
    if (track)
        cursor->track = *track;
    if (!cursor->track.data)
        cursor->ended = true;
}

#ifdef SAUTI_RMT_ROW_EXTERNAL
/* The NASM routine operates on these SysV layouts. Fail at build time
 * rather than silently accepting a changed C struct or short enums. */
typedef char RmtCursorLayout[
    offsetof(Atari8RmtTrackCursor,track.data)==0 &&
    offsetof(Atari8RmtTrackCursor,track.size)==8 &&
    offsetof(Atari8RmtTrackCursor,offset)==24 &&
    offsetof(Atari8RmtTrackCursor,pause_remaining)==32 &&
    offsetof(Atari8RmtTrackCursor,ended)==36 &&
    offsetof(Atari8RmtTrackCursor,stale)==37 && sizeof(size_t)==8 ? 1 : -1];
typedef char RmtRowLayout[
    sizeof(Atari8RmtRow)==24 && offsetof(Atari8RmtRow,has_event)==0 &&
    offsetof(Atari8RmtRow,has_speed)==1 && offsetof(Atari8RmtRow,ended)==2 &&
    offsetof(Atari8RmtRow,stale_event)==4 && offsetof(Atari8RmtRow,speed)==6 &&
    offsetof(Atari8RmtRow,event.type)==8 && offsetof(Atari8RmtRow,event.note)==12 &&
    offsetof(Atari8RmtRow,event.instrument)==13 && offsetof(Atari8RmtRow,event.volume)==14 &&
    offsetof(Atari8RmtRow,event.size)==16 && ATARI8_RMT_NOTE==0 && ATARI8_RMT_VOLUME==1 &&
    ATARI8_RMT_OK==0 && ATARI8_RMT_BAD_FORMAT==1 ? 1 : -1];
#else
Atari8RmtResult atari8_rmt_track_next_row(Atari8RmtTrackCursor *cursor,
                                          Atari8RmtRow *row)
{
    Atari8RmtTrackCursor next;
    Atari8RmtRow output = {0};
    if (!cursor || !row)
        return ATARI8_RMT_BAD_FORMAT;
    next = *cursor;
    if (next.ended) {
        output.ended = true;
    } else if (next.pause_remaining) {
        --next.pause_remaining;
    } else {
        unsigned commands;
        for (commands = 0; commands < 256u; ++commands) {
            Atari8RmtEvent event;
            Atari8RmtResult r;
            if (next.track.data && next.track.size==256u && next.offset==255u) {
                /* The 6502 track index wraps between the two event bytes. */
                uint8_t bytes[256]={0};
                Atari8RmtTrack wrapped={bytes,sizeof(bytes),0};
                size_t offset=0;
                bytes[0]=next.track.data[255]; bytes[1]=next.track.data[0];
                r=atari8_rmt_event(&wrapped,&offset,&event);
                if (r==ATARI8_RMT_OK) next.offset=(255u+event.size)&255u;
            } else {
                r=atari8_rmt_event(&next.track, &next.offset, &event);
                if (r==ATARI8_RMT_OK && next.track.size==256u) next.offset&=255u;
            }
            if (r != ATARI8_RMT_OK && next.stale) {
                /* A stale pointer can leave the known track slice; the
                 * reference driver then reads unrelated machine memory. */
                next.track.data=NULL;
                next.ended=true;
                break;
            }
            if (r != ATARI8_RMT_OK)
                return r;
            if (event.type == ATARI8_RMT_SPEED) {
                output.has_speed = true;
                output.speed = event.value;
                continue;
            }
            if (event.type == ATARI8_RMT_JUMP) {
                next.offset = event.value;
                continue;
            }
            if (event.type == ATARI8_RMT_TRACK_END) {
                output.ended = true;
                next.ended = true;
            } else if (event.type == ATARI8_RMT_PAUSE) {
                next.pause_remaining = event.value - 1u;
            } else {
                output.has_event = true;
                output.event = event;
                output.stale_event = next.stale;
            }
            break;
        }
        if (commands == 256u) {
            if (!next.stale) return ATARI8_RMT_BAD_FORMAT;
            next.track.data=NULL;
            next.ended=true;
            memset(&output,0,sizeof(output));
        }
    }
    *cursor = next;
    *row = output;
    return ATARI8_RMT_OK;
}

#endif

static Atari8RmtResult sequence_offset(const Atari8RmtInfo *info, size_t offset,
                                       bool aligned_targets, Atari8RmtSequenceLine *result)
{
    Atari8RmtSequenceLine x;
    const uint8_t *p;
    size_t base, position, available;
    if (!info || !result || !info->segment ||
        (info->channels != 4u && info->channels != 8u) ||
        info->sequence_address < info->load_address)
        return ATARI8_RMT_BAD_FORMAT;
    base = (size_t)(info->sequence_address - info->load_address);
    if (base > info->segment_size ||
        info->sequence_size > info->segment_size - base)
        return ATARI8_RMT_BAD_FORMAT;
    if (offset>65535u) return ATARI8_RMT_BAD_FORMAT;
    uint16_t address=(uint16_t)(info->sequence_address+offset);
    if (address<info->load_address) return ATARI8_RMT_BAD_FORMAT;
    position=(size_t)(address-info->load_address);
    if (position>info->segment_size || info->segment_size-position<4u ||
        (aligned_targets && (offset>info->sequence_size || info->sequence_size-offset<4u)))
        return ATARI8_RMT_BAD_FORMAT;
    available=info->segment_size-position;
    p = info->segment + position;
    memset(&x, 0, sizeof(x));
    memset(x.tracks, 0xff, sizeof(x.tracks));
    unsigned jump_channel=0;
    if (p[0]!=0xfeu) {
        while (jump_channel<info->channels) {
            if (jump_channel>=available) return ATARI8_RMT_BAD_FORMAT;
            if (p[jump_channel]==0xfeu) break;
            if (p[jump_channel]!=0xffu && p[jump_channel]>=info->track_count)
                return ATARI8_RMT_BAD_FORMAT;
            x.tracks[jump_channel]=p[jump_channel];
            ++jump_channel;
        }
    }
    if (jump_channel<info->channels) {
        size_t target;
        x.is_jump = true;
        x.jump_channel=(uint8_t)jump_channel;
        x.declared_line = p[1];
        x.target_address = le16(p + 2u);
        target = (uint16_t)(x.target_address - info->sequence_address);
        if (!in_segment(info->load_address,info->segment_size,x.target_address,4u) ||
            (aligned_targets && (target%info->channels || target>info->sequence_size ||
                                 info->sequence_size-target<4u)))
            return ATARI8_RMT_BAD_FORMAT;
        x.target_line = target / info->channels;
        x.target_offset = target;
        if (aligned_targets && x.target_line > 255u)
            return ATARI8_RMT_BAD_FORMAT;
    } else {
        if (available < info->channels)
            return ATARI8_RMT_BAD_FORMAT;
        /* Ordinary channel values were validated while searching for $fe. */
    }
    *result = x;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_sequence_line(const Atari8RmtInfo *info,
                                         size_t line, Atari8RmtSequenceLine *result)
{
    if (!info || line>255u || (info->channels!=4u && info->channels!=8u))
        return ATARI8_RMT_BAD_FORMAT;
    return sequence_offset(info,line*info->channels,true,result);
}

static size_t legacy_default_line(const Atari8RmtInfo *info)
{
    Atari8RmtSequenceLine first, jump, candidate;
    bool present=false;
    if (!info || (info->version==2u && info->metadata) ||
        atari8_rmt_sequence_line(info,0,&first)!=ATARI8_RMT_OK || first.is_jump ||
        atari8_rmt_sequence_line(info,1,&jump)!=ATARI8_RMT_OK || !jump.is_jump ||
        jump.jump_channel!=0u || jump.target_offset!=0u ||
        atari8_rmt_sequence_line(info,2,&candidate)!=ATARI8_RMT_OK || candidate.is_jump)
        return 0;
    for (unsigned ch=0;ch<info->channels;++ch) {
        Atari8RmtTrack track;
        if (first.tracks[ch]!=0xffu) return 0;
        if (candidate.tracks[ch]==0xffu) continue;
        if (atari8_rmt_track(info,candidate.tracks[ch],&track)!=ATARI8_RMT_OK || !track.data)
            return 0;
        present=true;
    }
    return present ? 2u : 0u;
}

/* A repeating sequence needs a note and nonzero track-volume evidence in
 * the same channel to sound from a fresh player. Evidence may span patterns.
 * Keep uncertain layouts as candidates. */
static bool silent_sequence_loop(const Atari8RmtInfo *info, size_t offset, size_t end)
{
    uint8_t visited[8192]={0};
    bool pattern_seen=false;
    uint8_t note_channels=0,nonzero_volume_channels=0;
    if (!info->track_length || info->track_length>=256u) return false;
    for (unsigned steps=0;steps<256u;++steps) {
        Atari8RmtSequenceLine line;
        if (sequence_offset(info,offset,false,&line)!=ATARI8_RMT_OK) return false;
        /* Repeated jumps can be a non-progressing error rather than a
         * playable loop, so only classify a repeated pattern as silent. */
        if (visited[offset/8u]&(1u<<(offset%8u)))
            return pattern_seen && !line.is_jump && !(note_channels & nonzero_volume_channels);
        visited[offset/8u]|=(uint8_t)(1u<<(offset%8u));
        if (line.is_jump) {
            /* A jump in a later channel can change earlier channel state. */
            if (line.jump_channel) return false;
            offset=line.target_offset;
            continue;
        }
        Atari8RmtTrackCursor cursors[8];
        bool present[8]={false};
        for (unsigned ch=0;ch<info->channels;++ch) {
            Atari8RmtTrack track;
            if (line.tracks[ch]==0xffu) continue;
            if (atari8_rmt_track(info,line.tracks[ch],&track)!=ATARI8_RMT_OK) return false;
            if (!track.data) {
                /* Recovery may prove a fresh null pattern silent only while
                 * every two-byte event fits known cold RAM below $CB.
                 * Continue following the sequence: a later real pattern can
                 * still activate a voice (e.g. Firstie). */
                if (!end || info->load_address<203u || info->track_length>101u) return false;
                continue;
            }
            atari8_rmt_track_cursor_init(&cursors[ch],&track);
            present[ch]=true;
        }
        /* A channel's END abandons the whole pattern, including later
         * channels on that row. Track-by-track inspection would count notes
         * that the player never decodes. Keep pre-END evidence conservative:
         * its volume can carry into the next pattern even without a note
         * starting on this row. */
        for (unsigned row=0;row<info->track_length;++row) {
            bool ended=false;
            for (unsigned ch=0;ch<info->channels;++ch) {
                Atari8RmtRow event;
                if (!present[ch]) continue;
                if (atari8_rmt_track_next_row(&cursors[ch],&event)!=ATARI8_RMT_OK) return false;
                if (event.ended) { ended=true; break; }
                if (event.has_event) {
                    if (event.event.type==ATARI8_RMT_NOTE) note_channels|=(uint8_t)(1u<<ch);
                    if (event.event.volume) nonzero_volume_channels|=(uint8_t)(1u<<ch);
                    /* Track volume belongs to its channel; another channel's
                     * volume-only event cannot activate this note. Retain the
                     * masks across patterns for continuing instruments. */
                    if (note_channels & nonzero_volume_channels) return false;
                }
            }
            if (ended) break;
            pattern_seen=true;
        }
        if (end && offset<end && offset+info->channels>=end)
            return pattern_seen && !(note_channels & nonzero_volume_channels);
        offset=(offset+info->channels)&65535u;
    }
    return false;
}

size_t atari8_rmt_default_line(const Atari8RmtInfo *info)
{
    Atari8RmtSubsongs songs;
    size_t legacy=legacy_default_line(info);
    if (!info || (info->version==2u && info->metadata) ||
        !silent_sequence_loop(info,legacy*info->channels,0)) return legacy;
    if (atari8_rmt_subsongs(info,&songs)!=ATARI8_RMT_OK || !songs.count) return legacy;
    return songs.start_lines[0];
}

/* Preflight before committing coverage. Invalid unreachable candidates must
 * not hide later entries by leaving marks in the shared visited bitmaps. */
static Atari8RmtResult complete_sequence_path(const Atari8RmtInfo *info,size_t offset,
                                             size_t end,const uint8_t known[8192])
{
    uint8_t seen[8192]={0};
    while (!((known[offset/8u]|seen[offset/8u])&(1u<<(offset%8u)))) {
        Atari8RmtSequenceLine entry;
        Atari8RmtResult r=sequence_offset(info,offset,false,&entry);
        if (r!=ATARI8_RMT_OK) return r;
        seen[offset/8u]|=(uint8_t)(1u<<(offset%8u));
        if (!entry.is_jump && offset<end && offset+info->channels>=end) {
            /* Candidate enumeration rounds a physical short suffix down.
             * Reaching that bound is not a complete path if the following
             * bytes cannot form even the minimum four-byte jump entry.
             * Exact finite boundaries retain their existing policy; a
             * heuristic boundary before other loaded data is not truncated. */
            size_t following=offset+info->channels;
            if (following<info->sequence_size && info->sequence_size-following<4u)
                return ATARI8_RMT_BAD_FORMAT;
            break;
        }
        offset=entry.is_jump ? entry.target_offset : (offset+info->channels)&65535u;
    }
    return ATARI8_RMT_OK;
}

static Atari8RmtResult scan_subsongs(const Atari8RmtInfo *info, Atari8RmtSubsongs *result,
                                    size_t limit, bool recover)
{
    Atari8RmtSubsongs found={0};
    uint8_t visited[8192]={0}, covered[8192]={0};
    size_t lines, remainder, sequence_size;
    if (!info || !result || (info->channels!=4u && info->channels!=8u) ||
        info->instrument_count>64u || info->track_count>256u ||
        info->sequence_size<4u || info->sequence_size>65536u)
        return ATARI8_RMT_BAD_FORMAT;
    if (info->version==2u && info->metadata) {
        if (info->metadata_song_count>1u) return ATARI8_RMT_UNSUPPORTED;
        /* The currently playable metadata subset accepts at most SONGS 1,
         * with DEFSONG 0; absent SONGS also defaults to one song. */
        found.count=1;
        *result=found;
        return ATARI8_RMT_OK;
    }
    sequence_size=info->sequence_size;
    /* A v1 load segment has no explicit sequence length. When a track or
     * instrument starts after the sequence, treat its address as the end
     * of the sequence for entry-point inference. Shared data is ambiguous;
     * this bounds a heuristic, not the playback view. */
    if (info->segment &&
        in_segment(info->load_address,info->segment_size,info->instruments_address,info->instrument_count*2u) &&
        in_segment(info->load_address,info->segment_size,info->tracks_lo_address,info->track_count) &&
        in_segment(info->load_address,info->segment_size,info->tracks_hi_address,info->track_count)) {
        size_t table=(size_t)(info->instruments_address-info->load_address);
        for (size_t i=0;i<info->instrument_count;++i) {
            size_t address=le16(info->segment+table+2u*i);
            if (address>info->sequence_address && address-info->sequence_address<sequence_size)
                sequence_size=address-info->sequence_address;
        }
        for (size_t i=0;i<info->track_count;++i) {
            size_t address=track_address(info,i);
            if (address>info->sequence_address && address-info->sequence_address<sequence_size)
                sequence_size=address-info->sequence_address;
        }
    }
    lines=sequence_size/info->channels;
    remainder=sequence_size%info->channels;
    if (remainder) {
        /* A data pointer can fall inside an otherwise valid sequence line.
         * Include that line in the candidate region; sequence_line still
         * checks that its actual bytes exist and encode a valid entry.
         * At the actual end of the segment, however, a short suffix is not
         * a candidate unless it contains a complete jump entry. */
        size_t available=info->sequence_size-lines*info->channels;
        Atari8RmtSequenceLine last;
        if (available>=info->channels ||
            (available>=4u && sequence_offset(info,lines*info->channels,false,&last)==ATARI8_RMT_OK))
            ++lines;
    }
    if (!lines) return ATARI8_RMT_BAD_FORMAT;
    size_t legacy=legacy_default_line(info);
    /* INIT accepts an 8-bit entry index, but the live sequence pointer is
     * 16-bit. Enumerate only those 256 starts while following reachable
     * patterns/jumps through the full loaded sequence below. */
    for (size_t start=legacy;start<lines && start<256u;++start) {
        size_t offset=start*info->channels;
        bool overlaps=false;
        /* An unaligned reachable line may cover an aligned candidate's
         * first bytes; treating those bytes as a new song is ambiguous. */
        for (size_t i=0;i<info->channels && offset+i<info->sequence_size;++i)
            if (covered[(offset+i)/8u]&(1u<<((offset+i)%8u))) overlaps=true;
        if (overlaps) continue;
        if (recover) {
            Atari8RmtResult r=complete_sequence_path(info,offset,lines*info->channels,visited);
            if (r!=ATARI8_RMT_OK) {
                if (start==legacy) return r;
                continue;
            }
        }
        if (!silent_sequence_loop(info,offset,recover ? lines*info->channels : 0))
            found.start_lines[found.count++]=(uint8_t)start;
        /* Explicit jumps can enter bytes shared with a later data region.
         * Follow those reachable lines even past the candidate-entry bound;
         * only the enumeration of new entries uses the heuristic bound. */
        while (!(visited[offset/8u]&(1u<<(offset%8u)))) {
            Atari8RmtSequenceLine entry;
            Atari8RmtResult r=sequence_offset(info,offset,false,&entry);
            if (r!=ATARI8_RMT_OK) {
                /* An explicitly requested entry can have a playable prefix
                 * even when a later sequence line is invalid. Do not use
                 * that incomplete traversal to infer subsequent entries. */
                if (limit && found.count==limit && found.start_lines[limit-1u]==start) {
                    Atari8RmtSong song;
                    Atari8RmtSongRow row;
                    if (atari8_rmt_song_init(&song,info,start)==ATARI8_RMT_OK &&
                        atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK) {
                        *result=found;
                        return ATARI8_RMT_OK;
                    }
                }
                return r;
            }
            visited[offset/8u]|=(uint8_t)(1u<<(offset%8u));
            size_t span=entry.is_jump ? (entry.jump_channel+1u>4u ? entry.jump_channel+1u : 4u) : info->channels;
            for (size_t i=0;i<span;++i)
                covered[((offset+i)&65535u)/8u]|=(uint8_t)(1u<<(((offset+i)&65535u)%8u));
            if (!entry.is_jump && offset<lines*info->channels &&
                offset+info->channels>=lines*info->channels) break;
            offset=entry.is_jump ? entry.target_offset : (offset+info->channels)&65535u;
        }
        if (limit && found.count>=limit) { *result=found; return ATARI8_RMT_OK; }
    }
    /* A module with only a proved-silent loop remains selectable. */
    if (!found.count) { found.count=1; found.start_lines[0]=(uint8_t)legacy; }
    *result=found;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_subsongs(const Atari8RmtInfo *info, Atari8RmtSubsongs *result)
{
    return scan_subsongs(info,result,0,false);
}

Atari8RmtResult atari8_rmt_subsongs_recover(const Atari8RmtInfo *info, Atari8RmtSubsongs *result)
{
    /* RMX1 numbers songs but does not store their sequence lines. The v1
     * entry walk is that order only when it finds exactly SONGS entries.
     * A different count is left unsupported instead of renumbered. */
    if (info && result && info->version==2u && info->metadata &&
        info->metadata_song_count>1u) {
        Atari8RmtInfo structural=*info;
        Atari8RmtSubsongs found;
        Atari8RmtResult r;
        structural.metadata=NULL;
        structural.version=1u;
        r=scan_subsongs(&structural,&found,0,true);
        if (r!=ATARI8_RMT_OK) return r;
        if (found.count!=info->metadata_song_count) return ATARI8_RMT_UNSUPPORTED;
        *result=found;
        return ATARI8_RMT_OK;
    }
    return scan_subsongs(info,result,0,true);
}

static const uint8_t rmt_audible_level[16]={
    16,8,4,3,2,2,2,2,1,1,1,1,1,1,1,1
};

static int envelope_song_frames(const Atari8RmtInfo *info, unsigned instrument,
                                int volume, int since_note, bool right)
{
    Atari8RmtInstrument ins;
    int per, step, heard, index, end, loop, slide;
    bool silent_lap;
    if (volume<0 || volume>15 || since_note<0 || info->engine_speed<1u || info->engine_speed>4u)
        return 0;
    if (atari8_rmt_instrument_playback(info,instrument,&ins)!=ATARI8_RMT_OK || !ins.data)
        return 0;
    end=(int)ins.envelope_end+3;
    loop=(int)ins.envelope_loop;
    if (loop>=end) return 0;
    per=(int)info->engine_speed;
    step=since_note*per;
    heard=step;
    index=(int)ins.table_end+1+step*3;
    if (index>=end) {
        int span=end-loop;
        index=span>0 ? (index-end)%span+loop : loop;
    } else {
        while (index<end) {
            uint8_t level;
            if (index<0 || !atari8_rmt_instrument_byte(&ins,(size_t)index,&level)) break;
            if (right) level=(uint8_t)(level>>4);
            if ((level&15u)>=rmt_audible_level[volume]) heard=step+1;
            step++;
            index+=3;
        }
    }
    if (!ins.volume_slide) return heard/per;
    slide=128;
    silent_lap=false;
    for (;;) {
        uint8_t level;
        if (index>=end) {
            if (silent_lap) break;
            silent_lap=true;
            index=loop;
        }
        if (index<0 || !atari8_rmt_instrument_byte(&ins,(size_t)index,&level)) break;
        if (right) level=(uint8_t)(level>>4);
        if ((level&15u)>=rmt_audible_level[volume]) {
            heard=step+1;
            silent_lap=false;
        }
        step++;
        index+=3;
        slide-=(int)ins.volume_slide;
        if (slide<0) {
            slide+=256;
            if (--volume<=(int)ins.volume_minimum) break;
        }
    }
    return heard/per;
}

static size_t duration_line_count(const Atari8RmtInfo *info)
{
    size_t lines=info->sequence_size/info->channels;
    if (info->channels==8u && (info->sequence_size&4u) && lines<256u) {
        Atari8RmtSequenceLine tail;
        if (atari8_rmt_sequence_line(info,lines,&tail)==ATARI8_RMT_OK && tail.is_jump)
            lines++;
    }
    return lines>256u ? 256u : lines;
}

static Atari8RmtResult song_player_calls(const Atari8RmtInfo *info, unsigned start,
                                         size_t lines, int *calls, bool *loop)
{
    uint8_t seen[256]={0};
    unsigned pos=start, tempo=info->song_speed;
    int total=0, tail=0, note_at[8]={0}, volume_at[8]={0}, volume_now[8]={0};
    unsigned instrument_no[8]={0};
    if (start>=lines || start>255u) return ATARI8_RMT_EOF;
    *loop=false;
    while (pos<lines && pos<256u) {
        Atari8RmtSequenceLine line;
        Atari8RmtTrackCursor cursor[8];
        int blank[8];
        bool count_row;
        if (seen[pos]) {
            if (seen[pos]!=1u) *loop=true;
            break;
        }
        seen[pos]=1u;
        if (atari8_rmt_sequence_line(info,pos,&line)!=ATARI8_RMT_OK) return ATARI8_RMT_BAD_FORMAT;
        if (line.is_jump) {
            pos=line.declared_line;
            continue;
        }
        for (size_t i=0;i<lines && i<256u;++i)
            if (seen[i]==1u) seen[i]=2u;
        for (unsigned ch=0;ch<info->channels;++ch) {
            blank[ch]=0;
            memset(&cursor[ch],0,sizeof cursor[ch]);
            if (line.tracks[ch]==0xffu) {
                blank[ch]=(int)info->track_length+1;
            } else {
                Atari8RmtTrack track;
                if (atari8_rmt_track(info,line.tracks[ch],&track)!=ATARI8_RMT_OK || !track.data)
                    return ATARI8_RMT_BAD_FORMAT;
                atari8_rmt_track_cursor_init(&cursor[ch],&track);
            }
        }
        for (unsigned rows=info->track_length; rows>0u; --rows) {
            count_row=true;
            for (unsigned ch=0;ch<info->channels;++ch) {
                Atari8RmtRow row;
                if (--blank[ch]>0) continue;
                if (atari8_rmt_track_next_row(&cursor[ch],&row)!=ATARI8_RMT_OK)
                    return ATARI8_RMT_BAD_FORMAT;
                if (row.ended) { count_row=false; break; }
                if (row.has_speed) tempo=row.speed;
                if (!row.has_event) continue;
                if (row.event.type==ATARI8_RMT_NOTE) {
                    instrument_no[ch]=row.event.instrument;
                    note_at[ch]=total;
                }
                volume_now[ch]=row.event.volume;
                volume_at[ch]=total;
            }
            if (!count_row) break;
            total+=(int)tempo;
        }
        pos++;
    }
    for (unsigned ch=0;ch<info->channels;++ch) {
        int frame=note_at[ch]+envelope_song_frames(info,instrument_no[ch],volume_now[ch],
                                                   volume_at[ch]-note_at[ch],ch>=4u);
        if (tail<frame) tail=frame;
    }
    if (total>tail) {
        if (total-tail>100) *loop=false;
        total=tail;
    }
    *calls=total;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_song_time(const Atari8RmtInfo *info, size_t start_line,
                                     Atari8RmtSongTime *result)
{
    Atari8RmtSongTime out;
    int calls=0;
    bool loop=false;
    Atari8RmtResult r;
    if (!info || !result || (info->channels!=4u && info->channels!=8u) ||
        info->engine_speed<1u || info->engine_speed>4u || start_line>255u)
        return ATARI8_RMT_BAD_FORMAT;
    r=song_player_calls(info,(unsigned)start_line,duration_line_count(info),&calls,&loop);
    if (r!=ATARI8_RMT_OK) return r;
    out.duration_ms=(uint32_t)((long long)calls*312*38000/591149);
    out.loops=loop;
    *result=out;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_subsong_at(const Atari8RmtInfo *info, size_t index, size_t *start_line)
{
    Atari8RmtSubsongs found;
    Atari8RmtResult r;
    if (!start_line || index>255u) return ATARI8_RMT_BAD_FORMAT;
    r=scan_subsongs(info,&found,index+1u,false);
    if (r!=ATARI8_RMT_OK) return r;
    if (index>=found.count) return ATARI8_RMT_EOF;
    *start_line=found.start_lines[index];
    return ATARI8_RMT_OK;
}

static Atari8RmtResult instrument_at(const Atari8RmtInfo *info, size_t number,
                                     Atari8RmtInstrument *instrument, bool playback)
{
    Atari8RmtInstrument x = {0};
    size_t table, limit, address, floor;
    const uint8_t *p;
    if (!info || !instrument || !info->segment ||
        number >= info->instrument_count || info->instrument_count > 64u ||
        info->track_count > 256u ||
        !in_segment(info->load_address, info->segment_size,
                    info->instruments_address, info->instrument_count * 2u) ||
        !in_segment(info->load_address, info->segment_size,
                    info->tracks_lo_address, info->track_count) ||
        !in_segment(info->load_address, info->segment_size,
                    info->tracks_hi_address, info->track_count))
        return ATARI8_RMT_BAD_FORMAT;
    table = (size_t)(info->instruments_address - info->load_address);
    address = le16(info->segment + table + number * 2u);
    if (!address) {
        *instrument = x;
        return ATARI8_RMT_OK;
    }
    floor = (size_t)info->tracks_hi_address + info->track_count;
    if (address < floor || address < info->load_address ||
        !in_segment(info->load_address, info->segment_size, (uint16_t)address, info->version==0u ? 16u : 12u))
        return ATARI8_RMT_BAD_FORMAT;
    limit = (!playback && address < info->sequence_address) ? info->sequence_address :
            (size_t)info->load_address + info->segment_size;
    if (!playback) {
        for (size_t n = 0; n < info->instrument_count; ++n) {
            size_t next = le16(info->segment + table + n * 2u);
            if (next > address && next < limit)
                limit = next;
        }
        for (size_t n = 0; n < info->track_count; ++n) {
            size_t next = track_address(info, n);
            if (next > address && next < limit)
                limit = next;
        }
    }
    if (limit - address < (info->version==0u ? 16u : 12u) || limit - info->load_address > info->segment_size)
        return ATARI8_RMT_BAD_FORMAT;
    p = info->segment + address - info->load_address;
    x.data = p;
    x.size = limit - address;
    if (playback && x.size>256u) x.size=256u;
    x.address = (uint16_t)address;
    if (info->version==0u) {
        x.legacy_v0=true;
        x.table_end=(uint8_t)(12u+(p[8]&7u));
        x.table_loop=(uint8_t)(12u+(p[9]&7u));
        x.envelope_end=(uint8_t)(x.table_end+1u+3u*(p[8]>>3));
        x.envelope_loop=(uint8_t)(x.table_end+1u+3u*(p[9]>>3));
        x.table_control=p[10]; x.audctl=(uint8_t)((p[12]&1u)|((p[12]&2u)<<6));
        x.volume_slide=p[11]; x.volume_minimum=p[12]&0xf0u;
        x.delay=p[13]; x.vibrato=p[14]&3u; x.frequency_shift=p[15];
    } else {
        x.table_end = p[0]; x.table_loop = p[1];
        x.envelope_end = p[2]; x.envelope_loop = p[3];
        x.table_control = p[4]; x.audctl = p[5];
        x.volume_slide = p[6]; x.volume_minimum = p[7];
        x.delay = p[8]; x.vibrato = p[9]; x.frequency_shift = p[10];
    }
    *instrument = x;
    return ATARI8_RMT_OK;
}

bool atari8_rmt_instrument_byte(const Atari8RmtInstrument *instrument, size_t offset, uint8_t *value)
{
    if (!instrument || !instrument->data || !value) return false;
    if (instrument->legacy_v0) {
        if (offset<12u) return false;
        offset=offset<=instrument->table_end ? offset-12u :
               16u+offset-(size_t)instrument->table_end-1u;
    }
    if (offset>=instrument->size) return false;
    *value=instrument->data[offset];
    return true;
}

Atari8RmtResult atari8_rmt_instrument(const Atari8RmtInfo *info, size_t number,
                                      Atari8RmtInstrument *instrument)
{
    return instrument_at(info,number,instrument,false);
}

Atari8RmtResult atari8_rmt_instrument_playback(const Atari8RmtInfo *info, size_t number,
                                               Atari8RmtInstrument *instrument)
{
    return instrument_at(info,number,instrument,true);
}

Atari8RmtResult atari8_rmt_instrument_name(const Atari8RmtInfo *info, size_t number,
                                            Atari8RmtText *name)
{
    Atari8RmtText text={0};
    size_t offset;
    if (!info || !name || number>=info->instrument_count) return ATARI8_RMT_BAD_FORMAT;
    if (!info->name || !info->names_size) { *name=text; return ATARI8_RMT_OK; }
    if (!info->segment || info->instrument_count>64u ||
        !in_segment(info->load_address,info->segment_size,info->instruments_address,
                    info->instrument_count*2u)) return ATARI8_RMT_BAD_FORMAT;
    if (info->name_size>=info->names_size) return ATARI8_RMT_BAD_FORMAT;
    offset=info->name_size+1u;
    for (size_t i=0;i<=number;++i) {
        size_t slot=(size_t)(info->instruments_address-info->load_address)+i*2u;
        if (!le16(info->segment+slot)) continue;
        if (offset==info->names_size) { *name=text; return ATARI8_RMT_OK; }
        if (offset>info->names_size) return ATARI8_RMT_BAD_FORMAT;
        const uint8_t *begin=info->name+offset;
        const uint8_t *end=memchr(begin,0,info->names_size-offset);
        if (!end) return ATARI8_RMT_BAD_FORMAT;
        if (i==number) { text.data=begin; text.size=(size_t)(end-begin); }
        offset=(size_t)(end-info->name)+1u;
    }
    *name=text;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_envelope_init(Atari8RmtEnvelopeCursor *cursor,
                                          const Atari8RmtInstrument *instrument)
{
    Atari8RmtEnvelopeCursor next;
    size_t start, end, loop;
    if (!cursor || !instrument || !instrument->data || instrument->size<12u)
        return ATARI8_RMT_BAD_FORMAT;
    start=(size_t)instrument->table_end+1u;
    end=instrument->envelope_end;
    loop=instrument->envelope_loop;
    uint8_t last;
    if (start<12u || end<start || loop<start || loop>end ||
        (end-start)%3u || (loop-start)%3u || (!instrument->legacy_v0 && end>instrument->size) ||
        (!instrument->legacy_v0 && (end>=254u ? instrument->size<256u : instrument->size-end<3u)) ||
        (instrument->legacy_v0 && !atari8_rmt_instrument_byte(instrument,end+2u,&last)))
        return ATARI8_RMT_BAD_FORMAT;
    memset(&next,0,sizeof(next));
    next.instrument=*instrument;
    next.offset=start;
    *cursor=next;
    return ATARI8_RMT_OK;
}

#ifdef SAUTI_RMT_ROW_EXTERNAL
typedef char RmtEnvelopeLayout[
    offsetof(Atari8RmtEnvelopeCursor,instrument.data)==0 &&
    offsetof(Atari8RmtEnvelopeCursor,instrument.size)==8 &&
    offsetof(Atari8RmtEnvelopeCursor,instrument.table_end)==18 &&
    offsetof(Atari8RmtEnvelopeCursor,instrument.envelope_end)==20 &&
    offsetof(Atari8RmtEnvelopeCursor,instrument.envelope_loop)==21 &&
    offsetof(Atari8RmtEnvelopeCursor,instrument.legacy_v0)==29 &&
    offsetof(Atari8RmtEnvelopeCursor,offset)==32 &&
    offsetof(Atari8RmtEnvelopeCursor,looped)==40 && sizeof(bool)==1 &&
    offsetof(Atari8RmtEnvelopeStep,volume_left)==0 &&
    offsetof(Atari8RmtEnvelopeStep,volume_right)==1 &&
    offsetof(Atari8RmtEnvelopeStep,distortion)==2 &&
    offsetof(Atari8RmtEnvelopeStep,command)==3 &&
    offsetof(Atari8RmtEnvelopeStep,parameter)==4 &&
    offsetof(Atari8RmtEnvelopeStep,filter)==5 &&
    offsetof(Atari8RmtEnvelopeStep,portamento)==6 &&
    sizeof(Atari8RmtEnvelopeStep)==7 ? 1 : -1];
#else
Atari8RmtResult atari8_rmt_envelope_next(Atari8RmtEnvelopeCursor *cursor,
                                          Atari8RmtEnvelopeStep *step)
{
    Atari8RmtEnvelopeStep out;
    Atari8RmtEnvelopeCursor next;
    uint8_t volume, control;
    size_t start;
    if (!cursor || !step || !cursor->instrument.data)
        return ATARI8_RMT_BAD_FORMAT;
    start=(size_t)cursor->instrument.table_end+1u;
    bool wrapped=cursor->instrument.envelope_end>=253u;
    if (start<12u || (!wrapped && cursor->offset<start) ||
        cursor->offset>cursor->instrument.envelope_end ||
        (!wrapped && (cursor->offset-start)%3u) || (!cursor->instrument.legacy_v0 && cursor->offset>cursor->instrument.size) ||
        (!cursor->instrument.legacy_v0 && (wrapped ? cursor->instrument.size<256u : cursor->instrument.size-cursor->offset<3u)) ||
        cursor->instrument.envelope_loop<start ||
        cursor->instrument.envelope_loop>cursor->instrument.envelope_end ||
        (cursor->instrument.envelope_loop-start)%3u)
        return ATARI8_RMT_BAD_FORMAT;
    next=*cursor;
    if (!atari8_rmt_instrument_byte(&next.instrument,next.offset,&volume) ||
        !atari8_rmt_instrument_byte(&next.instrument,(uint8_t)(next.offset+1u),&control) ||
        !atari8_rmt_instrument_byte(&next.instrument,(uint8_t)(next.offset+2u),&out.parameter))
        return ATARI8_RMT_BAD_FORMAT;
    out.volume_left=volume&15u;
    out.volume_right=volume>>4;
    out.portamento=(control&1u)!=0;
    out.distortion=control&14u;
    out.command=(control>>4)&7u;
    out.filter=(control&0x80u)!=0;
    /* The original player advances and indexes the envelope in one byte.
     * At $fd..$ff, advancing wraps and traverses the instrument header;
     * at $fe or $ff the three-byte step itself also crosses the boundary. */
    size_t following=next.offset+3u;
    if (wrapped) following=(uint8_t)following;
    if (following>next.instrument.envelope_end) {
        next.offset=next.instrument.envelope_loop;
        next.looped=true;
    } else {
        next.offset=following;
    }
    *cursor=next;
    *step=out;
    return ATARI8_RMT_OK;
}

#endif

Atari8RmtResult atari8_rmt_song_init(Atari8RmtSong *song,
                                      const Atari8RmtInfo *info,
                                      size_t start_line)
{
    Atari8RmtSong next;
    Atari8RmtSequenceLine line;
    if (!song || !info || !info->track_length ||
        start_line>255u || (info->channels!=4u && info->channels!=8u) ||
        sequence_offset(info,start_line*info->channels,false,&line)!=ATARI8_RMT_OK)
        return ATARI8_RMT_BAD_FORMAT;
    memset(&next,0,sizeof(next));
    next.info=*info;
    next.sequence_line=start_line;
    next.sequence_offset=start_line*info->channels;
    next.speed=info->song_speed;
    next.need_pattern=true;
    *song=next;
    return ATARI8_RMT_OK;
}

/* The standalone reference starts with zeroed memory below its player
 * zero-page workspace ($cb). Stop before workspace or loaded module data:
 * their subsequent contents need the actual host's memory model. */
static const uint8_t initial_empty_track[203]={0};
/* A module loaded at $0001 contributes the second byte of the first event. */
static const uint8_t initial_empty_track_at_one[2]={0,'R'};

static void initial_zero_track(const Atari8RmtInfo *info, Atari8RmtTrack *track)
{
    memset(track,0,sizeof(*track));
    if (!info->load_address) {
        track->data=info->segment;
        track->size=info->segment_size<256u ? info->segment_size : 256u;
    } else if (info->load_address==1u) {
        track->data=initial_empty_track_at_one;
        track->size=sizeof(initial_empty_track_at_one);
    } else {
        track->data=initial_empty_track;
        track->size=info->load_address<sizeof(initial_empty_track) ?
            info->load_address : sizeof(initial_empty_track);
    }
}

static Atari8RmtResult song_load_pattern(Atari8RmtSong *song)
{
    Atari8RmtSequenceLine line;
    uint8_t visited[8192];
    bool tracking=false;
    for (;;) {
        Atari8RmtResult r=sequence_offset(&song->info,song->sequence_offset,false,&line);
        if (r!=ATARI8_RMT_OK) return r;
        /* Most patterns contain no sequence jump. Initialize the bitmap
         * only when a jump actually needs cycle detection. */
        if (line.is_jump) {
            if (!tracking) { memset(visited,0,sizeof(visited)); tracking=true; }
            if (visited[song->sequence_offset/8u]&(1u<<(song->sequence_offset%8u)))
                return ATARI8_RMT_BAD_FORMAT;
            visited[song->sequence_offset/8u]|=(uint8_t)(1u<<(song->sequence_offset%8u));
        }
        {
            unsigned channels=line.is_jump ? line.jump_channel : song->info.channels;
            for (unsigned ch=0;ch<channels;++ch) {
                Atari8RmtTrack track={0};
                if (line.tracks[ch]==0xffu && !song->channel[ch].track.data &&
                    !song->channel[ch].stale) {
                    initial_zero_track(&song->info,&song->channel[ch].track);
                    song->channel[ch].pause_remaining=255u;
                    song->channel[ch].ended=false;
                    song->channel[ch].stale=true;
                    continue;
                }
                if (line.tracks[ch]==0xffu && !song->channel[ch].track.data &&
                    song->channel[ch].stale) continue;
                if (line.tracks[ch]==0xffu && song->channel[ch].track.data) {
                    if (song->channel[ch].track.data==initial_empty_track ||
                        song->channel[ch].track.data==initial_empty_track_at_one) {
                        song->channel[ch].pause_remaining=255u;
                        song->channel[ch].ended=false;
                        continue;
                    }
                    /* The original driver's empty-channel countdown wraps
                     * after 255 rows, retaining its prior pointer/index.
                     * Its indexed reads can cross into other loaded data. */
                    if (song->channel[ch].track.address<song->info.load_address)
                        return ATARI8_RMT_BAD_FORMAT;
                    size_t offset=(size_t)(song->channel[ch].track.address-song->info.load_address);
                    if (offset>=song->info.segment_size) return ATARI8_RMT_BAD_FORMAT;
                    size_t available=song->info.segment_size-offset;
                    song->channel[ch].track.size=available<256u ? available : 256u;
                    song->channel[ch].offset&=255u;
                    song->channel[ch].pause_remaining=255u;
                    song->channel[ch].ended=false;
                    song->channel[ch].stale=true;
                    continue;
                }
                if (line.tracks[ch]!=0xffu) {
                    r=track_at(&song->info,line.tracks[ch],&track,true);
                    if (r!=ATARI8_RMT_OK) return r;
                    /* A numbered track whose pointer is zero is not $FF.
                     * The driver immediately decodes address zero, starting
                     * at index zero, instead of holding the previous voice.
                     * Reuse only known startup RAM, stopping at workspace. */
                    if (!track.data) initial_zero_track(&song->info,&track);
                }
                atari8_rmt_track_cursor_init(&song->channel[ch],&track);
            }
            if (!line.is_jump) {
                song->pattern_row=0;
                song->need_pattern=false;
                return ATARI8_RMT_OK;
            }
        }
        song->sequence_offset=line.target_offset;
        song->sequence_line=line.target_line;
    }
}

Atari8RmtResult atari8_rmt_song_prepare(Atari8RmtSong *song)
{
    if (!song) return ATARI8_RMT_BAD_FORMAT;
    if (!song->need_pattern) return ATARI8_RMT_OK;
    Atari8RmtSong next=*song;
    Atari8RmtResult r=song_load_pattern(&next);
    if (r==ATARI8_RMT_OK) *song=next;
    return r;
}

/* No pending audio event affects the row scheduler. If every scheduler
 * field repeats after an early end, the same transition will recur forever. */
static bool same_song_position(const Atari8RmtSong *a, const Atari8RmtSong *b)
{
    if (a->sequence_offset!=b->sequence_offset || a->sequence_line!=b->sequence_line ||
        a->pattern_row!=b->pattern_row || a->speed!=b->speed ||
        a->need_pattern!=b->need_pattern) return false;
    for (unsigned ch=0;ch<a->info.channels;++ch) {
        const Atari8RmtTrackCursor *x=&a->channel[ch], *y=&b->channel[ch];
        if (x->track.data!=y->track.data || x->track.size!=y->track.size ||
            x->track.address!=y->track.address || x->offset!=y->offset ||
            x->pause_remaining!=y->pause_remaining || x->ended!=y->ended ||
            x->stale!=y->stale) return false;
    }
    return true;
}

Atari8RmtResult atari8_rmt_song_next_row(Atari8RmtSong *song,
                                         Atari8RmtSongRow *row)
{
    Atari8RmtSong next;
    Atari8RmtRow pending[8]={{0}};
    if (!song || !row || !song->info.segment ||
        (song->info.channels!=4u && song->info.channels!=8u))
        return ATARI8_RMT_BAD_FORMAT;
    next=*song;
    /* A player can encounter many consecutive patterns that end before a
     * row is produced. Bound the work to the 16-bit address space, rather
     * than rejecting a valid chain after 256 pattern transitions. */
    for (unsigned transitions=0;transitions<65536u;++transitions) {
        Atari8RmtSong previous=next;
        Atari8RmtSong before;
        Atari8RmtSongRow output={0};
        bool end=false;
        if (next.need_pattern) {
            Atari8RmtResult r=song_load_pattern(&next);
            if (r!=ATARI8_RMT_OK) return r;
        }
        before=next;
        output.sequence_line=next.sequence_line;
        output.pattern_row=next.pattern_row;
        output.channels=next.info.channels;
        for (unsigned ch=0;ch<next.info.channels;++ch) {
            Atari8RmtResult r;
            if (!next.channel[ch].track.data) continue;
            r=atari8_rmt_track_next_row(&next.channel[ch],&output.channel[ch]);
            if (r!=ATARI8_RMT_OK) return r;
            if (output.channel[ch].ended) { end=true; break; }
            if (output.channel[ch].has_speed) next.speed=output.channel[ch].speed;
        }
        if (end) {
            /* On the standard driver, events decoded before another
             * channel ends the pattern update track volume immediately,
             * but their notes do not start. Keep that volume unless the
             * next pattern supplies a newer event for the same channel. */
            for (unsigned ch=0;ch<next.info.channels;++ch) {
                Atari8RmtRow *source=&output.channel[ch], *target=&pending[ch];
                if (!source->has_event) continue;
                if (source->event.type==ATARI8_RMT_NOTE) {
                    target->has_pending_note=true;
                    target->pending_note=source->event.note;
                }
                target->has_event=true;
                target->event=source->event;
                target->event.type=ATARI8_RMT_VOLUME;
            }
            /* Loading a following empty channel retains the actual cursor,
             * including events read before this premature pattern end. */
            memcpy(before.channel,next.channel,sizeof(before.channel));
            next=before;
            next.sequence_offset=(next.sequence_offset+next.info.channels)&65535u;
            next.sequence_line=next.sequence_offset/next.info.channels;
            next.need_pattern=true;
            if (same_song_position(&previous,&next)) return ATARI8_RMT_BAD_FORMAT;
            continue;
        }
        for (unsigned ch=0;ch<next.info.channels;++ch) {
            Atari8RmtRow *source=&output.channel[ch], *target=&pending[ch];
            if (!target->has_event) continue;
            if (!source->has_event || source->event.type!=ATARI8_RMT_NOTE) {
                source->has_pending_note=target->has_pending_note;
                source->pending_note=target->pending_note;
            }
            if (!source->has_event) { source->has_event=true; source->event=target->event; }
        }
        output.speed=next.speed;
        if (++next.pattern_row>=next.info.track_length) {
            next.sequence_offset=(next.sequence_offset+next.info.channels)&65535u;
            next.sequence_line=next.sequence_offset/next.info.channels;
            next.need_pattern=true;
        }
        *row=output;
        *song=next;
        return ATARI8_RMT_OK;
    }
    return ATARI8_RMT_BAD_FORMAT;
}
