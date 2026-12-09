#!/usr/bin/env bash
# MIX1/YMT1/YMT2 (src/decoders/retro/atari/sauti_decoder_ymt.c): testy pod ASan/UBSan + mutanty.
set -uo pipefail
cd "$(dirname "$0")/.."
W=$(mktemp -d "${TMPDIR:-/tmp}/ymtmut.XXXXXX") || exit 1
trap 'rm -rf -- "$W"' EXIT
S=src/decoders/retro/atari/sauti_decoder_ymt.c
build() { gcc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude tests/test_decoder_ymt.c "$1" -o "$W/t" 2>"$W/err"; }
build "$S" || { head -5 "$W/err"; echo "FAIL: budowa"; exit 1; }
ASAN_OPTIONS=detect_leaks=1 "$W/t" || exit 1
total=0; killed=0
mut() {
    total=$((total+1))
    python3 - "$S" "$W/m.c" "$2" "$3" <<'PY' || { echo "  NIE PASUJE: $1"; exit 1; }
import sys
s = open(sys.argv[1]).read(); a, b = sys.argv[3], sys.argv[4]
sys.exit(1) if s.count(a) != 1 else open(sys.argv[2], "w").write(s.replace(a, b))
PY
    build "$W/m.c" || { echo "  blad budowy: $1"; head -3 "$W/err"; exit 1; }
    if ASAN_OPTIONS=detect_leaks=1 timeout 20 "$W/t" >/dev/null 2>&1; then echo "  PRZEZYL: $1"; else killed=$((killed+1)); fi
}
mut "MIX1: znak probek ignorowany"        "s->signed_samples = be32(data + 12) & 1u;" "s->signed_samples = 0u;"
mut "MIX1: bez konwersji unsigned"        "(int)(int8_t)(smp[idx] ^ (s->signed_samples ? 0u : 0x80u)) * 256 : 0;" "(int)(int8_t)smp[idx] * 256 : 0;"
mut "MIX1: ulamek wejscia ignorowany"     "uint64_t need = (len << 32) - f;" "uint64_t need = (len << 32); (void)f;"
mut "MIX1: ulamek nie przechodzi dalej"   "frac = (uint32_t)(end & 0xFFFFFFFFull);" "frac = 0u; (void)end;"
mut "MIX1: blok poza probkami"            "if (st + len > s->sample_size) return 0;" "(void)st;"
mut "MIX1: zerowa czestotliwosc"          "if (!be16(s->table + 12u * b + 10u) || !block_step(s, b)) return 0;" ""
mut "MIX1: seek do powtorzenia"           "if (target < at + n || s->crep + 1u >= block_reps(s, b)) {" "if (1) {"
mut "MIX1: rozmiar probek poza plikiem"   "if (s->sample_size > length - at) goto bad;" ""
mut "MIX1: brak terminatora tekstu"       "if (k >= s->length) return 0;" ""
mut "YMT: skala glosow"                   "int32_t scale = (int32_t)(256u / s->nvoices);" "int32_t scale = 256;"
mut "YMT: glosnosc 7 bitow"               "vo->vol = vol & 63u;" "vo->vol = vol & 127u;"
mut "YMT: bit petli"                      "vo->loop = (vol & 0x40u) != 0u;" "vo->loop = (vol & 0x80u) != 0u;"
mut "YMT: czestotliwosc 0 nie zatrzymuje" "if (!freq) { vo->running = 0; vo->freq = 0u; continue; }" "if (!freq) { continue; }"
mut "YMT: nuta poza tablica"              "if (note != 0xFFu && note < s->ndrums) {" "if (note != 0xFFu) {"
mut "YMT: 0xFF startuje bebna"            "if (note != 0xFFu && note < s->ndrums) {" "if (note < s->ndrums) {"
mut "YMT2: przesuniecie czestotliwosci"   "s->shift = (s->flags >> 28) & 15u;" "s->shift = 0u;"
mut "YMT: przeplot zly"                   "plane * s->nframes + frame : " "plane + frame : "
mut "YMT: koniec ramki zaokraglany w gore" ": (uint64_t)(s->frame + 1u) * YMT_RATE / s->rate;" ": ((uint64_t)(s->frame + 1u) * YMT_RATE + s->rate - 1u) / s->rate;"
mut "YMT: dlugosc calkowita"              ": (uint64_t)s->nframes * YMT_RATE / s->rate; }" ": (uint64_t)s->nframes * YMT_RATE / s->rate + 1u; }"
mut "YMT1 czyta pola YMT2"                "if (s->kind == K_YMT2) {
                if (length - at < 4u) goto bad;" "if (1) {
                if (length - at < 4u) goto bad;"
mut "YMT2: powtorzenie nie ograniczone"   "if (rep > size) rep = size;" ""
mut "YMT: krok bez przesuniecia"          ": (((uint64_t)vo->freq << s->shift) << 32) / YMT_RATE;" ": (((uint64_t)vo->freq) << 32) / YMT_RATE;"
mut "YMT: petla od zera"                  "if (vo->loop && vo->rep && vo->rep <= vo->size) vo->pos -= (uint64_t)vo->rep << 32;" "if (vo->loop && vo->rep && vo->rep <= vo->size) vo->pos = 0u;"
mut "YMT: petla bez ograniczenia"         "if (vo->loop && vo->rep && vo->rep <= vo->size)" "if (vo->loop)"
mut "YMT: brak bufora zdarzen"            "if (events * 4u > length - at) goto bad;" ""
mut "YMT: za duzo glosow"                 "s->nvoices > YMT_MAX_VOICES" "s->nvoices > 4096u"
mut "YMT: seek bez powtorki stanu"        "ymt_reset(s);
    {   float scratch[1024];" "{   float scratch[1024]; s->pos = frame; frame = 0u;"
mut "YMT: tabela beben ponad plik"        "if (size > length - at) goto bad;" ""
mut "MIX1: powtorzenie 0 nie gra"          "return r ? r : 1u; }" "return r; }"
mut "MIX1: znak probek przy interpolacji"  "int b = (int)(int8_t)(smp[idx + 1u] ^ (s->signed_samples ? 0u : 0x80u)) * 256;" "int b = (int)(int8_t)smp[idx + 1u] * 256;"
mut "MIX1: ulamek interpolacji"            "(int)((at >> 20) & 0xFFFu)) >> 12;" "(int)((at >> 19) & 0xFFFu)) >> 12;"
mut "MIX1: przesuniecie interpolacji"      "(int)((at >> 20) & 0xFFFu)) >> 12;" "(int)((at >> 20) & 0xFFFu)) >> 11;"
mut "MIX1: ostatnia probka bez sasiada"    "if (!s->hold && idx + 1u < len) {" "if (!s->hold && idx < len) {"
mut "MIX1: interpolacja zawsze wylaczona"  "if (!s->hold && idx + 1u < len) {" "if (0) {"
mut "YMT: interpolacja zawsze wylaczona"   "if (!s->hold && idx + 1u < vo->size) {" "if (0) {"
mut "YMT: ostatnia probka bez sasiada"     "if (!s->hold && idx + 1u < vo->size) {" "if (!s->hold && idx < vo->size) {"
mut "YMT: ulamek interpolacji"             "(int64_t)((vo->pos >> 16) & 0xFFFFu)) >> 16);" "(int64_t)((vo->pos >> 15) & 0xFFFFu)) >> 16);"
mut "YMT: przesuniecie interpolacji"       "(int64_t)((vo->pos >> 16) & 0xFFFFu)) >> 16);" "(int64_t)((vo->pos >> 16) & 0xFFFFu)) >> 15);"
mut "domyslnie przytrzymanie"              "s->hold = 0;
    s->kind" "s->hold = 1;
    s->kind"
mut "compat: krok MIX1 bez obciecia"      "return s->compat ? ((f << 12) / YMT_RATE) << 20 : (f << 32) / YMT_RATE;" "return (f << 32) / YMT_RATE;"
mut "compat: krok YMT bez obciecia"       "s->compat ? ((((uint64_t)vo->freq << 16) << s->shift) / YMT_RATE) << 16 : " ""
mut "compat: ramka calkowita"             "s->compat ? (uint64_t)(s->frame + 1u) * (YMT_RATE / s->rate) : " ""
mut "compat: dlugosc YMT"                 "return s->compat ? (uint64_t)s->nframes * (YMT_RATE / s->rate) : (uint64_t)s->nframes * YMT_RATE / s->rate;" "return (uint64_t)s->nframes * YMT_RATE / s->rate;"
mut "compat: bez przeliczenia dlugosci MIX1" "mix_reset_to(s, 0u);
    } else {
        s->total = ymt_total(s);" "(void)mix_reset_to;
    } else {
        s->total = ymt_total(s);"
mut "YMT: iloczyn interpolacji 32-bitowy" "a += (int32_t)(((int64_t)(b - a) * (int64_t)((vo->pos >> 16) & 0xFFFFu)) >> 16);" "a += ((b - a) * (int32_t)((vo->pos >> 16) & 0xFFFFu)) >> 16;"
# Pominiete mutanty rownowazne (nie da sie ich odroznic z zewnatrz): blok bez powtorzen na liscie (wyszukiwanie i tak wybiera ostatni blok o tym samym poczatku), `<` zamiast `<=` w wyszukiwaniu
# (granica powtorzenia obsluzona w odczycie), seek na koniec (odczyt zwraca 0), kontrola liczby blokow (powtorzona przez kontrole tekstu), maska flag YMT2 (uzywany tylko bit 0).
echo "mutanty: $killed/$total zabitych"
[ "$killed" = "$total" ] && echo "PASS: ymt decoder (testy + $total mutantow)" || { echo "FAIL"; exit 1; }
