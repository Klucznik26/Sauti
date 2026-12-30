#ifndef SAUTI_AAC_MP4_H
#define SAUTI_AAC_MP4_H
#include "sauti_aac_lcw.h"
#include "sauti_aac_scalable.h"
#include <stddef.h>
#include <stdint.h>

/* Minimalny demuxer ISO BMFF (MP4/M4A/M4B) dla AAC: znajduje pierwsza ssciezke dzwiekowa `mp4a` (AAC), czyta AudioSpecificConfig i tablice probek (stsz, stsc,
 * stco/co64) i owija KAZDA jednostke dostepu w naglowek ADTS (bez CRC), dzieki czemu wszystkie natywne adaptery ADTS (LC mono/stereo/wielokanalowy, HE) dzialaja bez zmian.
 * Lista edycji (elst, pierwszy wpis niepusty) daje przyciecie jak w FFmpeg: `skip_samples` (opoznienie kodera) i `duration_samples`.
 * Fragmentowane MP4 (moov z mvex/trex + moof/traf/trun, rozmiary z trun, tfhd albo trex, podstawa offsetow z base_data_offset albo poczatek moof): jednostki z tablic stbl i z
 * fragmentow tworza jedna liste; niepelny (ucięty) ostatni fragment jest pomijany, kompletne zostaja.
 * Warianty kontenera: esds takze w pudelku `wave` (QuickTime, wersja 1/2 wpisu mp4a), rozmiary z stsz albo stz2 (4/8/16 bitow), segmenty DASH (styp/sidx pomijane).
 * Nieobslugiwane (zwraca 0, bez PCM zastepczego): brak sciezki AAC, inny kodek (np. ALAC), czestotliwosc poza tablica ADTS, AU > 8184 B, uszkodzone tabele. */
typedef struct {
    unsigned aot;                 /* typ obiektu z ASC (2 = LC; 5/29 = SBR/PS jawnie; 23 = AAC-LD, 39 = AAC-ELD bez SBR: tylko sciezka strumieniowa silnika) */
    unsigned frame480;            /* AAC-LD / ELD: ramka 480 zamiast 512 probek; AAC-LC (aot 2): frameLengthFlag = 1, ramka 960 (tylko mono i stereo bez SBR) */
    unsigned rate_index;          /* indeks czestotliwosci rdzenia (ADTS) */
    unsigned sample_rate;         /* czestotliwosc rdzenia, Hz */
    unsigned channel_config;      /* channel_configuration z ASC (0 = PCE w strumieniu) */
    unsigned sbr_downsampled;     /* explicit SBR signalling with the extension sampling frequency equal to the core rate: the SBR output has the core rate (32-band synthesis) */
    unsigned sbr_explicit;        /* the AudioSpecificConfig signals SBR explicitly (AOT 5 / 29 or the 0x2b7 extension) */
    unsigned has_pce;             /* AOT 1 / 2 with channelConfiguration 0: the program_config_element of the ASC is in `pce` (decoded by sauti_aac_lcw) */
    SautiAacLcwLayout pce;
    uint64_t sample_count;        /* liczba jednostek dostepu (po 1024 probki rdzenia) */
    uint64_t skip_samples;        /* z elst: probki do pominiecia na poczatku (czestotliwosc rdzenia) */
    uint64_t duration_samples;    /* z elst: dlugosc po przycieciu (0 = bez ograniczenia) */
    /* iTunSMPB (informacja "gapless" iTunes) w moov, uzyta tylko gdy nie ma listy edycji: wartosci w probkach RDZENIA jak w pliku (dla HE-AAC 24 kHz plik ma 2048 / 768 /
     * 288000, FFmpeg podwaja je do 4096 / 1536 / 576000): adapter skaluje je jak liste edycji. */
    uint32_t gapless;             /* 1 = jest iTunSMPB */
    uint64_t gapless_priming;     /* probki do pominiecia na poczatku */
    uint64_t gapless_samples;     /* dlugosc po przycieciu (0 = bez ograniczenia) */
    uint8_t asc[256];             /* AudioSpecificConfig (kopia z esds): USAC (42), BSAC (22), ELD z SBR: konfiguracja przekazywana do silnika */
    unsigned asc_len;
    unsigned ep_config;           /* AOT 20: 1 = polaczone AU. ER TwinVQ: 0 = jedna jednostka, 1 = dwie klasy bajtowe. sauti_aac_asc_info odrzuca wartosc inna niz 0. */
} SautiAacMp4Info;

/* 1 = zbudowano strumien ADTS (`*adts` z malloc, zwolnic free()), 0 = nie dotyczy / nieobslugiwane / bledne. */
int sauti_aac_mp4_to_adts(const uint8_t *data,size_t size,uint8_t **adts,size_t *adts_length,SautiAacMp4Info *info);
/* Tani test prefiksu: `ftyp` w pierwszych bajtach. */
int sauti_aac_mp4_probe(const uint8_t *data,size_t size);

/* STRUMIENIOWO / INDEKS PROBEK: ten sam demuxer bez wczytywania pliku.  Wywolujacy czyta tylko pudelko moov (jego zawartosc) i kolejne moof (zawartosc + pozycja w pliku), a indeks
 * trzyma liste jednostek dostepu {pozycja w pliku, rozmiar} (16 B na probke: pamiec O(liczba probek), jak w kazdym demuxerze MP4; nie ma w niej danych audio).  Cala pamiec przez
 * podane funkcje alokatora.  Jednostki z tablic stbl (moov) i z fragmentow (moof, w kolejnosci dodania) tworza jedna liste, jak w sauti_aac_mp4_to_adts. */
typedef struct {
    void *user;
    void *(*alloc)(void *user,size_t size);
    void (*free)(void *user,void *ptr);                  /* ptr != NULL */
} SautiAacMp4Alloc;
/* AudioSpecificConfig of a container (MP4 esds, Matroska CodecPrivate) -> info; 0 = not an AAC configuration the engine decodes. */
int sauti_aac_asc_info(const uint8_t *asc,size_t n,SautiAacMp4Info *info);
typedef struct SautiAacMp4Index SautiAacMp4Index;
/* Memory-backed Scalable track, including fragments. The caller owns the index. */
SautiAacMp4Index *sauti_aac_mp4_scalable_index(const uint8_t *data,size_t size,SautiAacMp4Info *info);
/* Tworzy indeks z zawartosci pudelka `moov` (bez naglowka pudelka).  NULL = brak sciezki AAC / nieobslugiwane / blad (przyczyny jak w sauti_aac_mp4_to_adts).  `info` wypelnione jak tam
 * (bez sample_count; skip/duration z elst albo iTunSMPB). */
SautiAacMp4Index *sauti_aac_mp4_index_new(const SautiAacMp4Alloc *a,const uint8_t *moov,size_t moov_size,SautiAacMp4Info *info);
/* ER TwinVQ epConfig 1: exactly two mp4a sound tracks, the same AOT 21
 * configuration and no edit list. The independent track is class 0 (bytes
 * before the shape vectors). The track whose single tref/dpnd names that
 * track is class 1. Sample counts in moov match, including both zero.
 * mvex is accepted when both tracks have trex; the caller then appends each
 * moof to both indexes and the counts must still match. The return value is
 * the class 0 index and *shape is class 1. NULL leaves *shape NULL. Live
 * input is handled by the caller using these same indexes; one-track
 * files are not this entry. Fragment appends validate complete tfhd/trun
 * syntax and offset arithmetic, leaving the sample list unchanged on error. */
SautiAacMp4Index *sauti_aac_mp4_tvq_ep1_new(const SautiAacMp4Alloc *a,const uint8_t *moov,size_t moov_size,SautiAacMp4Info *info,SautiAacMp4Index **shape);
/* Dodaje jednostki z fragmentu: `box_start` = pozycja pudelka moof w pliku (domyslna podstawa offsetow), `payload` = zawartosc pudelka (bez naglowka). 1 = ok, 0 = blad (indeks nietkniety). */
int sauti_aac_mp4_index_add_moof(SautiAacMp4Index *idx,uint64_t box_start,const uint8_t *payload,size_t payload_size);
uint64_t sauti_aac_mp4_index_count(const SautiAacMp4Index *idx);
/* pozycja i rozmiar jednostki i; 1 = ok, 0 = poza zakresem */
/* 0 for ordinary tracks, 2..8 for an aligned epConfig 0 stack.
 * Configurations are borrowed until index_free. Layer 0 is the base. */
unsigned sauti_aac_mp4_er_stack(const SautiAacMp4Index *idx,const SautiAacErScalableConfig **cfg);
int sauti_aac_mp4_layer_get(const SautiAacMp4Index *idx,unsigned layer,uint64_t sample,
                            uint64_t *offset,uint32_t *bytes);
int sauti_aac_mp4_index_get(const SautiAacMp4Index *idx,uint64_t i,uint64_t *offset,uint32_t *size);
int sauti_aac_mp4_index_has_fragments(const SautiAacMp4Index *idx);   /* moov ma mvex: moga istniec moof */
/* Zapomina wszystkie dotychczasowe jednostki (indeks zostaje uzyteczny: nastepne moof dopisuja od zera).  Dla wejscia NA ZYWO: pamiec indeksu jest ograniczona rozmiarem jednego
 * fragmentu, a nie dlugoscia strumienia. */
void sauti_aac_mp4_index_forget_units(SautiAacMp4Index *idx);
void sauti_aac_mp4_index_free(SautiAacMp4Index *idx);
/* epConfig=1 BSAC: one dependency chain of 1..6
 * synchronized tracks, cumulative frame boundaries in each mdhd timescale
 * with a fixed inferred quantization phase (floor/ceil/nearest included),
 * including zero-tick frames in coarse positive clocks, optional padb per
 * sample. AU count and payload bytes define progress. Independent class
 * clocks require a common possible nonnegative initial origin under one
 * shared floor, ceil or nearest (ties upward) convention. Subsequent DTS must
 * continue exactly. All phases consistent with durations are retained;
 * phase is never reset between moofs.
 * MP4/fMP4 admits positive contiguous unit-rate elst v0/v1 segments per
 * class, collapsing to identical exact core-sample trim bounds. Edited fMP4 origins must
 * resolve to the same core PCM sample in all classes. After composition
 * shift, the first presentation sample must be at/before edit media_time.
 * Query index_trim after anchoring; the adapter checks source bounds after
 * indexing or when live input ends. ctts v0/v1 and trun composition offsets
 * admit one constant exact core-sample shift shared by all AUs/classes.
 * mvex/trex may initialize fragment defaults.
 * Metadata only; each get returns exact payload bits for the full source;
 * info retains absolute edit start/duration; index_trim returns PCM trim.
 * info contains the normalized epConfig=0 core ASC after class reassembly. */
typedef struct SautiAacMp4EscIndex SautiAacMp4EscIndex;
SautiAacMp4EscIndex *sauti_aac_mp4_esc_index_new(const SautiAacMp4Alloc *a,const uint8_t *moov,size_t size,SautiAacMp4Info *info);
void sauti_aac_mp4_esc_index_free(SautiAacMp4EscIndex *index);
unsigned sauti_aac_mp4_esc_index_classes(const SautiAacMp4EscIndex *index);
uint64_t sauti_aac_mp4_esc_index_count(const SautiAacMp4EscIndex *index);
/* 1: fixed signed composition shift in core PCM samples. 0: no source AU
 * indexed yet; output unchanged. An omitted offset is zero once anchored. */
int sauti_aac_mp4_esc_index_composition_offset(const SautiAacMp4EscIndex *index,int64_t *offset);
/* 1: normalized explicit edit in core PCM samples, relative to the first
 * source AU. 0: no edit or first fragment not anchored; outputs unchanged.
 * info from index_new contains absolute edit time; this query supplies the
 * relative trim after the first fragment, without modifying that info. */
int sauti_aac_mp4_esc_index_trim(const SautiAacMp4EscIndex *index,uint64_t *skip,uint64_t *duration);
int sauti_aac_mp4_esc_index_get(const SautiAacMp4EscIndex *index,unsigned cls,uint64_t sample,uint64_t *offset,uint32_t *bytes,size_t *bits);
/* Fragment append is atomic across all classes, including decode-time and rounding-phase interval state.
 * Exact class bit lengths come from sample_flags padding bits (trex/tfhd/trun).
 * All classes must contribute the same number of synchronized AUs per moof.
 * Forgetting samples retains the next decode time, rounding-phase interval and allocated capacity. */
int sauti_aac_mp4_esc_index_has_fragments(const SautiAacMp4EscIndex *index);
int sauti_aac_mp4_esc_index_add_moof(SautiAacMp4EscIndex *index,uint64_t start,const uint8_t *data,size_t size);
void sauti_aac_mp4_esc_index_forget_units(SautiAacMp4EscIndex *index);
#endif
