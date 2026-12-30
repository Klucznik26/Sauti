/* MaktabaSauti, modul maktabasauti_aac: kontener MP4/M4A/M4B (ISO BMFF, takze fragmentowany) dla wspolnego silnika strumieniowego (maktabasauti_aac_engine.h).
 *
 * Plik jest INDEKSOWANY, nie wczytywany: przy otwarciu przegladane sa pudelka najwyzszego poziomu (naglowki; mdat jest pomijany), zawartosc `moov` i kolejnych `moof` jest czytana
 * pojedynczo, parsowana przez sauti_aac_mp4_index_* i zwalniana, a w pamieci zostaje tylko LISTA JEDNOSTEK DOSTEPU {pozycja, rozmiar} (16 B na probke, jak w kazdym demuxerze MP4).
 * Probka jest pobierana przez seek + read i owijana w ADTS; pozycja kontenera dla punktow kontrolnych to numer probki.  Przyciecie gapless (lista edycji / iTunSMPB) jak w starym adapterze
 * (silnik: trim_skip / avail).  Wejscie PRZEWIJALNE: indeks jak wyzej (dane probek leza gdziekolwiek w mdat).
 * Wejscie NIEPRZEWIJALNE (tryb NA ZYWO, np. fMP4 z sieci): pudelka sa czytane po kolei jednym przebiegiem; moov musi byc PRZED mdat (init-segment / faststart; moov na koncu: E_NOT_SEEKABLE),
 * kolejne moof sa indeksowane, gdy nadchodza, a indeks jest zapominany po zuzyciu fragmentu (pamiec rosnie z rozmiarem fragmentu, nie dlugoscia strumienia).  Probki musza lezec w
 * strumieniu w kolejnosci i za biezaca pozycja (inaczej E_UNSUPPORTED_FEATURE).  ER TwinVQ epConfig 1 czyta obie klasy kazdej probki w ich fizycznej kolejnosci, skladajac je w kolejnosci 0/1;
 * przeplatanie probek wymagajace cofania wejscia daje E_NOT_SEEKABLE.  Kazde pobranie jest WZNAWIALNE po E_WOULD_BLOCK (zadnego cofania wejscia).  Dlugosc jest znana tylko
 * dla pliku bez fragmentow (liczba probek z moov); przewijanie: E_NOT_SEEKABLE.  Otwarcie (przejrzenie pudelek az do moov) nie jest wznawialne po E_WOULD_BLOCK (wejscia nieprzewijalnego
 * nie da sie cofnac): zrodlo na zywo ma dostarczyc ftyp+moov przed open().
 * Nieobslugiwane (E_UNSUPPORTED_FORMAT / FEATURE, nic nie zastepuje): brak sciezki AAC, ALAC i inne kodeki, czestotliwosc poza tablica ADTS, AU > 8184 B, uszkodzone tablice. */
#include "maktabasauti_aac_engine.h"
#include "sauti_aac_mp4.h"

#define MOOV_MAX ((size_t)128 << 20)
#define MOOF_MAX ((size_t)16 << 20)

typedef struct {
    SautiAacMp4Index *idx;
    SautiAacMp4Index *shape;                     /* ER TwinVQ epConfig 1, class 1; idx is class 0. */
    SautiAacMp4EscIndex *esc;
    unsigned esc_class;size_t esc_got;
    uint8_t (*esc_data)[2047];
    SautiAacMp4Info mi;
    uint64_t pos;                                        /* numer nastepnej probki (w trybie na zywo: licznik od poczatku strumienia, indeks zawiera probki od `base`) */
    /* tryb NA ZYWO (wejscie nieprzewijalne): jedyny przebieg po strumieniu, caly stan wznawialny */
    int live, moov_seen, acc_active;
    uint64_t cur;                                        /* bezwzgledna pozycja nastepnego nieprzeczytanego bajtu */
    uint64_t boundary;                                   /* pozycja naglowka nastepnego nieprzeczytanego pudelka najwyzszego poziomu (UINT64_MAX = ostatnie pudelko bez konca) */
    uint32_t live_box_type;                              /* typ biezacego pudelka: klasy TwinVQ musza lezec w mdat */
    uint64_t base;                                       /* numer probki odpowiadajacej wpisowi 0 indeksu */
    uint8_t *acc; size_t acc_have, acc_need, acc_cap;    /* zawartosc moov/moof w trakcie wczytywania */
    uint32_t acc_type; uint64_t acc_at;
    size_t got;                                          /* bajty biezacej probki juz w d->frame */
    unsigned live_part;                                 /* epConfig 1 na zywo: 0/1 = pierwsza/druga fizyczna klasa probki */
} mp4_priv_t;

#define FCC_MOOV 0x6d6f6f76u
#define FCC_MOOF 0x6d6f6f66u
#define FCC_MDAT 0x6d646174u

static void *a_alloc(void *u, size_t n) { const maktabasauti_host_t *h = (const maktabasauti_host_t *)u; return h->alloc(h->user, n); }
static void a_free(void *u, void *p) { const maktabasauti_host_t *h = (const maktabasauti_host_t *)u; h->free(h->user, p); }

/* czyta naglowek pudelka na pozycji `at`: *size = calkowity rozmiar (0 = do konca pliku), *type, *hdr = dlugosc naglowka.  OK / EOF / blad */
static maktabasauti_result_t box_header(dec_t *d, int64_t at, uint64_t *size, uint32_t *type, unsigned *hdr, int64_t file_size) {
    const maktabasauti_host_t *h = d->host; uint8_t b[16]; int64_t n;
    if (h->seek(h->user, d->rd, at, 0) < 0) return MAKTABASAUTI_E_NOT_SEEKABLE;
    n = h->peek(h->user, d->rd, b, 16u);
    if (n < 0) return (maktabasauti_result_t)n;
    if (n < 8) return MAKTABASAUTI_EOF;
    *size = ((uint64_t)b[0] << 24) | ((uint64_t)b[1] << 16) | ((uint64_t)b[2] << 8) | b[3];
    *type = ((uint32_t)b[4] << 24) | ((uint32_t)b[5] << 16) | ((uint32_t)b[6] << 8) | b[7];
    *hdr = 8u;
    if (*size == 1u) {
        if (n < 16) return MAKTABASAUTI_E_TRUNCATED;
        *size = 0; { unsigned i; for (i = 0; i < 8u; i++) *size = (*size << 8) | b[8 + i]; }
        *hdr = 16u;
    } else if (*size == 0u) *size = file_size >= 0 ? (uint64_t)(file_size - at) : 0u;
    if (*size < *hdr) return MAKTABASAUTI_E_CORRUPT_DATA;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t read_payload(dec_t *d, int64_t at, uint64_t size, unsigned hdr, size_t max, uint8_t **out, size_t *n) {
    const maktabasauti_host_t *h = d->host; uint8_t *buf; size_t pn, got = 0;
    *out = NULL; *n = 0;
    if (size - hdr > max) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    pn = (size_t)(size - hdr);
    buf = (uint8_t *)h->alloc(h->user, pn ? pn : 1u);
    if (!buf) return MAKTABASAUTI_E_NO_MEMORY;
    if (h->seek(h->user, d->rd, at + (int64_t)hdr, 0) < 0) { h->free(h->user, buf); return MAKTABASAUTI_E_NOT_SEEKABLE; }
    while (got < pn) {
        int64_t m = h->read(h->user, d->rd, buf + got, pn - got);
        if (m < 0) { h->free(h->user, buf); return (maktabasauti_result_t)m; }
        if (m == 0) { h->free(h->user, buf); return MAKTABASAUTI_E_TRUNCATED; }
        got += (size_t)m;
    }
    *out = buf; *n = pn;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t esc_buffers(dec_t *d,mp4_priv_t *p){
    p->esc_data=d->host->alloc(d->host->user,sauti_aac_mp4_esc_index_classes(p->esc)*sizeof *p->esc_data);
    return p->esc_data?MAKTABASAUTI_OK:MAKTABASAUTI_E_NO_MEMORY;
}
static int esc_forward_order(const mp4_priv_t *p){
    uint64_t end=p->cur,count=sauti_aac_mp4_esc_index_count(p->esc),offset;uint32_t bytes;size_t bits;
    unsigned classes=sauti_aac_mp4_esc_index_classes(p->esc);
    for(uint64_t sample=0;sample<count;sample++)for(unsigned c=0;c<classes;c++){
        if(!sauti_aac_mp4_esc_index_get(p->esc,c,sample,&offset,&bytes,&bits)||offset<end||offset>UINT64_MAX-bytes)return 0;
        end=offset+bytes;
    }
    return 1;
}
/* A live TwinVQ AU needs both classes before the following AU. Either
 * class may come first physically; class indices keep their codec meaning. */
static int tvq_forward_order(const mp4_priv_t *p, uint64_t from) {
    uint64_t end = p->cur, n = sauti_aac_mp4_index_count(p->idx);
    if (!p->shape || sauti_aac_mp4_index_count(p->shape) != n || from > n) return 0;
    for (uint64_t i = from; i < n; i++) {
        uint64_t o0, o1; uint32_t z0, z1;
        if (!sauti_aac_mp4_index_get(p->idx, i, &o0, &z0) || !sauti_aac_mp4_index_get(p->shape, i, &o1, &z1)) return 0;
        if (!z0 || !z1) return 0;
        uint64_t first = o1 < o0 ? o1 : o0, second = o1 < o0 ? o0 : o1;
        uint32_t first_size = o1 < o0 ? z1 : z0, second_size = o1 < o0 ? z0 : z1;
        if (first < end || first > UINT64_MAX - first_size) return 0;
        end = first + first_size;
        if (second < end || second > UINT64_MAX - second_size) return 0;
        end = second + second_size;
    }
    return 1;
}

/* ---- tryb NA ZYWO (wejscie nieprzewijalne) ---- */
static maktabasauti_result_t live_discard(dec_t *d, mp4_priv_t *p, uint64_t target) {
    const maktabasauti_host_t *h = d->host; uint8_t tmp[2048];
    while (p->cur < target) {
        uint64_t want = target - p->cur; int64_t m;
        if (want > sizeof tmp) want = sizeof tmp;
        m = h->read(h->user, d->rd, tmp, (size_t)want);
        if (m < 0) return (maktabasauti_result_t)m;
        if (m == 0) return MAKTABASAUTI_EOF;
        p->cur += (uint64_t)m;
    }
    return MAKTABASAUTI_OK;
}
static void live_acc_free(dec_t *d, mp4_priv_t *p) {
    if (p->acc) d->host->free(d->host->user, p->acc);
    p->acc = NULL; p->acc_have = p->acc_need = p->acc_cap = 0; p->acc_active = 0;
}
/* wczytuje zawartosc moov/moof (rosnacy bufor: pamiec idzie za danymi, ktore naprawde przyszly, nie za deklarowanym rozmiarem) */
static maktabasauti_result_t live_pump(dec_t *d, mp4_priv_t *p) {
    const maktabasauti_host_t *h = d->host; SautiAacMp4Alloc al;
    while (p->acc_have < p->acc_need) {
        size_t want; int64_t m;
        if (p->acc_have == p->acc_cap) {
            size_t nc = p->acc_cap ? p->acc_cap * 2u : 65536u; uint8_t *nb;
            if (nc > p->acc_need) nc = p->acc_need;
            nb = (uint8_t *)h->alloc(h->user, nc);
            if (!nb) return MAKTABASAUTI_E_NO_MEMORY;
            if (p->acc_have) memcpy(nb, p->acc, p->acc_have);
            if (p->acc) h->free(h->user, p->acc);
            p->acc = nb; p->acc_cap = nc;
        }
        want = p->acc_cap - p->acc_have;
        m = h->read(h->user, d->rd, p->acc + p->acc_have, want);
        if (m < 0) return (maktabasauti_result_t)m;
        if (m == 0) return MAKTABASAUTI_E_TRUNCATED;
        p->acc_have += (size_t)m; p->cur += (uint64_t)m;
    }
    al.user = (void *)h; al.alloc = a_alloc; al.free = a_free;
    if (p->acc_type == FCC_MOOV) {
        p->idx = sauti_aac_mp4_index_new(&al, p->acc, p->acc_need, &p->mi);
        if (!p->idx) p->esc = sauti_aac_mp4_esc_index_new(&al, p->acc, p->acc_need, &p->mi);
        if (!p->idx && !p->esc) {
            p->idx = sauti_aac_mp4_tvq_ep1_new(&al, p->acc, p->acc_need, &p->mi, &p->shape);
            if (p->idx && !p->shape && p->mi.aot != 20u && p->mi.ep_config == 1u) { sauti_aac_mp4_index_free(p->idx); p->idx = NULL; }
        }
        live_acc_free(d, p);
        if(sauti_aac_mp4_er_stack(p->idx,NULL)){
            if(!sauti_aac_mp4_index_has_fragments(p->idx) || sauti_aac_mp4_index_count(p->idx))
                return MAKTABASAUTI_E_NOT_SEEKABLE;
            d->scalable_stack=p->idx;
        }
        if (!p->idx && !p->esc) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        if (p->esc) {
            if (!esc_forward_order(p)) return MAKTABASAUTI_E_NOT_SEEKABLE;
            maktabasauti_result_t r = esc_buffers(d, p); if (r != MAKTABASAUTI_OK) return r;
        }
        if (p->shape) {
            uint64_t n0 = sauti_aac_mp4_index_count(p->idx), n1 = sauti_aac_mp4_index_count(p->shape);
            if (n0 != n1) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
            if (n0 && !tvq_forward_order(p, 0)) return MAKTABASAUTI_E_NOT_SEEKABLE;
        }
        p->moov_seen = 1;
    } else if (p->shape) {
        uint64_t from = sauti_aac_mp4_index_count(p->idx), shape_from = sauti_aac_mp4_index_count(p->shape);
        int added = sauti_aac_mp4_index_add_moof(p->idx, p->acc_at, p->acc, p->acc_need);
        int shape_added = added && sauti_aac_mp4_index_add_moof(p->shape, p->acc_at, p->acc, p->acc_need);
        uint64_t n0 = sauti_aac_mp4_index_count(p->idx), n1 = sauti_aac_mp4_index_count(p->shape);
        live_acc_free(d, p);
        if (!added || !shape_added) return MAKTABASAUTI_E_CORRUPT_DATA;
        if (from > n0 || shape_from > n1 || n0 - from != n1 - shape_from) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        if (!tvq_forward_order(p, from)) return MAKTABASAUTI_E_NOT_SEEKABLE;
    } else {
        const int ok = p->esc ? sauti_aac_mp4_esc_index_add_moof(p->esc, p->acc_at, p->acc, p->acc_need) : sauti_aac_mp4_index_add_moof(p->idx, p->acc_at, p->acc, p->acc_need);
        live_acc_free(d, p);
        if (!ok) return MAKTABASAUTI_E_CORRUPT_DATA;
        if (p->esc && !esc_forward_order(p)) return MAKTABASAUTI_E_NOT_SEEKABLE;
    }
    return MAKTABASAUTI_OK;
}
/* przechodzi do nastepnego pudelka najwyzszego poziomu: moov i moof sa wczytywane (zawartosc), reszta jest tylko oznaczana jako pominiecie.  OK = postep, EOF = koniec strumienia */
static maktabasauti_result_t live_next_box(dec_t *d, mp4_priv_t *p) {
    const maktabasauti_host_t *h = d->host; uint8_t b[16]; uint64_t size, end, at; uint32_t type; unsigned hdr, got = 0; int64_t n; maktabasauti_result_t r;
    if (p->boundary == UINT64_MAX) return MAKTABASAUTI_EOF;
    r = live_discard(d, p, p->boundary);
    if (r != MAKTABASAUTI_OK) return r;                                                  /* EOF: urwane ostatnie pudelko = koniec (jak w starym demuxerze) */
    n = h->peek(h->user, d->rd, b, 16u);
    if (n < 0) return (maktabasauti_result_t)n;
    if (n < 8) return (p->esc||d->scalable_stack)&&n>0?MAKTABASAUTI_E_TRUNCATED:MAKTABASAUTI_EOF;                                                   /* smieci krotsze niz naglowek za ostatnim pudelkiem */
    size = ((uint64_t)b[0] << 24) | ((uint64_t)b[1] << 16) | ((uint64_t)b[2] << 8) | b[3];
    type = ((uint32_t)b[4] << 24) | ((uint32_t)b[5] << 16) | ((uint32_t)b[6] << 8) | b[7];
    hdr = 8u;
    if (size == 1u) {
        unsigned i;
        if (n < 16) return (p->esc||d->scalable_stack)?MAKTABASAUTI_E_TRUNCATED:MAKTABASAUTI_EOF;
        size = 0; for (i = 0; i < 8u; i++) size = (size << 8) | b[8 + i];
        hdr = 16u;
    }
    if (size != 0 && size < hdr) return MAKTABASAUTI_E_CORRUPT_DATA;
    at = p->cur;
    if (size == 0) end = UINT64_MAX; else { if (at > UINT64_MAX - size) return MAKTABASAUTI_E_CORRUPT_DATA; end = at + size; }
    if(p->esc&&type==FCC_MOOF&&!sauti_aac_mp4_esc_index_has_fragments(p->esc))return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    if (type == FCC_MDAT && !p->moov_seen) return MAKTABASAUTI_E_NOT_SEEKABLE;           /* dane przed moov: bez cofania nie da sie ich zdekodowac */
    while (got < hdr) {                                                                   /* naglowek jest w buforze czytnika po peek: bez wejscia */
        int64_t m = h->read(h->user, d->rd, b + got, hdr - got);
        if (m <= 0) return m < 0 ? (maktabasauti_result_t)m : MAKTABASAUTI_E_INTERNAL;
        got += (unsigned)m;
    }
    p->cur += hdr; p->boundary = end; p->live_box_type = type;
    if ((type == FCC_MOOV && !p->moov_seen) || (type == FCC_MOOF && p->moov_seen && (p->esc?sauti_aac_mp4_esc_index_has_fragments(p->esc):sauti_aac_mp4_index_has_fragments(p->idx)))) {
        const size_t max = type == FCC_MOOV ? MOOV_MAX : MOOF_MAX;
        if (size == 0 || size - hdr > max) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        p->acc_type = type; p->acc_at = at; p->acc_need = (size_t)(size - hdr); p->acc_have = 0; p->acc_cap = 0; p->acc = NULL; p->acc_active = 1;
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t live_prepare(dec_t *d, mp4_priv_t *p) {
    const maktabasauti_host_t *h = d->host; int64_t t = h->tell(h->user, d->rd); maktabasauti_result_t r;
    p->live = 1; p->cur = t > 0 ? (uint64_t)t : 0u; p->boundary = p->cur;
    while (!p->moov_seen) {
        r = p->acc_active ? live_pump(d, p) : live_next_box(d, p);
        if (r == MAKTABASAUTI_EOF || r == MAKTABASAUTI_E_CORRUPT_DATA || r == MAKTABASAUTI_E_TRUNCATED) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        if (r != MAKTABASAUTI_OK) return r;
    }
    if (p->shape) {
        if (sauti_aac_mp4_index_count(p->shape) != sauti_aac_mp4_index_count(p->idx)) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    } else if (!p->esc && !sauti_aac_mp4_index_has_fragments(p->idx) && sauti_aac_mp4_index_count(p->idx) == 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    return MAKTABASAUTI_OK;
}
/* The access unit is already in d->frame + 7: the pseudo ADTS header in front of it (see aac_er_wrap) from the AudioSpecificConfig info of the container. */
void aac_au_wrap(dec_t *d, const SautiAacMp4Info *mi, uint32_t sz) {
    const size_t l = 7u + sz;
    if (mi->aot == 7u) { d->frame_len = aac_er_wrap(d->frame, 103u, mi->rate_index, mi->channel_config, mi->frame480, sz); return; }               /* TwinVQ */
    if (mi->aot == 21u) { d->frame_len = aac_er_wrap(d->frame, 104u, mi->rate_index, mi->channel_config, mi->frame480, sz); return; }              /* ER TwinVQ: one buffer, or two classes packed after this header */
    if (mi->sbr_explicit && (mi->has_pce || mi->channel_config >= 3u)) { d->frame_len = aac_er_wrap(d->frame, 102u, mi->rate_index, 0u, 0u, sz); return; }      /* HE-AAC multichannel */
    if (mi->has_pce) { d->frame_len = aac_er_wrap(d->frame, mi->aot == 1u ? 101u : 100u, mi->rate_index, 0u, mi->frame480, sz); return; }
    if (mi->aot == 1u || mi->aot == 3u || mi->aot == 4u || mi->aot == 6u || mi->aot == 20u || mi->aot == 17u || mi->aot == 19u || mi->aot == 22u || mi->aot == 23u || mi->aot == 39u || mi->aot == 42u || (mi->aot == 2u && mi->frame480)) { d->frame_len = aac_er_wrap(d->frame, mi->aot, mi->rate_index, mi->channel_config, mi->frame480, sz); return; }
    d->frame[0] = 0xff; d->frame[1] = 0xf1;
    const unsigned cfg = (sz && (d->frame[7] >> 5) == 5u) ? 0u : mi->channel_config;     /* AU opens with a PCE: the layout is read from it (ADTS channel_configuration 0) */
    d->frame[2] = (uint8_t)(0x40u | (mi->rate_index << 2) | ((cfg >> 2) & 1u));
    d->frame[3] = (uint8_t)(((cfg & 3u) << 6) | ((l >> 11) & 3u));
    d->frame[4] = (uint8_t)(l >> 3);
    d->frame[5] = (uint8_t)(((l & 7u) << 5) | 0x1fu);
    d->frame[6] = 0xfc;
    d->frame_len = l;
}
static void wrap_adts(dec_t *d, const mp4_priv_t *p, uint32_t sz) { aac_au_wrap(d, &p->mi, sz); }
/* Forward read of one epConfig 1 access unit. Lengths sit in front of the classes; a short read resumes at `got` and `live_part`. No seek. */
static maktabasauti_result_t live_tvq_fetch(dec_t *d, mp4_priv_t *p) {
    const maktabasauti_host_t *h = d->host;
    for (;;) {
        uint64_t off, n, local; uint32_t sz; maktabasauti_result_t r;
        if (p->acc_active) { r = live_pump(d, p); if (r != MAKTABASAUTI_OK) return r; continue; }
        n = sauti_aac_mp4_index_count(p->idx);
        if (sauti_aac_mp4_index_count(p->shape) != n) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
        local = p->pos - p->base;
        if (local >= n) {
            if (!sauti_aac_mp4_index_has_fragments(p->idx)) return MAKTABASAUTI_EOF;
            sauti_aac_mp4_index_forget_units(p->idx);
            sauti_aac_mp4_index_forget_units(p->shape);
            p->base = p->pos; p->got = 0; p->live_part = 0;
            r = live_next_box(d, p);
            if (r != MAKTABASAUTI_OK) return r;
            continue;
        }
        uint64_t o0, o1; uint32_t n0, n1;
        if (!sauti_aac_mp4_index_get(p->idx, local, &o0, &n0) ||
            !sauti_aac_mp4_index_get(p->shape, local, &o1, &n1)) return MAKTABASAUTI_E_CORRUPT_DATA;
        if (!n0 || !n1 || n0 > 8184u || n1 > 8184u || (size_t)n0 + (size_t)n1 + 4u > FRAME_BUF_MAX)
            return MAKTABASAUTI_E_CORRUPT_DATA;
        unsigned first = o1 < o0 ? 1u : 0u;
        unsigned which = p->live_part ? first ^ 1u : first;
        off = which ? o1 : o0; sz = which ? n1 : n0;
        if (p->got == 0) {
            if (!p->live_part) {
                d->frame[7] = (uint8_t)(n0 >> 8); d->frame[8] = (uint8_t)n0;
                d->frame[9] = (uint8_t)(n1 >> 8); d->frame[10] = (uint8_t)n1;
            }
            if (off < p->cur) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
            if (off >= p->boundary && p->boundary != UINT64_MAX) {
                r = live_next_box(d, p);
                if (r == MAKTABASAUTI_EOF) return MAKTABASAUTI_E_TRUNCATED;
                if (r != MAKTABASAUTI_OK) return r;
                continue;
            }
            /* A class belongs wholly to one mdat payload. Do not feed box
             * headers, metadata or bytes beyond its declared end to the codec. */
            if (p->live_box_type != FCC_MDAT || (uint64_t)sz > p->boundary - off)
                return MAKTABASAUTI_E_CORRUPT_DATA;
            r = live_discard(d, p, off);
            if (r == MAKTABASAUTI_EOF) return MAKTABASAUTI_E_TRUNCATED;
            if (r != MAKTABASAUTI_OK) return r;
        }
        {
            uint8_t *dst = d->frame + 11u + (which ? n0 : 0u) + p->got;
            while (p->got < sz) {
                int64_t m = h->read(h->user, d->rd, dst, sz - p->got);
                if (m < 0) return (maktabasauti_result_t)m;
                if (m == 0) return MAKTABASAUTI_E_TRUNCATED;
                p->got += (size_t)m; p->cur += (uint64_t)m; dst += (size_t)m;
            }
        }
        if (!p->live_part) { p->live_part = 1; p->got = 0; continue; }
        {
            uint32_t n0 = ((uint32_t)d->frame[7] << 8) | d->frame[8];
            uint32_t n1 = ((uint32_t)d->frame[9] << 8) | d->frame[10];
            aac_au_wrap(d, &p->mi, 4u + n0 + n1);
        }
        p->got = 0; p->live_part = 0; p->pos++;
        return MAKTABASAUTI_OK;
    }
}
static maktabasauti_result_t live_fetch(dec_t *d, mp4_priv_t *p) {
    const maktabasauti_host_t *h = d->host;
    if (p->shape) return live_tvq_fetch(d, p);
    for (;;) {
        uint64_t off; uint32_t sz; maktabasauti_result_t r;
        if (p->acc_active) { r = live_pump(d, p); if (r != MAKTABASAUTI_OK) return r; continue; }
        if (p->pos - p->base >= sauti_aac_mp4_index_count(p->idx)) {                      /* indeks wyczerpany: potrzebny nastepny fragment */
            if (!sauti_aac_mp4_index_has_fragments(p->idx)) return MAKTABASAUTI_EOF;
            sauti_aac_mp4_index_forget_units(p->idx); p->base = p->pos;
            r = live_next_box(d, p);
            if (r != MAKTABASAUTI_OK) return r;
            continue;
        }
        (void)sauti_aac_mp4_index_get(p->idx, p->pos - p->base, &off, &sz);
        if (sz == 0u || sz > (p->mi.has_pce ? 49152u : 8184u)) return MAKTABASAUTI_E_CORRUPT_DATA;
        if (p->got == 0) {
            if (off < p->cur) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;                 /* dane przed biezaca pozycja: bez cofania nie do odczytania */
            if (off >= p->boundary && p->boundary != UINT64_MAX) {                        /* probka lezy w jeszcze nie przejrzanym pudelku (np. mdat po moof) */
                r = live_next_box(d, p);
                if (r == MAKTABASAUTI_EOF) return MAKTABASAUTI_E_TRUNCATED;
                if (r != MAKTABASAUTI_OK) return r;
                continue;
            }
            r = live_discard(d, p, off);
            if (r == MAKTABASAUTI_EOF) return MAKTABASAUTI_E_TRUNCATED;
            if (r != MAKTABASAUTI_OK) return r;
        }
        while (p->got < sz) {
            int64_t m = h->read(h->user, d->rd, d->frame + 7u + p->got, sz - p->got);
            if (m < 0) return (maktabasauti_result_t)m;                                    /* WOULD_BLOCK: dotychczasowe bajty zostaja w d->frame, ponowienie wznawia */
            if (m == 0) return MAKTABASAUTI_E_TRUNCATED;
            p->got += (size_t)m; p->cur += (uint64_t)m;
        }
        wrap_adts(d, p, sz);
        p->got = 0; p->pos++;
        return MAKTABASAUTI_OK;
    }
}

/* USAC: the engine needs the UsacConfig of the stream (the access units carry no parameters); parsed again from the copy of the esds bytes that sauti_aac_mp4_index_new validated */
static void usac_setup(dec_t *d, const SautiAacMp4Info *mi) {
    d->usac_ready = 0;
    if (mi->aot == 42u && mi->asc_len && sauti_usac_asc_parse(mi->asc, mi->asc_len, &d->usac) == 1) { d->usac_ready = 1; d->usac_asc_len = mi->asc_len < sizeof d->usac_asc ? mi->asc_len : sizeof d->usac_asc; memcpy(d->usac_asc, mi->asc, d->usac_asc_len); }
}
static void eld_setup(dec_t *d, const SautiAacMp4Info *mi) {
    d->lcw_ready = 0; d->hm_ready = 0; d->hm_config = 0;
    if (mi->sbr_explicit && !mi->frame480 && (mi->has_pce || (mi->channel_config >= 3u && mi->channel_config <= 7u))) {
        memset(&d->lcw_cfg, 0, sizeof d->lcw_cfg); d->lcw_cfg.rate_index = mi->rate_index;
        if (mi->has_pce) d->lcw_cfg.layout = mi->pce; else d->hm_config = mi->channel_config;
        d->hm_ready = 1;
    }
    if (mi->has_pce) { memset(&d->lcw_cfg, 0, sizeof d->lcw_cfg); d->lcw_cfg.rate_index = mi->rate_index; d->lcw_cfg.frame960 = mi->frame480; d->lcw_cfg.main = mi->aot == 1u; d->lcw_cfg.layout = mi->pce; d->lcw_ready = 1; }
    d->eld_ready = 0;
    if (mi->aot == 39u && mi->asc_len && sauti_aac_er_asc_parse(mi->asc, mi->asc_len, &d->eld_asc) == 1 && d->eld_asc.ld_sbr) d->eld_ready = 1;
}
void aac_au_setup(dec_t *d, const SautiAacMp4Info *mi) {
    if(mi->aot==20u){
        memset(&d->scalable_er,0,sizeof d->scalable_er);
        d->scalable_ep1=mi->ep_config;
        if(mi->asc_len<=sizeof mi->asc)
            (d->scalable_ep1?sauti_aac_scalable_ep1_config:sauti_aac_scalable_er_config)(mi->asc,mi->asc_len,&d->scalable_er,NULL);
    }
    usac_setup(d, mi); eld_setup(d, mi); d->sbr_down = mi->sbr_downsampled; d->bsac_ready = mi->aot == 22u && mi->asc_len && sauti_aac_bsac_asc_parse(mi->asc, mi->asc_len, &d->bsac) == 1; d->tvq_ep = mi->aot == 21u && mi->ep_config == 1u; }
static maktabasauti_result_t mp4_prepare(dec_t *d) {
    const maktabasauti_host_t *h = d->host; mp4_priv_t *p; SautiAacMp4Alloc al; int64_t fsize, at; int pass;
    maktabasauti_result_t r;
    p = (mp4_priv_t *)h->alloc(h->user, sizeof *p);
    if (!p) return MAKTABASAUTI_E_NO_MEMORY;
    memset(p, 0, sizeof *p); d->cptr = p;
    if (!d->seekable) { r = live_prepare(d, p); if (r == MAKTABASAUTI_OK) { aac_au_setup(d, &p->mi); } return r; }
    al.user = (void *)h; al.alloc = a_alloc; al.free = a_free;
    fsize = h->size(h->user, d->rd);
    for (pass = 0; pass < 2; pass++) {                                                  /* 1: moov, 2: moof (po znalezieniu moov) */
        if (pass == 1 && !(p->esc?sauti_aac_mp4_esc_index_has_fragments(p->esc):p->idx&&sauti_aac_mp4_index_has_fragments(p->idx))) break;
        for (at = 0;;) {
            uint64_t size = 0; uint32_t type = 0; unsigned hdr = 0; uint8_t *buf; size_t bn;
            r = box_header(d, at, &size, &type, &hdr, fsize);
            if (r == MAKTABASAUTI_EOF) {if(p->esc&&pass==1&&fsize>=0&&at<fsize)return MAKTABASAUTI_E_TRUNCATED;break;}
            if (r == MAKTABASAUTI_E_CORRUPT_DATA || r == MAKTABASAUTI_E_TRUNCATED) { if (p->idx) break; return MAKTABASAUTI_E_UNSUPPORTED_FORMAT; }   /* smieci/znacznik za ostatnim pudelkiem: koniec przegladu (jak w starym demuxerze) */
            if (r != MAKTABASAUTI_OK) return r;
            if (fsize >= 0 && (size>(uint64_t)INT64_MAX||(uint64_t)at+size>(uint64_t)fsize)) {if(p->esc&&pass==1&&type==FCC_MOOF)return MAKTABASAUTI_E_TRUNCATED;break;}                       /* urwane ostatnie pudelko: ignorujemy (jak w starym demuxerze) */
            if (pass == 0 && !p->idx && type == 0x66726565u && size >= (uint64_t)hdr + 8u) {   /* 'free' (or 'skip' / 'wide'-like padding) that holds a movie header: an editor renamed the moov box (FFmpeg: "Detected moov in a free atom"); its first child is 'mvhd' */
                uint64_t csz = 0; uint32_t ctype = 0; unsigned chdr = 0;
                if (box_header(d, at + (int64_t)hdr, &csz, &ctype, &chdr, fsize) == MAKTABASAUTI_OK && ctype == 0x6d766864u) type = 0x6d6f6f76u;
            }
            if (pass == 0 && type == 0x6d6f6f76u && !p->idx&&!p->esc) {                         /* 'moov' */
                r = read_payload(d, at, size, hdr, MOOV_MAX, &buf, &bn);
                if (r != MAKTABASAUTI_OK) return r;
                p->idx = sauti_aac_mp4_index_new(&al, buf, bn, &p->mi);
                if(!p->idx)p->esc=sauti_aac_mp4_esc_index_new(&al,buf,bn,&p->mi);
                if(!p->idx&&!p->esc)p->idx=sauti_aac_mp4_tvq_ep1_new(&al,buf,bn,&p->mi,&p->shape);
                if(p->idx&&!p->shape&&p->mi.aot!=20u&&p->mi.ep_config==1u){sauti_aac_mp4_index_free(p->idx);p->idx=NULL;}
                if(p->esc){
                    r=esc_buffers(d,p);
                    if(r!=MAKTABASAUTI_OK){h->free(h->user,buf);return r;}
                }
                h->free(h->user, buf);
                if (!p->idx&&!p->esc) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
            } else if (pass == 1 && type == 0x6d6f6f66u) {                              /* 'moof' */
                r = read_payload(d, at, size, hdr, MOOF_MAX, &buf, &bn);
                if (r != MAKTABASAUTI_OK) return r;
                if (p->esc) { if (!sauti_aac_mp4_esc_index_add_moof(p->esc, (uint64_t)at, buf, bn)) { h->free(h->user, buf); return MAKTABASAUTI_E_CORRUPT_DATA; } }
                else if (!sauti_aac_mp4_index_add_moof(p->idx, (uint64_t)at, buf, bn) || (p->shape && !sauti_aac_mp4_index_add_moof(p->shape, (uint64_t)at, buf, bn))) { h->free(h->user, buf); return MAKTABASAUTI_E_CORRUPT_DATA; }
                h->free(h->user, buf);
            }
            if (size == 0) break;
            at += (int64_t)size;
        }
    }
    if ((!p->idx&&!p->esc) || (p->esc?sauti_aac_mp4_esc_index_count(p->esc):sauti_aac_mp4_index_count(p->idx)) == 0) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    if (p->shape && sauti_aac_mp4_index_count(p->shape) != sauti_aac_mp4_index_count(p->idx)) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    p->pos = 0;
    aac_au_setup(d, &p->mi);
    if(sauti_aac_mp4_er_stack(p->idx,NULL))d->scalable_stack=p->idx;
    return h->seek(h->user, d->rd, 0, 0) < 0 ? MAKTABASAUTI_E_NOT_SEEKABLE : MAKTABASAUTI_OK;
}

/* A live edited stream promises this source range. Clean container EOF
 * before the final required AU is truncation, including during priming. */
static maktabasauti_result_t esc_source_eof(const mp4_priv_t *p){
    if(p->mi.duration_samples){
        uint64_t skip,duration;
        if(!sauti_aac_mp4_esc_index_trim(p->esc,&skip,&duration))return MAKTABASAUTI_E_TRUNCATED;
        uint64_t end=skip+duration;
        unsigned block=p->mi.frame480?960u:1024u;
        uint64_t required=end/block+(end%block!=0u);
        if(p->pos<required)return MAKTABASAUTI_E_TRUNCATED;
    }
    return MAKTABASAUTI_EOF;
}
static maktabasauti_result_t mp4_esc_fetch(dec_t *d,mp4_priv_t *p){
    const maktabasauti_host_t *h=d->host;unsigned count=sauti_aac_mp4_esc_index_classes(p->esc);
    SautiAacBsacEsc cls[6];uint64_t offset;uint32_t bytes;size_t bits,length=0;
    while(p->pos-p->base>=sauti_aac_mp4_esc_index_count(p->esc)){
        if(!p->live||!sauti_aac_mp4_esc_index_has_fragments(p->esc))return esc_source_eof(p);
        sauti_aac_mp4_esc_index_forget_units(p->esc);p->base=p->pos;
        maktabasauti_result_t r=p->acc_active?live_pump(d,p):live_next_box(d,p);
        if(r==MAKTABASAUTI_EOF)return esc_source_eof(p);
        if(r!=MAKTABASAUTI_OK)return r;
    }
    while(p->esc_class<count){
        if(!sauti_aac_mp4_esc_index_get(p->esc,p->esc_class,p->pos-p->base,&offset,&bytes,&bits))return MAKTABASAUTI_E_CORRUPT_DATA;
        if(!p->esc_got){
            if(p->live){
                if(offset<p->cur)return MAKTABASAUTI_E_NOT_SEEKABLE;
                while(offset>=p->boundary&&p->boundary!=UINT64_MAX){
                    maktabasauti_result_t r=live_next_box(d,p);
                    if(r==MAKTABASAUTI_EOF)return MAKTABASAUTI_E_TRUNCATED;
                    if(r!=MAKTABASAUTI_OK)return r;
                }
                maktabasauti_result_t r=live_discard(d,p,offset);
                if(r==MAKTABASAUTI_EOF)return MAKTABASAUTI_E_TRUNCATED;
                if(r!=MAKTABASAUTI_OK)return r;
            }else if(offset>(uint64_t)INT64_MAX||h->seek(h->user,d->rd,(int64_t)offset,0)<0)return MAKTABASAUTI_E_IO;
        }
        while(p->esc_got<bytes){
            int64_t n=h->read(h->user,d->rd,p->esc_data[p->esc_class]+p->esc_got,bytes-p->esc_got);
            if(n<0)return (maktabasauti_result_t)n;
            if(!n)return MAKTABASAUTI_E_TRUNCATED;
            p->esc_got+=(size_t)n;if(p->live)p->cur+=(uint64_t)n;
        }
        p->esc_class++;p->esc_got=0;
    }
    for(unsigned c=0;c<count;c++){
        if(!sauti_aac_mp4_esc_index_get(p->esc,c,p->pos-p->base,&offset,&bytes,&bits))return MAKTABASAUTI_E_CORRUPT_DATA;
        cls[c].data=p->esc_data[c];cls[c].bytes=bytes;cls[c].bits=bits;
    }
    if(!sauti_aac_bsac_esc_join(cls,count,d->frame+7,2047,&length))return MAKTABASAUTI_E_CORRUPT_DATA;
    aac_au_wrap(d,&p->mi,(uint32_t)length);p->pos++;p->esc_class=0;return MAKTABASAUTI_OK;
}
static maktabasauti_result_t mp4_read_at(dec_t *d, uint64_t off, uint8_t *dst, uint32_t n) {
    const maktabasauti_host_t *h = d->host; size_t got = 0;
    if (!n || off > (uint64_t)INT64_MAX || h->seek(h->user, d->rd, (int64_t)off, 0) < 0) return MAKTABASAUTI_E_CORRUPT_DATA;
    while (got < n) {
        int64_t m = h->read(h->user, d->rd, dst + got, n - got);
        if (m < 0) return (maktabasauti_result_t)m;
        if (m == 0) return MAKTABASAUTI_E_TRUNCATED;
        got += (size_t)m;
    }
    return MAKTABASAUTI_OK;
}
/* Two byte-padded classes become one internal frame: [len0 u16][len1 u16][class0][class1]. The 0x19 tag stays 0x64; the low bits of that byte are raw_blocks. */
static maktabasauti_result_t mp4_tvq_fetch(dec_t *d, mp4_priv_t *p) {
    uint64_t off0, off1; uint32_t n0, n1; maktabasauti_result_t r;
    if (!sauti_aac_mp4_index_get(p->idx, p->pos, &off0, &n0)) return MAKTABASAUTI_EOF;
    if (!p->shape || !sauti_aac_mp4_index_get(p->shape, p->pos, &off1, &n1)) return MAKTABASAUTI_E_CORRUPT_DATA;
    if (!n0 || !n1 || n0 > 8184u || n1 > 8184u || (size_t)n0 + (size_t)n1 + 4u > FRAME_BUF_MAX) return MAKTABASAUTI_E_CORRUPT_DATA;
    d->frame[7] = (uint8_t)(n0 >> 8); d->frame[8] = (uint8_t)n0; d->frame[9] = (uint8_t)(n1 >> 8); d->frame[10] = (uint8_t)n1;
    r = mp4_read_at(d, off0, d->frame + 11u, n0);
    if (r != MAKTABASAUTI_OK) return r;
    r = mp4_read_at(d, off1, d->frame + 11u + n0, n1);
    if (r != MAKTABASAUTI_OK) return r;
    aac_au_wrap(d, &p->mi, 4u + n0 + n1);
    p->pos++;
    return MAKTABASAUTI_OK;
}
/* Keep the layer lengths inside the cached frame so seeks and retries
 * never pair a saved base AU with another sample's enhancement data. */
static maktabasauti_result_t stack_fetch(dec_t *d,mp4_priv_t *p){
    const maktabasauti_host_t *h=d->host;
    while(p->pos-p->base>=sauti_aac_mp4_index_count(p->idx)){
        if(!p->live)return MAKTABASAUTI_EOF;
        sauti_aac_mp4_index_forget_units(p->idx);
        p->base=p->pos;
        maktabasauti_result_t r=p->acc_active?live_pump(d,p):live_next_box(d,p);
        if(r!=MAKTABASAUTI_OK)return r;
    }
    unsigned count=sauti_aac_mp4_er_stack(p->idx,NULL);
    uint32_t used=2*count;
    uint8_t *payload=d->frame+7;
    for(unsigned i=0;i<count;i++){
        uint64_t off;
        uint32_t bytes;
        if(!sauti_aac_mp4_layer_get(p->idx,i,p->pos-p->base,&off,&bytes) || !bytes ||
           bytes>FRAME_BUF_MAX-7u-used || off>INT64_MAX)return MAKTABASAUTI_E_CORRUPT_DATA;
        if(p->live){
            if(i<p->live_part){used+=bytes;continue;}
            if(!p->got){
                while(off>=p->boundary){
                    maktabasauti_result_t r=live_next_box(d,p);
                    if(r==MAKTABASAUTI_EOF)return MAKTABASAUTI_E_TRUNCATED;
                    if(r!=MAKTABASAUTI_OK)return r;
                    if(p->acc_active)return MAKTABASAUTI_E_CORRUPT_DATA;
                }
                if(off<p->cur)return MAKTABASAUTI_E_NOT_SEEKABLE;
                if(p->live_box_type!=FCC_MDAT || bytes>p->boundary-off)return MAKTABASAUTI_E_CORRUPT_DATA;
                maktabasauti_result_t r=live_discard(d,p,off);
                if(r==MAKTABASAUTI_EOF)return MAKTABASAUTI_E_TRUNCATED;
                if(r!=MAKTABASAUTI_OK)return r;
            }
        }else{
            if(h->seek(h->user,d->rd,(int64_t)off,0)<0)return MAKTABASAUTI_E_CORRUPT_DATA;
            p->got=0;
        }
        payload[2*i]=(uint8_t)(bytes>>8);
        payload[2*i+1]=(uint8_t)bytes;
        while(p->got<bytes){
            int64_t got=h->read(h->user,d->rd,payload+used+p->got,bytes-p->got);
            if(got<0)return (maktabasauti_result_t)got;
            if(!got)return MAKTABASAUTI_E_TRUNCATED;
            if((uint64_t)got>bytes-p->got)return MAKTABASAUTI_E_CORRUPT_DATA;
            p->got+=(size_t)got;
            if(p->live)p->cur+=(uint64_t)got;
        }
        p->got=0;
        used+=bytes;
        if(p->live)p->live_part=i+1;
    }
    p->live_part=0;
    wrap_adts(d,p,used);
    p->pos++;
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t mp4_fetch(dec_t *d) {
    const maktabasauti_host_t *h = d->host; mp4_priv_t *p = (mp4_priv_t *)d->cptr; uint64_t off; uint32_t sz; size_t got = 0;
    if (!p) return MAKTABASAUTI_E_INTERNAL;
    if(p->esc)return mp4_esc_fetch(d,p);
    if(d->scalable_stack)return stack_fetch(d,p);
    if (p->live) return live_fetch(d, p);
    if (p->shape) return mp4_tvq_fetch(d, p);
    if (!sauti_aac_mp4_index_get(p->idx, p->pos, &off, &sz)) return MAKTABASAUTI_EOF;
    if (sz == 0u || sz > (p->mi.has_pce ? 49152u : 8184u)) return MAKTABASAUTI_E_CORRUPT_DATA;
    if (off > (uint64_t)INT64_MAX || h->seek(h->user, d->rd, (int64_t)off, 0) < 0) return MAKTABASAUTI_E_CORRUPT_DATA;   /* pozycja poza plikiem */
    while (got < sz) {
        int64_t m = h->read(h->user, d->rd, d->frame + 7u + got, sz - got);
        if (m < 0) return (maktabasauti_result_t)m;                                    /* WOULD_BLOCK: numer probki sie nie zmienia, ponowienie czyta ja od nowa */
        if (m == 0) return MAKTABASAUTI_E_TRUNCATED;
        got += (size_t)m;
    }
    wrap_adts(d, p, sz);
    p->pos++;
    return MAKTABASAUTI_OK;
}
static int64_t mp4_position(dec_t *d) { const mp4_priv_t *p = (const mp4_priv_t *)d->cptr; return p ? (int64_t)p->pos : 0; }
static maktabasauti_result_t mp4_seek_to(dec_t *d, int64_t pos) { mp4_priv_t *p = (mp4_priv_t *)d->cptr; if (!p || pos < 0) return MAKTABASAUTI_E_INVALID_ARGUMENT; p->pos = (uint64_t)pos; p->esc_class = 0; p->esc_got = 0; p->got = 0; p->live_part = 0; return MAKTABASAUTI_OK; }
static maktabasauti_result_t mp4_resync(dec_t *d) {
    const mp4_priv_t *p = d->cptr;
    /* Indexed live TwinVQ classes are promised audio, not trailing tags.
     * Preserve container corruption instead of translating it to clean EOF. */
    return p && (p->esc || d->scalable_stack || (p->live && p->shape)) ? MAKTABASAUTI_E_CORRUPT_DATA : MAKTABASAUTI_EOF;
}
static maktabasauti_result_t mp4_scan(dec_t *d, int64_t resume, uint64_t *count, int *consistent) {
    mp4_priv_t *p = (mp4_priv_t *)d->cptr; (void)resume;
    if (p->live && (p->esc?sauti_aac_mp4_esc_index_has_fragments(p->esc):sauti_aac_mp4_index_has_fragments(p->idx))) { *count = 0; *consistent = 0; return MAKTABASAUTI_OK; }   /* na zywo z fragmentami: dlugosc nieznana */
    *count = p->esc?sauti_aac_mp4_esc_index_count(p->esc):sauti_aac_mp4_index_count(p->idx); *consistent = 1;                      /* liczba jednostek znana z indeksu: bez przejscia po danych */
    return MAKTABASAUTI_OK;
}
/* przyciecie jak w starym adapterze (sauti_decoder_aac_mp4.c); wartosci z elst/iTunSMPB sa w probkach RDZENIA, HE podwaja czestotliwosc wyjscia */
static int mp4_trim(dec_t *d, uint64_t total, uint64_t *skip_out, uint64_t *avail_out) {
    const mp4_priv_t *p = (const mp4_priv_t *)d->cptr; const SautiAacMp4Info *mi = &p->mi;
    const uint64_t num = d->out_rate, den = mi->sample_rate;
    if(p->esc&&mi->duration_samples){
        /* BSAC outputs core-rate PCM. Keep the identity conversion exact
         * even for a live edit whose promised length approaches uint64. */
        uint64_t skip,duration;
        if(num!=den||!sauti_aac_mp4_esc_index_trim(p->esc,&skip,&duration)||skip>UINT64_MAX-duration)return 0;
        uint64_t end=skip+duration;
        if(total&&end>total)return 0;
        *skip_out=skip;*avail_out=duration;return 1;
    }
    uint64_t skip = mi->skip_samples * num / den, available = 0;
    const int itunes = mi->gapless && !mi->skip_samples && !mi->duration_samples;     /* bez listy edycji: iTunSMPB (wartosci w probkach rdzenia, skalowane jak lista edycji) */
    if (itunes) skip = mi->gapless_priming * num / den;
    if (total == 0u) {                                                                 /* dlugosc strumienia nieznana (np. fMP4 na zywo): pominiecie poczatku + dlugosc z listy edycji / iTunSMPB, jesli ja podaje */
        const uint64_t dur = itunes ? mi->gapless_samples : mi->duration_samples;
        *skip_out = skip; *avail_out = dur ? dur * num / den : 0u; return 1;
    }
    if (skip >= total) return 0;                                                       /* jak w starym adapterze: pusty wynik = nieobslugiwane */
    available = total - skip;
    {   const uint64_t dur = itunes ? mi->gapless_samples : mi->duration_samples;
        if (dur) { const uint64_t dd = dur * num / den; if (dd && dd < available) available = dd; } }
    *skip_out = skip; *avail_out = available;
    return 1;
}
static void mp4_release(dec_t *d) {
    mp4_priv_t *p = (mp4_priv_t *)d->cptr;
    d->scalable_stack=NULL;
    if (p) { live_acc_free(d, p); if (p->idx) sauti_aac_mp4_index_free(p->idx); if (p->shape) sauti_aac_mp4_index_free(p->shape);if(p->esc)sauti_aac_mp4_esc_index_free(p->esc);if(p->esc_data)d->host->free(d->host->user,p->esc_data); d->host->free(d->host->user, p); d->cptr = NULL; }
}

static const aac_container_t mp4_container = { "mp4", mp4_fetch, mp4_resync, mp4_scan, NULL, NULL, mp4_release, mp4_prepare, mp4_seek_to, mp4_position, mp4_trim, 1 };

/* the same codec descriptor takes the other containers that hold raw AAC access units or ADTS frames: Matroska / WebM (maktabasauti_aac_mkv.c), MPEG-2 transport streams (maktabasauti_aac_ts.c) and FLV (maktabasauti_aac_flv.c) */
extern const aac_container_t aac_mkv_container, aac_ts_container, aac_flv_container;
extern const aac_container_t aac_vm_container;
int aac_vm_probe(const uint8_t *p, size_t n);
int aac_mkv_probe(const uint8_t *p, size_t n);
int aac_ts_probe(const uint8_t *p, size_t n);
int aac_flv_probe(const uint8_t *p, size_t n);
static int32_t MAKTABASAUTI_CALL mp4_probe(const maktabasauti_codec_t *self, const uint8_t *p, size_t n, const char *hint) {
    (void)self; (void)hint;
    if (!p) return 0;
    if (aac_vm_probe(p, n)) return 85;
    if (sauti_aac_mp4_probe(p, n)) return 60;                                           /* ftyp: ALAC/inne odrzuci open */
    if (aac_mkv_probe(p, n)) return 55;                                                 /* a Matroska file without an AAC track is refused by open */
    if (aac_ts_probe(p, n)) return 55;
    if (aac_flv_probe(p, n)) return 55;
    return 0;
}
static maktabasauti_result_t MAKTABASAUTI_CALL mp4_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *host, maktabasauti_reader_t *rd, maktabasauti_stream_info_t *info, void **state) {
    uint8_t head[1100]; int64_t n = host->peek(host->user, rd, head, sizeof head);
    if (n < 0) return (maktabasauti_result_t)n;
    if (aac_vm_probe(head, (size_t)n)) return aac_eng_open(self, &aac_vm_container, host, rd, info, state);
    if (!sauti_aac_mp4_probe(head, (size_t)n)) {
        if (aac_mkv_probe(head, (size_t)n)) return aac_eng_open(self, &aac_mkv_container, host, rd, info, state);
        if (aac_ts_probe(head, (size_t)n)) return aac_eng_open(self, &aac_ts_container, host, rd, info, state);
        if (aac_flv_probe(head, (size_t)n)) return aac_eng_open(self, &aac_flv_container, host, rd, info, state);
    }
    return aac_eng_open(self, &mp4_container, host, rd, info, state);
}

const maktabasauti_codec_t maktabasauti_aac_mp4_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "aac-mp4", "AAC in MP4/M4A/M4B (LC, HE-AAC v1/v2; also fragmented): indexed on seekable input, one-pass live on non-seekable input; also Matroska / WebM, MPEG-2 TS and FLV", "maktabasauti_aac",
    MAKTABASAUTI_CODEC_FLAG_HAS_SEEK, 0u, NULL,
    mp4_probe, mp4_open, aac_eng_read, aac_eng_seek, aac_eng_reset, aac_eng_flush, NULL, aac_eng_last_error, aac_eng_get_info, aac_eng_close, { NULL }, { NULL }
};
const maktabasauti_codec_t *maktabasauti_aac_mp4_codec(void) { return &maktabasauti_aac_mp4_desc; }
