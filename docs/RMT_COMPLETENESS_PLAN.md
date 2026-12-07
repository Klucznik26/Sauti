# RMT w Sauti: pozostała praca i kryteria ukończenia

Cel: pełna obsługa RMT w publicznym dekoderze Sauti, potwierdzona testami.
Obecny dekoder jest zarejestrowany jako eksperymentalny. Szczegółowe wyniki
historyczne i polecenia odtworzenia pomiarów znajdują się w
[README Atari 8-bit](../src/decoders/retro/atari8/README.md).

## Wspólna praca z SAP

RMT i SAP rozwijamy równolegle. Każda zmiana wspólnego POKEY, PCM,
resetu lub zegarów wymaga kontroli obu ścieżek: natywnego playera RMT
oraz SAP B/C/D/S wykonywanego przez emulowany procesor i strumienia SAP R.
Zgodność jednego formatu nie stanowi dowodu zgodności drugiego. Osobno
pozostają sekwencer/instrumenty RMT oraz programy, przerwania i planowanie
SAP. Wspólne polecenie regresji: `make test-atari8-rmt-sap`; sam SAP:
`make test-atari8-sap`. Wyniki cyfrowe i PCM nadal raportujemy oddzielnie.
Nowa samodzielna regresja SAP przeszła na poprawkach filtrów POKEY pod
ASan/UBSan z wykrywaniem wycieków: B/C/D/S/R, jawny rejestr adaptera/hosta
i 200 współbieżnych sesji w 10 wątkach. To kontrola działania i niezależności
instancji, bez deklaracji zgodności PCM rzeczywistych nagrań ani testu TSAN.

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
- Rozszerzyć dowody dla obsługiwanego formatu v0 o historyczne pliki i
  playery; dotychczasowe porównania obejmują głównie dane syntetyczne lub
  przekształcone z v1. Uzupełnić obsługę roboczego v2, w tym znanych
  segmentów wpływających na odtwarzanie. Nie deklarować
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
  zmodyfikowanych playerów ani zgodności PCM. W pierwszych 1000 wierszach
  184 moduły używały 15 kHz, a 59 zmieniało wolny dzielnik; migawki nie
  wykrywają krótszych zmian między wierszami.
- Na aktualnym kodzie trzy lokalne pliki RMT zgodne są z ASAP przez pierwsze
  15 000 wierszy każdy. Pięciosekundowe porównanie PCM tych plików przy
  eksperymentalnych opóźnionych zapisach dało korelację 100-ms obwiedni
  0,9930–0,9999 oraz korelację próbek od −0,0284 do 0,5518 w pięciu kanałach
  wyjściowych. To pomiar, nie dowód, który renderer odpowiada sprzętowi.
- Dekoder jest nadal eksperymentalny. Wyniki określonej próbki nie są
  podstawą do wiarygodnej oceny procentu ukończenia ani terminu.

- W dodatkowej próbce 12 modułów znaleziono utwór, którego pięciosekundowy
  miks miał korelację obwiedni −0,581 wobec ASAP, mimo zgodnych 250 wierszy
  rejestrów i zgodnego początku utworu. Obwiednie izolowanych kanałów miały
  korelacje 0,998–1,000, a wzajemna korelacja kanałów 1 i 3 wynosiła −0,333
  w Sauti i +0,327 w ASAP. Testowa, przybliżona inicjalizacja zmieniła te
  wartości odpowiednio na +0,335 i +0,327 oraz korelację obwiedni miksu na
  +0,986. Jest to diagnoza fazy startowej, nie uzasadnienie zmiany domyślnej
  inicjalizacji ani dowód zgodności ze sprzętem. W lokalnym ASAP zewnętrzne
  wyciszenie zatrzymuje liczniki, dlatego diagnostyka izolacji odrzuca
  sprzężone tryby wykryte w migawkach rejestrów; krótsze zmiany między
  migawkami pozostają poza zakresem tej kontroli.

- Nowa diagnostyka porównuje cyfrowy stan POKEY-a takt po takcie dla
  rzeczywistych zapisów wytwarzanych przez natywny player RMT. Trzy lokalne
  moduły mono i jeden stereo zgodziły się z niezależnym modelem przez pięć
  sekund po ręcznym wyrównaniu faz dzielników. Bez tego wyrównania występują
  rozbieżności; test nie rozstrzyga fizycznego stanu początkowego ani PCM.

- W 59 lokalnych modułach zmieniających wolny dzielnik znaleziono trzy z
  różnicą cyfrowego przebiegu kanałów po jednoczesnej zmianie dzielnika i
  włączeniu szybkiego zegara. Poprawka usuwa te różnice w pięciosekundowym
  porównaniu z wyrównanymi fazami; jeden utwór zachowuje osobną różnicę
  filtra. Przy domyślnym starcie zmieniła próbki PCM jednego z 59 utworów,
  ale pomiar sam nie rozstrzyga zgodności sprzętowej ani pełnego PCM.

- 2026-12-07: usunięto zależność dokładniejszego próbkowania drugiego filtra
  od niezależnego szybkiego zegara kanału 1. Nowy test wobec lokalnego modelu
  c012294 obejmuje 1536 konfiguracji i 4608000 taktów po rozgrzewce: liczba
  różnic spadła z 31364 do zera. Samodzielna regresja bez referencji sprawdza
  niezależność połączeń w 144 konfiguracjach. W pięciosekundowym porównaniu
  czterech lokalnych modułów z ręcznym wyrównaniem faz nie pogorszył się
  żaden porównywany zatrzask. Moduł mono ma teraz zero różnic cyfrowych
  (wcześniej 942 takty drugiego filtra); w stereo zniknęło 3339 różnic drugiego
  filtra na drugim chipie. Osobne różnice pierwszego filtra w stereo pozostają.
  To zgodność przebiegu cyfrowego dla tych samych zapisów, nie potwierdzenie
  całego PCM ani stanu początkowego sprzętu.
  Pełna samodzielna regresja RMT oraz nowy i wybrane istniejące testy modelu
  referencyjnego przeszły pod ASan/UBSan z wykrywaniem wycieków. Przy tej
  kontroli naprawiono brak zamknięcia wejścia w teście hosta po spodziewanym
  nieudanym otwarciu; reguły własności i alokacje produkcyjne są bez zmian.

- 2026-12-07, kolejny krok po `fd39268`: dokładniejsze próbkowanie obejmuje
  również pierwszy filtr z niezależnym szybkim źródłem. Zmiana zegara źródła
  zachowuje oczekującą próbkę filtra, a ścieżka dwóch szybkich timerów zachowuje
  ją także podczas eksperymentalnego opóźnionego STIMER. Nowy test 1536
  konfiguracji zmniejszył liczbę różnic z 529066 do zera na 4608000 taktach;
  osobny przegląd 14592 przypadków faz resetu dał zero różnic na 7296000
  taktach. Dodano dwa krótkie syntetyczne ślady wzorcowe do zwykłego testu
  jednostkowego bez zależności od zewnętrznego modelu. Nie oznacza to jeszcze
  potwierdzenia zgodności PCM ani fizycznej fazy początkowej POKEY.
  Porównanie przed/po na 59 lokalnych modułach wybranych ze względu na zmiany
  wolnego dzielnika wykazało poprawę siedmiu utworów i brak pogorszeń. Wszystkie
  59 mają teraz zero różnic czterech wyjść i dwóch filtrów na każdym aktywnym
  chipie w pierwszych pięciu sekundach, przy ręcznym wyrównaniu faz i rozłożonych
  zapisach (wcześniej 52). Porównywano ten sam ślad zapisów natywnego playera;
  dłuższe fragmenty, inne moduły, domyślny reset i PCM wymagają osobnej walidacji.
  Pełna samodzielna regresja RMT, nowe testy pierwszego filtra, wcześniejszy
  test drugiego oraz wybrane istniejące testy filtrów i timerów przeszły pod
  ASan/UBSan z wykrywaniem wycieków. Kontrole C99, składni skryptu i białych
  znaków również przechodzą.

- 2026-12-07: diagnostyka A/B PCM zapisuje teraz osobno korelację próbek,
  korelację obwiedni, RMS i udział zmienionych próbek w raporcie JSON, wraz
  z błędami i pominięciami. Harmonogram rozłożonych zapisów można wybrać
  jednocześnie dla obu rendererów. Siedem testów obejmuje m.in. odwrócenie
  sygnału przy identycznej obwiedni i brak wyniku korelacji dla ciszy.
  Porównanie fd39268 z poprawką pierwszego filtra, na pierwszych pięciu
  sekundach 59 modułów i 76 kanałów, przy domyślnym starcie zmieniło PCM
  11 kanałów w obu harmonogramach. W jednoczesnym zapisie żadna korelacja
  obwiedni z ASAP nie zmieniła się o więcej niż 0,01; przy rozłożonych zapisach
  dwa kanały miały spadki o 0,010017 i 0,017116. To otwarte rozbieżności PCM;
  cyfrowa zgodność z c012294 po wyrównaniu faz nie rozstrzyga zgodności PCM
  z ASAP przy natywnym resecie. Przyczyny wymagają rozdzielenia, nie dobrania
  arbitralnej fazy początkowej. W tym kroku zmieniono narzędzia pomiarowe,
  bez dalszych zmian kodu dekodera; 15 testów diagnostyki PCM przechodzi.
