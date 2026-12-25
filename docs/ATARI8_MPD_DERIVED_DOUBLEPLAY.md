# MPD — odbiór pochodnego wejścia DoublePlay

Stan: 2026-12-20, uzupełnione 2026-12-25. Rozszerzenie testów, bez zmian dekodera ani ABI.
Część z `Komar` nie jest odbiorem autentycznego utworu MPD; taki jest niżej.

## Prawdziwy plik MPD (2026-12-25)

Od tego dnia jest też plik zapisany jako `.mpd`: `POKEY_1999.mpd`, 2256 bajtów,
od właściciela projektu. SHA-256:
`dd431fb62220a6a2454527e3f6acaa96cfb16df1a1fe240bfbea0d39c2aacb45`.
Utwór wygenerował ChatGPT na zlecenie właściciela projektu, który udostępnił go do
testów Sauti. Plik, jego pochodzenie i oczekiwane wyniki są w
[tests/data/atari8](../tests/data/atari8/README.md); stały test to
`make test-atari8-mpd-file`.

- Kodek `mpd` otwiera go bez opcji i gra do naturalnego końca: 418,767 s;
  ASAP podaje 418,766 s (`FASTPLAY 156`, bez `LOOP`).
- Cały utwór, 41761 wywołań PLAY, porównano z oryginalnym odtwarzaczem 6502:
  20100818 ramek PCM w PAL i 19917466 w NTSC, 48 kHz, z odświeżaniem pamięci,
  a także przez publiczne SDK. Wszystkie ramki są identyczne, tak samo stan
  układu i filtra na końcu. Emulator CPU i układu POKEY jest po obu stronach
  ten sam, więc to dowód zgodności odtwarzacza, a nie brzmienia układu.
- Z nagraniem z ASAP zgadza się obwiednia głośności (korelacja 0,985 w oknach
  0,1 s) i widmo (0,971). Przebiegów próbka w próbkę to nie potwierdza.

Przy okazji poprawiono sondy porównujące z odtwarzaczem 6502: od wprowadzenia
filtra o ograniczonym paśmie liczyły wzorzec starym filtrem i padały na
początku, także dla `Komar.mpd`.

## Pochodzenie i zakres

Z [oficjalnego archiwum przykładów ASAP](https://asap.sourceforge.net/examples.zip)
użyto `Komar.mpt`. Pochodne `Komar.mpd` ma identyczne bajty; zmieniono
interpretację wariantu. [Opis formatów ASAP](https://asap.sourceforge.net/formats.html)
określa MPD jako MPT DoublePlay. Oryginalny konwerter ASAP potwierdził
siatkę `FASTPLAY 156`, wobec 312 dla MPT, i wyliczył odpowiednio
88596 oraz 177193 ms z LOOP. Nie edytowano danych modułu.

SHA-256 modułu w obu wariantach:
`9a7251b4201ec74a71c830a542634cc2e7e6ce45c063387f2a2f5852e97b7401`.
SHA-256 pobranego archiwum:
`ceec720f9aef41b32cd440ff2c5de2b9371e67418459edc30735f0ff692add9b`.
Muzyka, player i konwerter pozostają zewnętrznymi zasobami.

## Wyniki

Każdy przebieg ma 8836 PLAY, refresh i 48 kHz. W obu zegarach zachowano
jawną siatkę 312/156; NTSC nie przechodzi tutaj na 262 linie jak w MD2.
Budżet pokrywa cały odpowiedni TIME ASAP z jednym dodatkowym PLAY na fazę.

| Wariant | PAL: ramki PCM | NTSC: ramki PCM | Weryfikacja |
| --- | ---: | ---: | --- |
| Oryginalny MPT | 8506251 | 8428660 | natywny player wobec oryginalnego CPU, PCM/stan/seek/reset |
| Pochodny MPD | 4253126 | 4214330 | ten sam zakres natywny oraz osobno publiczne SDK |

Wszystkie sześć konfiguracji przeszło O2/NASM. MPD przez publiczne SDK
zachował dokładnie te same liczniki i PCM. Próby potwierdzają wykonanie
DoublePlay oraz pełne sprawdzane okna. Utwór pozostaje zapętlony;
osiągnięcie budżetu nie jest naturalnym EOF. Nie jest to analogowe
porównanie z ASAP: oryginalny program 6502 i model natywny używają
wspólnego CPU/renderera POKEY. Nie wykonywano osobnego ASan tego wejścia.

## Odtworzenie

Sondę `reference` buduje istniejący `run_atari8_mpt_tests.sh` po podaniu
zewnętrznego `MPT_REFERENCE_DIR`. Dla pochodnego wejścia PAL:

```sh
cp /external/Komar.mpt /tmp/Komar-derived.mpd
MPT_PUBLIC_SUBSONG=0 MPT_AUTOMATIC_PLAYER=1 MPT_ENGINE_PCM_REFRESH=1 \
  MPT_ENGINE_PCM_RATE=48000 /fresh/reference \
  /reference/mpt.obx /reference/mpt.labels mpd \
  /tmp/Komar-derived.mpd 8836 0 --track-end
```

NTSC dodaje `MPT_ENGINE_PCM_NTSC=1`; siatka MPD pozostaje 156.

## Dowody i ograniczenia

`build/mpt-time-corpus-audit/komar-doubleplay/` zawiera `provenance.json`,
`report.json`, `public-report.json`, sześć logów i `time-validation.json`.
Pierwszy pomocnik zaniżał minimum ramek NTSC przez zastosowanie 262 linii.
Surowy raport zachowano; osobne sprawdzenie potwierdza pełne TIME na
rzeczywistej siatce 312/156 dla wszystkich już uzyskanych ramek. Nie
powtarzano renderowania ani nie obniżono wymagań. Publiczna próba używała
od początku poprawnego minimum. Źródła i binaria wskazuje
`build/mpt-time-corpus-audit/source-snapshot.json`.

Nie zwiększono liczby rzeczywistych plików MPD ani par korpusu MD1/MD2.
W sprawdzonych wcześniej przykładach i publicznej migawce metadanych
ASMA nie znaleziono autentycznego MPD; nie dowodzi to jego nieistnienia
w innych zbiorach. Pozostają takie wejścia, pozostałe profile oraz
niezależna zgodność brzmienia.

## Poszukiwanie autentycznego MPD — 2026-12-24

- **ASMA:** 282 pliki SAP mają `FASTPLAY 156`. ASAP rozpoznaje w nich
  158 RMT, 74 TMC, 27 DMC i 3 TM2, ale żadnego MPD. Pozostałych 20 nie
  rozpoznaje. Porównano ich kod z plikiem MPT `Jade.sap`: pięć znanych
  plików MPT ma podobieństwo 0,43–0,47, sześć plików RMT i TMC do 0,041,
  a te 20 do 0,052. Nie ma więc śladu odtwarzacza MPT.
- **Modland** (spis z 2026-12-24, 517925 pozycji): brak plików `.mpd`,
  `.md1`, `.md2`, `.d8` i `.d15`; z Atari 8-bit są tylko pliki SAP.
- **Archiwum Uniwersytetu Michigan:** strona odrzuca automatyczne
  pobieranie, więc go nie przejrzano.

Odbiór MPD nadal opiera się na wejściu pochodnym `Komar.mpd`.
