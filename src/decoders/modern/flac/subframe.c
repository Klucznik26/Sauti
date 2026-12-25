/* Native FLAC subframes, RFC 9639 section 9.2. */
#include "subframe.h"

static uint64_t take(SautiFlacBits *b, unsigned n) {
    uint64_t value = 0;
    while (n && !b->error) {
        if (b->bit/8 >= b->bytes) {
            b->error = FLAC_SHORT;
            break;
        }
        unsigned left = 8 - (b->bit & 7);
        unsigned k = left < n ? left : n;
        unsigned byte = b->data[b->bit/8];
        value = (value << k) | ((byte >> (left-k)) & ((1u << k)-1));
        b->bit += k;
        n -= k;
    }
    return value;
}

static int64_t signed_bits(SautiFlacBits *b, unsigned n) {
    if (!n) return 0;
    int64_t sign = INT64_C(1) << (n-1);
    return ((int64_t)take(b,n) ^ sign) - sign;
}

static int residual(SautiFlacBits *b, int64_t *dst, unsigned count, unsigned order) {
    unsigned method = take(b,2);
    unsigned parts = 1u << take(b,4);
    if (b->error) return b->error;
    if (method > 1 || count%parts || count/parts <= order) return FLAC_INVALID;
    for (unsigned p = 0; p < parts; p++) {
        unsigned k = take(b,4+method);
        unsigned end = (p+1)*(count/parts);
        if (k == (16u << method)-1) {
            unsigned width = take(b,5);
            for (unsigned i = p ? p*(count/parts) : order; i < end; i++)
                dst[i] = signed_bits(b,width);
        } else {
            for (unsigned i = p ? p*(count/parts) : order; i < end; i++) {
                uint32_t q = 0;
                while (!take(b,1)) {
                    if (b->error) return b->error;
                    if (++q > (UINT32_MAX >> k)) return FLAC_INVALID;
                }
                uint32_t u = (q << k) | (uint32_t)take(b,k);
                if (b->error) return b->error;
                if (u == UINT32_MAX) return FLAC_INVALID;
                dst[i] = (u & 1) ? -(int64_t)(u >> 1)-1 : (int64_t)(u >> 1);
            }
        }
        if (b->error) return b->error;
    }
    return 0;
}

int sauti_flac_subframe(SautiFlacBits *b, int64_t *pcm, unsigned count, unsigned width) {
    static const int32_t fixed[5][4] = {
        {0}, {1}, {2,-1}, {3,-3,1}, {4,-6,4,-1}
    };
    if (!b || !pcm || !count || count > 65535 || !width || width > 33) return FLAC_INVALID;
    unsigned header = take(b,8);
    if (b->error) return b->error;
    if (header & 128) return FLAC_INVALID;
    unsigned kind = header >> 1, wasted = 0;
    if (header & 1) {
        do {
            if (++wasted >= width) return FLAC_INVALID;
        } while (!take(b,1) && !b->error);
        if (b->error) return b->error;
        width -= wasted;
    }
    if (kind == 0) {
        int64_t value = signed_bits(b,width);
        for (unsigned i = 0; i < count; i++) pcm[i] = value;
    } else if (kind == 1) {
        for (unsigned i = 0; i < count; i++) pcm[i] = signed_bits(b,width);
    } else {
        if (kind < 8 || (kind > 12 && kind < 32)) return FLAC_INVALID;
        unsigned order = kind >= 32 ? kind-31 : kind-8;
        if (order >= count) return FLAC_INVALID;
        for (unsigned i = 0; i < order; i++) pcm[i] = signed_bits(b,width);
        int32_t lpc[32];
        unsigned shift = 0;
        const int32_t *coeff;
        if (kind >= 32) {
            unsigned precision = take(b,4)+1;
            shift = take(b,5);
            if (b->error) return b->error;
            if (precision == 16 || shift > 15) return FLAC_INVALID;
            for (unsigned i = 0; i < order; i++) lpc[i] = (int32_t)signed_bits(b,precision);
            coeff = lpc;
        } else {
            coeff = fixed[order];
        }
        if (b->error) return b->error;
        int r = residual(b,pcm,count,order);
        if (r) return r;
        if (!sauti_flac_restore(pcm,count,coeff,order,shift,width)) return FLAC_INVALID;
    }
    if (b->error) return b->error;
    if (wasted)
        for (unsigned i = 0; i < count; i++) pcm[i] *= INT64_C(1) << wasted;
    return 0;
}
