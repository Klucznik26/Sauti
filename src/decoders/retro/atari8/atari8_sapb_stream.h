#ifndef ATARI8_SAPB_STREAM_H
#define ATARI8_SAPB_STREAM_H

#include "atari8_sapb.h"
#include "atari8_sap_alloc.h"

/* Internal buffered pull interface. Owns a copy of the input and an
 * immovable emulator. Output frames always contain two int16_t values;
 * mono uses the first and zeroes the second. No external dependencies.
 * Not yet a registered MaktabaSauti decoder. */
typedef struct Atari8SapbStream Atari8SapbStream;

/* Stream open option beside the timing flags, for B without frame_restart.
 * The first PLAYER call is tried on a private copy of the state. If it does
 * not return within the call budget, PLAYER is a main loop and the stream is
 * opened with frame_restart instead. Also try restart after two calls
 * each missing at least two deadlines in the first 24 calls and 600 ms.
 * Require an on-time return and a retry without skipped calls. */
#define ATARI8_STREAM_FIND_MAIN_LOOP 0x100u

/* Set *out to NULL on failure. Valid TIME is an optional EOF limit;
 * absent/invalid TIME leaves the stream unbounded. LOOP is metadata.
 * frame_restart selects the existing explicit alternate scheduler. */
Atari8SapbResult atari8_sapb_stream_open(Atari8SapbStream **out,
    const uint8_t *data, size_t size, int song, uint32_t rate,
    bool declared_eof, bool frame_restart);
Atari8SapbResult atari8_sapb_stream_open_alloc(Atari8SapbStream **out,
    const uint8_t *data, size_t size, int song, uint32_t rate,
    bool declared_eof, bool frame_restart, const Atari8SapAllocator *allocator);
/* Explicit private diagnostic model, retained across fresh replay and cached
 * seek states. timing_flags currently accepts SERVICE_STACK only, requiring
 * frame_restart and SAP-D with PLAYER; zero selects the ordinary scheduler.
 * All buffered streams use physical STIMER, including fresh seek states.
 * Does not enable auto-selection or change the default public scheduler. */
Atari8SapbResult atari8_sapb_stream_open_model(Atari8SapbStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,
    bool declared_eof,bool frame_restart,unsigned timing_flags);
Atari8SapbResult atari8_sapb_stream_open_model_alloc(Atari8SapbStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,
    bool declared_eof,bool frame_restart,unsigned timing_flags,
    const Atari8SapAllocator *allocator);
void atari8_sapb_stream_close(Atari8SapbStream *s);

/* Read up to capacity frames. If less than requested, return EOF or an
 * error with *produced set to the valid prefix. A full read returns OK;
 * the next read reports a pending terminal condition after draining.
 * Buffer allocation failure returns NO_MEMORY. A zero-capacity read is a no-op. */
Atari8SapbResult atari8_sapb_stream_read(Atari8SapbStream *s,
    int16_t (*out)[2], size_t capacity, size_t *produced);
uint64_t atari8_sapb_stream_tell(const Atari8SapbStream *s);
bool atari8_sapb_stream_length(const Atari8SapbStream *s, uint64_t *frames);
const Atari8SapbInfo *atari8_sapb_stream_info(const Atari8SapbStream *s);
/* The scheduler in use, after ATARI8_STREAM_FIND_MAIN_LOOP. */
bool atari8_sapb_stream_frame_restart(const Atari8SapbStream *s);

/* Replay privately from the closest earlier state (current, cached,
 * or fresh INIT). Cache up to 32 ten-second checkpoints during read
 * and seek. Long FASTPLAY intervals may use the preceding drained
 * state to bound cached audio. Allocation failure does not affect PCM.
 * Commit playback position/state only on successful seek. */
Atari8SapbResult atari8_sapb_stream_seek(Atari8SapbStream *s, uint64_t position);
/* Diagnostic: discarded frames in the last successful seek. */
uint64_t atari8_sapb_stream_last_seek_replayed(const Atari8SapbStream *s);

#endif
