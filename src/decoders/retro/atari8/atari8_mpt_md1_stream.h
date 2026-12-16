#ifndef ATARI8_MPT_MD1_STREAM_H
#define ATARI8_MPT_MD1_STREAM_H
#include "atari8_mpt_md1_run.h"
#include "atari8_mpt_load.h"
typedef struct Atari8MptMd1Stream Atari8MptMd1Stream;
typedef struct {
    void *context;
    void *(*alloc)(void *context,size_t size);
    void (*free)(void *context,void *pointer);
} Atari8MptMd1Allocator;
typedef struct {
    Atari8MptBassTable bass;
    uint64_t call_limit,first_play_delay;
    uint32_t rate;
    unsigned start_position,scanlines;
    uint16_t init_address,play_address,bass_low_address,bass_high_address;
    Atari8MptEndPolicy end_policy;
    bool ntsc,dc_block,nonlinear,refresh;
    Atari8MptMd1GuestRead guest_read;
    void *guest_context;
    const uint8_t *initial_low_ram; /* Optional 236 bytes for $00..$EB, copied. */
    uint16_t wrapper_address; /* Explicit 15-byte preserving PLAY wrapper. */
    const uint8_t *resident; /* Optional cold [PLAY-3, PLAY-3+$920), copied. */
    size_t resident_size;
    bool framed_startup; /* Opt-in framed INIT + first mode-0 PLAY; see below. */
} Atari8MptMd1StreamConfig;
/* Private owning stream for the explicit MPT 2.4 MD1 callback profile.
 * Copies/canonicalizes parsed module, bank and bass tables. Original images
 * may be freed after success. No player binary, filesystem or default host
 * profile. Standard placement reserves driver RAM below $0F00 and I/O/ROM
 * from $D000; code/bass addresses must fit the former. INIT=PLAY+$6CA.
 * INIT 0/3/2/5 is rendered silently, preserving hardware/fractional state;
 * position zero starts at J7. first_play_delay is relative to that boundary,
 * and scanlines (1..65535) is explicit, also on NTSC.
 * With no guest_read callback, cold MD1 zero page is owned: $00..$EB
 * copies initial_low_ram (or zero on cold start); $EC..$FF follows PLAY
 * and the live sampler. The complete cold stack page and SP are owned:
 * INIT, sampler JSR/RTS and wrapper/PLAY update its physical bytes.
 * wrapper_address must be >=$0200 and its 15 bytes below PLAY-3.
 * Complete owned module payload/bank images also
 * supply physical reads (including bank header/trailing bytes). Other
 * addresses remain unsupported.
 * An explicit guest_read overrides this profile, with the old pure,
 * deterministic (context,address,absolute cycle) contract. Its context
 * and allocator context must outlive the stream, also during reset/seek.
 * Optional resident bytes enable owned original-layout driver memory and
 * patches. Bass must then match its physical 256-byte tables and addresses.
 * An absent image preserves the legacy callback-only resident profile.
 * Explicit wrapper bytes are available in either profile. I/O RAM and
 * addresses outside the owned images are not reconstructed; missing addresses
 * are never silently zero-filled. Inputs/output must not alias. Open failures leave
 * *out unchanged; allocation failure is LIMIT. NULL allocator uses malloc.
 */
/* framed_startup requires cold resident, refresh=true, wrapper=$D200,
 * first_play_delay=0 (grid derives from frame origin). INIT frames are
 * excluded; first PLAY/INIT samples are retained with fresh user PCM phase.
 * Owns cold RAM/stack projections. Untouched $0200..$CFFF is declared
 * zero cold RAM after loaded/dynamic overlays; I/O is excluded.
 * MD1 guest_read override is unavailable in this owned framed profile.
 * STOP ends before the unframed outer RTS; initial mode-0 STOP ends after
 * its queued bootstrap interval. Other config fields retain their meaning.
 * Default false preserves the existing explicit callback profile. */
Atari8MptResult atari8_mpt_md1_stream_open(Atari8MptMd1Stream **out,
    const Atari8Mpt *module,const Atari8MptBank *bank,
    const Atari8MptMd1StreamConfig *config,const Atari8MptMd1Allocator *allocator);
void atari8_mpt_md1_stream_close(Atari8MptMd1Stream *s);
/* Two samples per frame, second zero (mono). INIT frames are excluded.
 * Partial output is valid on EOF or a sticky late error. Zero capacity is
 * always a no-op on an open stream. Explicit STOP drains through K1 RTS;
 * TRACK0 cuts at the sequence-end checkpoint, without fabricated tail/fade.
 * A call limit remains LIMIT, never EOF. No inferred length/subsongs. */
Atari8MptResult atari8_mpt_md1_stream_read(Atari8MptMd1Stream *s,
    int16_t (*out)[2],size_t capacity,size_t *produced);
uint64_t atari8_mpt_md1_stream_tell(const Atari8MptMd1Stream *s);
/* Deterministic linear replay from INIT. Failed reset/seek preserves current
 * playback, including queued interval/fractional phase and sticky status.
 * Exactly EOF is seekable; beyond finite EOF returns OUT_OF_RANGE. */
Atari8MptResult atari8_mpt_md1_stream_reset(Atari8MptMd1Stream *s);
Atari8MptResult atari8_mpt_md1_stream_seek(Atari8MptMd1Stream *s,uint64_t frame);
#endif
