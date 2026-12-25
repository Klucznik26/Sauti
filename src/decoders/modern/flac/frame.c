/* RFC 9639 section 9. Native FLAC frame, including both checksums. */
#include "frame.h"

/* The extended UTF-8-like integer can occupy seven bytes. */
static int number(const uint8_t *p, size_t n, SautiFlacFrame *f) {
    unsigned lead = p[4], k = 0;
    while (lead & (128u >> k)) k++;
    if (k == 1 || k > 6 + f->variable) return FLAC_INVALID;
    if (!k) k = 1;
    if (n < 4+k) return FLAC_SHORT;
    uint64_t v = k == 1 ? lead : lead & (127u >> k);
    for (unsigned i = 1; i < k; i++) {
        if ((p[4+i] & 192) != 128) return FLAC_INVALID;
        v = (v << 6) | (p[4+i] & 63);
    }
    if (k > 1 && v < (UINT64_C(1) << (k == 2 ? 7 : 5*k-4))) return FLAC_INVALID;
    f->number = v;
    f->bytes = 4+k;
    return 0;
}

static int header(const uint8_t *p, size_t n, const SautiFlacFormat *fmt, SautiFlacFrame *f) {
    static const unsigned rates[] = {0,88200,176400,192000,8000,16000,22050,24000,32000,44100,48000,96000};
    static const unsigned depths[] = {0,8,12,0,16,20,24,32};
    if (n < 5) return FLAC_SHORT;
    unsigned block = p[2] >> 4, rate = p[2] & 15, layout = p[3] >> 4, depth = (p[3] >> 1)&7;
    if (p[0] != 255 || (p[1]&254) != 248 || (p[3]&1) || !block || rate == 15 ||
        depth == 3 || (depth && depths[depth] != fmt->depth) ||
        (layout < 8 ? layout+1 != fmt->channels : layout > 10 || fmt->channels != 2))
        return FLAC_INVALID;
    f->variable = p[1]&1;
    int r = number(p,n,f);
    if (r) return r;
    size_t i = f->bytes;
    if (n-i < 1u + (block == 6 ? 1 : block == 7 ? 2 : 0) + (rate < 12 ? 0 : rate == 12 ? 1 : 2))
        return FLAC_SHORT;
    if (block == 6) f->count = p[i++]+1u;
    else if (block == 7) {
        f->count = 1u + p[i]*256u + p[i+1];
        i += 2;
    } else if (block == 1) f->count = 192;
    else if (block < 6) f->count = 576u << (block-2);
    else f->count = 256u << (block-8);
    if (f->count > fmt->max_block) return FLAC_INVALID;
    if (rate < 12) rate = rates[rate] ? rates[rate] : fmt->rate;
    else if (rate == 12) rate = p[i++]*1000u;
    else {
        rate = (p[i]*256u + p[i+1]) * (rate == 14 ? 10u : 1u);
        i += 2;
    }
    if (rate != fmt->rate || sauti_flac_crc(p,i,8,7) != p[i]) return FLAC_INVALID;
    f->bytes = i+1;
    return 0;
}

int sauti_flac_frame(const uint8_t *src, size_t len, const SautiFlacFormat *fmt,
                     int64_t *planes, SautiFlacFrame *frame) {
    SautiFlacFrame f = {0};
    if (!src || !fmt || !planes || !frame || !fmt->channels || fmt->channels > 8 ||
        fmt->depth < 4 || fmt->depth > 32 || !fmt->rate || fmt->max_block > 65535)
        return FLAC_INVALID;
    int r = header(src,len,fmt,&f);
    if (r) return r;
    unsigned layout = src[3] >> 4;
    SautiFlacBits b = {src,len,8*f.bytes,0};
    for (unsigned c = 0; c < fmt->channels; c++) {
        unsigned side = (layout == 9 && !c) || ((layout == 8 || layout == 10) && c);
        r = sauti_flac_subframe(&b,planes+c*fmt->max_block,f.count,fmt->depth+side);
        if (r) return r;
    }
    size_t end = (b.bit+7)/8;
    if (len-end < 2) return FLAC_SHORT;
    if ((b.bit&7) && (src[end-1] & (255u >> (b.bit&7)))) return FLAC_INVALID;
    if (sauti_flac_crc(src,end,16,0x8005) != src[end]*256u+src[end+1]) return FLAC_INVALID;
    if (layout >= 8 && !sauti_flac_stereo(planes,planes+fmt->max_block,f.count,layout,fmt->depth))
        return FLAC_INVALID;
    f.bytes = end+2;
    *frame = f;
    return 0;
}
