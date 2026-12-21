# VGM 1.70/1.71 — pełne odtwarzanie extra-header z libvgm

Stan: 2026-12-21. Uzupełniono istniejące testy metadanych i projekcji
mono o wykonanie całego, niezmienionego odtwarzacza libvgm/MAME.
Nie zmieniono kodu dekodera, jąder NASM ani publicznego ABI.

## Macierz i niezależny wzorzec

Własne pliki mają dwa POKEY, osobny zegar drugiego chipu oraz tabelę
absolutnych lub względnych głośności. Wskaźniki tabel są liczone względem
ich własnych pól, nie początku extra-header. Dwadzieścia cztery obrazy
obejmują wersje 1.70/1.71, pary zegarów 1789772/1773447 oraz
1512000/2000000 Hz i sześć par słów głośności:
`8100/0080`, `0040/00C0`, `8080/8180`, `0000/0080`, `0080/0000`,
`8001/8100` (szesnastkowo).

Każdy obraz przechodzi 8/44,1/48 kHz, bez dodatkowej pętli i z dwoma
powtórzeniami, w obu kontenerach VGM/VGZ. To 144 konfiguracje na backend.
Natywna sonda SDK sprawdza cały PCM, własność wejścia, porcjowanie,
seek/reset, odrzucony seek i EOF. Dla każdej konfiguracji porównuje także
okna przed, na i za początkiem oraz końcem pętli; wymagane jest osobne
potwierdzenie wszystkich sześciu punktów.

Nie użyto tylko wyjętych funkcji metadanych: osobny proces pełnego
[libvgm b27cbcd54955513c4a4d88b5f5ebd9e853acca0d](https://github.com/ValleyBell/libvgm/tree/b27cbcd54955513c4a4d88b5f5ebd9e853acca0d)
renderuje każdy plik do WAV. Jego raport urządzeń musi zawierać oba
POKEY, dokładnie zadane zegary, prawidłowe wyciszenie i całkowitoliczbową
proporcję efektywnych głośności. libvgm stosuje globalną normalizację;
sprawdzana jest proporcja ustawień urządzeń, bez dopasowania amplitudy
PCM. Natywne metadane muszą równocześnie zgadzać się z zadanymi polami.
Długość, częstotliwość i kształt WAV są osobnym warunkiem zaliczenia.

## Wyniki i kontrole

| Backend Sauti | Konfiguracje | Ramki SDK, oba kontenery | Potwierdzenia sześciu okien seek |
| --- | ---: | ---: | ---: |
| NASM DAC/VGZ | 144/144 | 1382064 | 288, czyli 1728 okien |
| Przenośny C DAC/VGZ | 144/144 | 1382064 | 288, czyli 1728 okien |

Całe PCM obu backendów, wszystkich kontenerów i wynikowe metryki są
identyczne bajtowo między odpowiadającymi sobie próbami. Natywne C
wykonano z ASan/UBSan i wyłączonym LSan; NASM nie jest instrumentowany
przez sanitizery. Referencja jest niezmienionym buildem O2/Release.
Jej binarny SHA-256:
`eab6e74c7afc1d44d77a8bc56e0f7032fd98255c40f40b2f3561e9390359e293`.

Siedem własnych testów waliduje dowody urządzeń, m.in. odrzucenie złego
zegara, bilansu, wyciszenia i niepełnego raportu. Dwie dodatkowe kontrole
integracyjne przekazują poprawny WAV referencji, zmieniając wyłącznie
pierwszy raportowany zegar lub głośność: oba przebiegi są odrzucone.
Pierwsze przygotowanie kompilacji nie zawierało katalogów include i
zakończyło się przed próbami; log i sterownik pozostają osobno. Wersja v2
poprawia tylko przygotowanie, bez zmiany kodu audio lub kryteriów.

## Odtworzenie i granice wyniku

```sh
ASAN_OPTIONS=detect_leaks=0 \
VGM_LIBVGM_RENDERER=/path/to/vgm2wav \
ATARI8_VGM_EXTRA_PLAYBACK_OUT=build/new-extra-playback \
sh tests/run_atari8_vgm_extra_playback.sh
```

Dla przenośnych jąder dodać `PORTABLE=1` i wskazać inny nowy katalog.
`tests/probe_atari8_vgm_extra_playback.py` przyjmuje również osobno
`--probe`, `--metadata`, `--reference` i `--out`. Nie pobiera referencji.
Testy walidacji raportu są w zwykłej bramce VGM; pełny zewnętrzny przebieg
jest jawnym oddzielnym poleceniem. Nie powtarzano niezmienionych pełnych
bramek pięciu rodzin dla nowych narzędzi testowych i własnych danych.

To własne obrazy extra-header, a nie nowe rzeczywiste pliki muzyczne
1.70/1.71. libvgm miesza oba chipy do stereo, Sauti zachowuje osobne
kanały. Korelacje i RMS są diagnostyką bez progu zgodności, przesuwania
fazy ani dopasowania gainu. Wynik nie dowodzi niezależnej analogowej
zgodności PCM, wszystkich nagłówków ani pełnego celu pięciu rodzin.

Dowody: `build/vgm-extra-full-reference-audit/`: pierwszy nieudany build,
`v2/snapshot.json`, `v2/results/report.json`, `v2/exit.json`,
`portable/results/report.json`, `portable-run.log`, pełne PCM/WAV i logi,
`negative-verified.json`, `verify.py`, `verified.json` i
`final-evidence.json`. Obce źródła i binaria pozostają poza Git.
