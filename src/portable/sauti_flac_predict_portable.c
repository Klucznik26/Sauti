#include "../decoders/modern/flac/frame.h"

int sauti_flac_restore(int64_t *pcm, unsigned count, const int32_t *coeff,
                       unsigned order, unsigned shift, unsigned width) {
    const int64_t limit = INT64_C(1) << (width-1);
    for (unsigned i = order; i < count; i++) {
        int64_t sum = 0;
        for (unsigned j = 0; j < order; j++)
            sum += pcm[i-j-1] * coeff[j];
        int64_t value = pcm[i] + (sum >> shift);
        if (value < -limit || value >= limit) return 0;
        pcm[i] = value;
    }
    return 1;
}

unsigned sauti_flac_crc(const uint8_t *p, size_t n, unsigned bits, unsigned poly) {
    unsigned value = 0, top = 1u << bits;
    while (n--) {
        value ^= (unsigned)*p++ << (bits-8);
        for (unsigned i = 0; i < 8; i++) {
            value <<= 1;
            if (value & top) value ^= top | poly;
        }
    }
    return value;
}

int sauti_flac_stereo(int64_t *a, int64_t *z, unsigned count, unsigned layout, unsigned depth) {
    int64_t limit = INT64_C(1) << (depth-1);
    for (unsigned i = 0; i < count; i++) {
        if (layout == 8) z[i] = a[i]-z[i];
        else if (layout == 9) a[i] += z[i];
        else {
            int64_t side = z[i];
            z[i] = a[i] - (side >> 1);
            a[i] = z[i] + side;
        }
        if (a[i] < -limit || a[i] >= limit || z[i] < -limit || z[i] >= limit)
            return 0;
    }
    return 1;
}
