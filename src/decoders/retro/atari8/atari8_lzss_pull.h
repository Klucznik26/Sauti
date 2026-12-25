#ifndef ATARI8_LZSS_PULL_H
#define ATARI8_LZSS_PULL_H
#include "atari8_lzss16.h"
/* A frame consumes at most nine two-byte tokens and two flag bytes, or in
 * the VUPlayer variant, stereo or not, eighteen tokens and three flag bytes.
 * One additional real byte distinguishes a chunk boundary from final EOF.
 * This window is independent of file/song length. No allocation or callbacks
 * are retained; snapshots can be copied and rebound on the next call. */
enum { ATARI8_LZSS_PULL_WINDOW=21, ATARI8_LZSS_PULL_WINDOW_VUPLAYER=40 };
typedef enum {
    ATARI8_LZSS_PULL_OK=0, ATARI8_LZSS_PULL_EOF, ATARI8_LZSS_PULL_BAD_FORMAT,
    ATARI8_LZSS_PULL_LIMIT, ATARI8_LZSS_PULL_WOULD_BLOCK, ATARI8_LZSS_PULL_IO
} Atari8LzssPullResult;
/* Return 0 for EOF, -1 for temporary unavailability, any other negative
 * value for I/O failure; positive counts must not exceed capacity. */
typedef int64_t (*Atari8LzssPullRead)(void *context,uint8_t *data,size_t capacity);
typedef struct {
    Atari8Lzss16 decoder;
    uint8_t bytes[ATARI8_LZSS_PULL_WINDOW_VUPLAYER];
    size_t used,window;
    uint64_t input_bytes,input_limit,expected,frame_limit;
    unsigned bits,channels;
    bool started,eof,legacy,vuplayer;
    Atari8LzssPullResult terminal;
} Atari8LzssPull;
/* Nonzero budgets; input_limit must be less than UINT64_MAX. */
Atari8LzssPullResult atari8_lzss_pull_open(Atari8LzssPull *s,uint64_t frames,
    uint64_t input_limit,unsigned bits,bool legacy,uint64_t expected);
/* The VUPlayer variant; channels as in atari8_lzss16_open_vuplayer. After the
 * first OK, decoder.registers, ntsc and speed say what the header says. */
Atari8LzssPullResult atari8_lzss_pull_open_vuplayer(Atari8LzssPull *s,uint64_t frames,
    uint64_t input_limit,unsigned bits,unsigned channels,uint64_t expected);
/* Output changes only on OK. WOULD_BLOCK retains received bytes and permits
 * retry without repeating consumed input. Other terminal results are sticky.
 * Read-ahead is at most the window, 21 or 40 bytes. input_bytes includes read-ahead; at the
 * byte limit a single probe byte may be read to distinguish excess from EOF.
 * A source must remain consistent for replay, just as a seekable file does. */
Atari8LzssPullResult atari8_lzss_pull_next(Atari8LzssPull *s,
    Atari8LzssPullRead read,void *context,uint8_t *registers); /* 9 or 18 bytes */
#endif
