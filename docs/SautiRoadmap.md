# Sauti — mapa rozwoju

**Ostatnia weryfikacja całości:** 2026-12-08

**Powiązane:** [API MaktabaSauti](MAKTABASAUTI_API.md) · [Architektura](ARCHITECTURE.md) · [Plan biblioteki](BIBLIOTEKA_PLAN.md) · [Drzewo dekoderów](../src/decoders) · [Rejestr kodeków](../src/maktabasauti/mks_legacy.c).

**Podstawa przeglądu:** main, commit `1f9cdb270624220ad660582ee0b8c43731cc8599`. Pierwsza inwentaryzacja, nie pełny audyt kodu ani ponowne wykonanie testów. Statusy są roboczą oceną na podstawie dokumentacji; nie zastępują odbioru właściciela. Daty statusów oznaczają datę tej oceny, a nie datę implementacji. Szczegółowe dowody pozostają w podlinkowanych dokumentach; liczby poniżej są historycznymi wynikami przywołanymi dla orientacji, nie niezależnym licznikiem testów.

## 1. Zasady aktualizacji

Paleta zgodna z [zasadymd.md AyoOS](https://github.com/Klucznik26/AyoOS/blob/main/docs/zasadymd.md), rewizja 2026-12-06. Nie używać procentów bez zdefiniowanego mianownika.

| Status | Kod | Znaczenie |
|---|---|---|
| Pomysł | purple | niezdecydowane |
| Do rozważenia | #17A2B8 | ocena |
| Plan | gray | zaakceptowane, nierozpoczęte |
| Zaczęte | yellow | szkielet |
| W toku (wczesny etap) | orange | część działa |
| W toku (zaawansowany etap) | navy | większość działa |
| Wykonane | #006A4E | odebrany zakres |
| Odłożone | #607D8B | świadome wstrzymanie |
| Porzucone | #795548 | świadoma rezygnacja |
| Błąd / zagrożenie | red | rzeczywista usterka lub bloker |

Przy każdej zmianie wpisu: status słowny i data YYYY-MM-DD. Brak danych nie jest statusem dojrzałości; oznaczenie **do audytu** nie jest dodatkowym kolorem. Odłożenie i porzucenie wymagają decyzji właściciela. Zachowywać historię wykonanych etapów. Aktualizować źródło prawdy i odnośniki; nie dublować bieżących liczników. Nowe powiązane dokumenty mają linkować w obie strony. Nie utożsamiać dekodowania, kodowania, adaptera zewnętrznego ani obsługi kontenera. Nie rozszerzać zakresu bez decyzji właściciela.

## 2. Rejestr formatów i odmian

47 pozycji inwentaryzacyjnych, nie 47 niezależnych kodeków ani 47 gotowych dekoderów. YMT1/YMT2 to jedna rodzina trackerowa; MIX1 to osobny format próbek. MPT/MPD/MD1/MD2 to jedna rodzina; podobnie AIFF/AIFF-C, DVS/DVSM i MOD/WOW. Profile AAC są rozwinięciem jednego wiersza. Banki D8/D15 nie są osobnymi utworami. WavPack i MIDI nie mają tu potwierdzonej pełnej integracji z domyślnym rejestrem. Własność implementacji i udział ASM/C wymagają odrębnego pomiaru dla każdego modułu.

| # | Format | Status | Zakres i otwarte sprawy | Źródło |
|---:|---|---|---|---|
| 1 | MP3 | <span style="color: navy;">w toku (zaawansowany etap) 2027-01-02</span> | własny dekoder warstw I, II i III (MPEG-1, 2 i 2.5), bez minimp3; VBR, ABR, Xing i Info; porównany z FFmpeg i LAME; zostaje odbiór właściciela | [Dokumentacja](MP3_LAYER3.md) |
| 2 | FLAC | własny rdzeń NASM i C | 1–8 kanałów w bibliotece, mono i stereo w SDL, układ kanałów z komentarza, kontrola MD5, testy PCM i strumieniowe (2027-01-02) | [Dokumentacja](FLAC_COMPLETENESS_PLAN.md) |
| 3 | WavPack | Do audytu — 2026-12-08 | adapter istnieje; zweryfikować zakres wersji, hybrydę, korekcję i testy | [Dokumentacja](MAKTABASAUTI_API.md) |
| 4 | ALAC | <span style="color: navy;">w toku (zaawansowany etap) 2027-01-02</span> | własny dekoder, 32 wzorce PCM (16/20/24/32 bity), MP4 także pofragmentowane, CAF, lista edycji; plik z iTunes zgodny bit w bit; zostaje odbiór właściciela | [Dokumentacja](ALAC.md) |
| 5 | TTA | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-27</span> | TTA1 z kontrolą CRC32 nagłówka, tabeli i ramek, 15/15 bitowo, bez TTA2 i Matroski | [Dokumentacja](TTA.md) |
| 6 | Vorbis | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | własny; floor 0/1 i residue 0/1/2; cały plik w pamięci, floor 0 bez rzeczywistych próbek | [Dokumentacja](VORBIS.md) |
| 7 | Opus | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | własny CELT/SILK/hybrid; pozostałe mapowania kanałów, FEC i odporność Ogg wymagają weryfikacji | [Dokumentacja](OPUS_PLAN.md) |
| 8 | Musepack | <span style="color: #006A4E;">wykonane 2026-12-08</span> | **ukończony**: SV7/SV8 mono i stereo, tagi APEv2; 10 + 13 plików bit w bit z `libmpcdec`; poza zakresem SV4–6, stosowanie ReplayGain i koder | [Dokumentacja](MUSEPACK.md) |
| 9 | AAC | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | Main/LC/SSR/LTP/HE/ER/LD/ELD; szczegółowy zakres w sekcji 3 | [Dokumentacja](AAC_COMPLETENESS_PLAN.md) |
| 10 | USAC / xHE-AAC | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | FD, LPD, eSBR, HBE, PVC, MPS; pozostałe kombinacje i narzędzia wg planu | [Dokumentacja](AAC_COMPLETENESS_PLAN.md) |
| 11 | TwinVQ | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | AOT 7: dekoder bazowy działa; sprawdzić pełny zakres transportów i zgodności | [Dokumentacja](TWINVQ_CONTAINERS.md) |
| 12 | ER TwinVQ | <span style="color: orange;">w toku (wczesny etap) 2026-12-08</span> | AOT 21: epConfig 0 i częściowo 1; warstwy, FEC, pozostałe transporty; scalenie ertwinvq nie jest odbiorem | [Dokumentacja](TWINVQ_ER.md) |
| 13 | BSAC | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | własne PCM, porównania ISO; publiczne transporty; pozostałe warianty i ochrona błędów | [Dokumentacja](AAC_COMPLETENESS_PLAN.md) |
| 14 | WAV | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-27</span> | PCM i float. Sprawdzone maski kanałów, granice cbSize oraz powtarzające się identyfikatory w RF64/BW64. Obsługa do 65 536 wpisów ds64 w plikach i strumieniach. ADPCM/G.711/G.726 osobno | [Dokumentacja](AUDYT_KODEKOW_2026_11_26.md) |
| 15 | AIFF | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | PCM, wielokanałowo; audyt pozostałych wariantów | [Dokumentacja](AUDYT_KODEKOW_2026_11_26.md) |
| 16 | AIFF-C | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-27</span> | PCM i wybrane kompresje, w tym IMA4 w MaktabaSauti | [Dokumentacja](AUDYT_KODEKOW_2026_11_26.md) |
| 17 | AU / SND | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-27</span> | PCM, G.711/G.726 oraz IEEE float 32/64 bit w plikach i strumieniach | [Dokumentacja](G711.md) |
| 18 | MS ADPCM | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-27</span> | WAV 1–8 kanałów, sprawdzone PCM, długość fact, skoki i błędne bloki. FFmpeg i libsndfile mono/stereo. Sprawdzony bezpośredni zapis SoX 5.1 i 7.1 na głosie Jensign. Do odbioru | [Dokumentacja](AUDYT_KODEKOW_2026_11_26.md) |
| 19 | IMA ADPCM | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-27</span> | WAV 1–8 kanałów, sprawdzone PCM, długość fact, skoki i błędne bloki. FFmpeg i libsndfile mono/stereo. Sprawdzony bezpośredni zapis SoX 5.1 i 7.1 na głosie Jensign. Do odbioru | [Dokumentacja](AUDYT_KODEKOW_2026_11_26.md) |
| 20 | Apple IMA4 | <span style="color: #006A4E;">wykonane 2026-12-27</span> | Dekodowanie AIFF-C w MaktabaSauti, stan predyktora między pakietami i dokładne przewijanie, potwierdzone dla mono i stereo | [Dokumentacja](AUDYT_KODEKOW_2026_11_26.md) |
| 21 | G.711 | <span style="color: #006A4E;">wykonane 2026-12-08</span> | **ukończony**: mu-law i A-law w WAV (także extensible), AIFF-C, AU i surowe; 17/17 prawdziwych plików bit w bit z FFmpeg; poza zakresem G.711.1 i G.726 (osobne pozycje), wektory ITU i wyjście 16-bitowe | [Dokumentacja](G711.md) |
| 22 | G.711.1 | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | R1/R2a/R2b/R3; nieobsługiwane aneksy, osobny audyt licencji danych | [Dokumentacja](G7111.md) |
| 23 | G.726 | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | WAV/AU/raw, także historyczne warianty G.721/G.723; inne kontenery i wielokanałowość otwarte | [Dokumentacja](G711.md) |
| 24 | SAP | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | B/C/D/R/S eksperymentalne; 6337 plików we wcześniejszej kampanii; ponowny odbiór po scheduler auto | [Dokumentacja](../src/decoders/retro/atari8/README.md) |
| 25 | RMT | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-26</span> | SDL dla RMT4 i RMT8, odczyt wierszy i konwersja PCM w NASM. Otwarte pozostają enumeracja podutworów, wierność PCM i warianty v2 | [Dokumentacja](RMT_COMPLETENESS_PLAN.md) |
| 26 | LZSS POKEY | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | 8/12/16, legacy, jawne ramki dla -e; ograniczenia autodetekcji i walidacji | [Dokumentacja](../src/decoders/retro/atari8/README.md) |
| 27 | VGM POKEY | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | mono/stereo, GD3, pętle; odbiór dokładności i pełnego zakresu poleceń | [Dokumentacja](../src/decoders/retro/atari8/README.md) |
| 28 | MPT | <span style="color: orange;">w toku (wczesny etap) 2026-12-08</span> | silnik i relatywne cykle POKEY, także relokacja; czas pierwszego zapisu, PCM i publiczny adapter otwarte | [Dokumentacja](MPT_COMPLETENESS_PLAN.md) |
| 29 | MPD | <span style="color: orange;">w toku (wczesny etap) 2026-12-08</span> | wspólny silnik MPT; pełne PCM i publiczny adapter otwarte | [Dokumentacja](MPT_COMPLETENESS_PLAN.md) |
| 30 | MD1 | <span style="color: orange;">w toku (wczesny etap) 2026-12-08</span> | próbki cyfrowe i model zegara; pełny odbiór odtwarzania | [Dokumentacja](MPT_COMPLETENESS_PLAN.md) |
| 31 | MD2 | <span style="color: orange;">w toku (wczesny etap) 2026-12-08</span> | melodia, sampler i sterowanie; pełny INIT/czas/PCM otwarte | [Dokumentacja](MPT_COMPLETENESS_PLAN.md) |
| 32 | YM | <span style="color: #006A4E;">wykonane 2026-12-09</span> | YM2/3/3b/5/6, tagi, natywne LHA poziomu 0 (LH0/LH5), publiczne API (NASM i portable C), fuzzery, porównanie ze ST-Sound. **Zamknięte decyzją właściciela 2026-12-09.** Granice: status `experimental` zostaje, brak zgodności cyklowej ze sprzętem, SID sinusoidalny i routing 8-bitowych digidrumów przybliżone (odniesienie ST-Sound też ich nie kończy), LHA poziomów 1/2/3 odrzucane. MIX1 i YMT1/2: pozycje 45–47. | [Dokumentacja](YM_SUPPORT_STATUS.md) |
| 33 | AVR | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | PCM 8/16, rzeczywiste pliki bitowo; 12/14 bit i pętle niepełne | [Dokumentacja](../src/decoders/retro/atari/README.md) |
| 34 | DVS | <span style="color: #006A4E;">wykonane 2026-12-08</span> | **ukończony** razem z DVSM (jeden format i moduł); granice w dokumentacji | [Dokumentacja](DVS.md) |
| 35 | DVSM | <span style="color: #006A4E;">wykonane 2026-12-08</span> | **ukończony**: Pack 0/2/4/5, tagi; 39 prawdziwych plików bit w bit; Voice mono i warianty bez próbek przyjęte jako granice | [Dokumentacja](DVS.md) |
| 36 | DTM | Do audytu — 2026-12-08 | adapter modułowy istnieje; audyt wariantów i regresji potrzebny | [Dokumentacja](MAKTABASAUTI_API.md) |
| 37 | IFF 8SVX | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | PCM, delta Fibonacci i wykładnicza, SEQN; PAN/obwiednie otwarte | [Dokumentacja](IFF_8SVX.md) |
| 38 | IFF 16SV | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | PCM mono/stereo; kompresja delta, quadro i SEQN nieobsługiwane | [Dokumentacja](IFF_16SV.md) |
| 39 | IFF MAUD | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | PCM, A-law/μ-law; pozostałe kompresje, float i pętle | [Dokumentacja](IFF_MAUD.md) |
| 40 | IFF SAMP | <span style="color: orange;">w toku (wczesny etap) 2026-12-08</span> | odtwarzanie fal; PlayMap, nuty, modulacja nieobsługiwane | [Dokumentacja](IFF_SAMP.md) |
| 41 | MOD | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | własny replay, wiele historycznych trackerów; dalszy odbiór wierności | [Dokumentacja](MOD_OPENMPT.md) |
| 42 | WOW | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | 8 kanałów, wspólny replay MOD; odbiór wariantów | [Dokumentacja](../src/decoders/retro/amiga/README.md) |
| 43 | VOC | <span style="color: navy;">w toku (zaawansowany etap) 2027-01-02</span> | PCM, cisza, Creative ADPCM 4; 2,6; 2 bity (mono), powtórzenia; wejście nieprzewijalne nie odtwarza powtórzeń, zmiana częstotliwości w środku pliku odrzucana | [Dokumentacja](../README.md) |
| 44 | MIDI | Do audytu — 2026-12-08 | adapter istnieje; zakres SMF, syntezy i testów wymaga audytu | [Dokumentacja](MAKTABASAUTI_API.md) |
| 45 | MIX1 | <span style="color: #006A4E;">wykonane 2026-12-09</span> | dekoder, publiczne API (surowy i LHA), tagi; tryb zgodności bit w bit z ST-Sound na Union Tcb 2.ym; 45 mutantów, fuzzing, ASan/UBSan. Zamknięte decyzją właściciela | [Dokumentacja](YM_MIX1_YMT.md) |
| 46 | YMT1 | <span style="color: #006A4E;">wykonane 2026-12-09</span> | dekoder trackera próbek; w trybie zgodności 99,9997 % próbek identycznych z ST-Sound na YMKNUCK.YM (różni się tylko niezapisany ogon odniesienia). Zamknięte decyzją właściciela | [Dokumentacja](YM_MIX1_YMT.md) |
| 47 | YMT2 | <span style="color: #006A4E;">wykonane 2026-12-09</span> | ten sam dekoder co YMT1 z różnicami YMT2; **brak prawdziwego pliku do porównania** (tylko fixtury według opisu formatu). Zamknięte decyzją właściciela, granica pozostaje | [Dokumentacja](YM_MIX1_YMT.md) |

## 3. Rodzina MPEG-4 Audio — szczegóły AAC

Źródło: [AAC_COMPLETENESS_PLAN.md](AAC_COMPLETENESS_PLAN.md). Status dotyczy całego wskazanego profilu, nie tylko podstawowego strumienia.

| Profil | Status | Odbiór / pozostałe sprawy |
|---|---|---|
| AAC Main | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | rzeczywisty plik, porównanie FFmpeg; pełny kontrakt do odbioru |
| AAC-LC | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | 960/1024, wielokanałowość, PCE, CCE; pełny odbiór |
| AAC SSR | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | synteza ISO, 216 strumieni; brak pełnego wzorca PCM |
| AAC LTP | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | porównania ISO/FFmpeg; odbiór wariantów |
| HE-AAC v1 | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | SBR 960/1024; odbiór kombinacji |
| HE-AAC v2 | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | PS, 960/1024; dalsza walidacja |
| ER AAC-LC / LTP | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | syntetyczne testy; pełna ochrona błędów do weryfikacji |
| AAC-LD | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | 480/512; LD z SBR niepotwierdzony |
| AAC-ELD | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | SBR, warianty niskoopóźnieniowe; pozostałe kombinacje |
| AAC-ELD v2 | <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> | LD-SAC; pozostałe kombinacje |
| AAC Scalable / ER Scalable | <span style="color: navy;">w toku 2026-12-25</span> | AOT 6, jedna warstwa w MP4, testy syntetyczne mono i stereo 960/1024. Warstwy zależne w MP4 i AOT 20 pozostają otwarte |

USAC, TwinVQ, ER TwinVQ i BSAC mają oddzielne wiersze w §2. CELP, ALS, SLS, HVXC i HILN nie są tutaj uznawane za rozpoczęte osobne dekodery.

## 4. Transporty i kontenery

ADTS, ADIF, LOAS/LATM, MP4/M4A/fMP4, Matroska, MPEG-TS, FLV, MPEG-4 AudioVM, Ogg, WebM (adapter), G.192. Obsługa jednego kodeka w kontenerze nie oznacza obsługi wszystkich kodeków, wariantów strumieniowania i metadanych. Matryca kodek × kontener × wejście przewijalne/nieprzewijalne wymaga osobnego odbioru. [API](MAKTABASAUTI_API.md).

## 5. Zamknięte etapy i decyzje

- <span style="color: #006A4E;">Podstawowe odtwarzanie YM — wykonane 2026-10-27</span>. [Decyzja o zamknięciu](YM_SUPPORT_STATUS.md). Nie oznacza zgodności cyklowej ze sprzętem. Wznowienie tylko przy udokumentowanej niezgodności.
- Dla pozostałych rodzin nie potwierdzono w tej rundzie formalnego zamknięcia całego zakresu. Nie przemalowywać działających dekoderów na zielono bez odbioru.

## 6. Priorytety i następne kroki

- <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> — domknięcie pięciu rodzin Atari 8-bit: SAP, RMT, LZSS POKEY, VGM POKEY i MPT (w tym MPD/MD1/MD2). Szczegóły w źródłach §2.
- <span style="color: #006A4E;">wykonane 2026-12-08</span> — Musepack SV7/SV8: dekoder ukończony i odebrany; wracać tylko przy konkretnym błędzie albo nowej decyzji o zakresie.
- <span style="color: navy;">w toku (zaawansowany etap) 2026-12-08</span> — kompletność AAC i pokrewnych profili według aktualnego planu; nie utożsamiać parsera z dekoderem PCM.
- **Propozycja kolejności po bieżących pracach:** audyt i zamykanie istniejących dekoderów (np. G.711, FLAC), następnie decyzja o nowych formatach. Nie jest to nowa decyzja o odłożeniu innych modułów.
- **Do audytu:** biblioteka, odtwarzacz, kodery, przenośność (AyoOS/Linux/Windows/BSD/ARM), ABI, zależności, licencje i rzeczywisty udział ASM. [Plan biblioteki](BIBLIOTEKA_PLAN.md) ma starsze wpisy — zweryfikować przed zmianą statusów.

## 7. Kryteria zamknięcia dekodera (proponowane do akceptacji)

1. Jawny zakres wersji, profili, kontenerów i kanałów; lista wyłączeń zaakceptowana przez właściciela.
2. Pełny tor od wejścia przez publiczne API do poprawnego PCM (lub odpowiedniego wyjścia zdarzeń).
3. Porównania z niezależnym wzorcem; rzeczywiste pliki i przypadki graniczne, a gdy wzorzec nie istnieje — udokumentowany plan weryfikacji.
4. Seek/reset, EOF, długość, gapless, metadane i pętle tam, gdzie dotyczą formatu.
5. Odporność na uszkodzenia, limity pamięci, izolacja instancji, regresje ASan/UBSan i kontrola wycieków lub jawna przyczyna braku.
6. Pochodzenie kodu i danych oraz zależności udokumentowane. Stan kodera oceniany oddzielnie.
7. Odbiór właściciela, data i odnośnik do wyników; po zamknięciu wracać tylko przy konkretnym błędzie lub nowej decyzji o zakresie.

## 8. Historia roadmapy

- <span style="color: #006A4E;">wykonane 2026-12-08</span> — pierwsza inwentaryzacja 44 pozycji i powiązanie ze źródłami; pozostaje szczegółowy audyt poszczególnych formatów i zatwierdzenie ocen.
- <span style="color: #006A4E;">wykonane 2026-12-08</span> — Musepack SV7/SV8 zamknięty jako pierwszy dekoder według kryteriów z §7 ([MUSEPACK.md](MUSEPACK.md)).
- <span style="color: #006A4E;">wykonane 2026-12-08</span> — DVS/DVSM zamknięty ([DVS.md](DVS.md)).
- <span style="color: #006A4E;">wykonane 2026-12-08</span> — G.711 zamknięty i odebrany przez właściciela ([G711.md](G711.md)).
- <span style="color: navy;">w toku 2026-12-08</span> — sprawdzenie YM: nie można go oznaczyć jako ukończonego dla biblioteki ([YM_SUPPORT_STATUS.md](YM_SUPPORT_STATUS.md)).
- <span style="color: #006A4E;">wykonane 2026-12-09</span> — metadane YM5/YM6 w bibliotece: publiczne API i regresje PASS, w tym ASan/UBSan/LeakSanitizer. Zamknięto tylko etap metadanych ([YM_SUPPORT_STATUS.md](YM_SUPPORT_STATUS.md)).
- <span style="color: #006A4E;">wykonane 2026-12-09</span> — stały fuzzer surowych YM: NASM i portable C, łącznie 12 625 971 przebiegów bez zgłoszonych awarii i błędów sanitizerów. Nie obejmuje natywnego LHA/LH5 ani pełnego publicznego API ([YM_SUPPORT_STATUS.md](YM_SUPPORT_STATUS.md)).

- <span style="color: navy;">w toku (zaawansowany etap) 2026-12-09</span> — natywny LHA/LH5 poziomu 0: integracja, regresje, 17 152 726 przebiegów długiego fuzzingu i identyczny WAV ANCOOL1 z wejścia surowego i skompresowanego. Porównanie PSG ze ST-Sound udokumentowane; odbiór YM nadal otwarty.
- <span style="color: purple;">pomysł 2026-12-09</span> — na wniosek właściciela dodano MIX1, YMT1 i YMT2 jako osobne pozycje przyszłych prac, bez rozpoczęcia implementacji. Dwie sygnatury rozpoznano po prawidłowej dekompresji LH5; nie są błędami dekodowania YM2149. Rejestr liczy 47 pozycji.
- <span style="color: navy;">w toku (zaawansowany etap) 2026-12-09</span> — MIX1, YMT1 i YMT2 (pozycje 45–47): dekoder, publiczne API, tagi, testy z mutantami, fuzzer, porównanie z `Ym2Wav` na prawdziwych plikach; wcześniej „pomysł”. Opis i granice: [YM_MIX1_YMT.md](YM_MIX1_YMT.md).
- <span style="color: #006A4E;">wykonane 2026-12-09</span> — YM, MIX1, YMT1 i YMT2 zamknięte przez właściciela. Wznawiać tylko przy konkretnym błędzie, prawdziwym pliku YMT2 albo nowej decyzji o zakresie ([YM_SUPPORT_STATUS.md](YM_SUPPORT_STATUS.md), [YM_MIX1_YMT.md](YM_MIX1_YMT.md)).
