# Odbiór CMC, CM3, CMS, CMR i DMC

**Status — ukończone w opisanym zakresie.** Wszystkie sześć deskryptorów
przeszło regresję po zdjęciu EXPERIMENTAL. Zachowano identyfikator
`atari-cmc-experimental` dla zgodności z klientami.

29.12.2026. Kryteriami są poprawny wybór wariantu przez SDK, zgodne
długości C i NASM, pełne rejestry wobec ASAP na przykładzie każdej
odmiany, identyczny PCM po resecie, dokładny seek oraz EOF. Regresja
obejmuje uszkodzone wejścia, limity, ASan i UBSan. Próba przewijania
po dziesięciu minutach działa osobno bez sanitizerów. LSan wyłączono
ze względu na ptrace.

## Moduły lokalne

Z plików SAP typu C przez asapconv wydzielono 1370 modułów z rozszerzeniem
wskazanym przez %e. Obie implementacje otworzyły podutwór 0 przez publiczne
API z rejestrem sześciu deskryptorów CMC. Zgadzają się warianty, liczby
wywołań, pętle i długości. Rozkład rozszerzeń to 1222 CMC, 7 CM3,
84 CMS, 36 CMR i 21 DMC. To osobny zbiór od opisanego wcześniej
w [analizie formatu](ATARI8_CMC_FORMAT.md).

| Moduł | Wywołania | Bajty rejestrów | Ramki 48 kHz |
|---|---:|---:|---:|
| 11223344.cmc | 2304 | 20 736 | 2 218 017 |
| Koleda_3.cm3 | 15 120 | 136 080 | 14 555 739 |
| 12th_Warrior.cms | 8129 | 146 322 | 7 825 635 |
| Asleep.cmr | 34 944 | 314 496 | 33 639 930 |
| Chaos.dmc | 9600 | 86 400 | 4 620 869 |

Każdy z 704 034 bajtów zgadza się z ASAP w C i NASM. W DMC lokalna
kopia skanera wykonuje 156 linii między odczytami. Ignorujemy znaczniki
czasu skanera. Dla CMS porównujemy oba układy, także wyciszone kanały.
Zakres obejmuje pierwsze przejście wraz z jedną iteracją pętli lub
odczyt do zatrzymania według Sauti. To kontrola zawartości rejestrów,
bez niezależnego pomiaru długości pętli.

SDK odczytało 62 860 190 ramek w blokach do 997 ramek. Po skokach
do środka, końcówki i EOF oraz resecie porównano wszystkie próbki
drugiego przebiegu w blokach do 251 ramek. Pomiar sprawdza powtarzalność.
Faza szumu i przesunięcia zapisów opisane w analizie formatu nadal
ograniczają zgodność brzmienia z oryginalnym odtwarzaczem.

## Powtarzanie

Katalog modułów i źródła ASAP z wygenerowanym asap-asapscan.c oraz
zbudowanym asapscan pozostają lokalne. Zmienna modules wskazuje katalog
z modułami. Dla samego porównania rejestrów można dodać --rows-only.

```sh
ASAN_OPTIONS=detect_leaks=0 make test-atari8-cmc
for portable in 0 1; do
    out=build/cmc-whole/$portable
    PORTABLE=$portable sh tests/build_atari8_cmc_whole.sh "$out"
    "$out/probe" open "$modules"/* > "$out/open.log"
    python3 tests/check_atari8_cmc_whole.py "$out/probe" "$modules" "$ASAP_SRC"
done
cmp build/cmc-whole/0/open.log build/cmc-whole/1/open.log
```
