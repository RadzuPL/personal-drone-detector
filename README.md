# personal-drone-detector

Firmware rekwizytu w klimacie cyberpunk: ręczny **detektor dronów** od fikcyjnego producenta **CYBERPOL SYSTEMS**, z odbiornikiem GNSS, poziomicą i zestawem „fejkowych” aplikacji na LARP-y.

| | |
|---|---|
| Płytka | Waveshare **ESP32-S3-Touch-LCD-2.8** (V1/V2), ST7789T 240×320, dotyk CST328/CST3530, IMU QMI8658, RTC PCF85063, 16 MB flash, 8 MB PSRAM |
| GNSS | u-blox **NEO-6M** (moduł NEO-6M-0-001), UART/NMEA 9600 |
| Stack | **ESP-IDF v5.3** + **LVGL 8.3.11** |
| Status | szkielet UI gotowy, **nieprzetestowany na płytce** (patrz [Stan](#stan)) |

![boot](docs/screenshots/03_boot_logo.png) ![home](docs/screenshots/04_home.png) ![quick](docs/screenshots/05_quick_panel.png) ![hazard](docs/screenshots/21_theme_hazard_home.png) ![terminal](docs/screenshots/22_theme_terminal_home.png)

![sky](docs/screenshots/30_gnss_p0.png) ![signal](docs/screenshots/30_gnss_p1.png) ![speed](docs/screenshots/30_gnss_p2.png) ![pos](docs/screenshots/30_gnss_p3.png)

*Zrzuty z symulatora (`sim/`), renderowane tym samym kodem UI co na płytce.*

---

## Dlaczego ESP-IDF, a nie Arduino/PlatformIO

1. **Remote ID wymaga radia na niskim poziomie**: Wi-Fi w trybie promiscuous (beacony + NAN) z przełączaniem kanałów równolegle ze skanowaniem BLE 5 (w tym Coded PHY / long range). W ESP-IDF to są natywne API (`esp_wifi_set_promiscuous_rx_cb`, NimBLE extended scan). W Arduino da się, ale walczy się z wrapperami.
2. **Demo producenta ma wersję ESP-IDF z LVGL 8.3** — sterowniki LCD/dotyku wziąłem stamtąd 1:1 (`components/ws_bsp/vendor`), więc inicjalizacja panelu jest ta sama, którą Waveshare przetestował.
3. Kontrola nad PSRAM, partycjami, NVS, priorytetami tasków i koegzystencją Wi-Fi/BLE.

## Architektura

```
main/                  app_main: NVS, BSP, UI, task zasilania
components/
  hal_esp/             implementacja hal.h na płytce (podświetlenie, bateria, NVS)
  ws_bsp/              BSP płytki: piny, LCD+dotyk+LVGL port, podświetlenie, bateria, latch zasilania
    vendor/            sterowniki z demo Waveshare (bez zmian) + shim
  gnss/                parser NMEA + licznik trasy (przenośny, testy na PC) + task UART (ESP)
  ui/                  CAŁE UI, niezależne od sprzętu (kompiluje się też na PC)
    include/hal.h      jedyny interfejs UI → sprzęt
    include/app_state.h  wspólny stan na żywo (GPS, radio, bateria) – piszą serwisy, czyta UI
    src/theme.c        palety + współdzielone style (zmiana motywu na żywo)
    src/shell.c        pasek statusu, host aplikacji, strony, toast
    src/gesture.c      silnik gestów (belka z góry, swipe z dołu, lewo/prawo)
    src/quick_panel.c  belka „Android-style”: kafelki, jasność, info
    src/launcher.c     ekran główny z ikonami
    src/boot.c         animacja startowa
    src/apps/          aplikacje (rejestr w apps.c)
    src/brand/         ← JEDYNE miejsce z brandingiem (nazwy + logo Cyberpol)
sim/                   symulator headless: zrzuty PNG + testy gestów (CI)
assets/brand/          logo Cyberpol: DXF (źródło), SVG, podgląd
tools/logo_dxf2assets.py  DXF → SVG + bitmapy LVGL
```

Zasady, które trzymają to w ryzach:

- **UI nie dotyka sprzętu** — tylko `hal.h` i `g_state`. Dzięki temu cały interfejs da się iterować i testować na PC.
- **UI nigdy nie ustawia kolorów lokalnie**, tylko dodaje style z `theme.h`. Zmiana motywu przestawia style i odświeża ekran bez przebudowy.
- **Aplikacja = lista stron** (`ui_app_t`): nazwa, ikona, tytuły stron, `build_page()`, opcjonalne `on_enter/on_leave/on_tick`. Shell sam robi przewijanie stron i powrót do menu.
- Serwisy (GNSS, Remote ID, IMU) to osobne taski FreeRTOS, piszą do `g_state`/kolejek; UI odczytuje w swoich `lv_timer`. Inny task, który musi dotknąć LVGL, bierze `bsp_lvgl_lock()`.

### Gesty

| Gest | Działanie |
|---|---|
| przeciągnięcie w dół od górnej krawędzi (24 px) | belka szybkich ustawień, idzie za palcem |
| przeciągnięcie w górę na otwartej belce / tap poza nią | zamyka belkę |
| swipe w górę od dolnej krawędzi (26 px) | powrót do ekranu głównego |
| swipe lewo/prawo w aplikacji | następna/poprzednia strona aplikacji |

Suwaki, łuki, rolki i obiekty oznaczone `ui_claim_drag()` nie wyzwalają zmiany strony.

### Motywy

`NEON` (cyan/magenta, domyślny), `HAZARD` (czarny/żółty), `TERMINAL` (zielony terminal), `AMBER CRT`, `BLOODLINE`. Nowy motyw = jedna linijka w `components/ui/src/theme.c`.

### Branding

Wszystko w `components/ui/src/brand/brand.h`: `CYBERPOL SYSTEMS`, skrót `CPL`, nazwa produktu `DD-1 SKYWATCH` i system `CPL//OS` (te dwie to propozycje — zmień w jednym miejscu). Logo jest bitmapą alpha-only, barwioną kolorem motywu w locie. Po zmianie DXF:

```bash
pip install ezdxf pillow
python3 tools/logo_dxf2assets.py assets/brand/cyberpol.dxf
```

## Podłączenie GPS (NEO-6M)

Złącze **J6** (SH1.0, 4 pin) na płytce:

| J6 | Sygnał | ESP32-S3 | NEO-6M |
|---|---|---|---|
| 1 | UART_RXD | IO44 | TX |
| 2 | UART_TXD | IO43 | RX |
| 3 | 3V3 | — | VCC |
| 4 | GND | — | GND |

Konsola leci po natywnym USB (`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG`), więc IO43/44 są wolne dla GPS na UART1. Uwaga: ROM bootloader przy starcie wypluwa parę bajtów na IO43 — NEO-6M je ignoruje. Moduły „GY-NEO6MV2” mają własny LDO i działają z 3V3.

## GNSS — jak to działa

- Task czyta UART1 (9600 8N1), składa linie, odrzuca złe sumy kontrolne. Co sekundę wysyła do odbiornika zapytanie `$PUBX,00` (komenda u-blox), w odpowiedzi przychodzi **szacowana dokładność pozioma/pionowa w metrach**. Gdyby moduł nie odpowiadał, dokładność liczona jest z HDOP × 2,5 m (oznaczone `~` i „(HDOP)”).
- Brak poprawnego zdania przez 3 s = „NO GNSS LINK” na ekranie (zwykle zamienione TX/RX albo inna prędkość).
- Licznik trasy liczy dystans tylko powyżej 2 km/h, bo stojący odbiornik „pływa” i nabijałby kilometry. Średnia jest liczona z czasu w ruchu.
- Strony apki: **SKY** (pozycje satelitów, użyte/śledzone/szukane), **SIGNAL** (SNR, DOP), **SPEED** (prędkość, kurs, max/śr./dystans/czas, reset), **POS** (DD i DMS, wysokość, dokładność, lokator Maidenhead, czas UTC).

## Remote ID — co realnie da się wykryć

Uczciwie, bo to rekwizyt, ale funkcja ma działać naprawdę:

- **Wykrywa** drony nadające **Direct Remote ID** (ASTM F3411 / ASD-STAN EN 4709-002): Wi-Fi Beacon, Wi-Fi NAN i BLE (legacy + BLE 5 long range). W UE obowiązuje to drony z klasą C1–C3 i moduły add-on; nowsze DJI (Mini 3/4, Air 3, Mavic 3 itd.) nadają RID przez Wi-Fi.
- Dostajemy to, co dron sam ogłasza: ID/numer seryjny, pozycję, wysokość, prędkość, kurs, **pozycję operatora**, status.
- **Nie wykrywa** dronów bez RID (starsze, DIY, „legacy”), ani nie dekoduje DJI DroneID/OcuSync — to wymaga SDR, nie ESP32.
- Zasięg zależy od nadajnika i anteny PCB płytki: orientacyjnie setki metrów dla BLE i więcej dla Wi-Fi w otwartym terenie. Zmierzymy na sprzęcie.
- Wi-Fi jest jedno: skan RID (kanały 1/6/11, przełączanie) i tryb klienta Wi-Fi będą się dzielić radiem. Hotspot na stałym kanale 6 pogodzi się z NAN najlepiej.
- **Tryb SIM** dokłada symulowane drony (domyślnie włączony — to rekwizyt). Ich ID zawierają „SIM”, w szczegółach link to „SIM”. Przełącznik: kafel SIM w szybkim panelu, strona RX w apce DRONES, ustawienia i strona WWW. Ramki demo przechodzą przez ten sam enkoder i dekoder co prawdziwe, więc demo testuje cały stos.

### Jak działa odbiornik (`components/rid`)

- `rid_core.c` — dekoder wiadomości 25 B (Basic ID, Location, Self ID, System, Operator ID, Message Pack) według układu z opendroneid-core-c, parsery transportów: BLE service data UUID 0xFFFA, beacon z vendor IE `FA:0B:BC`/0x0D, NAN action frame z service ID `88 69 19 9D 92 09`. Tabela 16 statków, aktywny = słyszany w ostatnich 30 s, najstarszy wypada przy przepełnieniu.
- Ten sam dron nadający po Wi-Fi i BLE ma zwykle dwa różne adresy MAC — wpisy są scalane po identycznym UAS ID.
- `rid_radio_esp.c` — Wi-Fi promiscuous (tylko ramki management), skakanie 6 → 1 → 6 → 11 z dłuższym postojem na 6 (kanał NAN); NimBLE pasywny skan extended na 1M i Coded PHY (BT5 long range), z fallbackiem na samo 1M. **Nie testowane jeszcze na płytce.**
- Strony apki: **RADAR** (północ u góry, 3 kręgi, auto zakres 150 m–15 km, opis skali poza kręgiem (RANGE = zasięg zewnętrznego kręgu, RING = odstęp kręgów), tap w radar przełącza zakres AUTO/ręczny; dron = kwadrat, operator = kółko, linia między nimi, pusty kwadrat = poza skalą, okrągły = EMERGENCY; w rogach liczba satelitów i dokładność), tabela aktywnych celów (tap = wszystkie pola), **LOG** (wszystkie widziane w sesji, czas, max wysokość, najmniejsza odległość; **CLEAR** kasuje tabelę i historię), **RX** (licznik ramek na transport, klatki/s, kanał, przełączniki RX i SIM).
- Bez fixa GPS radar jest centrowany na domyślnym punkcie (Warszawa) i odległości liczy się tylko dla celów demo.

## Poziomica — jak to działa

- QMI8658 na I2C0 (SDA 11, SCL 10), sam akcelerometr ±4 g, odczyt 50 Hz, filtr wykładniczy ~0,3 s. Adres 0x6B lub 0x6A wykrywany automatycznie.
- Strony: **BUBBLE** (bąbel dwuosiowy, pełna skala ±10°, kręgi 1° i 5°, „LEVEL” poniżej 0,3°), **AXES** (dwie długie libelle przy krawędziach ekranu, ±5°, podziałka co 1°), **CLINO** (urządzenie postawione na krawędzi: pion, kąt, spadek w % i mm/m, HOLD).
- **ZERO** zapisuje bieżące położenie jako poziom (w NVS, osobno dla leżenia i krawędzi), **CLR** kasuje. Zero większe niż 15° jest odrzucane jako pomyłka.
- **Do sprawdzenia na płytce:** orientacja osi czujnika względem ekranu. Mapowanie jest w `components/imu/src/imu_qmi8658_esp.c` (`MAP_X/Y/Z`). Test: połóż płasko, podnieś prawą krawędź — bąbel ma iść w prawo, X ujemne.

## Apki LARP

Czysto teatralne, nic nie robią naprawdę.

- **COPY / DECODE / ICE** mają ten sam schemat: ustawiasz czas (rolki mm:ss albo 30 s / 1 / 5 / 15 min) i **wynik** (SUKCES, PORAŻKA, LOSOWO — dla mistrza gry), START, pasek postępu z ETA i animacją, na końcu duży werdykt. ABORT kończy porażką. Zadanie leci dalej, gdy wyjdziesz z apki — po powrocie widać aktualny stan.
  - COPY: lista „kopiowanych” plików, GB i MB/s → TRANSFER OK / LINK LOST.
  - DECODE: zrzut hex i klucz zatrzaskiwany bajt po bajcie → ACCESS GRANTED / ACCESS DENIED.
  - ICE: pięć warstw zabezpieczeń łamanych po kolei i rosnący licznik namierzania → ICE DOWN / TRACED.
- **BIOMON**: EKG, tętno, SpO2, temperatura, ciśnienie; przyciski scenariusza dla MG: OFF (brak pacjenta, elektrody odpięte; domyślny po starcie), CALM, STRESS, CRIT, FLAT.

## Sieć i strona konfiguracji

- Tryby z belki (kafelek NET) albo SETUP > RADIO: **OFF**, **CLIENT** (dołącza do zapisanej sieci, ponawia co 5 s), **HOTSPOT** (`CPL-DD1-xxxx`, WPA2, kanał 6). Hasło hotspotu generuje się przy pierwszym użyciu i widać je na ekranie RADIO razem z kodem QR do dołączenia (przewiń niżej); kafelek NET pokazuje je też na chwilę po przełączeniu na HOTSPOT.
- **Jak wejść na stronę / OTA:** SETUP > RADIO > HOTSPOT, zeskanuj QR albo wpisz SSID i PASS z ekranu, otwórz `http://192.168.4.1`. SSID i hasło sieci klienta wpisuje się na tej stronie (urządzenie nie ma klawiatury), potem na urządzeniu wybierz CLIENT.
- Strona `http://192.168.4.1` (hotspot) albo `http://<IP>` (klient): status, motyw, jasność, RX Remote ID, demo, sieć klienta, hasło hotspotu, **aktualizacja firmware** (`pdd-vX.Y.Z-ota.bin` z release, nie `*-usb-full-0x0.bin`). Zmiany ustawień urządzenie podchwytuje od razu („CONFIG FROM WEB”).
- Strona nie ma logowania: dostęp ma tylko ktoś w hotspocie (WPA2) albo w Twojej sieci. Na LARP-a wystarczy, ale nie wystawiaj tego do internetu.
- Gdy hotspot działa albo klient jest połączony, odbiornik Remote ID przestaje skakać po kanałach i słucha tylko na kanale łącza (hotspot = 6 = kanał NAN). BLE działa bez zmian.
- **Zmiana tablicy partycji** (dwie partycje OTA po 6 MB): pierwszy raz po tej wersji wgraj `pdd-vX.Y.Z-usb-full-0x0.bin` kablem od `0x0`, potem już można przez stronę.
- **Nie testowane na płytce:** cała część sieciowa.

## Zegar i oszczędzanie

- Czas z RTC PCF85063 (I2C0, 0x51) od startu. Bez baterii w RTC zegar bierze godzinę z pierwszej ramki GPS, która ją ma (RMC/GGA/ZDA, także bez fixa), a datę tymczasowo z daty kompilacji firmware (wystarcza do wyboru czasu letniego). Gdy odbiornik poda datę, zegar bierze pełne UTC z GPS co minutę i poprawia RTC, jeśli rozjechał się o więcej niż 2 s. NEO-6M bez bateryjki podaje godzinę dopiero po zdekodowaniu danych z pierwszego satelity (kilka sekund stabilnego sygnału ~25 dB-Hz i więcej), co w pomieszczeniu potrafi trwać minutami albo wcale, nawet gdy na SIGNAL migają słupki. Strona GNSS > SIGNAL pokazuje stan: TRK (śledzone/widoczne), najsilniejszy sygnał, TIME (godzina albo WAIT SAT DATA) i ostatnie surowe zdanie RMC; puste pole czasu w RMC znaczy, że odbiornik sam jeszcze nie zna godziny. Wyświetlany czas lokalny CET/CEST (reguły UE, liczone w kodzie, bez strefy z systemu).
- Godzina zawsze z lewej w pasku statusu (`--:--`, dopóki nie ma czasu), z datą w belce. RTC nie ma baterii podtrzymującej, więc czas bierze się z GPS już od pierwszego satelity z datą, bez czekania na fix (do fixa może się różnić o kilkanaście sekund).
- Procent baterii ma stałe miejsce, pasek nie skacze.
- SETUP > DISPLAY > AUTO SCREEN OFF: NEVER (domyślnie, rekwizyt ma świecić) / 1 / 5 / 15 min bez dotyku. Dotyk budzi ekran i nie klika niczego pod palcem.

## Dźwięk

- Wyjście I2S (BCK 48, WS 38, DOUT 47) na przetwornik PCM5101 i złącze głośnika. Wszystkie dźwięki są syntezowane w locie (`components/sound`), bez sampli we flashu.
- Klik przycisków, glitch i akord przy starcie, podwójny sygnał przy nowym dronie (najwyżej raz na 3 s, nie przy pierwszym liczeniu po starcie), wynik zadań LARP (sukces / porażka), w BIOMONITOR pik na każde uderzenie serca i ciągły ton przy FLATLINE.
- SETUP > DISPLAY > SOUND: MUTE / LOW / MID (domyślnie) / HIGH. Kafelek SOUND w belce wycisza wszystko jednym dotknięciem i przywraca poprzedni poziom.
- **Nie testowane na płytce.** `test_snd` w symulatorze zapisuje każdy dźwięk jako WAV (`./build-sim/test_snd <katalog>`), więc da się ich posłuchać bez sprzętu.

## Plan etapów

| # | Etap | Zawartość | Stan |
|---|---|---|---|
| 1 | **Szkielet** | BSP, LVGL, boot, launcher, gesty, belka, motywy, ustawienia w NVS, logo Cyberpol, symulator, CI | ✅ |
| 2 | **GNSS** | parser NMEA (GGA/RMC/GSA/GSV + u-blox PUBX,00 z dokładnością), task UART1, apka: sky plot, SNR, licznik rowerowy, pozycja; sats + dokładność w statusie | ✅ |
| 3 | **Drone Detector** | odbiornik RID (Wi-Fi promiscuous + NimBLE, opendroneid-core-c), radar z kręgami i skalą, tabela, szczegóły, log, tryb demo | ✅ |
| 4 | **Poziomica** | QMI8658, bąbel 2D, dwie libelle 1D, inklinometr, kalibracja zera | ✅ |
| 5 | **Apki LARP** | Kopiowanie danych, Dekoder, ICE Breaker, Biomonitor (czas mm:ss, wynik SUKCES / PORAŻKA / LOSOWO, ABORT) | ✅ |
| 6 | **Sieć** | Wi-Fi klient + hotspot, strona konfiguracji (motyw, jasność, RX, demo, sieć klienta, hasło hotspotu), OTA przez przeglądarkę | ✅ |
| 7 | **Szlif** | zegar (RTC PCF85063 + czas z GPS, CET/CEST) w belce i statusie, automatyczne wygaszanie ekranu, ikony aplikacji Cyberpol (tools/gen_app_icons.py), dźwięki przez I2S (syntezowane: klik, boot, nowy dron, wynik LARP, puls i flatline; głośność w SETUP > DISPLAY) | ✅ |

## Budowanie

```bash
# firmware (ESP-IDF v5.3.x)
idf.py set-target esp32s3
idf.py build flash monitor

# symulator UI na PC (Linux, potrzebuje cmake + zlib)
cmake -S sim -B build-sim && cmake --build build-sim -j
./build-sim/ui_sim out/        # PNG w out/, kod wyjścia != 0 gdy test gestów padnie
```

CI (GitHub Actions) buduje firmware w kontenerze `espressif/idf:v5.3.2` i wrzuca artefakt `firmware` (w tym `personal-drone-detector-merged.bin` do wgrania od adresu `0x0`, np. `esptool.py --chip esp32s3 write_flash 0x0 personal-drone-detector-merged.bin`), oraz uruchamia symulator i publikuje zrzuty ekranu.

**Release:** każdy merge do `main` robi automatycznie tag i release z podbitą wersją patch (`v0.1.0`, `v0.1.1`, …) z dwoma plikami: `pdd-vX.Y.Z-ota.bin` (aktualizacja przez stronę urządzenia) i `pdd-vX.Y.Z-usb-full-0x0.bin` (pełny obraz kablem od `0x0`; tylko pierwszy raz albo na ratunek). Wcześniejsze wydania (do v0.1.9) mają stare nazwy: `personal-drone-detector.bin` = OTA, `*-merged.bin` = USB. Minor/major podbijasz ręcznym tagiem (np. `v0.2.0`), kolejne merge liczą od niego.

## Stan

Kompiluje się w CI; **nic nie było uruchomione na fizycznej płytce**. Najbardziej prawdopodobne miejsca do poprawki przy pierwszym uruchomieniu:

- orientacja/odbicie dotyku względem obrazu (konfiguracja z demo, ale V2 ma inny kontroler),
- krzywa podświetlenia i przelicznik napięcia baterii,
- zachowanie przycisku zasilania (przytrzymanie 2 s = wyłączenie na baterii).
