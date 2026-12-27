#ifndef ATARI8_SAP_STREAM_H
#define ATARI8_SAP_STREAM_H

#include "atari8_sapb_stream.h"
#include "atari8_sapr.h"

/* Common internal pull decoder for all five SAP types. Owns input.
 * Results use the executable SAP status enum for both backends.
 * Each output frame contains two int16_t values, right=0 for mono. */
typedef struct Atari8SapStream Atari8SapStream;
typedef struct Atari8SapModeCache Atari8SapModeCache;
#define ATARI8_SAP_STREAM_MAX_READ_FRAMES 65536u
#define ATARI8_SAP_STREAM_MAX_RESTARTS 16u
#define ATARI8_SAP_STREAM_DEFAULT_SEEK_SECONDS 600u
typedef struct {
    char type;
    unsigned channels, songs, default_song, selected_song;
    uint32_t rate;
    Atari8SapTime time;
    Atari8SapMetadata metadata;
    bool stack_service, frame_restart;
} Atari8SapStreamInfo;

Atari8SapbResult atari8_sap_stream_open(Atari8SapStream **out,
    const uint8_t *data, size_t size, int song, uint32_t rate,
    bool declared_eof, bool frame_restart);
Atari8SapbResult atari8_sap_stream_open_alloc(Atari8SapStream **out,
    const uint8_t *data, size_t size, int song, uint32_t rate,
    bool declared_eof, bool frame_restart, const Atari8SapAllocator *allocator);
/* Explicit model selection; only SERVICE_STACK is accepted and requires
 * frame_restart plus SAP-D with PLAYER. The executable backend retains it
 * across cached/fresh seek, reset and whole-song repeat. Zero preserves
 * existing open/open_alloc behavior. ATARI8_STREAM_FIND_MAIN_LOOP is passed on
 * to the executable backend and refused for SAP-R. Auto chooses it for D with PLAYER. */
Atari8SapbResult atari8_sap_stream_open_model(Atari8SapStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,
    bool declared_eof,bool frame_restart,unsigned timing_flags);
Atari8SapbResult atari8_sap_stream_open_model_alloc(Atari8SapStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,
    bool declared_eof,bool frame_restart,unsigned timing_flags,
    const Atari8SapAllocator *allocator);
/* Optional offline auto selection for finite executable SAP. See
 * atari8_sapb_select_model_alloc. Always uses declared EOF; SAP-R bypasses
 * scheduler preflight because it has no executable player.
 * frame_restart reports whether a restart/service model is selected;
 * info.stack_service distinguishes the instruction-backed D service. */
Atari8SapbResult atari8_sap_stream_open_auto(Atari8SapStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,
    uint32_t max_ms,bool *frame_restart);
/* Allocator-aware auto open, including disposable preflight storage.
 * No global decision cache; the stream owns its input after success. */
Atari8SapbResult atari8_sap_stream_open_auto_alloc(Atari8SapStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,
    uint32_t max_ms,bool *frame_restart,const Atari8SapAllocator *allocator);
/* Optional caller-owned, process-local FIFO cache of up to 16 exact
 * source images, each <=1 MiB. No global state or disk persistence.
 * Key includes source bytes, requested song, rate and max_ms.
 * Successful auto-open only. NULL cache, larger input or SAP-R
 * bypasses cache. Allocation failure only disables acceleration.
 * Sharing a cache across threads requires external synchronization.
 * Open streams never borrow memory from the cache. */
Atari8SapModeCache *atari8_sap_mode_cache_create(void);
void atari8_sap_mode_cache_close(Atari8SapModeCache *cache);
Atari8SapbResult atari8_sap_stream_open_cached(Atari8SapStream **out,
    Atari8SapModeCache *cache,const uint8_t *data,size_t size,int song,
    uint32_t rate,uint32_t max_ms,bool *frame_restart,bool *cache_hit);
void atari8_sap_stream_close(Atari8SapStream *s);
const Atari8SapStreamInfo *atari8_sap_stream_info(const Atari8SapStream *s);
/* Metadata only; does not initialize another song or change playback.
 * False for an invalid index; leaves *time unchanged on failure. */
bool atari8_sap_stream_song_time(const Atari8SapStream *s,unsigned song,Atari8SapTime *time);
bool atari8_sap_stream_length(const Atari8SapStream *s, uint64_t *frames);
uint64_t atari8_sap_stream_tell(const Atari8SapStream *s);
/* Default seek budget: 600 seconds of PCM from the beginning, even
 * for a known longer song. Caller may explicitly adjust the budget.
 * Zero permits reset only. Outside a known length is BAD_FORMAT;
 * exceeding the budget is LIMIT, with the old state unchanged. */
void atari8_sap_stream_set_seek_limit(Atari8SapStream *s,uint64_t max_frames);
Atari8SapbResult atari8_sap_stream_seek(Atari8SapStream *s,uint64_t position);
/* Diagnostic: PCM frames discarded by the last successful seek.
 * All SAP types may use up to 32 cached ten-second states. */
uint64_t atari8_sap_stream_last_seek_replayed(const Atari8SapStream *s);
Atari8SapbResult atari8_sap_stream_reset(Atari8SapStream *s);
/* Repeat means restart the entire selected song, not a native loop
 * point. Enabled only for finite, nonempty streams. TIME LOOP alone
 * does not enable repeat. tell is position in the current repetition.
 * Errors are never treated as EOF. */
bool atari8_sap_stream_set_repeat(Atari8SapStream *s,bool repeat);
/* Same prefix/status contract as atari8_sapb_stream_read, except
 * oversized requests return LIMIT without consuming PCM; repeated
 * songs may return LIMIT with a valid prefix after the restart budget.
 * LIMIT is recoverable: split reads or resume after the prefix. */
Atari8SapbResult atari8_sap_stream_read(Atari8SapStream *s,
    int16_t (*out)[2], size_t capacity, size_t *produced);
#endif
