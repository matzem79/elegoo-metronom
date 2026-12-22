# ELEGOO E32R28T Metronom & Stimmgerät (+ Smartphone PWA)

Eigenständiges **Metronom & chromatisches Stimmgerät** für das **ELEGOO ESP-32 2,8" Touch-LCD (`LCDWiki E32R28T`) + 1100 mAh LiPo** — inklusive fertiger **Offline-PWA fürs Smartphone im Querformat** (`pwa/`) und Desktop-Simulator (`simulator.html`).

**Live-App (Handy-PWA, Chrome & Safari):** **https://matzem79.github.io/elegoo-metronom/**  
*(Über HTTPS inkl. echtem Smartphone-Mikrofon fürs Stimmgerät & offline nutzbar über „Zum Home-Bildschirm“ / „App installieren“.)*

## Features
- **Metronom (`30–240 BPM`)**
  - **Ton an / abschaltbar (`TON` / `AUS`)**: Bei Pause oder Stummschaltung wird der `FM8002E`-Verstärker (`GPIO 4`) automatisch abgeschaltet — kein Rauschen, schont den Akku.
  - **Akzent auf die Eins an / abschaltbar (`1!` / `1`)**: Deutlich abgesetzter Ton & visuelle Hervorhebung auf Schlag 1 oder neutraler Puls auf allen Schlägen.
  - **10 Taktarten direkt auswählbar**: `2/4`, `3/4`, `4/4`, `6/8`, `5/4`, `7/8`, `9/8`, `12/8`, `2/2`, `1/4`.
  - **Visuelle Punktanzeige am unteren Rand**: Dauerhaft sichtbar, mit Leuchtimpuls, Schlagnummern und musikalischer Gruppierung (`3+3` bei `6/8`, `3+2` bei `5/4`, `4×3` bei `12/8`).
  - **Zwei animierte Männchen** (per Tippen auf die Bühne oder das Modus-Pill oben links umschaltbar):
    1. **Schlagzeuger**: **Schlag 1** trifft die linke große Akzent-Trommel (rot/gold), **alle übrigen Schläge** treffen die rechte Snare-Trommel (türkis/silber).
    2. **Dirigent**: Klassische **Dirigier-Schlagfiguren** für jede Taktart (auf die **Eins immer gerade von oben nach unten**, `4/4` runter → innen → außen → hoch, `3/4` Dreieck, `6/8` 6er-Figur usw.) mit 3D-Armkinematik, Taktstock-Leuchtspur und optionaler Hilfslinie.
  - **Tap-Tempo**, Hold-to-Repeat (`+`/`−`), italienische Tempoanzeige (*Largo, Adagio, Andante, Moderato, Allegro, Presto…*) und **3 Klangsets** (`Holzblock`, `Schlagzeug`, `Klick`).
- **Chromatisches Stimmgerät (`TUNER` in der oberen Leiste)**
  - **Zwei Ansichten** (per Tippen umschaltbar):
    1. **Flugzeug-Einweiser (verspielt)**: Männchen in Warnweste & Gehörschutz mit leuchtenden Stäben — winkt bei **zu tief** nach **oben** (`▲`), drückt bei **zu hoch** nach **unten** (`▼`) und zeigt bei **richtig** das Überkopf-**X** (`RICHTIG!`) mit Funken.
    2. **Klassische Analog-Nadel**: Halbkreisförmige Cent-Skala (`-50` bis `+50 ct`).
  - **Hardware-Modus (ESP32):** Vorbereitet für ein externes **`MAX9814`-Mikrofon-Modul an `GPIO 35`** (DMA-ADC @ 24 kHz → 12 kHz + YIN-Tonhöhenerkennung `G1` / 50 Hz bis `F#6` / 1500 Hz, < 1 Cent Genauigkeit).
  - **RGB-LED-Stimmhilfe** (Blau = zu tief, Grün = gestimmt, Rot = zu hoch), kalibrierbarer Kammerton **`A4 = 430–450 Hz`** und eingebauter **Referenzton (`TON A4`)** über den Lautsprecher (funktioniert auch ohne Mikrofon).
- **Smartphone-PWA im Querformat (`pwa/`)**
  - Vollbild-HiDPI-Ansicht für **Chrome (Android)** und **Safari „Zum Home-Bildschirm“ (iOS)**, offline-fähig per Service Worker (`sw.js`), Screen Wake Lock und echtes **Smartphone-Mikrofon** (über HTTPS) fürs Stimmgerät.

## Hardware-Belegung (`ELEGOO E32R28T`)
| Funktion | Pin | Hinweis |
|---|---|---|
| Display (`ILI9341` / `ST7789` Auto-Detect) | MOSI `13`, MISO `12`, SCK `14`, CS `15`, DC `2`, BL `21` | nativ 320×240, 40 MHz DMA |
| Resistiver Touchscreen (`XPT2046`) | CLK `25`, MOSI `32`, MISO `39`, CS `33`, IRQ `36` | 5-Punkt-Kalibrierung (NVS `wsboard`) |
| **Audio / Lautsprecher** | DAC `26` + **Amp Enable `GPIO 4`** | 22 kHz DAC-Synth (~6 ms Latenz), Amp im Leerlauf aus |
| **RGB-LED (Active-Low)** | R `22`, G `16`, B `17` | synchroner Takt-Blitz / Stimmgerät-Indikator |
| **Akku-Messung (1100 mAh LiPo)** | `GPIO 34` (`BATT_DIVIDER = 2.0`) | Prozent- & Ladeanzeige oben rechts |
| **BOOT-Taste** | `GPIO 0` | kurzer Druck = Start/Stop (Tuner: `TON A4`), beim Boot halten = Touch kalibrieren |
| **Stimmgerät-Mikrofon (optional)** | **`GPIO 35`** (`ADC1_CH7`) | `MAX9814`: `VDD → 3.3V`, `GND → GND`, `OUT → GPIO 35` *(GAIN offen = 60 dB oder an VDD = 40 dB)* |

## Projektstruktur
- `Metronom_Elegoo/` — Arduino/ESP32-Quellcode (`Metronom_Elegoo.ino`, `m_config.h`, `m_board.h`, `m_audio.h`, `m_anim.h`, `m_tuner.h`, `m_ui.h`)
- `firmware/` — Fertig kompilierte `.bin`-Dateien (`_full.bin` für `0x0`, `_app.bin` für `0x10000`)
- `pwa/` — Statische, offline-fähige Handy-Querformat-PWA (bereit für HTTPS-Hosting / Reverse-Proxy / GitHub Pages)
- `simulator.html` — Eigenständiger Desktop-Simulator im Browser (mit Web Audio & Test-Ton-Regler)

## Flashen im Browser (ohne Software)
1. **Chrome oder Edge** öffnen → [Espressif Web Flasher](https://espressif.github.io/esptool-js/)
2. ELEGOO per USB-C-Datenkabel verbinden → **Connect** klicken und Port wählen.
3. **Flash Address:** `0x0` · **Datei:** `firmware/Metronom_Elegoo_E32R28T_full.bin` → **Program** klicken.
4. Kurz ab- und wieder anstecken → beim ersten Start die 5 Kalibrierkreuze antippen.

*(App-Update ohne NVS/Kalibrierung zu überschreiben: `firmware/Metronom_Elegoo_E32R28T_app.bin` an Adresse `0x10000` flashen.)*

## Selbst kompilieren (CLI)
```bash
arduino-cli compile \
  --fqbn "esp32:esp32:esp32:PartitionScheme=huge_app,PSRAM=disabled,FlashSize=4M,CPUFreq=240" \
  Metronom_Elegoo
```

## Lizenz
[MIT](LICENSE)
