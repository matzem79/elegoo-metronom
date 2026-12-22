#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   m_config.h — Hardware pins, time signatures, settings & color palette
   Target: ELEGOO ESP-32 2.8" Touch-LCD (LCDWiki E32R28T) + 1100 mAh LiPo
   ═══════════════════════════════════════════════════════════════════════════ */

#include <Arduino.h>
#include <Preferences.h>

#define FW_VERSION "1.0-Elegoo"

// ─── Display (ILI9341 / ST7789 auto-detect, 320x240 landscape) ──────────────
#define PIN_LCD_MOSI  13
#define PIN_LCD_MISO  12
#define PIN_LCD_SCLK  14
#define PIN_LCD_CS    15
#define PIN_LCD_DC     2
#define PIN_LCD_RST   -1
#define PIN_LCD_BL    21

#define SCREEN_W     320
#define SCREEN_H     240

// ─── Resistive Touch (XPT2046, bit-banged on dedicated pins) ────────────────
#define PIN_TP_CLK    25
#define PIN_TP_MOSI   32
#define PIN_TP_MISO   39
#define PIN_TP_CS     33
#define PIN_TP_IRQ    36

// ─── Audio (DAC GPIO26 + FM8002E Amp Enable GPIO4, active LOW) ─────────────
#define PIN_AUDIO_EN   4

// ─── RGB LED (ELEGOO E32R28T: active LOW, R=22, G=16, B=17) ────────────────
#define PIN_LED_R     22
#define PIN_LED_G     16
#define PIN_LED_B     17

// ─── Physical BOOT Button (short press = Start/Stop, hold on boot = cal) ───
#define PIN_BOOT_KEY   0

// ─── Battery Sense (100k/100k divider on GPIO 34, 1100 mAh 1S LiPo) ─────────
#define PIN_BATT      34
#define BATT_DIVIDER  2.000f

// ─── External Microphone for Chromatic Tuner (MAX9814 on GPIO 35 / ADC1_CH7) ─
#define PIN_MIC       35
#define A4_MIN       430
#define A4_MAX       450

// ─── Metronome Limits ───────────────────────────────────────────────────────
#define BPM_MIN       30
#define BPM_MAX       240

// ─── Layout Geometry (320x240 native) ───────────────────────────────────────
#define TOP_BAR_Y      0
#define TOP_BAR_H     28

#define STAGE_X        4
#define STAGE_Y       30
#define STAGE_W      204
#define STAGE_H      168

#define CTRL_X       212
#define CTRL_Y        30
#define CTRL_W       104
#define CTRL_H       168

#define DOTS_Y       202
#define DOTS_H        38

// ─── Color Palette (RGB565) ─────────────────────────────────────────────────
static inline constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return ((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3);
}

constexpr uint16_t COL_BG          = rgb565(10, 15, 28);    // Deep studio midnight
constexpr uint16_t COL_PANEL       = rgb565(20, 29, 48);    // Card surface
constexpr uint16_t COL_PANEL_HI    = rgb565(30, 44, 70);    // Highlighted card / button
constexpr uint16_t COL_PANEL_DN    = rgb565(14, 21, 36);    // Recessed card
constexpr uint16_t COL_BORDER      = rgb565(48, 66, 98);    // Subtle hairline border
constexpr uint16_t COL_TEXT        = rgb565(241, 245, 249); // Crisp near-white
constexpr uint16_t COL_MUTED       = rgb565(132, 149, 176); // Secondary label
constexpr uint16_t COL_DIM         = rgb565(72, 88, 116);   // Dim hint

constexpr uint16_t COL_ACCENT      = rgb565(251, 180, 36);  // Warm gold (Beat 1)
constexpr uint16_t COL_ACCENT_HOT  = rgb565(255, 224, 130); // Gold highlight
constexpr uint16_t COL_ACCENT_DARK = rgb565(115, 74, 14);   // Dim gold fill
constexpr uint16_t COL_CORAL       = rgb565(239, 68, 68);   // Stop / Beat 1 drum shell
constexpr uint16_t COL_CORAL_DARK  = rgb565(135, 32, 36);   // Stop button dark

constexpr uint16_t COL_BEAT        = rgb565(34, 211, 238);  // Electric cyan (Beats 2..N)
constexpr uint16_t COL_BEAT_HOT    = rgb565(165, 243, 252); // Cyan highlight
constexpr uint16_t COL_BEAT_DARK   = rgb565(18, 88, 108);   // Dim cyan fill

constexpr uint16_t COL_GREEN       = rgb565(16, 185, 129);  // Start / Sound ON / Battery good
constexpr uint16_t COL_GREEN_DARK  = rgb565(14, 96, 70);    // Active green pill

// ─── Time Signatures (Taktarten) ────────────────────────────────────────────
enum ConductPattern : uint8_t {
  PAT_1 = 0,
  PAT_2,
  PAT_3,
  PAT_4,
  PAT_5,
  PAT_6,
  PAT_7,
  PAT_9,
  PAT_12
};

struct TimeSig {
  uint8_t num;            // Beats per measure
  uint8_t den;            // Note value (2, 4, 8)
  const char* label;      // Display label ("4/4")
  const char* desc;       // Short German descriptor
  uint8_t groupSize;      // Dot grouping hint (0 = uniform, 3 = triplets, etc.)
  uint8_t secAccent;      // 1-based secondary beat highlight (0 = none), e.g. 4 in 6/8
  ConductPattern pattern; // Authentic conducting pattern
};

static const TimeSig TIME_SIGS[] = {
  {  2, 4, "2/4",  "Marsch",     0, 0, PAT_2  },
  {  3, 4, "3/4",  "Walzer",     0, 0, PAT_3  },
  {  4, 4, "4/4",  "Standard",   0, 0, PAT_4  },
  {  6, 8, "6/8",  "6er-Takt",   3, 4, PAT_6  },
  {  5, 4, "5/4",  "3 + 2",      3, 4, PAT_5  },
  {  7, 8, "7/8",  "2+2+3",      0, 5, PAT_7  },
  {  9, 8, "9/8",  "3 x 3",      3, 4, PAT_9  },
  { 12, 8, "12/8", "4 x 3",      3, 7, PAT_12 },
  {  2, 2, "2/2",  "Alla breve", 0, 0, PAT_2  },
  {  1, 4, "1/4",  "Puls",       0, 0, PAT_1  },
};
static constexpr uint8_t TIME_SIG_COUNT = sizeof(TIME_SIGS) / sizeof(TIME_SIGS[0]);

// ─── View Modes & Sound Kits ────────────────────────────────────────────────
enum ViewMode : uint8_t {
  VIEW_DRUMMER = 0,
  VIEW_CONDUCTOR = 1
};

enum TunerView : uint8_t {
  TUNER_NEEDLE = 0,
  TUNER_MARSHALLER = 1
};

enum NoteSystem : uint8_t {
  NOTES_DE = 0,      // C, C#, D, D#, E, F, F#, G, G#, A, A#, H
  NOTES_SOLFEGE = 1  // Do, Do#, Re, Re#, Mi, Fa, Fa#, Sol, Sol#, La, La#, Si
};

static const char* const NOTE_SYS_NAMES[2] = { "C D E H", "Do Re Mi" };

enum SoundKit : uint8_t {
  KIT_WOOD = 0,
  KIT_DRUMS = 1,
  KIT_CLICK = 2,
  KIT_COUNT = 3
};

static const char* const KIT_NAMES[KIT_COUNT] = { "Holzblock", "Schlagzeug", "Klick" };
static const char* const VOL_NAMES[3]         = { "Leise", "Mittel", "Laut" };
static const uint8_t BRIGHT_VALS[4]           = { 70, 130, 195, 255 };
static const char* const BRIGHT_NAMES[4]      = { "25%", "50%", "75%", "100%" };

// ─── Persistent Settings ────────────────────────────────────────────────────
struct MetroSettings {
  uint16_t bpm        = 100;
  uint8_t  tsIdx      = 2;     // 4/4
  bool     soundOn    = true;
  bool     accentOn   = true;
  uint8_t  viewMode   = VIEW_DRUMMER;
  uint8_t  soundKit   = KIT_WOOD;
  uint8_t  volume     = 2;     // Laut
  bool     ledFlash   = true;
  uint8_t  brightness = 2;     // 75%
  bool     showGuide  = true;  // Dirigenten-Spur anzeigen
  uint16_t a4Hz       = 440;   // Kammerton A4 (430..450 Hz)
  uint8_t  tunerView  = TUNER_MARSHALLER; // 0 = Nadel, 1 = Einweiser
  uint8_t  noteSys    = NOTES_DE;         // 0 = Deutsch (H), 1 = Do Re Mi
};

inline const char* tempoItalian(uint16_t bpm) {
  if (bpm < 45)  return "Grave";
  if (bpm < 60)  return "Largo";
  if (bpm < 66)  return "Larghetto";
  if (bpm < 76)  return "Adagio";
  if (bpm < 92)  return "Andante";
  if (bpm < 108) return "Moderato";
  if (bpm < 120) return "Allegretto";
  if (bpm < 156) return "Allegro";
  if (bpm < 176) return "Vivace";
  if (bpm < 200) return "Presto";
  return "Prestissimo";
}
