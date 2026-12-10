# Personal Drone Detector

Firmware ręcznego **detektora dronów Remote ID** w stylistyce cyberpunk, zaprojektowanego jako rekwizyt na LARP-y. W fikcji urządzenie produkuje **CYBERPOL SYSTEMS** (model DD-1 SKYWATCH, system CPL//OS). Pod spodem działa prawdziwy odbiornik Remote ID, odbiornik GNSS, poziomica i zestaw scenicznych aplikacji dla mistrza gry.

| | |
|---|---|
| Płytka | Waveshare **ESP32-S3-Touch-LCD-2.8** (V1/V2): ST7789T 240×320, dotyk CST328/CST3530, IMU QMI8658, RTC PCF85063, DAC PCM5101, 16 MB flash, 8 MB PSRAM |
| GNSS | u-blox **NEO-6M**, UART/NMEA 9600 |
| Oprogramowanie | **ESP-IDF v5.3** + **LVGL 8.3.11** |
| Wydania | [github.com/RadzuPL/personal-drone-detector/releases](https://github.com/RadzuPL/personal-drone-detector/releases) |

![boot](docs/screenshots/03_boot_logo.png) ![home](docs/screenshots/04_home.png) ![quick](docs/screenshots/05_quick_panel.png) ![radar](docs/screenshots/40_drones_radar.png) ![hazard](docs/screenshots/21_theme_hazard_home.png)

![sky](docs/screenshots/30_gnss_p0.png) ![signal](docs/screenshots/30_gnss_p1.png) ![axes](docs/screenshots/51_level_axes.png) ![about](docs/screenshots/12_settings_about_qr.png)

*Zrzuty z symulatora (`sim/`), renderowane tym samym kodem UI, który działa na urządzeniu.*

---

## Spis treści

- [Instalacja i aktualizacja](#instalacja-i-aktualizacja)
- [Obsługa](#obsługa)
- [Aplikacje](#aplikacje)
- [Sieć i strona konfiguracji](#sieć-i-strona-konfiguracji)
- [Podłączenie GPS](#podłączenie-gps-neo-6m)
- [Architektura](#architektura)
- [Budowanie i CI](#budowanie-i-ci)
- [Znane ograniczenia](#znane-ograniczenia)

## Instalacja i aktualizacja

Każde wydanie zawiera dwa pliki:

| Plik | Zastosowanie |
|---|---|
| `pdd-vX.Y.Z-ota.bin` | aktualizacja bez kabla, przez stronę urządzenia (sekcja FIRMWARE UPDATE) |
| `pdd-vX.Y.Z-usb-full-0x0.bin` | pełny obraz przez USB od adresu `0x0`: pierwsze wgranie albo odzyskiwanie |

```bash
esptool.py --chip esp32s3 write_flash 0x0 pdd-vX.Y.Z-usb-full-0x0.bin
```

Link do wydań jest też w urządzeniu: **SETUP > ABOUT**, dotknięcie ekranu pokazuje kod QR, ponowne dotknięcie wraca. Na stronie konfiguracji link jest na samym dole.

Wydania do v0.1.9 mają starsze nazwy plików: `personal-drone-detector.bin` (OTA) i `*-merged.bin` (USB).

## Obsługa

### Gesty

| Gest | Działanie |
|---|---|
| przeciągnięcie w dół od górnej krawędzi | belka szybkich ustawień (idzie za palcem) |
| przeciągnięcie w górę na otwartej belce, tap poza nią | zamknięcie belki |
| przeciągnięcie w górę od dolnej krawędzi | powrót do ekranu głównego |
| przesunięcie w lewo/prawo w aplikacji | następna/poprzednia strona aplikacji |

Nazwa bieżącej strony jest w pasku statusu obok zegara, kropki nad dolną krawędzią pokazują pozycję. Suwaki, rolki i przewijane listy nie zmieniają strony.

### Pasek statusu i belka

- Z lewej: godzina (`--:--`, dopóki nie ma czasu) i nazwa aplikacji/strony. Z prawej: Remote ID, Wi-Fi, liczba satelitów, bateria (stała szerokość).
- Belka: kafelki NET, R-ID RX, SIM, motyw, SETUP, uśpienie ekranu, wyłączenie, dźwięk; suwak jasności; godzina z datą, napięcie baterii, stan GPS, liczba celów i sieć.

### Motywy

`NEON` (domyślny), `HAZARD`, `TERMINAL`, `AMBER CRT`, `BLOODLINE`. Zmiana działa na żywo, z belki, z SETUP > DISPLAY albo ze strony konfiguracji.

### Zegar

- RTC PCF85063 podaje czas od startu, o ile ma zasilanie podtrzymujące.
- Bez niego zegar bierze godzinę z pierwszej ramki GPS, która ją zawiera (RMC/GGA/ZDA, również bez fixa). Do czasu, aż odbiornik poda datę, data jest tymczasowo brana z daty kompilacji firmware (wpływa tylko na wybór czasu letniego).
- Gdy odbiornik poda datę, zegar synchronizuje się z GPS co minutę i koryguje RTC przy odchyłce powyżej 2 s.
- Wyświetlany jest czas lokalny CET/CEST według reguł UE.

### Dźwięk

- Wyjście I2S (BCK 48, WS 38, DOUT 47) na DAC PCM5101. Wszystkie dźwięki są syntezowane w locie (`components/sound`), bez sampli we flashu.
- Klik przycisków, sekwencja startowa, sygnał nowego drona (najwyżej raz na 3 s), wynik zadań LARP, puls i flatline w BIOMON.
- SETUP > DISPLAY > SOUND: MUTE / LOW / MID (domyślnie) / HIGH. Kafelek SOUND w belce wycisza wszystko i przywraca poprzedni poziom.

### Oszczędzanie energii

- SETUP > DISPLAY > AUTO SCREEN OFF: NEVER (domyślnie) / 1 / 5 / 15 min. Dotyk budzi ekran i nie aktywuje niczego pod palcem.
- Przytrzymanie przycisku zasilania przez 2 s wyłącza urządzenie na baterii.

## Aplikacje

### DRONES (Remote ID)

Odbiornik wykrywa drony nadające **Direct Remote ID** (ASTM F3411 / ASD-STAN EN 4709-002) przez Wi-Fi Beacon, Wi-Fi NAN i BLE (legacy oraz BLE 5 Long Range). W UE dotyczy to dronów klas C1–C3 i modułów add-on; nowsze DJI (Mini 3/4, Air 3, Mavic 3 i in.) nadają RID przez Wi-Fi.

- Odbierane dane: UAS ID / numer seryjny, pozycja, wysokość, prędkość, kurs, **pozycja operatora**, status.
- Poza zakresem: drony bez Remote ID oraz DJI DroneID/OcuSync (wymaga SDR).
- Zasięg zależy od nadajnika i anteny PCB: orientacyjnie 100–300 m dla BLE 4 i do ~1 km dla BLE 5 LR i Wi-Fi w terenie otwartym.

Strony:

- **RADAR**: północ u góry, trzy kręgi, automatyczny zakres 150 m–15 km (tap w radar przełącza AUTO/ręczny). RANGE to promień zewnętrznego kręgu, RING odstęp kręgów. Dron = kwadrat, operator = kółko, pusty kwadrat = poza skalą, okrągły znacznik = EMERGENCY. Pod radarem tabela aktywnych celów; tap otwiera wszystkie pola.
- **LOG**: wszystkie cele z sesji (czas, maksymalna wysokość, najmniejsza odległość); **CLEAR** czyści tabelę i historię.
- **RX**: liczniki ramek na transport, ramki/s, kanał, przełączniki R-ID RX i SIM.

**Tryb SIM** dodaje symulowane cele (domyślnie włączony, bo to rekwizyt). Ich ID zawierają „SIM”. Ramki SIM przechodzą przez ten sam enkoder i dekoder co prawdziwe. Przełącznik: kafel SIM w belce, strona RX, SETUP i strona konfiguracji. Bez fixa GPS radar jest centrowany na punkcie domyślnym (`NO FIX / SIM CTR`).

Implementacja (`components/rid`):

- `rid_core.c`: dekoder wiadomości 25 B (Basic ID, Location, Self ID, System, Operator ID, Message Pack) zgodny z opendroneid-core-c; parsery BLE service data UUID 0xFFFA, beacon z vendor IE `FA:0B:BC`/0x0D, NAN action frame z service ID `88 69 19 9D 92 09`. Tabela 16 celów, aktywny = słyszany w ostatnich 30 s. Ten sam dron nadający po Wi-Fi i BLE (różne MAC) jest scalany po UAS ID.
- `rid_radio_esp.c`: Wi-Fi promiscuous (ramki management), cykl kanałów 6 → 1 → 6 → 11 z dłuższym postojem na 6 (kanał NAN); NimBLE pasywny skan extended na 1M i Coded PHY. Gdy działa hotspot albo połączenie klienta, Wi-Fi zostaje na kanale łącza, BLE działa bez zmian.

### GNSS

- Task czyta UART1 (9600 8N1), weryfikuje sumy kontrolne i co sekundę odpytuje odbiornik `$PUBX,00` o szacowaną dokładność. Bez odpowiedzi dokładność jest liczona z HDOP × 2,5 m (oznaczenie `~ … (HDOP)`).
- Brak poprawnego zdania przez 3 s sygnalizuje „NO GNSS LINK”.
- Licznik trasy liczy dystans powyżej 2 km/h; średnia liczona jest z czasu w ruchu.
- Strony: **SKY** (pozycje satelitów: użyte / śledzone / szukane), **SIGNAL** (SNR, DOP, stan odbiornika: TRK śledzone/widoczne, najsilniejszy sygnał, TIME oraz ostatnie surowe zdanie RMC), **SPEED** (prędkość, kurs, max / średnia / dystans / czas, reset), **POS** (DD i DMS, wysokość, dokładność, lokator Maidenhead, UTC).

### LEVEL

- QMI8658 na I2C0 (SDA 11, SCL 10), akcelerometr ±4 g, odczyt 50 Hz, filtr ~0,3 s; adres 0x6B/0x6A wykrywany automatycznie.
- **BUBBLE**: libella dwuosiowa, pełna skala ±10°, kręgi 1° i 5°, „LEVEL” poniżej 0,3°.
- **AXES**: dwie libelle wzdłuż krawędzi ekranu, ±5°, podziałka co 1°.
- **CLINO**: urządzenie postawione na krawędzi; pion, kąt, spadek w % i mm/m, HOLD.
- **ZERO** zapisuje bieżące położenie jako poziom (osobno dla leżenia i krawędzi), **CLR** kasuje. Zero powyżej 15° jest odrzucane.

### Aplikacje LARP

Aplikacje sceniczne; nie wykonują żadnych realnych operacji.

- **COPY / DECODE / ICE**: czas (rolki mm:ss albo 30 s / 1 / 5 / 15 min) i wynik ustalany przez mistrza gry (SUKCES, PORAŻKA, LOSOWO), START, postęp z ETA, werdykt. ABORT kończy porażką. Zadanie trwa dalej po wyjściu z aplikacji.
  - COPY: kopiowane pliki, GB i MB/s → TRANSFER OK / LINK LOST.
  - DECODE: zrzut hex i klucz odkrywany bajt po bajcie → ACCESS GRANTED / ACCESS DENIED.
  - ICE: pięć warstw zabezpieczeń i licznik namierzania → ICE DOWN / TRACED.
- **BIOMON**: EKG, tętno, SpO2, temperatura, ciśnienie; scenariusze OFF (domyślny: brak pacjenta), CALM, STRESS, CRIT, FLAT.

### SETUP

- **DISPLAY**: motyw, jasność, dźwięk, automatyczne wygaszanie.
- **RADIO**: tryb sieci, R-ID RX, SIM, dane hotspotu z kodem QR do dołączenia.
- **ABOUT**: wersja firmware i dane urządzenia; dotknięcie pokazuje kod QR do strony wydań.

## Sieć i strona konfiguracji

- Tryby (kafelek NET albo SETUP > RADIO): **OFF**, **CLIENT** (łączy z zapisaną siecią, ponawia co 5 s), **HOTSPOT** (`CPL-DD1-xxxx`, WPA2, kanał 6).
- Hasło hotspotu jest generowane przy pierwszym uruchomieniu; SETUP > RADIO pokazuje SSID, hasło i kod QR do dołączenia.
- **Dostęp do strony:** włącz HOTSPOT, zeskanuj kod QR i otwórz `http://192.168.4.1`. W trybie klienta strona działa pod `http://<IP urządzenia>`.
- Strona: status, motyw, jasność, R-ID RX, SIM, sieć klienta, hasło hotspotu, **aktualizacja firmware** (`pdd-vX.Y.Z-ota.bin`). Zmiany są stosowane od razu („CONFIG FROM WEB”).
- Strona nie wymaga logowania: dostęp ma tylko urządzenie w hotspocie (WPA2) lub w tej samej sieci lokalnej. Nie należy wystawiać jej do internetu.
- Tablica partycji ma dwie partycje OTA po 6 MB. Jeśli urządzenie ma starszy układ partycji, pierwszy raz wgraj obraz `*-usb-full-0x0.bin` przez USB.

## Podłączenie GPS (NEO-6M)

Złącze **J6** (SH1.0, 4 pin):

| J6 | Sygnał | ESP32-S3 | NEO-6M |
|---|---|---|---|
| 1 | UART_RXD | IO44 | TX |
| 2 | UART_TXD | IO43 | RX |
| 3 | 3V3 | — | VCC |
| 4 | GND | — | GND |

Konsola działa na natywnym USB (`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG`), więc IO43/IO44 są wolne dla UART1. ROM bootloader wysyła przy starcie kilka bajtów na IO43; NEO-6M je ignoruje. Moduły „GY-NEO6MV2” mają własny regulator i pracują z 3V3.

## Architektura

```
main/                  app_main: NVS, BSP, UI, task zasilania
components/
  ws_bsp/              BSP płytki: piny, LCD + dotyk + port LVGL, podświetlenie, bateria, latch zasilania
    vendor/            sterowniki z demo Waveshare (bez zmian) + shim
  hal_esp/             implementacja hal.h na urządzeniu (podświetlenie, bateria, NVS)
  gnss/                parser NMEA + licznik trasy (przenośny) + task UART (ESP)
  rid/                 dekoder Remote ID (przenośny) + radio Wi-Fi/BLE (ESP)
  imu/                 obliczenia kątów (przenośne) + sterownik QMI8658 (ESP)
  clock/               kalendarz, CET/CEST (przenośne) + RTC PCF85063 (ESP)
  sound/               syntezator (przenośny) + wyjście I2S (ESP)
  net/                 Wi-Fi klient/hotspot, serwer HTTP, OTA, strona web/index.html
  ui/                  całe UI, niezależne od sprzętu (kompiluje się też na PC)
    include/hal.h      jedyny interfejs UI → sprzęt
    src/theme.c        palety i współdzielone style
    src/shell.c        pasek statusu, host aplikacji, strony, toast
    src/gesture.c      silnik gestów
    src/apps/          aplikacje (rejestr w apps.c)
    src/brand/         jedyne miejsce z brandingiem (nazwy, logo, ikony)
sim/                   symulator headless: zrzuty PNG, testy gestów i testy jednostkowe
assets/brand/          logo Cyberpol: DXF (źródło), SVG, podgląd
tools/                 generatory zasobów: logo_dxf2assets.py, gen_app_icons.py
```

Zasady:

- **UI nie dotyka sprzętu**: korzysta wyłącznie z `hal.h` i `g_state`, dzięki czemu cały interfejs jest budowany i testowany na PC.
- **Kolory tylko przez style** z `theme.h`; zmiana motywu przestawia style bez przebudowy ekranu.
- **Aplikacja = lista stron** (`ui_app_t`): nazwa, ikona, tytuły stron, `build_page()`, opcjonalne `on_enter/on_leave/on_tick`. Shell obsługuje przełączanie stron i powrót do menu.
- Serwisy (GNSS, Remote ID, IMU, sieć) to osobne taski FreeRTOS; UI czyta ich stan w `lv_timer`. Task spoza UI, który musi dotknąć LVGL, bierze `bsp_lvgl_lock()`.

Branding jest w całości w `components/ui/src/brand/brand.h`. Zasoby graficzne generują skrypty:

```bash
pip install ezdxf pillow
python3 tools/logo_dxf2assets.py assets/brand/cyberpol.dxf   # logo: DXF → SVG + bitmapy LVGL
python3 tools/gen_app_icons.py                               # ikony aplikacji
```

## Budowanie i CI

```bash
# firmware (ESP-IDF v5.3.x)
idf.py set-target esp32s3
idf.py build flash monitor

# symulator UI i testy na PC (Linux: cmake, zlib)
cmake -S sim -B build-sim && cmake --build build-sim -j
./build-sim/ui_sim out/          # zrzuty PNG + testy gestów; kod != 0 przy błędzie
./build-sim/test_gnss            # także test_rid, test_imu, test_clock, test_snd
./build-sim/test_snd wav/        # zapisuje wszystkie dźwięki jako WAV
```

GitHub Actions:

- **build** (pull requesty): firmware w kontenerze `espressif/idf:v5.3.2` oraz symulator z testami jednostkowymi i zrzutami ekranu (artefakty `firmware` i `ui-screenshots`). Zmiany wyłącznie w dokumentacji nie uruchamiają CI, nowy push do PR anuluje poprzedni przebieg.
- **release** (merge do `main`): tag z podbitym numerem patch (`v0.1.0`, `v0.1.1`, …) i wydanie z plikami `pdd-vX.Y.Z-ota.bin` i `pdd-vX.Y.Z-usb-full-0x0.bin`. Merge samej dokumentacji nie tworzy wydania. Wersję minor/major ustawia się ręcznym tagiem (np. `v0.2.0`); kolejne wydania liczą od niego.

## Znane ograniczenia

- **Czas i pozycja na zimnym starcie GPS.** NEO-6M bez baterii podtrzymującej podaje godzinę dopiero po zdekodowaniu danych z co najmniej jednego satelity (kilka sekund stabilnego sygnału ≥ ~25 dB-Hz). W pomieszczeniu może to trwać minuty albo nie nastąpić wcale, nawet gdy satelity są widoczne. Stan widać na GNSS > SIGNAL: puste pole czasu w surowym RMC oznacza, że odbiornik sam nie zna jeszcze godziny.
- **Jedno radio Wi-Fi.** Skan Remote ID dzieli radio z hotspotem i trybem klienta; przy aktywnym łączu Wi-Fi odbiór RID odbywa się tylko na kanale łącza (hotspot = kanał 6 = kanał NAN).
- **Remote ID tylko bezpośredni.** Urządzenie nie wykrywa dronów bez Remote ID ani sygnałów DJI DroneID/OcuSync.
- **Strona konfiguracji bez uwierzytelniania**, przeznaczona do użytku w hotspocie lub zaufanej sieci lokalnej.
