# Atari Falcon DVS / DVSM — MaktabaSauti

<span style="color: #006A4E;">wykonane 2026-12-08</span> — **dekoder ukończony** w zakresie opisanym niżej (odbiór właściciela, z przyjętymi granicami). `.dvs` to rozszerzenie, `DVSM` to magia nagłówka: jeden format i jeden moduł (`src/decoders/retro/atari/maktabasauti_dvs.c`). Koder nie wchodzi w zakres.

## Zakres

| Pakowanie | Kanały | Wzorzec |
|---|---|---|
| Pack 0, PCM 8/16 bit | mono, stereo | dawny adapter całobuforowy |
| Pack 2, Delta 16 bit (także własna tablica `PACK` 512 B) | mono, stereo | 39 prawdziwych plików mono; stereo: procedury WinRec Pro 2.11H w emulacji |
| Pack 4, Voice 16 bit | mono, stereo | stereo: emulacja WinReca |
| Pack 5, IMA ADPCM 16 bit | stereo | emulacja WinReca ([falcon-dvsm-pack5.md](falcon-dvsm-pack5.md)) |

Strumieniowo albo z dokładnym przewijaniem; ucięte dane dają kompletne ramki i `E_TRUNCATED`.

## Tagi

Z rozszerzeń nagłówka: `TITL` (tytuł), `AUTH` (autor), `INFO` (komentarz; także tytuł, gdy brak `TITL` — dokumentacja WinReca: „np. pełny tytuł”). Tekst przeliczany z zestawu znaków Atari ST na UTF-8 (litery 0x80–0xA5; pozostałe znaki spoza ASCII jako `?`), do 255 bajtów, pierwsze wystąpienie. Żaden z 39 prawdziwych plików nie ma tych rozszerzeń, więc tagi sprawdzono tylko na plikach zbudowanych w teście.

## Dowody (2026-12-08)

| Sprawdzenie | Wynik |
|---|---|
| `make test-dvsm`, `test-dvsm-winrec`, `test-maktabasauti-dvs-stream` (każde obcięcie, wrogie nagłówki, tagi) | PASS pod ASan/UBSan |
| `scripts/test_real_dvs.sh` na 30 + 9 prawdziwych plikach (poza repozytorium) | bit w bit z niezależną referencją w Pythonie |
| `make fuzz-dvs` | ok. 4 mln przebiegów, 0 awarii |
| `test-maktabasauti-core`, `-probe-audit`, `-hostile-io`, `-regression`, `-headers` | PASS |

## Granice przyjęte

- **Voice mono:** program wzorcowy ma tylko procedurę stereo.
- **Brak prawdziwych plików** stereo, Voice, Pack 0 i Pack 5 (przejrzano 83 dyski Falcon PD).
- **Kompresja liczona na DSP** w WinRecu nie była emulowana.
- **Warianty 8-bitowe z kompresją** są odrzucane.
- **Tablica `PACK` o innej długości niż 512 B** (dokumentacja WinReca Pro wymienia też „128 albo 8”) jest odrzucana: układu nie znamy. Tę granicę wykryto przy zamykaniu, po przyjęciu czterech powyższych.
