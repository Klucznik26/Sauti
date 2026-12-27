/* MaktabaSauti, modul maktabasauti_pcm: STRUMIENIOWE dekodery RIFF/WAVE PCM, AIFF / AIFF-C (NONE, sowt, raw, fl32, fl64) i Sun/NeXT AU (.au / .snd), napisane w czystym C.
 * AIFF-C fl32 / fl64 (Apple): IEEE 754, bajty starsze pierwsze, sampleSize 32 albo 64.  Wartosc przechodzi bez skali, tak jak float WAV.  NaN i Inf daja 0.  FL32 / FL64 (SoundHack) odmawiamy.
 * AIFF-C "raw " (Apple, k8BitOffsetBinaryFormat): 8 bit offset-binary, 128 to cisza, (v-128)/128.  sampleSize inne niz 8 odmawiamy.  twos / in24 / in32 odmawiamy: tabela QuickTime nie ustala szerokosci albo kolejnosci bajtow.
 *
 * G.711 (ITU-T, 8 bit, 8 kHz w telefonii, tu dowolna czestotliwosc zapisana w pliku): mu-law i A-law w WAV (format 6 / 7, takze WAVE_FORMAT_EXTENSIBLE), AIFF-C (ulaw / ULAW / alaw / ALAW) i AU (kodowanie 1 / 27).
 * Dekodowanie = definicja ITU-T G.711 (segmenty, wartosc srodka przedzialu; jak implementacja referencyjna Sun, domena publiczna): 16-bitowa liczba ze znakiem, wyjscie f32 = wartosc / 32768.
 *
 * Plik NIE jest wczytywany do pamieci: dane ida przez maly bufor posredni (4 KiB), wiec wejscie moze byc nieprzewijalne, bez znanego rozmiaru i dowolnie dlugie.  Dla poprawnych plikow wynik jest
 * IDENTYCZNY bit w bit z dawnymi adapterami (sauti_decoder_wav.c / sauti_decoder_aiff.c): te same wyrazenia (8 bit bez znaku: (v-128)/128, pozostale: wartosc ze znakiem / 2^(bits-1)).
 *
 * Naglowek jest czytany z prefiksu okna czytnika (peek; do czasu otwarcia nic nie jest zuzywane, wiec E_WOULD_BLOCK jest wznawialny); gdy nie miesci sie w prefiksie (duzy chunk przed danymi),
 * moduly przechodza chunk po chunku (seek albo odczyt z odrzuceniem).  Kontrole naglowka jak w dawnych adapterach (rozmiary chunkow, nagłowek fmt, rozmiary ramek, czestotliwosc AIFF), z roznicami
 * wynikajacymi ze strumieniowania:
 *   - plik ucięty: ramki sprzed ucięcia sa wydawane, potem E_TRUNCATED (stary adapter odrzucal caly plik przy otwarciu);
 *   - koniec naglowka dalej niz dane (chunki za danymi, np. LIST) nie sa sprawdzane, gdy fmt/COMM wystepuje przed danymi; wejscie przewijalne szuka ich za danymi;
 *   - WAV z rozmiarem RIFF 0 / 0xFFFFFFFF albo rozmiarem data 0xFFFFFFFF (zapis strumieniowy, np. potok): dlugosc = reszta wejscia (nieznana, gdy rozmiar wejscia nieznany);
 *   - AU: kodowania 1 (mu-law), 27 (A-law), 2..5 (PCM ze znakiem 8 / 16 / 24 / 32 bit, big-endian); rozmiar danych 0xffffffff = reszta wejscia; niepelna ostatnia ramka jest pomijana;
 *   - WAV IEEE float 32/64 bit (format 3, takze WAVE_FORMAT_EXTENSIBLE): dekoder to czyta; dawny adapter odrzucal te pliki (stala kontrola format == 1).
 *   - WAVE_FORMAT_EXTENSIBLE: dwChannelMask (bajty 20..23 fmt) jest maska wyjsciowa, gdy liczba ustawionych bitow rowna sie liczbie kanalow.
 *     Maska 0 albo inna liczba bitow: rozmieszczenie nieokreslone (0), bez ukladu domyslnego. Probki zostaja w kolejnosci pliku (rosnace bity maski).
 *     Zwykly fmt i AU nie maja tej maski i dostaja uklad domyslny (1, 2, 6, 8 kanalow).
 *   - WAV: bits_per_sample to wValidBitsPerSample (extensible) albo szerokosc kontenera. PCM calkowity jest wyrownany do lewej:
 *     dolne bity kontenera ponizej precyzji sa zerowane, skala zostaje skala kontenera. Float i G.711 nie sa maskowane. AIFF i AU zostawiaja bits_per_sample = 0.
 *   - chunk fact (pierwsze 4 bajty: liczba ramek): niezerowy skraca znana dlugosc, gdy jest mniejszy niz data / align.
 *     Gdy dlugosc data jest nieznana, fact ja ustala. Zero, brak chunku i fact dluzszy niz dane nie wydluzaja.
 *     Fact krotszy niz 4 bajty jest pomijany. Fact za data nie jest czytany, gdy fmt jest juz przed danymi.
 *     PCM, float i G.711 dostaja ten sam limit; wartosci probek sie nie zmieniaja.
 *   - RF64 i BW64 (EBU Tech 3306 / 3285): obowiazkowy chunk ds64. Pole 0xFFFFFFFF w naglowku, w data i w chunku
 *     wpisanym do tabeli ds64 (do MAX_CHUNKS pozycji, wpis 12 B: identyfikator i rozmiar 64-bit) jest rozmiarem 64-bitowym.
 *     sampleCount jest limitem ramek jak fact; gdy sa oba, wygrywa krotszy niezerowy. Bez ds64 plik jest odrzucany.
 *     Zwykly RIFF 0 / 0xFFFFFFFF bez ds64 zostaje zapisem strumieniowym. RIFF, ktory ds64 ma, bierze z niego rozmiary
 *     tam, gdzie pole 32-bitowe jest 0xFFFFFFFF. Kontener w opisie strumienia zostaje "wav".
 *   - AIFF CHAN (AudioChannelLayout, big-endian): bitmapa UseChannelBitmap i etykiety 1..18 juz ulozone
 *     rosnaco wedlug bitow WAVE, oraz znaczniki o tej samej kolejnosci (mono, stereo, sluchawki L R,
 *     quadro, MPEG 3.0 A, 4.0 A, 5.0 A, 5.1 A, 6.1 A, 7.1 A). Liczba bitow musi rownac sie liczbie kanalow.
 *     Inny odczytany CHAN (inna kolejnosc, nieznany znacznik, opis ktory sie nie miesci) daje 0, bez ukladu
 *     domyslnego i bez przestawiania probek. Brak CHAN zostawia uklad domyslny. CHAN krotszy niz 12 B jest
 *     pomijany. Pierwszy pelny CHAN wygrywa. CHAN za SSND, gdy COMM jest juz wczesniej, nie jest czytany.
 *     bits_per_sample AIFF zostaje 0.
 *
 * Przewijanie: dokladne z arytmetyki pozycji (wejscie przewijalne).  Bledy sa lepkie (E_TRUNCATED), czyszczone przez seek/reset/flush. */
#include "maktabasauti/maktabasauti_codec.h"
#include <math.h>
#include <float.h>
#include <stdlib.h>
#include <string.h>

#define STAGE_BYTES 4096u
#define PREFIX_BYTES 512u
#define MAX_CHUNKS 65536u

typedef struct { uint8_t buf[STAGE_BYTES]; size_t at, have; } stage_t;
static maktabasauti_result_t st_need(const maktabasauti_host_t *h, maktabasauti_reader_t *rd, stage_t *s, size_t n) {
    if (s->have - s->at >= n) return MAKTABASAUTI_OK;
    if (s->at) { memmove(s->buf, s->buf + s->at, s->have - s->at); s->have -= s->at; s->at = 0; }
    while (s->have < n) {
        const int64_t m = h->read(h->user, rd, s->buf + s->have, STAGE_BYTES - s->have);
        if (m < 0) return (maktabasauti_result_t)m;
        if (m == 0) return MAKTABASAUTI_EOF;
        s->have += (size_t)m;
    }
    return MAKTABASAUTI_OK;
}
static size_t st_avail(const stage_t *s) { return s->have - s->at; }
static void st_clear(stage_t *s) { s->at = s->have = 0; }

static uint16_t le16(const uint8_t *p) { return (uint16_t)((unsigned)p[0] | ((unsigned)p[1] << 8)); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint64_t le64(const uint8_t *p) { return (uint64_t)le32(p) | ((uint64_t)le32(p + 4) << 32); }
static uint16_t be16(const uint8_t *p) { return (uint16_t)(((unsigned)p[0] << 8) | p[1]); }
static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static int is_tag(const uint8_t *p, const char *tag) { return memcmp(p, tag, 4) == 0; }
static uint64_t default_mask(uint32_t ch) {
    switch (ch) {
    case 1: return MAKTABASAUTI_LAYOUT_MONO;
    case 2: return MAKTABASAUTI_LAYOUT_STEREO;
    case 6: return MAKTABASAUTI_LAYOUT_5_1;
    case 8: return MAKTABASAUTI_LAYOUT_7_1;
    default: return 0;
    }
}
static unsigned mask_bits(uint32_t m) { unsigned n = 0; while (m) { n += m & 1u; m >>= 1; } return n; }

/* ---- skaner naglowka: odczyt na bezwzglednych przesunieciach, z prefiksu albo z wejscia ---- */
typedef struct {
    const maktabasauti_host_t *h; maktabasauti_reader_t *rd;
    uint8_t pre[PREFIX_BYTES]; size_t pre_n;
    uint64_t pos;                                                  /* pozycja wejscia (bajty zuzyte lub przewiniete) */
    int seekable;
} scan_t;

static maktabasauti_result_t sc_move(scan_t *s, uint64_t off) {
    if (s->pos == off) return MAKTABASAUTI_OK;
    if (s->seekable) {
        const int64_t r = s->h->seek(s->h->user, s->rd, (int64_t)off, 0);
        if (r < 0) return r == MAKTABASAUTI_E_OUT_OF_RANGE ? MAKTABASAUTI_E_UNSUPPORTED_FORMAT : (maktabasauti_result_t)r;   /* chunk poza koncem pliku = uszkodzony naglowek */
        s->pos = off;
        return MAKTABASAUTI_OK;
    }
    if (off < s->pos) return MAKTABASAUTI_E_NOT_SEEKABLE;
    while (s->pos < off) {
        uint8_t tmp[256]; const uint64_t left = off - s->pos; const size_t want = left < sizeof tmp ? (size_t)left : sizeof tmp;
        const int64_t m = s->h->read(s->h->user, s->rd, tmp, want);
        if (m < 0) return (maktabasauti_result_t)m;
        if (m == 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        s->pos += (uint64_t)m;
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t sc_fetch(scan_t *s, uint64_t off, void *dst, size_t len) {
    uint8_t *o = (uint8_t *)dst; maktabasauti_result_t r;
    if (off + len <= s->pre_n) { memcpy(dst, s->pre + off, len); return MAKTABASAUTI_OK; }
    r = sc_move(s, off);
    if (r != MAKTABASAUTI_OK) return r;
    while (len) {
        const int64_t m = s->h->read(s->h->user, s->rd, o, len);
        if (m < 0) return (maktabasauti_result_t)m;
        if (m == 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;                                   /* naglowek urwany */
        o += m; len -= (size_t)m; s->pos += (uint64_t)m;
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t sc_begin(scan_t *s, const maktabasauti_host_t *h, maktabasauti_reader_t *rd) {
    int64_t n; const uint32_t fl = h->input_flags ? h->input_flags(h->user, rd) : 0u;
    memset(s->pre, 0, sizeof s->pre);                                                              /* nic nie czytamy spoza pre_n, ale bufor ma byc okreslony */
    s->h = h; s->rd = rd; s->pos = 0; s->seekable = (fl & MAKTABASAUTI_INPUT_SEEKABLE) != 0;
    n = h->peek(h->user, rd, s->pre, sizeof s->pre);
    if (n < 0) return (maktabasauti_result_t)n;
    s->pre_n = (size_t)n;
    return MAKTABASAUTI_OK;
}

/* ---- G.711 (ITU-T): mu-law i A-law -> 16 bit ze znakiem; wzor implementacji referencyjnej Sun (g711.c, domena publiczna), tablice tylko z definicji segmentow ---- */
static int g711_ulaw(uint8_t u) {
    int t; u = (uint8_t)~u;
    t = (((int)u & 0x0f) << 3) + 0x84;
    t <<= ((int)u & 0x70) >> 4;
    return (u & 0x80u) ? 0x84 - t : t - 0x84;
}
static int g711_alaw(uint8_t a) {
    int t, seg; a ^= 0x55u;
    t = ((int)a & 0x0f) << 4;
    seg = ((int)a & 0x70) >> 4;
    if (seg == 0) t += 8;
    else { t += 0x108; if (seg > 1) t <<= seg - 1; }
    return (a & 0x80u) ? t : -t;
}

/* ---- wspolny stan odczytu ---- */
typedef struct {
    const maktabasauti_host_t *host; maktabasauti_reader_t *rd; stage_t st;
    uint32_t channels, bits, width; int kind;                         /* kind: 0 = WAV PCM albo AIFF-C raw (8 bit offset-binary), 1 = WAV float, 2 = AIFF / AU big-endian, 3 = AIFF little-endian (sowt), 4 = G.711 mu-law, 5 = G.711 A-law, 6 = AIFF-C / AU big-endian float */
    uint64_t channel_mask; int have_mask;                             /* have_mask: WAV extensible albo AIFF CHAN podal maske (takze 0); inaczej uklad domyslny */
    uint32_t prec;                                                    /* precyzja WAV do info; 0 = nie raportuj (AIFF, AU). Maska PCM tylko gdy 0 < prec < bits */
    uint64_t data_off, total, pos; int seekable, total_known;
    int partial_tail; /* AU/raw with known byte length ending inside a frame */
    int check_stream_tail; /* AU/raw with no byte length: inspect buffered bytes at EOF */
    maktabasauti_result_t pend;
} pcm_t;

static void fill_info(maktabasauti_stream_info_t *info, const pcm_t *p, uint32_t rate, const char *container) {
    memset(info, 0, sizeof *info);
    info->struct_size = sizeof *info;
    info->sample_rate = rate; info->channels = p->channels; info->channel_mask = p->have_mask ? p->channel_mask : default_mask(p->channels);
    info->native_format = MAKTABASAUTI_FORMAT_F32;
    info->bits_per_sample = p->prec;
    info->total_frames = (p->total_known && p->total) ? p->total : MAKTABASAUTI_UNKNOWN_LENGTH;
    info->flags = (p->seekable ? MAKTABASAUTI_STREAM_SEEKABLE : 0u) | (p->kind == 4 || p->kind == 5 ? 0u : MAKTABASAUTI_STREAM_LOSSLESS);
    strncpy(info->codec_name, p->kind == 4 ? "g711-ulaw" : p->kind == 5 ? "g711-alaw" : "pcm", sizeof info->codec_name - 1u);
    strncpy(info->container_name, container, sizeof info->container_name - 1u);
}

static float sample_value(const pcm_t *p, const uint8_t *v) {
    switch (p->kind) {
    case 4: return (float)g711_ulaw(v[0]) / 32768.0f;
    case 5: return (float)g711_alaw(v[0]) / 32768.0f;
    case 1:
        if (p->bits == 32u) { uint32_t raw = le32(v); float x; memcpy(&x, &raw, 4); return isfinite(x) ? x : 0.0f; }
        else { uint64_t raw = (uint64_t)le32(v) | ((uint64_t)le32(v + 4) << 32); double x; memcpy(&x, &raw, 8); return x >= -FLT_MAX && x <= FLT_MAX ? (float)x : 0.0f; }
    case 6:
        if (p->bits == 32u) { uint32_t raw = be32(v); float x; memcpy(&x, &raw, 4); return isfinite(x) ? x : 0.0f; }
        else { uint64_t raw = ((uint64_t)be32(v) << 32) | be32(v + 4); double x; memcpy(&x, &raw, 8); return x >= -FLT_MAX && x <= FLT_MAX ? (float)x : 0.0f; }
    case 0: {
        uint32_t raw = p->bits == 8u ? v[0] : p->bits == 16u ? le16(v) : p->bits == 24u ? ((uint32_t)v[0] | ((uint32_t)v[1] << 8) | ((uint32_t)v[2] << 16)) : le32(v);
        if (p->prec && p->prec < p->bits) raw &= ~((1u << (p->bits - p->prec)) - 1u);             /* wyrownanie do lewej: dolne bity kontenera nie naleza do probki */
        if (p->bits == 8u) return ((float)raw - 128.0f) / 128.0f;
        return (float)(int32_t)(raw << (32u - p->bits)) / 2147483648.0f; }
    default: {
        uint32_t raw = 0; unsigned j; const uint64_t sign = UINT64_C(1) << (p->bits - 1u); int64_t value;
        for (j = 0; j < p->width; j++) { if (p->kind == 3) raw |= (uint32_t)v[j] << (8u * j); else raw = (raw << 8) | v[j]; }
        value = (raw & sign) ? (int64_t)raw - (int64_t)(sign * 2u) : (int64_t)raw;
        return (float)((double)value / (double)sign);
    }
    }
}

static maktabasauti_result_t MAKTABASAUTI_CALL pcm_read(void *state, void *dst, size_t n, size_t *frames) {
    pcm_t *p = (pcm_t *)state; float *o = (float *)dst; const size_t fb = (size_t)p->channels * p->width; size_t done = 0; maktabasauti_result_t r = MAKTABASAUTI_OK;
    *frames = 0;
    if (p->pend != MAKTABASAUTI_OK) return p->pend;
    while (done < n) {
        size_t k, i, avail_f, want = n - done;
        if (p->total_known && p->pos >= p->total) {
            r = p->partial_tail ? MAKTABASAUTI_E_TRUNCATED : MAKTABASAUTI_EOF;
            break;
        }
        if (p->total_known && (uint64_t)want > p->total - p->pos) want = (size_t)(p->total - p->pos);
        if (want > STAGE_BYTES / fb) want = STAGE_BYTES / fb;
        r = st_need(p->host, p->rd, &p->st, fb);
        if (r == MAKTABASAUTI_EOF) {
            if (p->total_known || (p->check_stream_tail && st_avail(&p->st)))
                r = MAKTABASAUTI_E_TRUNCATED;
            break;
        }
        if (r != MAKTABASAUTI_OK) break;
        avail_f = st_avail(&p->st) / fb;
        if (want > avail_f) want = avail_f;
        for (k = 0; k < want; k++) {
            const uint8_t *s = p->st.buf + p->st.at + k * fb;
            for (i = 0; i < p->channels; i++) o[(done + k) * p->channels + i] = sample_value(p, s + (size_t)i * p->width);
        }
        p->st.at += want * fb; p->pos += want; done += want; r = MAKTABASAUTI_OK;
    }
    *frames = done;
    if (done) { if (r == MAKTABASAUTI_E_TRUNCATED) p->pend = r; return MAKTABASAUTI_OK; }       /* blad po wydanych ramkach: najpierw ramki, blad przy nastepnym wywolaniu */
    if (r == MAKTABASAUTI_E_TRUNCATED) p->pend = r;
    return r;
}
static maktabasauti_result_t pcm_goto(pcm_t *p, uint64_t frame) {
    const uint64_t off = p->data_off + frame * p->channels * p->width;
    if (p->host->seek(p->host->user, p->rd, (int64_t)off, 0) < 0) return MAKTABASAUTI_E_NOT_SEEKABLE;
    st_clear(&p->st); p->pos = frame; p->pend = MAKTABASAUTI_OK;
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL pcm_seek(void *state, uint64_t frame, uint32_t flags, uint64_t *actual) {
    pcm_t *p = (pcm_t *)state; maktabasauti_result_t r; (void)flags;
    if (!p->seekable) return MAKTABASAUTI_E_NOT_SEEKABLE;
    if (p->total_known && frame > p->total) return MAKTABASAUTI_E_OUT_OF_RANGE;
    r = pcm_goto(p, frame);
    if (r == MAKTABASAUTI_OK) *actual = frame;
    return r;
}
static maktabasauti_result_t MAKTABASAUTI_CALL pcm_reset(void *state) { pcm_t *p = (pcm_t *)state; return p->seekable ? pcm_goto(p, 0) : MAKTABASAUTI_E_NOT_SEEKABLE; }
static maktabasauti_result_t MAKTABASAUTI_CALL pcm_flush(void *state) { ((pcm_t *)state)->pend = MAKTABASAUTI_OK; return MAKTABASAUTI_OK; }
static const char *MAKTABASAUTI_CALL pcm_last_error(const void *state) { (void)state; return NULL; }
static void MAKTABASAUTI_CALL pcm_close(void *state) { pcm_t *p = (pcm_t *)state; if (p) p->host->free(p->host->user, p); }

/* po udanym skanie: ustawia wejscie na poczatku danych i buduje stan */
static maktabasauti_result_t pcm_finish(scan_t *s, const maktabasauti_host_t *h, maktabasauti_reader_t *rd, pcm_t *proto, uint32_t rate, const char *container,
                                        maktabasauti_stream_info_t *info, void **state) {
    pcm_t *p; maktabasauti_result_t r;
    r = sc_move(s, proto->data_off);
    if (r != MAKTABASAUTI_OK) return r;
    p = (pcm_t *)h->alloc(h->user, sizeof *p);
    if (!p) return MAKTABASAUTI_E_NO_MEMORY;
    *p = *proto;
    p->host = h; p->rd = rd; p->seekable = s->seekable;
    fill_info(info, p, rate, container);
    *state = p;
    return MAKTABASAUTI_OK;
}

/* ====================================================================== WAV ====================================================================== */
static int wave_form(const uint8_t *p) { return is_tag(p, "RIFF") || is_tag(p, "RF64") || is_tag(p, "BW64"); }
static int32_t MAKTABASAUTI_CALL wav_probe(const maktabasauti_codec_t *self, const uint8_t *p, size_t n, const char *hint) {
    (void)self; (void)hint;
    return (p && n >= 12u && wave_form(p) && is_tag(p + 8, "WAVE")) ? 50 : 0;
}
typedef struct {
    uint32_t id, used;
    uint64_t size;
} ds64_entry;

/* Stable byte-wise radix sort preserves the order of repeated IDs.
 * Four passes leave the result in the first half of the allocation. */
static void ds64_sort(ds64_entry *rows, unsigned n) {
    ds64_entry *tmp = rows + n;
    for (unsigned shift = 0; shift < 32; shift += 8) {
        unsigned offsets[256] = {0};
        for (unsigned i = 0; i < n; ++i) ++offsets[(rows[i].id >> shift) & 255u];
        unsigned pos = 0;
        for (unsigned i = 0; i < 256; ++i) {
            unsigned count = offsets[i];
            offsets[i] = pos;
            pos += count;
        }
        for (unsigned i = 0; i < n; ++i)
            tmp[offsets[(rows[i].id >> shift) & 255u]++] = rows[i];
        ds64_entry *swap = rows; rows = tmp; tmp = swap;
    }
}

static int ds64_take(ds64_entry *rows, unsigned n, uint32_t id, uint64_t *size) {
    unsigned lo = 0, hi = n;
    while (lo < hi) {
        unsigned mid = lo + (hi - lo) / 2;
        if (rows[mid].id < id) lo = mid + 1;
        else hi = mid;
    }
    if (lo == n || rows[lo].id != id) return 0;
    /* Only the first row for an ID holds the number already consumed. */
    unsigned next = lo + rows[lo].used;
    if (next >= n || rows[next].id != id) return 0;
    ++rows[lo].used;
    *size = rows[next].size;
    return 1;
}

static maktabasauti_result_t wav_scan(const maktabasauti_host_t *h, maktabasauti_reader_t *rd,
                                     maktabasauti_stream_info_t *info, void **state, ds64_entry **table) {
    scan_t s; pcm_t proto; uint8_t hd[12], ch[8], body[40] = { 0 }; maktabasauti_result_t r;
    uint64_t riff_end, off = 12, data_sz = 0, size_in = 0, ds64_data = 0, frame_limit = 0;
    unsigned chunks = 0, over_n = 0;
    uint32_t riff_sz, rate = 0, align = 0, chan_mask = 0; unsigned format = 0, channels = 0, bits = 0, valid = 0;
    int fmt_seen = 0, data_seen = 0, data_unbounded = 0, placeholder, extensible = 0, fact_seen = 0, rf64 = 0, ds64_seen = 0;
    *state = NULL;
    r = sc_begin(&s, h, rd);
    if (r != MAKTABASAUTI_OK) return r;
    if (s.pre_n < sizeof hd || !wave_form(s.pre) || !is_tag(s.pre + 8, "WAVE")) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    memcpy(hd, s.pre, sizeof hd);
    rf64 = !is_tag(hd, "RIFF");
    riff_sz = le32(hd + 4);
    placeholder = riff_sz == 0u || riff_sz == 0xffffffffu;                                       /* RIFF 0 / 0xFFFFFFFF: zapis strumieniowy, chyba ze ds64 poda rozmiar */
    riff_end = placeholder ? UINT64_MAX : (uint64_t)riff_sz + 8u;
    if (!placeholder && riff_end < 12u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    memset(&proto, 0, sizeof proto);
    while (off <= riff_end && riff_end - off >= 8u && chunks++ < MAX_CHUNKS) {
        uint32_t sz32; uint64_t sz, start, step;
        r = sc_fetch(&s, off, ch, sizeof ch);
        if (r != MAKTABASAUTI_OK) return r;
        sz32 = le32(ch + 4); start = off + 8u; sz = sz32;
        if (sz32 == 0xffffffffu && ds64_seen) {
            if (is_tag(ch, "data")) sz = ds64_data;                                              /* rozmiar data jest polem ds64, nie wpisem tabeli */
            else if (!ds64_take(*table, over_n, le32(ch), &sz)) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        } else if (sz32 == 0xffffffffu && rf64) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;       /* RF64/BW64 bez wczesniejszego ds64 */
        if (!placeholder && sz > riff_end - start) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        if (is_tag(ch, "fmt ")) {
            if (sz < 16u || fmt_seen) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
            r = sc_fetch(&s, start, body, sz >= 40u ? 40u : 16u);
            if (r != MAKTABASAUTI_OK) return r;
            format = le16(body); channels = le16(body + 2); rate = le32(body + 4); align = le16(body + 12); bits = le16(body + 14);
            if (format == 0xfffeu) {
                static const uint8_t guid_tail[12] = { 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71 };
                if (sz < 40u || le16(body + 16) < 22u || le16(body + 16) > sz - 18u || memcmp(body + 28, guid_tail, 12) != 0 || le16(body + 18) == 0u || le16(body + 18) > bits || body[26] != 0 || body[27] != 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
                chan_mask = le32(body + 20); valid = le16(body + 18); extensible = 1;                 /* dwChannelMask; probki juz sa w kolejnosci bitow */
                format = le16(body + 24);
            }
            fmt_seen = 1;
        } else if (is_tag(ch, "data") && !data_seen) {
            proto.data_off = start; data_sz = sz; data_seen = 1; data_unbounded = sz32 == 0xffffffffu && !ds64_seen;
        } else if (is_tag(ch, "fact") && !fact_seen && sz >= 4u) {
            uint8_t fb[4]; uint32_t n;
            r = sc_fetch(&s, start, fb, 4);
            if (r != MAKTABASAUTI_OK) return r;
            n = le32(fb); fact_seen = 1;                                                       /* 0 nie jest limitem; drugi fact nie nadpisuje pierwszego */
            if (n && (!frame_limit || (uint64_t)n < frame_limit)) frame_limit = n;
        } else if (is_tag(ch, "ds64") && !ds64_seen) {
            uint8_t db[28]; uint64_t riff64, samples, fit; uint32_t ntab; unsigned k;
            if (sz32 < 28u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
            r = sc_fetch(&s, start, db, 28);
            if (r != MAKTABASAUTI_OK) return r;
            riff64 = le64(db); ds64_data = le64(db + 8); samples = le64(db + 16); ntab = le32(db + 24);
            fit = (sz - 28u) / 12u;                                                            /* wpis tabeli: 4 B identyfikatora i 8 B rozmiaru */
            if ((uint64_t)ntab > fit) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
            if (samples && (!frame_limit || samples < frame_limit)) frame_limit = samples;
            if (ntab > MAX_CHUNKS) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
            if (ntab) {
                *table = h->alloc(h->user, 2u * ntab * sizeof(ds64_entry));
                if (!*table) return MAKTABASAUTI_E_NO_MEMORY;
            }
            for (k = 0; k < ntab; k++) {
                uint8_t row[12];
                r = sc_fetch(&s, start + 28u + (uint64_t)k * 12u, row, 12);
                if (r != MAKTABASAUTI_OK) return r;
                (*table)[k] = (ds64_entry){le32(row), 0, le64(row + 4)};
            }
            if (ntab > 1) ds64_sort(*table, ntab);
            over_n = ntab; ds64_seen = 1;
            if (rf64 || placeholder) {                                                         /* rozmiar 32-bitowy nie niesie dlugosci pliku */
                if (riff64 < 4u || riff64 > UINT64_MAX - 8u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
                riff_end = riff64 + 8u; placeholder = 0;
            }
        }
        if (fmt_seen && data_seen) break;
        if (data_seen && !fmt_seen && !s.seekable) return MAKTABASAUTI_E_NOT_SEEKABLE;           /* fmt za danymi: trzeba wrocic */
        if (sz32 == 0xffffffffu && placeholder) break;                                           /* chunk bez konca: nic za nim */
        step = sz + (sz & 1u);
        if (!placeholder && step > riff_end - start) break;
        off = start + step;
    }
    if (rf64 && !ds64_seen) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (!fmt_seen || !data_seen) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (!rate || channels == 0u || channels > 32u || !((format == 1u && (bits == 8u || bits == 16u || bits == 24u || bits == 32u)) || (format == 3u && (bits == 32u || bits == 64u)) || ((format == 6u || format == 7u) && bits == 8u)) ||
        align != channels * (bits / 8u)) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    proto.channels = channels; proto.bits = bits; proto.width = bits / 8u; proto.kind = format == 3u ? 1 : format == 6u ? 5 : format == 7u ? 4 : 0;   /* WAVE_FORMAT_ALAW = 6, WAVE_FORMAT_MULAW = 7 */
    proto.prec = extensible ? valid : bits;
    if (extensible) { proto.have_mask = 1; proto.channel_mask = (chan_mask && mask_bits(chan_mask) == channels) ? chan_mask : 0; }
    if (data_unbounded || (placeholder && data_sz == 0u)) {                                     /* dlugosc = reszta wejscia; 0xFFFFFFFF po ds64 jest prawdziwym rozmiarem */
        const int64_t sz_in = h->size ? h->size(h->user, rd) : -1;
        if (sz_in >= 0 && (uint64_t)sz_in >= proto.data_off) { size_in = (uint64_t)sz_in - proto.data_off; proto.total = size_in / align; proto.total_known = 1; }
        else { proto.total = 0; proto.total_known = 0; }
    } else {
        if (data_sz % align) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        proto.total = data_sz / align; proto.total_known = 1;
    }
    if (frame_limit) {                                                                 /* fact / sampleCount nie wydluzaja: krotszy limit, albo jedyna dlugosc */
        if (!proto.total_known) { proto.total = frame_limit; proto.total_known = 1; }
        else if (frame_limit < proto.total) proto.total = frame_limit;
    }
    return pcm_finish(&s, h, rd, &proto, rate, "wav", info, state);
}

static maktabasauti_result_t MAKTABASAUTI_CALL wav_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *h, maktabasauti_reader_t *rd, maktabasauti_stream_info_t *info, void **state) {
    ds64_entry *table = NULL;
    (void)self;
    maktabasauti_result_t result = wav_scan(h, rd, info, state, &table);
    if (table) h->free(h->user, table);
    return result;
}

/* ====================================================================== AIFF ====================================================================== */
static uint32_t parse_rate(const uint8_t *p) {
    const unsigned exp = be16(p);
    uint64_t mantissa; double rate; uint32_t rounded;
    if (exp == 0 || exp >= 0x7fffu || (exp & 0x8000u)) return 0;
    mantissa = ((uint64_t)be32(p + 2) << 32) | be32(p + 6);
    if (!(mantissa & UINT64_C(0x8000000000000000))) return 0;
    rate = ldexp((double)mantissa, (int)exp - 16383 - 63);
    if (!isfinite(rate) || rate < 1000.0 || rate > 384000.0) return 0;
    rounded = (uint32_t)(rate + 0.5);
    return fabs(rate - (double)rounded) < 0.01 ? rounded : 0;
}
/* Znacznik AudioChannelLayout, ktorego udokumentowana kolejnosc jest rosnaca kolejnosc bitow WAVE. 0 = nie publikowac tej maski. */
static uint32_t aiff_layout_mask(uint32_t tag) {
    switch (tag) {
    case (100u << 16) | 1u: return (uint32_t)MAKTABASAUTI_CH_FC;                                                                 /* mono: Center */
    case (101u << 16) | 2u: return (uint32_t)MAKTABASAUTI_LAYOUT_STEREO;                                                       /* L R */
    case (102u << 16) | 2u: return (uint32_t)MAKTABASAUTI_LAYOUT_STEREO;                                                       /* sluchawki: L R, bez osobnego bitu */
    case (108u << 16) | 4u: return (uint32_t)(MAKTABASAUTI_CH_FL | MAKTABASAUTI_CH_FR | MAKTABASAUTI_CH_BL | MAKTABASAUTI_CH_BR); /* L R Ls Rs */
    case (113u << 16) | 3u: return (uint32_t)(MAKTABASAUTI_CH_FL | MAKTABASAUTI_CH_FR | MAKTABASAUTI_CH_FC);                     /* L R C */
    case (115u << 16) | 4u: return (uint32_t)(MAKTABASAUTI_CH_FL | MAKTABASAUTI_CH_FR | MAKTABASAUTI_CH_FC | MAKTABASAUTI_CH_BC); /* L R C Cs */
    case (117u << 16) | 5u: return (uint32_t)(MAKTABASAUTI_CH_FL | MAKTABASAUTI_CH_FR | MAKTABASAUTI_CH_FC | MAKTABASAUTI_CH_BL | MAKTABASAUTI_CH_BR); /* L R C Ls Rs */
    case (121u << 16) | 6u: return (uint32_t)MAKTABASAUTI_LAYOUT_5_1;                                                           /* L R C LFE Ls Rs; ten sam numer: AudioUnit 5.1, WAVE 5.1 A */
    case (125u << 16) | 7u: return (uint32_t)(MAKTABASAUTI_LAYOUT_5_1 | MAKTABASAUTI_CH_BC);                                    /* L R C LFE Ls Rs Cs */
    case (126u << 16) | 8u: return 0xffu;                                                                                       /* L R C LFE Ls Rs Lc Rc */
    default: return 0;
    }
}
/* 1: *mask do sprawdzenia z liczba kanalow. 2: CHAN odczytany, maska 0. -1: blad wejscia w *err. */
static int aiff_chan_take(scan_t *s, uint64_t at, uint32_t size, uint32_t *mask, maktabasauti_result_t *err) {
    uint8_t hb[12]; maktabasauti_result_t r; uint32_t tag, nd, i, acc, prev;
    r = sc_fetch(s, at, hb, 12);
    if (r != MAKTABASAUTI_OK) { *err = r; return -1; }
    tag = be32(hb); nd = be32(hb + 8);
    if (nd > 32u || (uint64_t)nd * 20u > (uint64_t)size - 12u) return 2;                         /* opis 20 B: etykieta, flagi, trzy floaty */
    if (tag == 0x00010000u) {                                                                   /* UseChannelBitmap: kolejnosc bitow, QA1638 */
        if (nd) return 2;
        *mask = be32(hb + 4); return 1;
    }
    if (tag == 0u) {                                                                            /* UseChannelDescriptions: etykiety 1..18 to bity 0..17 */
        if (!nd) return 2;
        acc = 0; prev = 0;
        for (i = 0; i < nd; i++) {
            uint8_t d[20]; uint32_t label, flags;
            r = sc_fetch(s, at + 12u + (uint64_t)i * 20u, d, 20);
            if (r != MAKTABASAUTI_OK) { *err = r; return -1; }
            label = be32(d); flags = be32(d + 4);
            if (flags || label < 1u || label > 18u || (i && label <= prev)) return 2;           /* inna kolejnosc: nie przestawiamy probek */
            prev = label; acc |= 1u << (label - 1u);
        }
        *mask = acc; return 1;
    }
    acc = aiff_layout_mask(tag);
    if (!acc || nd) return 2;
    *mask = acc; return 1;
}
static int32_t MAKTABASAUTI_CALL aiff_probe(const maktabasauti_codec_t *self, const uint8_t *p, size_t n, const char *hint) {
    (void)self; (void)hint;
    return (p && n >= 12u && is_tag(p, "FORM") && (is_tag(p + 8, "AIFF") || is_tag(p + 8, "AIFC"))) ? 50 : 0;
}
static maktabasauti_result_t MAKTABASAUTI_CALL aiff_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *h, maktabasauti_reader_t *rd, maktabasauti_stream_info_t *info, void **state) {
    scan_t s; pcm_t proto; uint8_t ch[8], body[22] = { 0 }; maktabasauti_result_t r; uint64_t end, off = 12, pcm_bytes = 0; unsigned chunks = 0;
    uint32_t form_size, frames = 0, rate = 0, channels = 0, bits = 0, chan_mask = 0; int aifc, saw_comm = 0, saw_ssnd = 0, little = 0, law = 0, flt = 0, raw8 = 0, chan_mode = 0;
    (void)self; *state = NULL;
    r = sc_begin(&s, h, rd);
    if (r != MAKTABASAUTI_OK) return r;
    if (s.pre_n < 12u || !is_tag(s.pre, "FORM") || !(is_tag(s.pre + 8, "AIFF") || is_tag(s.pre + 8, "AIFC"))) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    aifc = is_tag(s.pre + 8, "AIFC");
    form_size = be32(s.pre + 4);
    if (form_size < 4u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    end = 8u + (uint64_t)form_size;
    memset(&proto, 0, sizeof proto);
    while (end - off >= 8u && off + 8u <= end && chunks++ < MAX_CHUNKS) {
        uint32_t size; uint64_t body_at;
        r = sc_fetch(&s, off, ch, sizeof ch);
        if (r != MAKTABASAUTI_OK) return r;
        size = be32(ch + 4); off += 8u; body_at = off;
        if ((uint64_t)size > end - off) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        if (is_tag(ch, "COMM")) {
            const uint32_t need = aifc ? 22u : 18u;
            if (saw_comm++ || size < need) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
            r = sc_fetch(&s, body_at, body, need);
            if (r != MAKTABASAUTI_OK) return r;
            channels = be16(body); frames = be32(body + 2); bits = be16(body + 6); rate = parse_rate(body + 8);
            if (aifc) {
                if (is_tag(body + 18, "sowt")) little = 1;
                else if (is_tag(body + 18, "ulaw") || is_tag(body + 18, "ULAW")) law = 4;               /* G.711 w AIFF-C: sampleSize 16 (rozmiar po dekodowaniu), w pliku 8 bit na probke */
                else if (is_tag(body + 18, "alaw") || is_tag(body + 18, "ALAW")) law = 5;
                else if (is_tag(body + 18, "fl32")) flt = 32;                                           /* Apple: IEEE 754, starszy bajt pierwszy */
                else if (is_tag(body + 18, "fl64")) flt = 64;
                else if (is_tag(body + 18, "raw ")) raw8 = 1;                                           /* Apple: 8 bit offset-binary, 128 = cisza */
                else if (!is_tag(body + 18, "NONE")) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
            }
        } else if (is_tag(ch, "SSND")) {
            uint32_t offset;
            if (saw_ssnd++ || size < 8u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
            r = sc_fetch(&s, body_at, body, 8u);
            if (r != MAKTABASAUTI_OK) return r;
            offset = be32(body);
            if ((uint64_t)offset > (uint64_t)size - 8u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
            proto.data_off = body_at + 8u + offset;
            pcm_bytes = (uint64_t)size - 8u - offset;
        } else if (is_tag(ch, "CHAN") && !chan_mode && size >= 12u) {
            maktabasauti_result_t err = MAKTABASAUTI_OK; const int took = aiff_chan_take(&s, body_at, size, &chan_mask, &err);
            if (took < 0) return err;
            chan_mode = took;
        }
        if (saw_comm && saw_ssnd) break;
        if (saw_ssnd && !saw_comm && !s.seekable) return MAKTABASAUTI_E_NOT_SEEKABLE;            /* COMM za danymi: trzeba wrocic */
        off += size;
        if (size & 1u) { if (off >= end) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT; ++off; }
    }
    if (law && bits != 16u && bits != 8u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (law) bits = 8u;                                                                         /* w pliku bajt na probke */
    if (flt == 32 && bits != 32u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (flt == 64 && bits != 64u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (raw8 && bits != 8u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (!saw_comm || !saw_ssnd || !frames || !rate || channels < 1u || channels > 32u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (!flt && bits != 8u && bits != 16u && bits != 24u && bits != 32u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if ((uint64_t)frames > pcm_bytes / ((uint64_t)(bits / 8u) * channels)) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    proto.channels = channels; proto.bits = bits; proto.width = bits / 8u; proto.kind = raw8 ? 0 : flt ? 6 : law ? law : little ? 3 : 2; proto.total = frames; proto.total_known = 1;
    if (chan_mode) { proto.have_mask = 1; proto.channel_mask = (chan_mode == 1 && chan_mask && mask_bits(chan_mask) == channels) ? chan_mask : 0; }
    return pcm_finish(&s, h, rd, &proto, rate, "aiff", info, state);
}

/* ======================================================================= AU ======================================================================= */
static void pcm_set_extent(pcm_t *p, uint64_t bytes, uint32_t align) {
    p->total = bytes / align;
    p->total_known = 1;
    p->partial_tail = bytes % align != 0;
}

#define AU_HEADER_MAX (16u << 20)
static int32_t MAKTABASAUTI_CALL au_probe(const maktabasauti_codec_t *self, const uint8_t *p, size_t n, const char *hint) {
    (void)self; (void)hint;
    return (p && n >= 24u && !memcmp(p, ".snd", 4)) ? 50 : 0;
}
static maktabasauti_result_t MAKTABASAUTI_CALL au_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *h, maktabasauti_reader_t *rd, maktabasauti_stream_info_t *info, void **state) {
    scan_t s; pcm_t proto; maktabasauti_result_t r; uint32_t off, size, enc, rate, channels, align; uint64_t size_in = 0;
    (void)self; *state = NULL;
    r = sc_begin(&s, h, rd);
    if (r != MAKTABASAUTI_OK) return r;
    if (s.pre_n < 24u || memcmp(s.pre, ".snd", 4) != 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    off = be32(s.pre + 4); size = be32(s.pre + 8); enc = be32(s.pre + 12); rate = be32(s.pre + 16); channels = be32(s.pre + 20);
    if (off < 24u || off > AU_HEADER_MAX || rate < 1u || rate > 768000u || channels < 1u || channels > 32u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    memset(&proto, 0, sizeof proto);
    switch (enc) {
    case 1: proto.kind = 4; proto.bits = 8u; break;                                             /* G.711 mu-law */
    case 27: proto.kind = 5; proto.bits = 8u; break;                                            /* G.711 A-law */
    case 2: proto.kind = 2; proto.bits = 8u; break;
    case 3: proto.kind = 2; proto.bits = 16u; break;
    case 4: proto.kind = 2; proto.bits = 24u; break;
    case 5: proto.kind = 2; proto.bits = 32u; break;
    case 6: proto.kind = 6; proto.bits = 32u; break;
    case 7: proto.kind = 6; proto.bits = 64u; break;
    default: return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;                                          /* ADPCM (G.721 / G.723), ... */
    }
    proto.channels = channels; proto.width = proto.bits / 8u; align = channels * proto.width; proto.data_off = off;
    if (size == UINT32_MAX) {
        const int64_t sz_in = h->size ? h->size(h->user, rd) : -1;
        if (sz_in >= 0 && (uint64_t)sz_in >= off) size_in = (uint64_t)sz_in - off;
        else proto.check_stream_tail = 1;
    } else size_in = size;
    if (!proto.check_stream_tail) pcm_set_extent(&proto, size_in, align);
    return pcm_finish(&s, h, rd, &proto, rate, "au", info, state);
}


/* ================================================ G.711 BEZ NAGLOWKA (.ul / .al) ================================================
 * Surowy strumien bajtow mu-law / A-law nie niesie czestotliwosci ani liczby kanalow: opcje `raw.rate` (domyslnie 8000) i `raw.channels` (domyslnie 1, najwyzej 8; kanaly przeplatane).
 * Rozpoznanie tylko po rozszerzeniu z `name_hint` (ul, ulaw, mulaw, pcmu / al, alaw, pcma) z NISKA pewnoscia (10), wiec kazdy kontener z naglowkiem wygrywa; bez podpowiedzi kodek trzeba
 * wymusic nazwa (`g711-ulaw-raw`, `g711-alaw-raw`). */
static int hint_ext_is(const char *hint, const char *const *list) {
    const char *dot; size_t i, j;
    if (!hint) return 0;
    dot = strrchr(hint, '.'); dot = dot ? dot + 1 : hint;
    for (i = 0; list[i]; i++) {
        for (j = 0; list[i][j] && dot[j]; j++) { char c = dot[j]; if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a'); if (c != list[i][j]) break; }
        if (!list[i][j] && !dot[j]) return 1;
    }
    return 0;
}
static int32_t MAKTABASAUTI_CALL raw_ulaw_probe(const maktabasauti_codec_t *self, const uint8_t *p, size_t n, const char *hint) {
    static const char *const ext[] = { "ul", "ulaw", "mulaw", "pcmu", NULL };
    (void)self; (void)p; (void)n;
    return hint_ext_is(hint, ext) ? 10 : 0;
}
static int32_t MAKTABASAUTI_CALL raw_alaw_probe(const maktabasauti_codec_t *self, const uint8_t *p, size_t n, const char *hint) {
    static const char *const ext[] = { "al", "alaw", "pcma", NULL };
    (void)self; (void)p; (void)n;
    return hint_ext_is(hint, ext) ? 10 : 0;
}
static maktabasauti_result_t raw_option(const maktabasauti_host_t *h, const char *key, uint32_t def, uint32_t lo, uint32_t hi, uint32_t *out) {
    const char *v = h->option ? h->option(h->user, key) : NULL; char *end; unsigned long x;
    *out = def;
    if (!v || !v[0]) return MAKTABASAUTI_OK;
    x = strtoul(v, &end, 10);
    if (*end || x < lo || x > hi) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    *out = (uint32_t)x;
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t raw_law_open(const maktabasauti_host_t *h, maktabasauti_reader_t *rd, maktabasauti_stream_info_t *info, void **state, int kind) {
    scan_t s; pcm_t proto; maktabasauti_result_t r; uint32_t rate, channels; int64_t size;
    *state = NULL;
    r = raw_option(h, "raw.rate", 8000u, 1u, 768000u, &rate); if (r != MAKTABASAUTI_OK) return r;
    r = raw_option(h, "raw.channels", 1u, 1u, 8u, &channels); if (r != MAKTABASAUTI_OK) return r;
    r = sc_begin(&s, h, rd);
    if (r != MAKTABASAUTI_OK) return r;
    memset(&proto, 0, sizeof proto);
    proto.kind = kind; proto.bits = 8u; proto.width = 1u; proto.channels = channels; proto.data_off = 0;
    size = h->size ? h->size(h->user, rd) : -1;
    if (size >= 0) pcm_set_extent(&proto, (uint64_t)size, channels);
    else proto.check_stream_tail = 1;
    return pcm_finish(&s, h, rd, &proto, rate, "raw", info, state);
}
static maktabasauti_result_t MAKTABASAUTI_CALL raw_ulaw_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *h, maktabasauti_reader_t *rd, maktabasauti_stream_info_t *info, void **state) {
    (void)self; return raw_law_open(h, rd, info, state, 4);
}
static maktabasauti_result_t MAKTABASAUTI_CALL raw_alaw_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *h, maktabasauti_reader_t *rd, maktabasauti_stream_info_t *info, void **state) {
    (void)self; return raw_law_open(h, rd, info, state, 5);
}

const maktabasauti_codec_t maktabasauti_pcm_wav_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "wav-pcm", "RIFF/WAVE PCM (streaming)", "maktabasauti_pcm",
    MAKTABASAUTI_CODEC_FLAG_STREAMING | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK, 0u, NULL,
    wav_probe, wav_open, pcm_read, pcm_seek, pcm_reset, pcm_flush, NULL, pcm_last_error, NULL, pcm_close, { NULL }, { NULL }
};
const maktabasauti_codec_t maktabasauti_pcm_aiff_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "aiff-pcm", "AIFF / AIFF-C PCM, raw and float (streaming)", "maktabasauti_pcm",
    MAKTABASAUTI_CODEC_FLAG_STREAMING | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK, 0u, NULL,
    aiff_probe, aiff_open, pcm_read, pcm_seek, pcm_reset, pcm_flush, NULL, pcm_last_error, NULL, pcm_close, { NULL }, { NULL }
};
const maktabasauti_codec_t maktabasauti_pcm_au_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "au-pcm", "Sun/NeXT AU: PCM, IEEE float, G.711 mu-law / A-law (streaming)", "maktabasauti_pcm",
    MAKTABASAUTI_CODEC_FLAG_STREAMING | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK, 0u, NULL,
    au_probe, au_open, pcm_read, pcm_seek, pcm_reset, pcm_flush, NULL, pcm_last_error, NULL, pcm_close, { NULL }, { NULL }
};
const maktabasauti_codec_t maktabasauti_pcm_rawulaw_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "g711-ulaw-raw", "G.711 mu-law without a header (options raw.rate, raw.channels)", "maktabasauti_pcm",
    MAKTABASAUTI_CODEC_FLAG_STREAMING | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK, 0u, NULL,
    raw_ulaw_probe, raw_ulaw_open, pcm_read, pcm_seek, pcm_reset, pcm_flush, NULL, pcm_last_error, NULL, pcm_close, { NULL }, { NULL }
};
const maktabasauti_codec_t maktabasauti_pcm_rawalaw_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "g711-alaw-raw", "G.711 A-law without a header (options raw.rate, raw.channels)", "maktabasauti_pcm",
    MAKTABASAUTI_CODEC_FLAG_STREAMING | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK, 0u, NULL,
    raw_alaw_probe, raw_alaw_open, pcm_read, pcm_seek, pcm_reset, pcm_flush, NULL, pcm_last_error, NULL, pcm_close, { NULL }, { NULL }
};
