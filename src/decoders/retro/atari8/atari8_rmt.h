#ifndef ATARI8_RMT_H
#define ATARI8_RMT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Parsing success does not guarantee that all playback effects are supported. */
typedef enum {
    ATARI8_RMT_OK = 0,
    ATARI8_RMT_BAD_FORMAT,
    ATARI8_RMT_UNSUPPORTED,
    ATARI8_RMT_RUNTIME,
    ATARI8_RMT_LIMIT,
    ATARI8_RMT_EOF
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
    const uint8_t *name;          /* optional borrowed song-name span */
    size_t name_size;              /* length, not including any terminator */
    size_t names_size;             /* full optional names segment */
    const uint8_t *author, *date; /* optional borrowed v2 ASCII spans */
    size_t author_size, date_size;
    const uint8_t *metadata;      /* optional borrowed raw RMX records */
    size_t metadata_size;
    uint32_t duration_ms;          /* draft v2 single-song TIME, if present */
    uint16_t metadata_fastplay;    /* optional scanlines per player call */
    uint16_t metadata_song_count;  /* declared v2 count; zero when absent */
    uint8_t metadata_default_song;
    bool has_duration, duration_loop;
    bool metadata_ntsc, metadata_has_song_count;
} Atari8RmtInfo;

/* Reads v1, single-segment draft v2 and a v2 metadata-only subset. The
 * input is borrowed. Unsupported replay-affecting fields are rejected. */
Atari8RmtResult atari8_rmt_parse(const uint8_t *data, size_t size,
                                 Atari8RmtInfo *info);

/* Structural inspection of draft v2; no embedded code is executed and a
 * successful inspection does not mean an extended module is playable. All
 * pointers borrow the input. Output is unchanged on failure. */
typedef struct {
    Atari8RmtInfo module;
    const uint8_t *metadata; /* ATASCII bytes after RMX1 + EOL, before NUL */
    size_t metadata_size, additional_segments;
    const uint8_t *extensions; /* load headers and payloads, borrowed */
    size_t extensions_size;
    uint16_t display_address;
    bool has_metadata, has_player, has_tuning;
} Atari8RmtV2Inspection;
Atari8RmtResult atari8_rmt_v2_inspect(const uint8_t *data, size_t size,
                                      Atari8RmtV2Inspection *result);

/* Iterate typed v2 extension segments in file order. The type is the three
 * ASCII letters, version is the raw ASCII digit; data excludes those four
 * bytes. EOF and errors leave offset and output unchanged. */
typedef struct {
    uint8_t type[3], version;
    const uint8_t *data;
    size_t size;
} Atari8RmtV2Segment;
Atari8RmtResult atari8_rmt_v2_segment_next(const Atari8RmtV2Inspection *inspection,
                                           size_t *offset, Atari8RmtV2Segment *segment);

/* Iterate RMX metadata without decoding ATASCII, interpreting tags, or
 * discarding duplicates. Keys and values are borrowed spans. Spaces/tabs
 * separating them are excluded, but quotation marks remain in the value.
 * EOF and errors leave both the cursor and output untouched. */
typedef struct {
    const uint8_t *key, *value;
    size_t key_size, value_size;
} Atari8RmtV2Field;
Atari8RmtResult atari8_rmt_v2_metadata_next(const Atari8RmtV2Inspection *inspection,
                                            size_t *offset, Atari8RmtV2Field *field);
/* Convert a supported ATASCII glyph to a Unicode scalar. Inverse video is
 * discarded; byte values with editor-control functions fail. */
bool atari8_rmt_atascii_scalar(uint8_t byte, uint32_t *scalar);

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

/* Get a track bounded by the next track, a later sequence, the segment end,
 * or 256 bytes. Absent entries return OK with data == NULL and size == 0. */
Atari8RmtResult atari8_rmt_track(const Atari8RmtInfo *info, size_t number,
                                 Atari8RmtTrack *track);
/* Decode one event without following jumps. offset and event are unchanged
 * on error; a jump target is a byte offset within the same track. */
Atari8RmtResult atari8_rmt_event(const Atari8RmtTrack *track, size_t *offset,
                                 Atari8RmtEvent *event);

typedef struct {
    Atari8RmtTrack track;
    size_t offset;
    unsigned pause_remaining;
    bool ended, stale; /* stale: retained pointer from an empty sequence channel */
} Atari8RmtTrackCursor;

typedef struct {
    bool has_event, has_speed, ended;
    bool has_pending_note, stale_event;
    uint8_t pending_note;
    uint8_t speed;
    Atari8RmtEvent event; /* NOTE or VOLUME when has_event is true */
} Atari8RmtRow;

/* A cursor consumes one track row per call. Speed commands and track jumps
 * are processed before the next note/volume/pause row; end is persistent.
 * A bounded command budget detects non-progressing malformed jump cycles.
 * State and output remain unchanged when the call fails. The caller owns
 * the row count and transitions to the next song line. */
void atari8_rmt_track_cursor_init(Atari8RmtTrackCursor *cursor,
                                  const Atari8RmtTrack *track);
Atari8RmtResult atari8_rmt_track_next_row(Atari8RmtTrackCursor *cursor,
                                          Atari8RmtRow *row);

typedef struct {
    bool is_jump;
    uint8_t jump_channel; /* channels before a jump are loaded first */
    uint8_t tracks[8]; /* 0xff denotes an empty track */
    uint8_t declared_line; /* tracker metadata; player uses target_address */
    uint16_t target_address;
    size_t target_line;
    size_t target_offset; /* 16-bit modular byte offset from sequence start */
} Atari8RmtSequenceLine;

/* Read a zero-based sequence line. The classic player treats $fe in any
 * channel as a jump after loading earlier channels. A jump line has a four-byte minimum,
 * including at the end of an RMT8 segment. The absolute jump address must
 * identify a complete line inside this sequence; it need not agree with
 * declared_line, which is ignored by the original replay convention. */
Atari8RmtResult atari8_rmt_sequence_line(const Atari8RmtInfo *info,
                                         size_t line,
                                         Atari8RmtSequenceLine *result);

/* Select the first inferred entry after a proved-silent opening loop. */
size_t atari8_rmt_default_line(const Atari8RmtInfo *info);

typedef struct {
    uint8_t start_lines[256];
    size_t count;
} Atari8RmtSubsongs;

/* Infer entry points from v1-style jumps. Later track/instrument addresses
 * bound candidate entries; explicit jumps are followed across that bound.
 * Start indices stay in 0..255, while reachable sequence patterns/jumps may
 * extend beyond that 8-bit entry window. Uses the playback sequence view;
 * the stricter sequence_line inspection API is unchanged.
 * Repeating sequences proved to contain no note are omitted when other
 * entries exist; a wholly silent module keeps its first entry.
 * Explicit start lines can still select them. Shared bytes can still make
 * entry detection ambiguous.
 * Metadata-bearing v2 with multiple declared songs has no line field in
 * RMX1. This strict scan returns UNSUPPORTED for that module. Errors leave
 * the result unchanged. */
Atari8RmtResult atari8_rmt_subsongs(const Atari8RmtInfo *info, Atari8RmtSubsongs *result);
/* Opt-in recovery of complete sequence paths. Invalid independent later
 * candidates are omitted without committing coverage; an invalid first path
 * still fails. Proven silent finite/null tails are omitted, but a wholly
 * silent module retains its first entry. Does not validate all pattern or
 * instrument playback, infer duration, or reproduce ASAP's metadata policy.
 * For metadata-bearing v2, the same walk is accepted only when its count
 * equals SONGS. Another count returns UNSUPPORTED and leaves the result
 * unchanged. That numbering is the entry order, not a metadata field.
 * Strict inspection and prefix-selecting APIs above/below remain unchanged. */
Atari8RmtResult atari8_rmt_subsongs_recover(const Atari8RmtInfo *info, Atari8RmtSubsongs *result);
/* Resolve one inferred entry without inspecting independent later entries.
 * A playable prefix may be selected even if its later sequence is invalid;
 * playback then reports the error when reached. Returns EOF when a complete
 * scan contains fewer entries than requested. */
Atari8RmtResult atari8_rmt_subsong_at(const Atari8RmtInfo *info, size_t index, size_t *start_line);

typedef struct {
    uint32_t duration_ms;
    bool loops;
} Atari8RmtSongTime;

/* Reported length of the song that starts on one sequence line. One
 * song-speed tick is one television frame: 312 PAL scanlines. A faster
 * engine steps the envelope more than once in that frame, so a song that
 * ends on the envelope is shorter. A pattern that continues more than 100
 * frames past the last audible step is reported as stopping. This is the
 * length shown as TIME, not a natural end of playback. A header track
 * length of 0 stays 256 rows. Errors leave the result unchanged. */
Atari8RmtResult atari8_rmt_song_time(const Atari8RmtInfo *info, size_t start_line,
                                     Atari8RmtSongTime *result);

typedef struct {
    const uint8_t *data; /* NULL when the table entry is absent */
    size_t size;
    uint16_t address;
    uint8_t table_end, table_loop, envelope_end, envelope_loop;
    uint8_t table_control, audctl, volume_slide, volume_minimum;
    uint8_t delay, vibrato, frequency_shift;
    bool legacy_v0;
} Atari8RmtInstrument;

/* Translate an instrument offset to its stored byte. */
bool atari8_rmt_instrument_byte(const Atari8RmtInstrument *instrument, size_t offset, uint8_t *value);

/* The returned slice is bounded by the next instrument or track address,
 * by the sequence when it follows the instrument, or by the segment end.
 * Offsets in the instrument are exposed as encoded;
 * envelope and note-table semantics are interpreted by the replay engine. */
Atari8RmtResult atari8_rmt_instrument(const Atari8RmtInfo *info, size_t number,
                                      Atari8RmtInstrument *instrument);
/* Replay view: instrument pointers need not delimit each other's data.
 * Reads remain within the first load segment and within the player's 8-bit
 * instrument index range, including when an instrument starts in or after
 * the sequence. */
Atari8RmtResult atari8_rmt_instrument_playback(const Atari8RmtInfo *info, size_t number,
                                               Atari8RmtInstrument *instrument);

typedef struct { const uint8_t *data; size_t size; } Atari8RmtText;
/* Names are stored only for instruments present, in instrument-number order.
 * Missing segment/instrument/name returns OK with NULL data. A truncated
 * non-empty name returns BAD_FORMAT. Text is borrowed from the module. */
Atari8RmtResult atari8_rmt_instrument_name(const Atari8RmtInfo *info, size_t number,
                                            Atari8RmtText *name);

typedef struct {
    uint8_t volume_left, volume_right;
    uint8_t distortion, command, parameter;
    bool filter, portamento;
} Atari8RmtEnvelopeStep;

typedef struct {
    Atari8RmtInstrument instrument;
    size_t offset;
    bool looped;
} Atari8RmtEnvelopeCursor;

/* Start an instrument envelope at its first three-byte step. The encoded
 * end and loop offsets identify step starts relative to the instrument.
 * Each next call returns one step and advances, looping at the end.
 * No amplitude calculation or command effects are applied here. */
Atari8RmtResult atari8_rmt_envelope_init(Atari8RmtEnvelopeCursor *cursor,
                                          const Atari8RmtInstrument *instrument);
Atari8RmtResult atari8_rmt_envelope_next(Atari8RmtEnvelopeCursor *cursor,
                                          Atari8RmtEnvelopeStep *step);

/* Experimental song-row interpreter. Input remains borrowed and must stay
 * immutable. A song may begin at any sequence line (subsong entry point).
 * Every successful call produces one row, with at most one note or volume
 * event per channel. Tempo changes are surfaced in channel order. */
typedef struct {
    Atari8RmtInfo info;
    Atari8RmtTrackCursor channel[8];
    size_t sequence_line;
    size_t sequence_offset; /* 16-bit modular byte offset from sequence start */
    unsigned pattern_row;
    uint8_t speed;
    bool need_pattern;
} Atari8RmtSong;

typedef struct {
    size_t sequence_line;
    unsigned pattern_row, channels;
    uint8_t speed;
    Atari8RmtRow channel[8];
} Atari8RmtSongRow;

Atari8RmtResult atari8_rmt_song_init(Atari8RmtSong *song,
                                      const Atari8RmtInfo *info,
                                      size_t start_line);
/* Resolve pending sequence jumps and load the next pattern transactionally. */
Atari8RmtResult atari8_rmt_song_prepare(Atari8RmtSong *song);
/* Errors are transactional: song and output remain unchanged. A bounded
 * transition budget detects jumps or empty patterns that cannot advance. */
Atari8RmtResult atari8_rmt_song_next_row(Atari8RmtSong *song,
                                         Atari8RmtSongRow *row);

#endif
