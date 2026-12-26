#include "atari8_rmt_voice.h"
#include <string.h>

/* C3..B3 in microhertz, rounded from A4=440 Hz and equal temperament. */
static const uint32_t hz_micro[12]={
        130812783u,138591315u,146832384u,155563492u,
        164813778u,174614116u,184997211u,195997718u,
        207652349u,220000000u,233081881u,246941651u
};

Atari8RmtResult atari8_rmt_equal_pure_frequency(uint8_t note, uint8_t *audf)
{
    uint64_t denominator, divisor;
    if (!audf || note>60u) return ATARI8_RMT_BAD_FORMAT;
    denominator=(uint64_t)56u*hz_micro[note%12u]*(1u<<(note/12u));
    divisor=(UINT64_C(1789773000000)+denominator/2u)/denominator;
    if (!divisor || divisor>256u) return ATARI8_RMT_UNSUPPORTED;
    *audf=(uint8_t)(divisor-1u);
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_approx_bass_frequency(uint8_t note,
                                                    uint8_t distortion,
                                                    uint8_t *audf)
{
    uint64_t clock, coefficient, best_error=UINT64_MAX;
    unsigned best=0, factor, period;
    if (!audf || note>60u || (distortion!=12u && distortion!=14u))
        return ATARI8_RMT_BAD_FORMAT;
    factor=distortion==12u ? 4u : 8u;
    period=distortion==12u ? 5u : 15u;
    /* Bass C cannot reach its lowest octave on an 8-bit divider; fold it
     * upwards until the ideal period fits. Bass E uses the nearest edge. */
    clock=UINT64_C(1789773000000)*factor;
    coefficient=(uint64_t)28u*period*hz_micro[note%12u]*(1u<<(note/12u));
    while (distortion==12u && clock>coefficient*256u) coefficient*=2u;
    for (unsigned divisor=1;divisor<=256u;++divisor) {
        uint64_t scaled,error;
        bool good=distortion==12u ? (divisor%3u==0u && divisor%5u!=0u) :
                                    (divisor%3u!=0u && divisor%5u!=0u);
        if (!good) continue;
        scaled=coefficient*divisor;
        error=scaled>clock ? scaled-clock : clock-scaled;
        /* Compare absolute frequency errors, each proportional to error/d. */
        if (!best || error*best<best_error*divisor) {
            best=divisor;
            best_error=error;
        }
    }
    if (!best) return ATARI8_RMT_UNSUPPORTED;
    *audf=(uint8_t)(best-1u);
    return ATARI8_RMT_OK;
}

static Atari8RmtResult bass16_frequency(uint8_t note, uint16_t *audf, uint32_t tuning_clock)
{
    uint64_t numerator, denominator, ideal, best_error=UINT64_MAX;
    unsigned best=0;
    if (!audf || note>60u) return ATARI8_RMT_BAD_FORMAT;
    /* Fast joined timer: period=(AUDF16+7) master clocks. Poly4 output
     * has 15 steps. RMT bass notes start approximately at C1. */
    numerator=(uint64_t)tuning_clock*UINT64_C(1000000)*4u;
    denominator=(uint64_t)15u*hz_micro[note%12u]*(1u<<(note/12u));
    ideal=numerator/denominator;
    if (ideal<7u) ideal=7u;
    if (ideal>65542u) ideal=65542u;
    for (int delta=-9;delta<=9;++delta) {
        int64_t candidate=(int64_t)ideal+delta;
        uint64_t scaled,error;
        unsigned divisor;
        if (candidate<7 || candidate>65542) continue;
        divisor=(unsigned)candidate;
        if (divisor%3u==0u || divisor%5u==0u) continue;
        scaled=denominator*divisor;
        error=scaled>numerator ? scaled-numerator : numerator-scaled;
        if (!best || error*best<best_error*divisor) {
            best=divisor;
            best_error=error;
        }
    }
    if (!best) return ATARI8_RMT_UNSUPPORTED;
    *audf=(uint16_t)(best-7u);
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_approx_bass16_frequency(uint8_t note, uint16_t *audf)
{
    return bass16_frequency(note,audf,1789773u);
}

/* Frequency error is monotonic on either side of clock/coefficient, so
 * only the nearest permitted divider below and above it can be optimal. */
static unsigned nearest_bass_divider(uint64_t clock, uint64_t coefficient, bool bass_c)
{
    uint64_t ideal=clock/coefficient, best_error=UINT64_MAX;
    unsigned best=0;
    unsigned lower=ideal>256u ? 256u : (unsigned)ideal;
    unsigned upper=ideal>=256u ? 257u : (unsigned)ideal+1u;
    while (lower && (bass_c ? (lower%3u!=0u || lower%5u==0u) :
                            (lower%3u==0u || lower%5u==0u))) --lower;
    while (upper<=256u && (bass_c ? (upper%3u!=0u || upper%5u==0u) :
                                   (upper%3u==0u || upper%5u==0u))) ++upper;
    if (lower) {
        uint64_t scaled=coefficient*lower;
        best=lower;
        best_error=scaled>clock ? scaled-clock : clock-scaled;
    }
    if (upper<=256u) {
        uint64_t scaled=coefficient*upper;
        uint64_t error=scaled>clock ? scaled-clock : clock-scaled;
        if (!best || error*best<best_error*upper) best=upper;
    }
    return best;
}

/* Empirical compact approximation of the standard driver's C-bass mapping.
 * The effective clock is a tuning parameter, not a POKEY clock claim. */
static uint8_t standard_bass_c(uint8_t note)
{
    uint64_t clock=UINT64_C(1767221000000)*4u;
    uint64_t coefficient=(uint64_t)140u*hz_micro[note%12u]*(1u<<(note/12u));
    unsigned divisor=0;
    while (clock>coefficient*256u) coefficient*=2u;
    if (note<32u) divisor=nearest_bass_divider(clock,coefficient,true);
    else divisor=(unsigned)((clock+coefficient/2u)/coefficient);
    unsigned value=divisor-1u;
    if (note>=50u && value>70u-note) value=70u-note;
    if (note==10u || note==11u) value+=3u;
    if (note==47u) --value;
    return (uint8_t)value;
}

/* Like the C-bass fallback, this is a measured standard-driver model;
 * the effective clock is a fitting parameter rather than hardware timing. */
static uint8_t standard_bass_e(uint8_t note)
{
    uint64_t clock=UINT64_C(1767221000000)*8u;
    uint64_t coefficient=(uint64_t)420u*hz_micro[note%12u]*(1u<<(note/12u));
    unsigned divisor=0;
    if (note<40u) divisor=nearest_bass_divider(clock,coefficient,false);
    else divisor=(unsigned)((clock+coefficient/2u)/coefficient);
    unsigned value=divisor-1u;
    if (note>=48u && value>63u-note) value=63u-note;
    if (note==13u || note==17u || note==20u || note==43u) ++value;
    else if (note==15u) value+=4u;
    else if (note==27u) value+=3u;
    else if (note==21u) --value;
    return (uint8_t)value;
}

static Atari8RmtResult tune8(const Atari8RmtVoice *voice, uint8_t note,
                              uint8_t distortion, bool pure, unsigned index, bool odd_override, uint8_t *out)
{
    const Atari8RmtTuning *t=voice->tuning;
    if (t && ((voice->channel&1u) || odd_override) && (t->present&ATARI8_RMT_TUNING_ODD_DISTORTION) &&
        (t->odd_distortion_mask&(1u<<index))) {
        *out=t->odd_distortion[index][note]; return ATARI8_RMT_OK;
    }
    if (t && (t->present&ATARI8_RMT_TUNING_PER_DISTORTION) &&
        (t->per_distortion_mask&(1u<<index))) {
        *out=t->per_distortion[index][note]; return ATARI8_RMT_OK;
    }
    if (t && pure && (t->present&ATARI8_RMT_TUNING_PURE)) { *out=t->pure[note]; return ATARI8_RMT_OK; }
    if (t && !pure && distortion==12u && (t->present&ATARI8_RMT_TUNING_BASS_C)) { *out=t->bass_c[note]; return ATARI8_RMT_OK; }
    if (t && !pure && distortion==14u && (t->present&ATARI8_RMT_TUNING_BASS_E)) { *out=t->bass_e[note]; return ATARI8_RMT_OK; }
    if (pure) {
        Atari8RmtResult r=atari8_rmt_equal_pure_frequency(note,out);
        /* At the top of the tracker range, rounded equal-tempered 8-bit
         * dividers collapse adjacent pitches. Limit them to a descending
         * one-divider-per-note progression, as observed in the standard
         * driver. Explicit caller tables always take priority above. */
        if (r==ATARI8_RMT_OK && note>=42u && *out>62u-note)
            *out=(uint8_t)(62u-note);
        /* Four lower pitches differ by one divider from the mathematical
         * rounding in the standard-driver tuning measured independently. */
        if (r==ATARI8_RMT_OK) {
            if (note==5u || note==36u || note==39u) --*out;
            else if (note==6u) ++*out;
        }
        return r;
    }
    if (distortion==12u) { *out=standard_bass_c(note); return ATARI8_RMT_OK; }
    if (distortion==14u) { *out=standard_bass_e(note); return ATARI8_RMT_OK; }
    return atari8_rmt_approx_bass_frequency(note,distortion,out);
}

static Atari8RmtResult tune16(const Atari8RmtVoice *voice, uint8_t note, unsigned index, uint16_t *out)
{
    Atari8RmtResult result;
    /* Corrections to the independently calculated divider, measured on
     * synthetic notes against the standard driver. They are not used for
     * caller-supplied tuning or the physical approximation helper. */
    static const int8_t correction[]={
        -46,-33,0,2,3,-7,4,-2,5,8,5,8,-4,8,0,-6,-2,-5,-5,-1,0,1,5,3,0,3,1,2
    };
    if (voice->tuning && (voice->tuning->present&ATARI8_RMT_TUNING_PER_DISTORTION16) &&
        (voice->tuning->per_distortion16_mask&(1u<<index))) {
        *out=voice->tuning->per_distortion16[index][note];
        return ATARI8_RMT_OK;
    }
    if (voice->tuning && (voice->tuning->present&ATARI8_RMT_TUNING_BASS16)) {
        *out=voice->tuning->bass16[note];
        return ATARI8_RMT_OK;
    }
    /* Empirical tuning constant for the standard driver; this does not
     * change the emulated POKEY clock or the physical approximation API. */
    result=bass16_frequency(note,out,1777423u);
    if (result!=ATARI8_RMT_OK) return result;
    if (note<sizeof(correction)) *out=(uint16_t)((int)*out+correction[note]);
    else if (note==41u) *out=(uint16_t)(*out+3u);
    else if (note==44u) *out=(uint16_t)(*out-2u);
    return ATARI8_RMT_OK;
}

/* Follow the known adjacent standard-driver tuning and volume tables.
 * Other offsets may point into state or unrelated driver data. */
static Atari8RmtResult overflow_porta(const Atari8RmtVoice *voice, uint8_t note,
                                      uint8_t kind, unsigned index, uint8_t *target)
{
    static const uint8_t tail[4][3]={{1,0,0},{9,8,7},{2,1,0},{0,0,0}};
    unsigned table=(kind==1u || kind==3u) ? 1u : (kind==2u ? 2u : 0u);
    unsigned block=note/64u, offset=note%64u;
    /* Tables are laid out bass C, bass E, pure and 16-bit high bytes. */
    unsigned current=(table==1u ? 0u : (table==2u ? 1u : 2u))+block;
    if (current==4u || (current==5u && table==0u)) {
        unsigned volume_index=(note%64u)+(block==3u && table==0u ? 64u : 0u);
        *target=(uint8_t)(((volume_index>>4)*(volume_index&15u)+7u)/15u);
        return ATARI8_RMT_OK;
    }
    if (current>3u) return ATARI8_RMT_OK;
    if (offset>=61u) {
        static const uint8_t order[]={1,2,0,3};
        *target=tail[order[current]][offset-61u];
    } else if (current==0u) {
        return tune8(voice,(uint8_t)offset,12u,false,index,false,target);
    } else if (current==1u) {
        return tune8(voice,(uint8_t)offset,14u,false,index,false,target);
    } else if (current==2u) {
        return tune8(voice,(uint8_t)offset,12u,true,index,false,target);
    } else {
        uint16_t period;
        Atari8RmtResult r=tune16(voice,(uint8_t)offset,index,&period);
        if (r!=ATARI8_RMT_OK) return r;
        *target=(uint8_t)(period>>8);
    }
    return ATARI8_RMT_OK;
}

bool atari8_rmt_tuning_valid(const Atari8RmtTuning *tuning)
{
    if (!tuning) return true;
    if (tuning->present&~ATARI8_RMT_TUNING_ALL) return false;
    if (tuning->present&ATARI8_RMT_TUNING_DISPATCH)
        for (unsigned i=0;i<8;++i) if (tuning->dispatch[i]>>4>4u) return false;
    return true;
}

Atari8RmtResult atari8_rmt_voice_init_note(Atari8RmtVoice *voice,
                                            const Atari8RmtInstrument *instrument,
                                            uint8_t note)
{
    Atari8RmtVoice next;
    Atari8RmtResult r;
    if (!voice || !instrument || !instrument->data || note>60u)
        return ATARI8_RMT_BAD_FORMAT;
    memset(&next,0,sizeof(next));
    r=atari8_rmt_envelope_init(&next.envelope,instrument);
    if (r!=ATARI8_RMT_OK) return r;
    /* Delay zero explicitly disables modulation effects. */
    if (instrument->delay && instrument->vibrato>3u)
        return ATARI8_RMT_UNSUPPORTED;
    if (instrument->table_end<12u || instrument->table_loop<12u ||
        instrument->table_loop>instrument->table_end)
        return ATARI8_RMT_BAD_FORMAT;
    next.table_offset=12u;
    /* Historical v0 preloads entry zero during instrument initialization. */
    if (instrument->legacy_v0) {
        if (!atari8_rmt_instrument_byte(instrument,12u,&next.table_value))
            return ATARI8_RMT_BAD_FORMAT;
        next.table_ticks=instrument->table_control&0x3fu;
        if (instrument->table_end>12u) next.table_offset=13u;
    }
    next.audctl=instrument->audctl;
    next.note=note;
    next.track_note=note;
    next.resolved_note=note;
    next.filter_shift=1u;
    next.effect_delay=instrument->delay;
    next.effects_enabled=instrument->delay!=0u;
    *voice=next;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_voice_init(Atari8RmtVoice *voice,
                                       const Atari8RmtInstrument *instrument)
{
    return atari8_rmt_voice_init_note(voice,instrument,0);
}

#ifdef SAUTI_RMT_ROW_EXTERNAL
typedef char RmtModulationLayout[
    offsetof(Atari8RmtVoice,envelope.instrument.data)==0 &&
    offsetof(Atari8RmtVoice,envelope.instrument.size)==8 &&
    offsetof(Atari8RmtVoice,envelope.instrument.table_end)==18 &&
    offsetof(Atari8RmtVoice,envelope.instrument.table_loop)==19 &&
    offsetof(Atari8RmtVoice,envelope.instrument.table_control)==22 &&
    offsetof(Atari8RmtVoice,envelope.instrument.vibrato)==27 &&
    offsetof(Atari8RmtVoice,envelope.instrument.frequency_shift)==28 &&
    offsetof(Atari8RmtVoice,envelope.instrument.legacy_v0)==29 &&
    offsetof(Atari8RmtVoice,frequency_shift)==52 &&
    offsetof(Atari8RmtVoice,table_offset)==55 &&
    offsetof(Atari8RmtVoice,table_value)==56 &&
    offsetof(Atari8RmtVoice,table_ticks)==57 &&
    offsetof(Atari8RmtVoice,effect_delay)==58 &&
    offsetof(Atari8RmtVoice,vibrato_phase)==59 &&
    offsetof(Atari8RmtVoice,effects_enabled)==66 && sizeof(size_t)==8 &&
    ATARI8_RMT_MODULATION_ERROR==3 ? 1 : -1];
#else
int atari8_rmt_modulate(Atari8RmtVoice *next)
{
    int vibrato=0;
    if (!next->envelope.instrument.legacy_v0 || next->envelope.instrument.table_end>12u) {
        if (!next->table_ticks) {
            const Atari8RmtInstrument *instrument=&next->envelope.instrument;
            uint8_t value;
            if (next->table_offset<12u || next->table_offset>instrument->table_end ||
                instrument->table_loop<12u ||
                instrument->table_loop>instrument->table_end)
                return ATARI8_RMT_MODULATION_ERROR;
            if (!atari8_rmt_instrument_byte(instrument,next->table_offset,&value)) return ATARI8_RMT_MODULATION_ERROR;
            /* A one-entry table is a constant in the standard RMT driver,
             * even when the cumulative bit is set. Multi-entry tables still
             * accumulate when looping on their last entry. */
            next->table_value=(instrument->table_end>12u && (instrument->table_control&0x40u)) ?
                (uint8_t)(next->table_value+value) : value;
            next->table_offset=next->table_offset==instrument->table_end ?
                instrument->table_loop : (uint8_t)(next->table_offset+1u);
            next->table_ticks=(uint8_t)((instrument->table_control&0x3fu)+1u);
        }
        --next->table_ticks;
    }
    if (next->effects_enabled) {
        if (next->effect_delay) --next->effect_delay;
        if (!next->effect_delay)
            next->frequency_shift=(uint8_t)(next->frequency_shift+
                                           next->envelope.instrument.frequency_shift);
        if (!next->effect_delay && next->envelope.instrument.vibrato) {
            unsigned level=next->envelope.instrument.vibrato;
            int amplitude=level==3u ? 2 : 1;
            unsigned plateau=level==1u ? 0u : 1u;
            unsigned phase=next->vibrato_phase;
            unsigned a=(unsigned)amplitude;
            unsigned period=4u*a+2u*plateau;
            if (level>3u || phase>=period) return ATARI8_RMT_MODULATION_ERROR;
            if (phase<a) vibrato=(int)phase+1;
            else if (phase<a+plateau) vibrato=amplitude;
            else if (phase<3u*a+plateau)
                vibrato=amplitude-(int)(phase-a-plateau+1u);
            else if (phase<3u*a+2u*plateau) vibrato=-amplitude;
            else vibrato=-amplitude+(int)(phase-3u*a-2u*plateau+1u);
            next->vibrato_phase=(uint8_t)((phase+1u)%period);
        }
    }
    return vibrato;
}
#endif

Atari8RmtResult atari8_rmt_voice_tick(Atari8RmtVoice *voice,
                                       uint8_t effective_volume,
                                       Atari8RmtVoiceOutput *output)
{
    Atari8RmtVoice next;
    Atari8RmtVoiceOutput result={0};
    Atari8RmtEnvelopeStep step;
    Atari8RmtResult r;
    static const uint8_t default_dispatch[]={0x00,0x02,0x04,0x3c,0x08,0x0a,0x1c,0x2c};
    uint8_t dispatch, kind, waveform;
    bool silent_link=false, low_unmodulated, filter_odd, silent_odd;
    int vibrato=0;
    if (!voice || !output || effective_volume>15u)
        return ATARI8_RMT_BAD_FORMAT;
    if (voice->channel>3u || !atari8_rmt_tuning_valid(voice->tuning)) return ATARI8_RMT_BAD_FORMAT;
    next=*voice;
    r=atari8_rmt_envelope_next(&next.envelope,&step);
    if (r!=ATARI8_RMT_OK) return r;
    filter_odd=next.tuning && (next.tuning->present&ATARI8_RMT_FILTER_ODD) &&
        (next.tuning->filter_odd_mask&(1u<<(step.distortion/2u))) &&
        !(next.channel&1u) && !next.filter_already_enabled &&
        ((next.channel==0u && step.filter) || next.inhibit_linked) && effective_volume;
    /* With zero effective volume this driver uses the ordinary odd-channel
     * table instead of its special low-channel divider. */
    silent_odd=next.tuning && (next.tuning->present&ATARI8_RMT_LOW_UNMODULATED) &&
        (next.tuning->low_unmodulated_mask&(1u<<(step.distortion/2u))) &&
        !(next.channel&1u) && !effective_volume;
    low_unmodulated=!filter_odd && next.tuning && (next.tuning->present&ATARI8_RMT_LOW_UNMODULATED) &&
        (next.tuning->low_unmodulated_mask&(1u<<(step.distortion/2u))) &&
        !(next.channel&1u) && effective_volume;
    result.low_unmodulated=low_unmodulated;
    dispatch=next.tuning && (next.tuning->present&ATARI8_RMT_TUNING_DISPATCH) ?
             next.tuning->dispatch[step.distortion/2u] : default_dispatch[step.distortion/2u];
    kind=(uint8_t)(dispatch>>4); waveform=(uint8_t)((dispatch&15u)<<4);
    result.filter=step.filter && voice->channel<2u && effective_volume!=0u;
    if (step.command==6u)
        next.filter_shift=(uint8_t)(next.filter_shift+step.parameter);
    result.filter_offset=next.filter_shift;
    vibrato=atari8_rmt_modulate(&next);
    if (vibrato==ATARI8_RMT_MODULATION_ERROR) return ATARI8_RMT_BAD_FORMAT;
    if (step.command==1u && !low_unmodulated && !(kind>=3u && (next.channel&1u) && !next.inhibit_linked && effective_volume)) {
        next.frequency=step.parameter;
        result.audf=next.frequency;
        result.audc=(uint8_t)(waveform|effective_volume);
    } else if (step.command==0u || step.command==1u || step.command==2u || step.command==3u ||
               step.command==4u || step.command==5u || step.command==6u || step.command==7u) {
        uint8_t note=next.note;
        bool modern7=next.tuning && (next.tuning->present&ATARI8_RMT_COMMAND7_AUDCTL);
        /* Historical v0 command 7 always replaces the note, including
         * $80. The DAC sentinel belongs to later/custom driver profiles. */
        bool dac=step.command==7u && (modern7 ? step.parameter==0xffu :
            !next.envelope.instrument.legacy_v0 && step.parameter==0x80u);
        if (modern7 && step.command==7u) {
            if (step.parameter<0xfcu) next.audctl=step.parameter;
        }
        bool standard=kind==0u || kind==4u;
        if (step.command==7u && !dac && !modern7) next.note=note=step.parameter;
        if (step.command==3u) next.note=note=(uint8_t)(note+step.parameter);
        if (step.command==0u) note=(uint8_t)(note+step.parameter);
        if (step.command==4u)
            next.frequency_shift=(uint8_t)(next.frequency_shift+step.parameter);
        if (!(next.envelope.instrument.table_control&0x80u))
            note=(uint8_t)(note+next.table_value);
        if (step.command==1u) note=next.resolved_note;
        else next.resolved_note=note;
        uint8_t porta_note=note;
        /* This low-channel player convention selects the original track
         * note in frequency-table mode, like its joined-bass path. */
        if ((note<=60u || step.command==1u) && low_unmodulated && (next.envelope.instrument.table_control&0x80u))
            note=next.track_note;
        if (note>60u && step.command==1u && low_unmodulated && next.tuning &&
            (next.tuning->present&ATARI8_RMT_LOW_INVALID_DIRECT) &&
            (next.tuning->low_invalid_direct_mask&(1u<<(step.distortion/2u)))) {
            next.frequency=next.tuning->low_invalid_direct[step.distortion/2u];
            result.audf=next.frequency;
            result.audc=(uint8_t)(waveform|effective_volume);
        } else if (note>60u && step.command==1u && kind>=3u && (next.channel&1u) &&
            !next.inhibit_linked && effective_volume) {
            /* Direct joined playback bypasses normal invalid-note muting.
             * A frequency table still selects the original tracker note;
             * in note-table mode the observed invalid divider is zero. */
            uint16_t period=0;
            if (next.envelope.instrument.table_control&0x80u) {
                r=tune16(&next,next.track_note,step.distortion/2u,&period);
                if (r!=ATARI8_RMT_OK) return r;
            }
            next.frequency=(uint8_t)(period>>8);
            result.linked=true;
            result.audf_low=(uint8_t)period;
            result.audf=next.frequency;
            result.audc=(uint8_t)(waveform|effective_volume);
        } else if (note>60u) {
            /* Out-of-range notes are silent, but still pass through the
             * ordinary 8-bit divider/modulation path. */
            unsigned index=step.distortion/2u;
            bool linked=kind>=3u && (next.channel&1u)!=0u && !next.inhibit_linked && effective_volume &&
                next.tuning && (next.tuning->present&ATARI8_RMT_TUNING_SILENT16) &&
                (next.tuning->silent16_mask&(1u<<index));
            next.frequency=next.tuning && (next.tuning->present&ATARI8_RMT_TUNING_SILENT8) ?
                next.tuning->silent8[index] : (uint8_t)((kind==1u || kind==3u) ? 7u : 0u);
            if (step.command==5u) {
                uint8_t target=next.frequency;
                if (next.tuning && (next.tuning->present&ATARI8_RMT_TUNING_OVERFLOW) &&
                    (next.tuning->overflow_mask&(1u<<index)) &&
                    (next.envelope.instrument.table_control&0x80u)) {
                    target=next.tuning->overflow[index][note-61u];
                } else if ((!next.tuning || !(next.tuning->present&~(ATARI8_RMT_COMMAND7_AUDCTL|ATARI8_RMT_HOLD_LINKED_VOICE|ATARI8_RMT_MUTE_LINKED_DAC|ATARI8_RMT_LINKED_FILTER_PRIORITY|ATARI8_RMT_FAST_DISTORTIONS|ATARI8_RMT_TUNING_AUDCTL_DISTORTION|ATARI8_RMT_LOW_UNMODULATED|ATARI8_RMT_FILTER_ODD|ATARI8_RMT_PRESERVE_FILTER_VOICE|ATARI8_RMT_LOW_INVALID_DIRECT|ATARI8_RMT_TUNING_OVERFLOW))) &&
                    (next.envelope.instrument.table_control&0x80u)) {
                    r=overflow_porta(&next,note,kind,index,&target);
                    if (r!=ATARI8_RMT_OK) return r;
                }
                next.porta_target=(uint8_t)(target+
                    ((next.envelope.instrument.table_control&0x80u) ? next.table_value : 0u));
                if (!step.parameter) next.porta_current=next.porta_target;
                next.porta_speed=(uint8_t)(step.parameter>>4);
                next.porta_counter=next.porta_speed;
                next.porta_depth=(uint8_t)(step.parameter&15u);
            }
            next.frequency=(uint8_t)(next.frequency+next.frequency_shift+vibrato);
            if (next.envelope.instrument.table_control&0x80u)
                next.frequency=(uint8_t)(next.frequency+next.table_value);
            if (step.command==2u)
                next.frequency=(uint8_t)(next.frequency+step.parameter);
            if (linked) {
                uint16_t period=next.tuning->silent16[index];
                result.linked=true; silent_link=true;
                result.audf_low=(uint8_t)period;
                result.audf=(uint8_t)(period>>8);
            } else result.audf=next.frequency;
            result.audc=0;
        } else {
            bool joined=kind>=3u && (next.channel&1u)!=0u && !next.inhibit_linked && effective_volume;
            uint16_t period16=0;
            if (joined) {
                if (step.command==5u) {
                    uint8_t target;
                    r=tune8(&next,note,12u,kind==4u,step.distortion/2u,false,&target);
                    if (r!=ATARI8_RMT_OK) return r;
                    next.porta_target=(uint8_t)(target+
                        ((next.envelope.instrument.table_control&0x80u) ? next.table_value : 0u));
                    if (!step.parameter) next.porta_current=next.porta_target;
                    next.porta_speed=(uint8_t)(step.parameter>>4);
                    next.porta_counter=next.porta_speed;
                    next.porta_depth=(uint8_t)(step.parameter&15u);
                }
                /* In frequency-table mode joined bass uses the tracker
                 * note, independently of envelope note commands. */
                r=tune16(&next,(next.envelope.instrument.table_control&0x80u) ? next.track_note : note,
                         step.distortion/2u,&period16);
                if (r==ATARI8_RMT_OK) {
                    /* The linked-bass path bypasses frequency modulation;
                     * retain its state for a subsequent unlinked step. */
                    result.linked=true;
                    result.audf_low=(uint8_t)period16;
                    next.frequency=(uint8_t)(period16>>8);
                }
            } else {
                r=tune8(&next,note,kind==2u ? 14u : 12u,
                        standard,step.distortion/2u,filter_odd || silent_odd,&next.frequency);
            }
            if (r!=ATARI8_RMT_OK) return r;
            if (!joined) {
                if (step.command==5u) {
                    uint8_t target=next.frequency;
                    if (low_unmodulated) {
                        r=tune8(&next,porta_note,kind==2u ? 14u : 12u,
                                standard,step.distortion/2u,true,&target);
                        if (r!=ATARI8_RMT_OK) return r;
                    }
                    next.porta_target=(uint8_t)(target+
                        ((next.envelope.instrument.table_control&0x80u) ? next.table_value : 0u));
                    if (!step.parameter) next.porta_current=next.porta_target;
                    next.porta_speed=(uint8_t)(step.parameter>>4);
                    next.porta_counter=next.porta_speed;
                    next.porta_depth=(uint8_t)(step.parameter&15u);
                }
                if (!low_unmodulated) {
                    next.frequency=(uint8_t)(next.frequency+next.frequency_shift);
                    next.frequency=(uint8_t)(next.frequency+vibrato);
                    if (next.envelope.instrument.table_control&0x80u)
                        next.frequency=(uint8_t)(next.frequency+next.table_value);
                    if (step.command==2u)
                        next.frequency=(uint8_t)(next.frequency+step.parameter);
                }
            }
            result.audf=next.frequency;
            result.audc=(uint8_t)((dac ? 0xf0u : waveform)|effective_volume);
        }
    } else {
        return ATARI8_RMT_UNSUPPORTED;
    }
    if (next.porta_counter && !--next.porta_counter) {
        unsigned current=next.porta_current, target=next.porta_target;
        unsigned depth=next.porta_depth;
        next.porta_counter=next.porta_speed;
        if (current<target) current=target-current<=depth ? target : current+depth;
        else if (current>target) current=current-target<=depth ? target : current-depth;
        next.porta_current=(uint8_t)current;
    }
    if (step.portamento && (!low_unmodulated || !(result.audc&15u)) && (!result.linked || silent_link))
        result.audf=(uint8_t)(next.porta_current+next.frequency_shift+vibrato);
    result.filter=result.filter && (result.audc&15u)!=0u;
    result.fast_clock=!filter_odd && next.tuning && (next.tuning->present&ATARI8_RMT_FAST_DISTORTIONS) &&
        (next.tuning->fast_distortion_mask&(1u<<(step.distortion/2u))) &&
        !(next.channel&1u) && (result.audc&15u)!=0u;
    if (!filter_odd && next.tuning && (next.tuning->present&ATARI8_RMT_TUNING_AUDCTL_DISTORTION) &&
        !(next.channel&1u) && (result.audc&15u)!=0u)
        result.extra_audctl=next.tuning->distortion_audctl[next.channel/2u][step.distortion/2u];
    *voice=next;
    *output=result;
    return ATARI8_RMT_OK;
}
