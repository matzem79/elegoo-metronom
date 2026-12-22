/* ═══════════════════════════════════════════════════════════════════════════
   Metronom_Elegoo.ino — Takt-Metronom für ELEGOO ESP-32 2.8" (E32R28T) + LiPo
     • Ton an/abschaltbar (DAC GPIO26 + FM8002E Amp Enable GPIO4)
     • Akzent auf die Eins an/abschaltbar
     • 10 Taktarten: 2/4, 3/4, 4/4, 6/8, 5/4, 7/8, 9/8, 12/8, 2/2, 1/4
     • Visuelle Punktanzeige am unteren Bildschirmrand
     • Zwei animierte Männchen:
         1. Schlagzeuger (Schlag 1 auf Trommel 1, übrige auf Trommel 2)
         2. Dirigent (klassische Schlagfiguren mit Taktstock & Leuchtspur)
     • Tap-Tempo, 3 Klangsets (Holzblock / Schlagzeug / Klick), RGB-LED Blitz,
       echte LiPo-Akkuanzeige (GPIO 34) & NVS-Speicherung
   ═══════════════════════════════════════════════════════════════════════════ */

#include "m_config.h"
#include <TFT_eSPI.h>
#include <Preferences.h>
#include "esp_timer.h"
#include "m_board.h"
#include "m_audio.h"
#include "m_anim.h"
#include "m_tuner.h"
#include "m_ui.h"

TFT_eSPI    tft;
TFT_eSprite sprStage(&tft);
TFT_eSprite sprBar(&tft);

MetroSettings cfg;
Preferences   mPrefs;
bool          cfgDirty   = false;
uint32_t      cfgDirtyMs = 0;

UiScreen uiScreen = UI_MAIN;
bool     tunerRefTone = false;

// ─── Metronome Timing State (64-bit microsecond precision) ──────────────────
bool     metroRunning  = false;
uint8_t  curBeat       = 0;
int64_t  lastBeatUs    = 0;
int64_t  nextBeatUs    = 0;
int64_t  beatIntUs     = 600000LL; // 100 BPM

// ─── Visual & Feedback State ────────────────────────────────────────────────
uint32_t lastActivityMs = 0;
bool     screenDimmed   = false;
uint32_t tapFlashUntil  = 0;
bool     tapFlashDrawn  = false;

// RGB LED beat pulse
uint8_t  ledR = 0, ledG = 0, ledB = 0;
int64_t  ledPulseUs = 0;

// Hold-to-repeat on [-] / [+] BPM buttons
int8_t   bpmHoldDir     = 0; // -1 or +1
uint32_t bpmHoldStartMs = 0;
uint32_t bpmHoldLastMs  = 0;

// Tap Tempo history
static constexpr int TAP_MAX = 4;
uint32_t tapTimes[TAP_MAX] = {};
uint8_t  tapCount = 0;

// ═══ Settings Persistence ═══════════════════════════════════════════════════
static void settingsLoad() {
  mPrefs.begin("metronom", false);
  cfg.bpm        = constrain(mPrefs.getUShort("bpm", 100), BPM_MIN, BPM_MAX);
  cfg.tsIdx      = min<uint8_t>(mPrefs.getUChar("ts", 2), TIME_SIG_COUNT - 1);
  cfg.soundOn    = mPrefs.getBool("snd", true);
  cfg.accentOn   = mPrefs.getBool("acc", true);
  cfg.viewMode   = min<uint8_t>(mPrefs.getUChar("view", VIEW_DRUMMER), 1);
  cfg.soundKit   = min<uint8_t>(mPrefs.getUChar("kit", KIT_WOOD), KIT_COUNT - 1);
  cfg.volume     = min<uint8_t>(mPrefs.getUChar("vol", 2), 2);
  cfg.ledFlash   = mPrefs.getBool("led", true);
  cfg.brightness = min<uint8_t>(mPrefs.getUChar("br", 2), 3);
  cfg.showGuide  = mPrefs.getBool("gd", true);
  cfg.a4Hz       = constrain(mPrefs.getUShort("a4", 440), A4_MIN, A4_MAX);
  cfg.tunerView  = min<uint8_t>(mPrefs.getUChar("tview", TUNER_MARSHALLER), 1);
  cfg.noteSys    = min<uint8_t>(mPrefs.getUChar("nsys", NOTES_DE), 1);
}

static void settingsMarkDirty() {
  cfgDirty   = true;
  cfgDirtyMs = millis();
}

static void settingsSaveNow() {
  cfgDirty = false;
  mPrefs.putUShort("bpm",  cfg.bpm);
  mPrefs.putUChar("ts",    cfg.tsIdx);
  mPrefs.putBool("snd",    cfg.soundOn);
  mPrefs.putBool("acc",    cfg.accentOn);
  mPrefs.putUChar("view",  cfg.viewMode);
  mPrefs.putUChar("kit",   cfg.soundKit);
  mPrefs.putUChar("vol",   cfg.volume);
  mPrefs.putBool("led",    cfg.ledFlash);
  mPrefs.putUChar("br",    cfg.brightness);
  mPrefs.putBool("gd",     cfg.showGuide);
  mPrefs.putUShort("a4",   cfg.a4Hz);
  mPrefs.putUChar("tview", cfg.tunerView);
  mPrefs.putUChar("nsys",  cfg.noteSys);
}

// ═══ Metronome Engine ═══════════════════════════════════════════════════════
static void triggerCurrentBeat(int64_t nowUs) {
  bool isAccent = (curBeat == 0) && cfg.accentOn;
  if (cfg.soundOn) {
    audioTriggerBeat(isAccent, cfg.soundKit, cfg.volume);
  }
  if (cfg.ledFlash) {
    if (isAccent) { ledR = 255; ledG = 125; ledB = 0;   } // Warm amber-gold on Beat 1
    else          { ledR = 0;   ledG = 195; ledB = 255; } // Electric cyan on other beats
    ledPulseUs = nowUs;
  }
}

static void setBpm(int newBpm) {
  newBpm = constrain(newBpm, BPM_MIN, BPM_MAX);
  if (newBpm == cfg.bpm) return;
  int64_t nowUs = esp_timer_get_time();
  float curPhase = 0.f;
  if (metroRunning && beatIntUs > 0) {
    curPhase = constrain((float)(nowUs - lastBeatUs) / (float)beatIntUs, 0.f, 0.99f);
  }
  cfg.bpm = (uint16_t)newBpm;
  beatIntUs = 60000000LL / cfg.bpm;
  if (metroRunning) {
    lastBeatUs = nowUs - (int64_t)(curPhase * beatIntUs);
    nextBeatUs = lastBeatUs + beatIntUs;
  }
  settingsMarkDirty();
}

static void metroStart() {
  int64_t nowUs = esp_timer_get_time();
  metroRunning = true;
  curBeat      = 0;
  beatIntUs    = 60000000LL / cfg.bpm;
  lastBeatUs   = nowUs;
  nextBeatUs   = nowUs + beatIntUs;
  animResetTrail();
  audioSetRunning(cfg.soundOn);
  triggerCurrentBeat(nowUs);
}

static void metroStop() {
  metroRunning = false;
  curBeat      = 0;
  audioSetRunning(false);
  boardLed(0, 0, 0);
  ledPulseUs = 0;
}

static void metroToggle() {
  if (metroRunning) metroStop();
  else              metroStart();
}

static void enterTuner() {
  if (metroRunning) metroStop();
  tunerRefTone = false;
  boardLed(0, 0, 0);
  uiScreen = UI_TUNER;
  tunerStart(cfg.a4Hz);
  TunerResult tr = tunerGetResult();
  uiDrawTunerAll(cfg, tr, false, millis());
}

static void leaveTuner() {
  tunerRefTone = false;
  audioSetRefTone(0, cfg.volume);
  tunerStop(true); // releases ADC DMA and cleanly restores DAC audio
  boardLed(0, 0, 0);
  uiScreen = UI_MAIN;
  uiDrawMainAll(cfg, metroRunning, curBeat, 0.f, millis());
}

static void toggleTunerRefTone() {
  tunerRefTone = !tunerRefTone;
  if (tunerRefTone) {
    // Pause ADC DMA so DAC can play clean pure A4 reference sine
    tunerStop(true);
    audioSetRefTone(cfg.a4Hz, cfg.volume);
    boardLed(0, 0, 0);
  } else {
    audioSetRefTone(0, cfg.volume);
    delay(20);
    tunerStart(cfg.a4Hz);
  }
  TunerResult tr = tunerGetResult();
  uiDrawTunerTop(cfg, tunerRefTone);
  uiDrawTunerContent(cfg, tr, tunerRefTone, millis());
  uiDrawTunerBottom(cfg, tr, tunerRefTone);
}

static float currentPhase(int64_t nowUs) {
  if (!metroRunning || beatIntUs <= 0) return 0.f;
  return constrain((float)(nowUs - lastBeatUs) / (float)beatIntUs, 0.f, 0.999f);
}

static void handleTapTempo(uint32_t nowMs) {
  if (tapCount > 0 && (nowMs - tapTimes[tapCount - 1]) > 2200) {
    tapCount = 0;
  }
  if (tapCount < TAP_MAX) {
    tapTimes[tapCount++] = nowMs;
  } else {
    memmove(tapTimes, tapTimes + 1, (TAP_MAX - 1) * sizeof(uint32_t));
    tapTimes[TAP_MAX - 1] = nowMs;
  }
  if (tapCount >= 2) {
    uint32_t total = tapTimes[tapCount - 1] - tapTimes[0];
    float avgMs = (float)total / (float)(tapCount - 1);
    if (avgMs >= 200.f && avgMs <= 2200.f) {
      setBpm((int)lroundf(60000.f / avgMs));
    }
  }
  tapFlashUntil = nowMs + 180;
  tapFlashDrawn = true;
  if (cfg.soundOn && !metroRunning) audioTriggerUiClick();
}

// ═══ Touch Dispatch ═════════════════════════════════════════════════════════
static inline bool inRect(int x, int y, int rx, int ry, int rw, int rh) {
  return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static void onTouchDown(int x, int y, uint32_t nowMs) {
  lastActivityMs = nowMs;
  if (screenDimmed) {
    screenDimmed = false;
    boardBlWrite(BRIGHT_VALS[cfg.brightness]);
    return; // First touch wakes screen without triggering accidental tap
  }

  if (uiScreen == UI_MAIN) {
    // Top-left Mode toggle pill (Drummer <-> Conductor)
    if (inRect(x, y, 0, 0, 152, 29)) {
      cfg.viewMode = (cfg.viewMode == VIEW_DRUMMER) ? VIEW_CONDUCTOR : VIEW_DRUMMER;
      animResetTrail();
      settingsMarkDirty();
      if (cfg.soundOn && !metroRunning) audioTriggerUiClick();
      uiDrawTopBar(cfg);
      return;
    }
    // Top-middle TUNER shortcut pill (x = 153..214)
    if (inRect(x, y, 153, 0, 62, 29)) {
      enterTuner();
      return;
    }
    // Top-right Settings gear button
    if (inRect(x, y, 276, 0, 44, 29)) {
      uiScreen = UI_SETTINGS;
      if (cfg.soundOn && !metroRunning) audioTriggerUiClick();
      uiDrawSettingsOverlay(cfg);
      return;
    }
    // Hero Stage tap -> toggle Drummer <-> Conductor
    if (inRect(x, y, STAGE_X, STAGE_Y, STAGE_W, STAGE_H)) {
      cfg.viewMode = (cfg.viewMode == VIEW_DRUMMER) ? VIEW_CONDUCTOR : VIEW_DRUMMER;
      animResetTrail();
      settingsMarkDirty();
      if (cfg.soundOn && !metroRunning) audioTriggerUiClick();
      uiDrawTopBar(cfg);
      return;
    }
    // BPM Display card -> Tap Tempo shortcut
    if (inRect(x, y, CTRL_X, 30, CTRL_W, 34)) {
      handleTapTempo(nowMs);
      uiDrawControls(cfg, metroRunning, true);
      return;
    }
    // [-] BPM button (supports hold-to-repeat)
    if (inRect(x, y, CTRL_X, 66, 52, 31)) {
      setBpm((int)cfg.bpm - 1);
      bpmHoldDir     = -1;
      bpmHoldStartMs = nowMs;
      bpmHoldLastMs  = nowMs;
      uiDrawControls(cfg, metroRunning, false);
      return;
    }
    // [+] BPM button (supports hold-to-repeat)
    if (inRect(x, y, CTRL_X + 52, 66, 54, 31)) {
      setBpm((int)cfg.bpm + 1);
      bpmHoldDir     = +1;
      bpmHoldStartMs = nowMs;
      bpmHoldLastMs  = nowMs;
      uiDrawControls(cfg, metroRunning, false);
      return;
    }
    // [Taktart] button -> open Time Signature picker
    if (inRect(x, y, CTRL_X, 98, 54, 32)) {
      uiScreen = UI_TIMESIG;
      if (cfg.soundOn && !metroRunning) audioTriggerUiClick();
      uiDrawTimeSigOverlay(cfg);
      return;
    }
    // [TAP] button -> Tap Tempo
    if (inRect(x, y, CTRL_X + 54, 98, 52, 32)) {
      handleTapTempo(nowMs);
      uiDrawControls(cfg, metroRunning, true);
      return;
    }
    // [TON] Sound ON/OFF toggle
    if (inRect(x, y, CTRL_X, 132, 54, 32)) {
      cfg.soundOn = !cfg.soundOn;
      audioSetRunning(metroRunning && cfg.soundOn);
      settingsMarkDirty();
      if (cfg.soundOn && !metroRunning) audioTriggerUiClick();
      uiDrawControls(cfg, metroRunning, false);
      return;
    }
    // [1!] Beat-1 Accent ON/OFF toggle
    if (inRect(x, y, CTRL_X + 54, 132, 52, 32)) {
      cfg.accentOn = !cfg.accentOn;
      settingsMarkDirty();
      if (cfg.soundOn && !metroRunning) audioTriggerBeat(cfg.accentOn, cfg.soundKit, cfg.volume);
      uiDrawControls(cfg, metroRunning, false);
      uiDrawBeatDots(cfg, metroRunning, curBeat, currentPhase(esp_timer_get_time()));
      return;
    }
    // [START / STOP] button
    if (inRect(x, y, CTRL_X, 166, CTRL_W + 2, 34)) {
      metroToggle();
      uiDrawControls(cfg, metroRunning, false);
      uiDrawBeatDots(cfg, metroRunning, curBeat, currentPhase(esp_timer_get_time()));
      return;
    }
    // Bottom Beat-Dots bar tap -> open Taktart picker
    if (inRect(x, y, 0, DOTS_Y, SCREEN_W, DOTS_H)) {
      uiScreen = UI_TIMESIG;
      if (cfg.soundOn && !metroRunning) audioTriggerUiClick();
      uiDrawTimeSigOverlay(cfg);
      return;
    }
  } else if (uiScreen == UI_TIMESIG) {
    // Back button
    if (inRect(x, y, 220, 0, 100, 42)) {
      uiScreen = UI_MAIN;
      uiDrawMainAll(cfg, metroRunning, curBeat, currentPhase(esp_timer_get_time()), nowMs);
      return;
    }
    // 2x5 Time Signature tile grid
    for (int row = 0; row < 2; row++) {
      int ry = (row == 0) ? 48 : 136;
      for (int col = 0; col < 5; col++) {
        uint8_t idx = row * 5 + col;
        if (idx >= TIME_SIG_COUNT) continue;
        int tx = 8 + col * 62;
        if (inRect(x, y, tx - 3, ry - 4, 62, 82)) {
          cfg.tsIdx = idx;
          curBeat = 0;
          animResetTrail();
          settingsMarkDirty();
          if (cfg.soundOn && !metroRunning) audioTriggerUiClick();
          uiScreen = UI_MAIN;
          uiDrawMainAll(cfg, metroRunning, curBeat, currentPhase(esp_timer_get_time()), nowMs);
          return;
        }
      }
    }
  } else if (uiScreen == UI_SETTINGS) {
    // Done / Back
    if (inRect(x, y, 220, 0, 100, 36)) {
      uiScreen = UI_MAIN;
      uiDrawMainAll(cfg, metroRunning, curBeat, currentPhase(esp_timer_get_time()), nowMs);
      return;
    }
    // Row 0: Sound kit
    if (inRect(x, y, 6, 36, 308, 32)) {
      cfg.soundKit = (cfg.soundKit + 1) % KIT_COUNT;
      settingsMarkDirty();
      if (cfg.soundOn) audioTriggerBeat(true, cfg.soundKit, cfg.volume);
      uiDrawSettingsOverlay(cfg);
      return;
    }
    // Row 1: Volume
    if (inRect(x, y, 6, 69, 308, 32)) {
      cfg.volume = (cfg.volume + 1) % 3;
      settingsMarkDirty();
      if (cfg.soundOn) audioTriggerBeat(true, cfg.soundKit, cfg.volume);
      uiDrawSettingsOverlay(cfg);
      return;
    }
    // Row 2: Note naming system (C D E H <-> Do Re Mi)
    if (inRect(x, y, 6, 102, 308, 32)) {
      cfg.noteSys = (cfg.noteSys == NOTES_DE) ? NOTES_SOLFEGE : NOTES_DE;
      settingsMarkDirty();
      uiDrawSettingsOverlay(cfg);
      return;
    }
    // Row 3: Conductor guide path
    if (inRect(x, y, 6, 135, 308, 32)) {
      cfg.showGuide = !cfg.showGuide;
      settingsMarkDirty();
      uiDrawSettingsOverlay(cfg);
      return;
    }
    // Row 4: Backlight brightness (cycles 25/50/75/100%, long/5th step toggles RGB LED)
    if (inRect(x, y, 6, 168, 308, 32)) {
      if (cfg.ledFlash && cfg.brightness == 3) {
        cfg.ledFlash = false;
        boardLed(0, 0, 0);
      } else if (!cfg.ledFlash) {
        cfg.ledFlash = true;
        cfg.brightness = 0;
      } else {
        cfg.brightness = (cfg.brightness + 1) % 4;
      }
      boardBlWrite(BRIGHT_VALS[cfg.brightness]);
      settingsMarkDirty();
      uiDrawSettingsOverlay(cfg);
      return;
    }
    // Row 5 Left: Rotate 180 deg
    if (inRect(x, y, 6, 201, 150, 36)) {
      boardFlipToggle();
      uiDrawSettingsOverlay(cfg);
      return;
    }
    // Row 5 Right: Recalibrate Touch
    if (inRect(x, y, 164, 201, 150, 36)) {
      settingsSaveNow();
      boardForceRecalibrate();
      return;
    }
  } else if (uiScreen == UI_TUNER) {
    // Top-left [< METRO]
    if (inRect(x, y, 0, 0, 84, 32)) {
      leaveTuner();
      return;
    }
    // Note-System quick toggle inside Tuner:
    //  - Marshaller mode: tap right Note Card (x=212..316, y=30..88)
    //  - Needle mode: tap top-right [H<>Do] badge inside gauge (x=250..314, y=32..60)
    if ((cfg.tunerView == TUNER_MARSHALLER && inRect(x, y, CTRL_X, 30, CTRL_W, 58)) ||
        (cfg.tunerView == TUNER_NEEDLE && inRect(x, y, 250, 32, 66, 30))) {
      cfg.noteSys = (cfg.noteSys == NOTES_DE) ? NOTES_SOLFEGE : NOTES_DE;
      settingsMarkDirty();
      TunerResult tr = tunerGetResult();
      uiDrawTunerTop(cfg, tunerRefTone);
      uiDrawTunerContent(cfg, tr, tunerRefTone, nowMs);
      return;
    }
    // Top-center [NADEL <>] / [EINWEISER <>] pill OR tapping the center stage toggles view!
    if (inRect(x, y, 85, 0, 144, 32) || inRect(x, y, 4, 32, 312, 166)) {
      cfg.tunerView = (cfg.tunerView == TUNER_NEEDLE) ? TUNER_MARSHALLER : TUNER_NEEDLE;
      settingsMarkDirty();
      TunerResult tr = tunerGetResult();
      uiDrawTunerAll(cfg, tr, tunerRefTone, nowMs);
      return;
    }
    // Top-right [TON A4]
    if (inRect(x, y, 229, 0, 91, 32)) {
      toggleTunerRefTone();
      return;
    }
    // Bottom-right A4 [-] button
    if (inRect(x, y, 162, DOTS_Y, 44, DOTS_H)) {
      if (cfg.a4Hz > A4_MIN) {
        cfg.a4Hz--;
        tunerSetA4(cfg.a4Hz);
        if (tunerRefTone) audioSetRefTone(cfg.a4Hz, cfg.volume);
        settingsMarkDirty();
        TunerResult tr = tunerGetResult();
        uiDrawTunerBottom(cfg, tr, tunerRefTone);
        if (tunerRefTone) uiDrawTunerContent(cfg, tr, tunerRefTone, nowMs);
      }
      return;
    }
    // Bottom-right A4 [+] button
    if (inRect(x, y, 272, DOTS_Y, 48, DOTS_H)) {
      if (cfg.a4Hz < A4_MAX) {
        cfg.a4Hz++;
        tunerSetA4(cfg.a4Hz);
        if (tunerRefTone) audioSetRefTone(cfg.a4Hz, cfg.volume);
        settingsMarkDirty();
        TunerResult tr = tunerGetResult();
        uiDrawTunerBottom(cfg, tr, tunerRefTone);
        if (tunerRefTone) uiDrawTunerContent(cfg, tr, tunerRefTone, nowMs);
      }
      return;
    }
  }
}

static void onTouchUp() {
  bpmHoldDir = 0;
}

// ═══ Serial Console (115200 Baud) ═══════════════════════════════════════════
static void pollSerial() {
  static char line[64];
  static uint8_t len = 0;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c != '\n') {
      if (len < sizeof(line) - 1) line[len++] = c;
      continue;
    }
    line[len] = 0;
    len = 0;
    if (!line[0]) continue;

    char* cmd = strtok(line, " ");
    char* a1  = strtok(nullptr, " ");
    if (!cmd) continue;

    if (!strcmp(cmd, "help")) {
      Serial.println("Metronom CLI: bpm <30-240> | ts <0-9> | start | stop | sound 0|1 | accent 0|1 | mode 0|1 | kit 0|1|2 | tuner | a4 <430-450> | flip | lcd invert|mirror | calibrate | batt");
    } else if (!strcmp(cmd, "tuner")) {
      if (uiScreen == UI_TUNER) leaveTuner(); else enterTuner();
    } else if (!strcmp(cmd, "tview") && a1) {
      cfg.tunerView = atoi(a1) ? TUNER_MARSHALLER : TUNER_NEEDLE;
      settingsMarkDirty();
      if (uiScreen == UI_TUNER) uiDrawTunerAll(cfg, tunerGetResult(), tunerRefTone, millis());
    } else if (!strcmp(cmd, "notes") && a1) {
      cfg.noteSys = atoi(a1) ? NOTES_SOLFEGE : NOTES_DE;
      settingsMarkDirty();
      if (uiScreen == UI_TUNER) uiDrawTunerAll(cfg, tunerGetResult(), tunerRefTone, millis());
    } else if (!strcmp(cmd, "a4") && a1) {
      cfg.a4Hz = constrain(atoi(a1), A4_MIN, A4_MAX);
      tunerSetA4(cfg.a4Hz); settingsMarkDirty();
      if (tunerRefTone) audioSetRefTone(cfg.a4Hz, cfg.volume);
      if (uiScreen == UI_TUNER) uiDrawTunerBottom(cfg, tunerGetResult(), tunerRefTone);
      Serial.printf("a4 = %u Hz\n", cfg.a4Hz);
    } else if (!strcmp(cmd, "bpm") && a1) {
      setBpm(atoi(a1));
      if (uiScreen == UI_MAIN) uiDrawControls(cfg, metroRunning, false);
      Serial.printf("bpm = %u\n", cfg.bpm);
    } else if (!strcmp(cmd, "ts") && a1) {
      cfg.tsIdx = constrain(atoi(a1), 0, TIME_SIG_COUNT - 1);
      curBeat = 0; animResetTrail(); settingsMarkDirty();
      if (uiScreen == UI_MAIN) uiDrawMainAll(cfg, metroRunning, curBeat, currentPhase(esp_timer_get_time()), millis());
      Serial.printf("ts = %s\n", TIME_SIGS[cfg.tsIdx].label);
    } else if (!strcmp(cmd, "start")) {
      if (!metroRunning) metroStart();
      if (uiScreen == UI_MAIN) uiDrawControls(cfg, metroRunning, false);
    } else if (!strcmp(cmd, "stop")) {
      if (metroRunning) metroStop();
      if (uiScreen == UI_MAIN) uiDrawMainAll(cfg, metroRunning, curBeat, 0.f, millis());
    } else if (!strcmp(cmd, "sound") && a1) {
      cfg.soundOn = atoi(a1) != 0;
      audioSetRunning(metroRunning && cfg.soundOn);
      settingsMarkDirty();
      if (uiScreen == UI_MAIN) uiDrawControls(cfg, metroRunning, false);
    } else if (!strcmp(cmd, "accent") && a1) {
      cfg.accentOn = atoi(a1) != 0;
      settingsMarkDirty();
      if (uiScreen == UI_MAIN) uiDrawControls(cfg, metroRunning, false);
    } else if (!strcmp(cmd, "mode") && a1) {
      cfg.viewMode = atoi(a1) ? VIEW_CONDUCTOR : VIEW_DRUMMER;
      animResetTrail(); settingsMarkDirty();
      if (uiScreen == UI_MAIN) uiDrawTopBar(cfg);
    } else if (!strcmp(cmd, "kit") && a1) {
      cfg.soundKit = constrain(atoi(a1), 0, KIT_COUNT - 1);
      settingsMarkDirty();
      if (uiScreen == UI_MAIN) uiDrawTopBar(cfg);
    } else if (!strcmp(cmd, "flip")) {
      boardFlipToggle();
      if (uiScreen == UI_MAIN) uiDrawMainAll(cfg, metroRunning, curBeat, currentPhase(esp_timer_get_time()), millis());
      else if (uiScreen == UI_TIMESIG) uiDrawTimeSigOverlay(cfg);
      else uiDrawSettingsOverlay(cfg);
      Serial.printf("flip = %u\n", bFlip);
    } else if (!strcmp(cmd, "lcd") && a1) {
      Preferences q; q.begin("wsboard", false);
      if (!strcmp(a1, "invert")) { bLcdInv ^= 1; q.putUChar("li", bLcdInv); esp_lcd_panel_invert_color(bPanel, bLcdInv != 0); }
      else if (!strcmp(a1, "mirror")) { bLcdMir ^= 1; q.putUChar("lm", bLcdMir); boardApplyOrient(); }
      q.end();
      if (uiScreen == UI_MAIN) uiDrawMainAll(cfg, metroRunning, curBeat, currentPhase(esp_timer_get_time()), millis());
    } else if (!strcmp(cmd, "calibrate")) {
      settingsSaveNow();
      boardForceRecalibrate();
    } else if (!strcmp(cmd, "batt")) {
      boardBattUpdate();
      Serial.printf("batt present=%d V=%.2f pct=%u%% chg=%d\n", batt.present, batt.volts, batt.pct, batt.charging);
    }
  }
}

// ═══ Setup ══════════════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  setCpuFrequencyMhz(240);
  settingsLoad();
  beatIntUs = 60000000LL / cfg.bpm;

  boardInit();
  audioInit();

  sprStage.setColorDepth(16);
  sprBar.setColorDepth(16);
  bool okStage = sprStage.createSprite(STAGE_W, STAGE_H) != nullptr;
  bool okBar   = sprBar.createSprite(SCREEN_W, 40) != nullptr;
  Serial.printf("[boot] Metronom %s | stage=%d bar=%d | freeHeap=%u\n",
                FW_VERSION, okStage, okBar, (unsigned)ESP.getFreeHeap());

  lastActivityMs = millis();
  uiDrawMainAll(cfg, metroRunning, curBeat, 0.f, millis());
  boardBlWrite(BRIGHT_VALS[cfg.brightness]);
}

// ═══ Main Loop ══════════════════════════════════════════════════════════════
void loop() {
  uint32_t nowMs = millis();
  int64_t  nowUs = esp_timer_get_time();

  // 1. High-precision Metronome Beat Scheduler
  bool beatChanged = false;
  if (metroRunning && nowUs >= nextBeatUs) {
    const TimeSig& ts = TIME_SIGS[cfg.tsIdx];
    curBeat = (curBeat + 1) % ts.num;
    lastBeatUs = nextBeatUs;
    nextBeatUs += beatIntUs;
    if (nowUs - nextBeatUs > beatIntUs * 2) {
      lastBeatUs = nowUs;
      nextBeatUs = nowUs + beatIntUs;
    }
    triggerCurrentBeat(nowUs);
    beatChanged = true;
  }

  // 2. RGB LED Beat Pulse Decay (~115 ms smooth fade)
  if (ledPulseUs > 0) {
    int64_t dtUs = nowUs - ledPulseUs;
    if (dtUs >= 120000LL || !cfg.ledFlash) {
      boardLed(0, 0, 0);
      ledPulseUs = 0;
    } else {
      float k = 1.f - (float)dtUs / 120000.f;
      k = k * k;
      boardLed((uint8_t)(ledR * k), (uint8_t)(ledG * k), (uint8_t)(ledB * k));
    }
  }

  // 3. Physical BOOT button -> Start/Stop (Metronom) or Toggle A4 Tone (Tuner)
  if (boardBootShortPress()) {
    lastActivityMs = nowMs;
    if (screenDimmed) {
      screenDimmed = false;
      boardBlWrite(BRIGHT_VALS[cfg.brightness]);
    } else if (uiScreen == UI_TUNER) {
      toggleTunerRefTone();
    } else {
      metroToggle();
      if (uiScreen == UI_MAIN) {
        uiDrawControls(cfg, metroRunning, false);
        uiDrawBeatDots(cfg, metroRunning, curBeat, currentPhase(nowUs));
      }
    }
  }

  // 4. Touch Events
  TouchEvent ev;
  while (boardTouchQ && xQueueReceive(boardTouchQ, &ev, 0) == pdTRUE) {
    if (ev.type == 1)      onTouchDown(ev.x, ev.y, nowMs);
    else if (ev.type == 3) onTouchUp();
  }

  // 5. Hold-to-repeat on [-] / [+] BPM buttons
  if (bpmHoldDir != 0 && uiScreen == UI_MAIN) {
    uint32_t held = nowMs - bpmHoldStartMs;
    if (held > 360) {
      uint32_t stepInt = (held > 1150) ? 90 : 75;
      int      delta   = (held > 1150) ? (bpmHoldDir * 5) : bpmHoldDir;
      if (nowMs - bpmHoldLastMs >= stepInt) {
        bpmHoldLastMs = nowMs;
        setBpm((int)cfg.bpm + delta);
        uiDrawControls(cfg, metroRunning, false);
      }
    }
  }

  // Clear Tap-Tempo highlight after brief flash
  if (tapFlashDrawn && nowMs > tapFlashUntil) {
    tapFlashDrawn = false;
    if (uiScreen == UI_MAIN) uiDrawControls(cfg, metroRunning, false);
  }

  // 6. Animation / Tuner Rendering
  static uint32_t lastAnimMs = 0;
  if (uiScreen == UI_MAIN) {
    uint32_t frameInterval = metroRunning ? 18 : 66;
    if (beatChanged || (nowMs - lastAnimMs >= frameInterval)) {
      lastAnimMs = nowMs;
      float ph = currentPhase(nowUs);
      animDrawStage(sprStage, cfg, metroRunning, curBeat, ph, nowMs);
      boardPushSprite(sprStage, STAGE_X, STAGE_Y);
      if (metroRunning && (beatChanged || ph < 0.38f)) {
        uiDrawBeatDots(cfg, metroRunning, curBeat, ph);
      }
    }
  } else if (uiScreen == UI_TUNER) {
    uint32_t tInt = (cfg.tunerView == TUNER_MARSHALLER) ? 32 : 45;
    if ((!tunerRefTone || cfg.tunerView == TUNER_MARSHALLER) && (nowMs - lastAnimMs >= tInt)) {
      lastAnimMs = nowMs;
      TunerResult tr = tunerGetResult();
      uiDrawTunerContent(cfg, tr, tunerRefTone, nowMs);
      if (!tunerRefTone) uiDrawTunerBottom(cfg, tr, false);
      if (cfg.ledFlash && !tunerRefTone) {
        if (tr.active) {
          if (tr.inTune)          boardLed(0, 220, 60);   // Emerald green = in tune
          else if (tr.cents < 0)  boardLed(0, 140, 255);  // Cyan/blue = too flat
          else                    boardLed(255, 50, 20);  // Red = too sharp
        } else {
          boardLed(0, 0, 0);
        }
      }
    }
  }

  // 7. Periodic Battery Poll (every 15 s — paused while ADC1 DMA owns Tuner!)
  static uint32_t lastBattMs = 0;
  if (nowMs - lastBattMs >= 15000 && !(uiScreen == UI_TUNER && !tunerRefTone)) {
    lastBattMs = nowMs;
    boardBattUpdate();
    if (uiScreen == UI_MAIN) uiDrawTopBar(cfg);
  }

  // 8. Auto-dim backlight when paused & idle for 90 s (never dims during Tuner or playback)
  bool stayBright = metroRunning || (uiScreen == UI_TUNER);
  if (!stayBright && !screenDimmed && (nowMs - lastActivityMs > 90000)) {
    screenDimmed = true;
    boardBlWrite(36);
  } else if (stayBright && screenDimmed) {
    screenDimmed = false;
    boardBlWrite(BRIGHT_VALS[cfg.brightness]);
  }

  // 9. Debounced NVS Settings Save
  if (cfgDirty && (nowMs - cfgDirtyMs > 2500)) {
    settingsSaveNow();
  }

  // 10. Serial Console
  pollSerial();

  vTaskDelay(1);
}
