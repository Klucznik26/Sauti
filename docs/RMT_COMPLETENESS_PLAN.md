# RMT w Sauti: pozostała praca i kryteria ukończenia

Cel: pełna obsługa RMT w publicznym dekoderze Sauti, potwierdzona testami.
Obecny dekoder jest zarejestrowany jako eksperymentalny. Szczegółowe wyniki
historyczne i polecenia odtworzenia pomiarów znajdują się w
[README Atari 8-bit](../src/decoders/retro/atari8/README.md).

## Standardowy RMT

- **Odtwarzanie i efekty:** zweryfikować pełny zakres formatu v1: RMT4 i RMT8,
  tabele instrumentów, nuty, efekty, tempo, skoki i współdzielenie kanałów.
  Usunąć lub uzasadnić pozostałe przybliżenia strojenia i nieobsługiwane
  kombinacje, w szczególności połączony bas. Porównanie pojedynczych próbek
  rejestrów na początku utworu nie dowodzi poprawności całego odtwarzania.
- **Subsongi i długość:** rozwiązać znane rozbieżności automatycznego wykrywania
  wejść w modułach ze współdzielonymi danymi. Zweryfikować końce, pętle,
  raportowaną długość i jawny wybór pozycji, również przy niejednoznacznych
  lub uszkodzonych danych.
- **POKEY i PCM:** wyjaśnić różnice czasowania impulsów, filtrów, fazy
  początkowej i odtwarzania PCM. Oddzielić błąd emulacji cyfrowej od różnic
  filtru analogowego, częstotliwości próbkowania oraz fazy rendererów.
- **API i integracja:** potwierdzić zachowanie dekodera z domyślną rejestracją,
  błędami, alokacją, pozycją, zakończeniem, resetem i dokładnym seekiem dla
  mono/stereo, PAL/NTSC i obsługiwanych częstotliwości próbkowania.
- **Pełna walidacja:** uruchomić aktualny korpus rzeczywistych modułów i
  przypadki syntetyczne przez pełne utwory oraz wszystkie ustalone subsongi;
  zapisać przypadki nieporównywalne i ich przyczyny. Nie traktować błędu
  programu referencyjnego jako zgodności ani niezgodności Sauti.

## Zmodyfikowane playery i inne warianty

- Osobno zinwentaryzować warianty playerów, niestandardowe tabele i opcje
  strojenia. Zweryfikować je na parach moduł–oryginalny player, a nie tylko
  na standardowym playerze ASAP. Gdy plik RMT nie zawiera danych drivera,
  ustalić jawny sposób ich dostarczenia; nie da się wiarygodnie odtworzyć
  brakujących danych przez zgadywanie.
- Uzupełnić obsługę i dowody dla starszego formatu v0 oraz roboczego v2,
  w tym znanych segmentów wpływających na odtwarzanie. Nie deklarować
  interpretacji nieustalonego formatu binarnego jako ukończonej; dla
  niedookreślonych elementów zapisać źródło semantyki lub ograniczenie.

## Bramka ukończenia

1. Macierz formatów, efektów i trybów ma wskazywać implementację, źródło
   semantyki, test i wynik dla każdego elementu w zakresie celu; brak
   nieuzasadnionych ścieżek `UNSUPPORTED` dla obsługiwanego wejścia.
2. Testy porównawcze rejestrów przechodzą bez różnic dla całych dostępnych
   utworów i wszystkich porównywalnych subsongów. Zestaw raportuje osobno
   odrzucone referencje, błędy dekodera i różnice danych.
3. Cyfrowy przebieg POKEY przechodzi porównanie bez różnic na ustalonej,
   powtarzalnej macierzy rzeczywistych śladów zapisów i testów granicznych.
   Porównania PCM mają zapisany wzorzec, wyrównanie, metrykę oraz liczbową
   tolerancję uzasadnioną różnicami modeli i pomiarami; sama wysoka korelacja
   obwiedni nie wystarcza. Przypadki bez wiarygodnego wzorca pozostają jawne.
4. Testy publicznego API obejmują cały powyższy zakres, w tym seek odtwarzany
   ponownie z identycznym wynikiem Sauti, oraz przechodzą wymagane sanitizery.
5. Flaga `EXPERIMENTAL` zostaje usunięta dopiero po przejściu tych bramek i
   przeglądzie udokumentowanych ograniczeń. Każdy większy etap otrzymuje
   zweryfikowany commit i push.

## Aktualny punkt kontrolny

- Na kodzie `aa90e55` ponowne porównanie 1533 modułów wyodrębnionych z
  lokalnego ASMA dało 22 995 000 zgodnych wierszy rejestrów: po 15 000 na
  moduł ze standardowym playerem ASAP. Jeden dodatkowy wyodrębniony moduł
  ASAP odrzucił i nie został porównany. Test nie sprawdzał oryginalnych
  zmodyfikowanych playerów ani zgodności PCM.
- Na aktualnym kodzie trzy lokalne pliki RMT zgodne są z ASAP przez pierwsze
  15 000 wierszy każdy. Pięciosekundowe porównanie PCM tych plików przy
  eksperymentalnych opóźnionych zapisach dało korelację 100-ms obwiedni
  0,9930–0,9999 oraz korelację próbek od −0,0284 do 0,5518 w pięciu kanałach
  wyjściowych. To pomiar, nie dowód, który renderer odpowiada sprzętowi.
- Dekoder jest nadal eksperymentalny. Wyniki określonej próbki nie są
  podstawą do wiarygodnej oceny procentu ukończenia ani terminu.
