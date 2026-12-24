#ifndef ATARI8_CMC_H
#define ATARI8_CMC_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Chaos Music Composer replay, written from docs/ATARI8_CMC_FORMAT.md.
 * Produces POKEY register values once per player call; no PCM, no I/O and
 * no allocation. No code of the original player or of ASAP is used. */
typedef enum { ATARI8_CMC_OK=0, ATARI8_CMC_BAD_FORMAT, ATARI8_CMC_OUT_OF_RANGE } Atari8CmcResult;
typedef enum {
    ATARI8_CMC_MONO,        /* 64 rows per pattern */
    ATARI8_CMC_THREE_FOUR,  /* 48 rows per pattern */
    ATARI8_CMC_STEREO       /* six channels, two POKEY chips, extended commands */
} Atari8CmcVariant;

/* Pitch data is supplied by the caller and must outlive the player. Indices
 * past the tables (possible with large transpositions) give frequency 0. */
enum { ATARI8_CMC_PITCH_BYTES=256 };
typedef struct {
    uint8_t normal[ATARI8_CMC_PITCH_BYTES]; /* AUDF by note */
    uint8_t bass[ATARI8_CMC_PITCH_BYTES];
    uint8_t wide[ATARI8_CMC_PITCH_BYTES];   /* 16-bit: low, high */
} Atari8CmcPitch;

/* Built-in pitch data; `alternate` selects the bass table of the rarer player. */
void atari8_cmc_default_pitch(Atari8CmcPitch *pitch,bool alternate);

/* Byte-only layout shared with the assembly kernels. */
typedef struct {
    uint8_t instrument[6];
    uint8_t first,second;       /* frequencies */
    uint8_t alternate,alternate_tone;
    uint8_t step,volume,fade,tick;
    uint8_t envelope;           /* offset from module + $130 */
    uint8_t state;              /* 0 plays, bit 7 fading out after the end, $40 silent */
    uint8_t position,wait,pattern,number;
} Atari8CmcVoice;

typedef struct {
    uint8_t memory[65536];      /* module at its own address, zero elsewhere */
    uint16_t address;
    Atari8CmcVariant variant;
    const Atari8CmcPitch *pitch;
    Atari8CmcVoice voice[6];
    uint8_t rows,line,row,tempo,count;
    uint8_t loop_start,loop_end,loop_count;
    uint8_t level[2],twice;
    uint8_t pause_frames;
    int16_t pause_seconds;      /* -1: no pause in progress */
    bool stopped,broken;
    bool row_started;           /* this call took a row of the order list */
    uint8_t registers[18];      /* AUDF1,AUDC1..AUDF4,AUDC4,AUDCTL per chip */
    uint8_t first[18];          /* the same after the first of two passes */
} Atari8CmcPlayer;

/* Module without the six byte Atari file header. A song outside the module,
 * or a module without any song, is OUT_OF_RANGE. */
Atari8CmcResult atari8_cmc_open(Atari8CmcPlayer *player,const uint8_t *module,size_t size,
    uint16_t address,Atari8CmcVariant variant,unsigned song,const Atari8CmcPitch *pitch);
/* Atari binary file: $FFFF, start, end, data. Output borrows the input. */
Atari8CmcResult atari8_cmc_file(const uint8_t *data,size_t size,const uint8_t **module,
    size_t *module_size,uint16_t *address);
unsigned atari8_cmc_songs(const Atari8CmcPlayer *player,Atari8CmcPlayer *work); /* `work` is scratch */
/* One player call. False: the order list has ended and nothing more changes.
 * The stop command returns true: the sounds still fade out. */
bool atari8_cmc_tick(Atari8CmcPlayer *player);
/* The player writes the registers one by one, always in the same order and at
 * nearly the same distance. Number of writes of the last call, and one of them:
 * its register, an index into `registers`, and value. Returns the machine
 * cycles since the first write. */
unsigned atari8_cmc_writes(const Atari8CmcPlayer *player);
uint32_t atari8_cmc_write(const Atari8CmcPlayer *player,unsigned index,uint8_t *reg,uint8_t *value);
/* Calls until the song ends, or until a row starts with the same song state
 * again; `loop` is then the length of the repeated part, otherwise 0. `work`
 * is scratch. False: no end within `limit` calls. */
bool atari8_cmc_length(const Atari8CmcPlayer *player,Atari8CmcPlayer *work,uint32_t limit,
    uint32_t *calls,uint32_t *loop);
#endif
