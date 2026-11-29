#ifndef ATARI8_RMT_H
#define ATARI8_RMT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* RMT v1 module reader.  This deliberately only describes and validates the
 * on-disk module.  Replaying its instruments is a separate, clean-room
 * milestone; do not treat a successful parse as playable audio. */
typedef enum {
    ATARI8_RMT_OK = 0,
    ATARI8_RMT_BAD_FORMAT,
    ATARI8_RMT_UNSUPPORTED
} Atari8RmtResult;

typedef struct {
    const uint8_t *segment;       /* first load segment, after its header */
    size_t segment_size;
    uint16_t load_address, end_address;
    uint16_t instruments_address, tracks_lo_address, tracks_hi_address;
    uint16_t sequence_address;
    unsigned channels;            /* 4 for RMT4, 8 for RMT8 */
    unsigned track_length;        /* header zero denotes 256 */
    uint8_t song_speed, engine_speed, version;
    size_t instrument_count, track_count, sequence_size;
    const uint8_t *name;          /* optional NUL-terminated song name */
    size_t name_size;              /* excludes NUL */
} Atari8RmtInfo;

/* Reads the documented RMT v1 binary-load layout. The input is borrowed.
 * RMT v2 and legacy pre-release layout are explicitly unsupported. */
Atari8RmtResult atari8_rmt_parse(const uint8_t *data, size_t size,
                                 Atari8RmtInfo *info);

typedef struct {
    const uint8_t *data;
    size_t size;
    uint16_t address;
} Atari8RmtTrack;

typedef enum {
    ATARI8_RMT_NOTE, ATARI8_RMT_VOLUME, ATARI8_RMT_PAUSE,
    ATARI8_RMT_SPEED, ATARI8_RMT_JUMP, ATARI8_RMT_TRACK_END
} Atari8RmtEventType;

typedef struct {
    Atari8RmtEventType type;
    uint8_t note, instrument, volume, value;
    size_t size;
} Atari8RmtEvent;

/* Get a bounded track by its table number. Absent entries return OK with
 * data == NULL and size == 0. Invalid pointers return BAD_FORMAT. */
Atari8RmtResult atari8_rmt_track(const Atari8RmtInfo *info, size_t number,
                                 Atari8RmtTrack *track);
/* Decode one event without following jumps. offset and event are unchanged
 * on error; a jump target is a byte offset within the same track. */
Atari8RmtResult atari8_rmt_event(const Atari8RmtTrack *track, size_t *offset,
                                 Atari8RmtEvent *event);

#endif
