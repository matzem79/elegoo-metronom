#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   m_ui.h — Native 320x240 Touch UI for ELEGOO E32R28T Metronome
     • Uses 2 fixed internal-RAM 16-bit sprites (zero fragmentation!):
       - sprStage (204x168 = 68.5 KB): Drummer / Conductor animation stage
       - sprBar   (320x40  = 25.6 KB): Top bar, Bottom beat dots, Right
         control cards & modal overlays (Taktart picker + Settings)
     • Full German UI, crisp icons, large touch hitboxes, hold-to-repeat BPM
   ═══════════════════════════════════════════════════════════════════════════ */

#include "m_config.h"
#include "m_board.h"
#include "m_anim.h"
#include "m_tuner.h"
#include <TFT_eSPI.h>

extern TFT_eSprite sprStage;
extern TFT_eSprite sprBar;

enum UiScreen : uint8_t {
  UI_MAIN = 0,
  UI_TIMESIG = 1,
  UI_SETTINGS = 2,
  UI_TUNER = 3
};

// ─── Small Custom Vector Icons ──────────────────────────────────────────────
static void drawSpeakerIcon(TFT_eSprite& s, int cx, int cy, bool on, uint16_t fg, uint16_t bg) {
  // Speaker cone
  s.fillRect(cx - 7, cy - 3, 4, 6, fg);
  s.fillTriangle(cx - 3, cy - 3, cx - 3, cy + 3, cx + 2, cy - 6, fg);
  s.fillTriangle(cx - 3, cy + 3, cx + 2, cy - 6, cx + 2, cy + 6, fg);
  if (on) {
    s.drawSmoothArc(cx + 2, cy, 6, 5, 235, 305, fg, bg, true);
    s.drawSmoothArc(cx + 2, cy, 9, 8, 240, 300, fg, bg, true);
  } else {
    s.drawWideLine(cx + 4, cy - 4, cx + 10, cy + 4, 1.8f, COL_CORAL, bg);
    s.drawWideLine(cx + 10, cy - 4, cx + 4, cy + 4, 1.8f, COL_CORAL, bg);
  }
}

static void drawGearIcon(TFT_eSprite& s, int cx, int cy, uint16_t fg, uint16_t bg) {
  for (int i = 0; i < 6; i++) {
    float a = i * 1.0472f;
    s.drawWideLine(cx + cosf(a) * 5.f, cy + sinf(a) * 5.f,
                   cx + cosf(a) * 8.f, cy + sinf(a) * 8.f, 2.2f, fg, bg);
  }
  s.fillCircle(cx, cy, 5, fg);
  s.fillCircle(cx, cy, 2, bg);
}

static void drawBatteryWidget(TFT_eSprite& s, int x, int y) {
  // Draws battery icon + % (or USB) right-aligned around x..x+68, centered at y
  if (!batt.present) {
    s.setTextFont(1);
    s.setTextDatum(MR_DATUM);
    s.setTextColor(COL_MUTED, COL_BG);
    s.drawString("USB", x + 62, y);
    return;
  }
  uint16_t fillCol = batt.charging ? COL_BEAT
                   : (batt.pct <= 15 ? COL_CORAL : (batt.pct <= 35 ? COL_ACCENT : COL_GREEN));
  // Battery outline (22x12)
  int bx = x + 38, by = y - 6;
  s.drawRoundRect(bx, by, 21, 12, 2, COL_MUTED);
  s.fillRect(bx + 21, by + 3, 2, 6, COL_MUTED);
  int fw = (int)((17.f * batt.pct) / 100.f + 0.5f);
  if (fw > 0) s.fillRect(bx + 2, by + 2, fw, 8, fillCol);
  if (batt.charging) {
    // Tiny lightning indicator
    s.drawLine(bx + 11, by + 2, bx + 8, by + 6, COL_TEXT);
    s.drawLine(bx + 8, by + 6, bx + 12, by + 6, COL_TEXT);
    s.drawLine(bx + 12, by + 6, bx + 9, by + 10, COL_TEXT);
  }
  char pBuf[8];
  snprintf(pBuf, sizeof pBuf, "%u%%", (unsigned)batt.pct);
  s.setTextFont(1);
  s.setTextDatum(MR_DATUM);
  s.setTextColor(batt.pct <= 15 ? COL_CORAL : COL_TEXT, COL_BG);
  s.drawString(pBuf, bx - 4, y + 1);
}

// ═══ 1. Top Status Bar (0, 0, 320, 28) ══════════════════════════════════════
void uiDrawTopBar(const MetroSettings& cfg) {
  sprBar.fillSprite(COL_BG);

  // Mode toggle pill (x = 4..148, y = 2..25): switches Drummer <-> Dirigent
  bool isDrums = (cfg.viewMode == VIEW_DRUMMER);
  uint16_t pillBg = isDrums ? rgb565(34, 48, 76) : rgb565(46, 38, 74);
  uint16_t pillBd = isDrums ? COL_ACCENT : COL_BEAT;
  sprBar.fillSmoothRoundRect(4, 2, 148, 24, 12, pillBg, COL_BG);
  sprBar.drawRoundRect(4, 2, 148, 24, 12, pillBd);

  // Tiny mode icon on left of pill
  if (isDrums) {
    // Mini drum + sticks
    sprBar.fillCircle(19, 15, 5, COL_CORAL);
    sprBar.drawEllipse(19, 13, 5, 2, COL_ACCENT);
    sprBar.drawLine(14, 7, 20, 13, COL_TEXT);
    sprBar.drawLine(25, 7, 19, 13, COL_TEXT);
  } else {
    // Mini baton with sparkle
    sprBar.drawWideLine(13, 19, 24, 8, 1.8f, COL_TEXT, pillBg);
    sprBar.fillCircle(24, 8, 2, COL_BEAT_HOT);
  }
  sprBar.setTextFont(2);
  sprBar.setTextDatum(ML_DATUM);
  sprBar.setTextColor(COL_TEXT, pillBg);
  sprBar.drawString(isDrums ? "SCHLAGZEUG" : "DIRIGENT", 31, 14);
  // Small swap arrow hint
  sprBar.setTextFont(1);
  sprBar.setTextDatum(MR_DATUM);
  sprBar.setTextColor(pillBd, pillBg);
  sprBar.drawString("<>", 145, 14);

  // Tuner shortcut pill (middle, x = 155..211, y = 2..25)
  sprBar.fillSmoothRoundRect(155, 2, 56, 24, 8, rgb565(20, 48, 56), COL_BG);
  sprBar.drawRoundRect(155, 2, 56, 24, 8, COL_GREEN);
  // Tiny tuning-fork icon at x=163
  sprBar.drawFastVLine(162, 7, 7, COL_GREEN);
  sprBar.drawFastVLine(166, 7, 7, COL_GREEN);
  sprBar.drawFastHLine(162, 14, 5, COL_GREEN);
  sprBar.drawFastVLine(164, 14, 6, COL_GREEN);
  sprBar.setTextFont(1);
  sprBar.setTextDatum(ML_DATUM);
  sprBar.setTextColor(COL_TEXT, rgb565(20, 48, 56));
  sprBar.drawString("TUNER", 172, 14);

  // Battery widget (x = 212..278)
  drawBatteryWidget(sprBar, 212, 14);

  // Settings gear button (x = 284..316, y = 2..25)
  sprBar.fillSmoothRoundRect(284, 2, 32, 24, 7, COL_PANEL_HI, COL_BG);
  sprBar.drawRoundRect(284, 2, 32, 24, 7, COL_BORDER);
  drawGearIcon(sprBar, 300, 14, COL_TEXT, COL_PANEL_HI);

  boardPushSpriteSub(sprBar, 0, TOP_BAR_Y, SCREEN_W, TOP_BAR_H);
}

// ═══ 2. Right Control Column (212, 30, 104, 168) ════════════════════════════
// Drawn as 5 crisp cards using sprBar (each <= 36 px tall!)
void uiDrawControls(const MetroSettings& cfg, bool running, bool tapFlash = false) {
  const TimeSig& ts = TIME_SIGS[cfg.tsIdx];

  // Card 1: BPM Display (y = 30..64, h = 34)
  sprBar.fillSprite(COL_BG);
  sprBar.fillSmoothRoundRect(0, 0, CTRL_W, 34, 8, COL_PANEL, COL_BG);
  sprBar.drawRoundRect(0, 0, CTRL_W, 34, 8, tapFlash ? COL_ACCENT : COL_BORDER);
  char bpmBuf[8];
  snprintf(bpmBuf, sizeof bpmBuf, "%u", (unsigned)cfg.bpm);
  sprBar.setTextFont(4);
  sprBar.setTextDatum(MR_DATUM);
  sprBar.setTextColor(COL_TEXT, COL_PANEL);
  sprBar.drawString(bpmBuf, 72, 18);
  sprBar.setTextFont(1);
  sprBar.setTextDatum(ML_DATUM);
  sprBar.setTextColor(COL_MUTED, COL_PANEL);
  sprBar.drawString("BPM", 76, 21);
  boardPushSpriteSub(sprBar, CTRL_X, 30, CTRL_W, 34);

  // Card 2: [-] and [+] BPM buttons (y = 67..95, h = 28)
  sprBar.fillSprite(COL_BG);
  sprBar.fillSmoothRoundRect(0, 0, 50, 28, 7, COL_PANEL_HI, COL_BG);
  sprBar.drawRoundRect(0, 0, 50, 28, 7, COL_BORDER);
  sprBar.fillRect(18, 13, 14, 3, COL_TEXT);

  sprBar.fillSmoothRoundRect(54, 0, 50, 28, 7, COL_PANEL_HI, COL_BG);
  sprBar.drawRoundRect(54, 0, 50, 28, 7, COL_BORDER);
  sprBar.fillRect(72, 13, 14, 3, COL_TEXT);
  sprBar.fillRect(78, 7, 3, 15, COL_TEXT);
  boardPushSpriteSub(sprBar, CTRL_X, 67, CTRL_W, 28);

  // Card 3: [Taktart e.g. 4/4] and [TAP] (y = 99..129, h = 30)
  sprBar.fillSprite(COL_BG);
  sprBar.fillSmoothRoundRect(0, 0, 52, 30, 7, rgb565(26, 42, 72), COL_BG);
  sprBar.drawRoundRect(0, 0, 52, 30, 7, COL_BEAT);
  sprBar.setTextFont(2);
  sprBar.setTextDatum(MC_DATUM);
  sprBar.setTextColor(COL_BEAT_HOT, rgb565(26, 42, 72));
  sprBar.drawString(ts.label, 26, 15);

  uint16_t tapBg = tapFlash ? COL_ACCENT_DARK : COL_PANEL_HI;
  sprBar.fillSmoothRoundRect(56, 0, 48, 30, 7, tapBg, COL_BG);
  sprBar.drawRoundRect(56, 0, 48, 30, 7, tapFlash ? COL_ACCENT : COL_BORDER);
  sprBar.setTextFont(2);
  sprBar.setTextColor(tapFlash ? COL_ACCENT_HOT : COL_TEXT, tapBg);
  sprBar.drawString("TAP", 80, 15);
  boardPushSpriteSub(sprBar, CTRL_X, 99, CTRL_W, 30);

  // Card 4: [TON] and [1! Akzent] toggles (y = 133..163, h = 30)
  sprBar.fillSprite(COL_BG);
  // Sound button (x = 0..51)
  uint16_t sndBg = cfg.soundOn ? COL_GREEN_DARK : rgb565(56, 24, 30);
  uint16_t sndBd = cfg.soundOn ? COL_GREEN : COL_CORAL;
  sprBar.fillSmoothRoundRect(0, 0, 52, 30, 7, sndBg, COL_BG);
  sprBar.drawRoundRect(0, 0, 52, 30, 7, sndBd);
  drawSpeakerIcon(sprBar, 14, 15, cfg.soundOn, cfg.soundOn ? COL_TEXT : COL_MUTED, sndBg);
  sprBar.setTextFont(1);
  sprBar.setTextDatum(ML_DATUM);
  sprBar.setTextColor(cfg.soundOn ? COL_TEXT : COL_MUTED, sndBg);
  sprBar.drawString(cfg.soundOn ? "TON" : "AUS", 28, 15);

  // Beat-1 Accent button (x = 56..103)
  uint16_t accBg = cfg.accentOn ? COL_ACCENT_DARK : COL_PANEL_DN;
  uint16_t accBd = cfg.accentOn ? COL_ACCENT : COL_BORDER;
  sprBar.fillSmoothRoundRect(56, 0, 48, 30, 7, accBg, COL_BG);
  sprBar.drawRoundRect(56, 0, 48, 30, 7, accBd);
  sprBar.setTextFont(2);
  sprBar.setTextDatum(MC_DATUM);
  sprBar.setTextColor(cfg.accentOn ? COL_ACCENT_HOT : COL_DIM, accBg);
  sprBar.drawString(cfg.accentOn ? "1!" : "1", 80, 15);
  boardPushSpriteSub(sprBar, CTRL_X, 133, CTRL_W, 30);

  // Card 5: Hero [START] / [STOP] button (y = 167..198, h = 31)
  sprBar.fillSprite(COL_BG);
  uint16_t runBg = running ? COL_CORAL_DARK : COL_GREEN_DARK;
  uint16_t runBd = running ? COL_CORAL      : COL_GREEN;
  sprBar.fillSmoothRoundRect(0, 0, CTRL_W, 31, 9, runBg, COL_BG);
  sprBar.drawRoundRect(0, 0, CTRL_W, 31, 9, runBd);
  if (running) {
    sprBar.fillRect(20, 10, 11, 11, COL_TEXT);
    sprBar.setTextFont(2);
    sprBar.setTextDatum(ML_DATUM);
    sprBar.setTextColor(COL_TEXT, runBg);
    sprBar.drawString("STOP", 38, 16);
  } else {
    sprBar.fillTriangle(18, 9, 18, 22, 30, 15, COL_TEXT);
    sprBar.setTextFont(2);
    sprBar.setTextDatum(ML_DATUM);
    sprBar.setTextColor(COL_TEXT, runBg);
    sprBar.drawString("START", 36, 16);
  }
  boardPushSpriteSub(sprBar, CTRL_X, 167, CTRL_W, 31);
}

// ═══ 3. Bottom Visual Beat-Dot Strip (0, 202, 320, 38) ══════════════════════
void uiDrawBeatDots(const MetroSettings& cfg, bool running, uint8_t curBeat, float phase) {
  const TimeSig& ts = TIME_SIGS[cfg.tsIdx];
  sprBar.fillSprite(COL_BG);
  sprBar.fillSmoothRoundRect(4, 0, SCREEN_W - 8, 34, 10, COL_PANEL_DN, COL_BG);
  sprBar.drawRoundRect(4, 0, SCREEN_W - 8, 34, 10, COL_BORDER);

  uint8_t n = ts.num;
  // Determine dot radius & grouping gaps so 1..12 dots all look balanced & legible
  int baseR = (n <= 4) ? 10 : (n <= 6) ? 9 : (n <= 9) ? 7 : 6;
  int extraGap = (ts.groupSize > 0 && n > ts.groupSize) ? ((n >= 12) ? 7 : 10) : 0;
  int numGroups = (ts.groupSize > 0) ? ((n + ts.groupSize - 1) / ts.groupSize) : 1;

  int innerL = 22, innerR = SCREEN_W - 22;
  int availW = innerR - innerL - extraGap * max(0, numGroups - 1);
  float step = (n > 1) ? ((float)availW / (float)(n - 1)) : 0.f;
  int cy = 17;

  float pulse = (running && phase < 0.35f) ? (1.f - phase / 0.35f) : 0.f;

  for (uint8_t i = 0; i < n; i++) {
    int gIdx = (ts.groupSize > 0) ? (i / ts.groupSize) : 0;
    int cx = (n == 1) ? (SCREEN_W / 2) : (int)lroundf(innerL + i * step + gIdx * extraGap);

    bool isBeat1  = (i == 0);
    bool isSec    = (ts.secAccent > 0 && (i + 1) == ts.secAccent);
    bool isActive = running && (i == curBeat);

    if (isActive) {
      uint16_t mainCol = (isBeat1 && cfg.accentOn) ? COL_ACCENT : COL_BEAT;
      uint16_t hotCol  = (isBeat1 && cfg.accentOn) ? COL_ACCENT_HOT : COL_BEAT_HOT;
      int r = baseR + (int)(pulse * 2.5f);
      // Expanding halo ring on beat hit
      if (pulse > 0.1f) {
        uint16_t haloCol = sprBar.alphaBlend((uint8_t)(pulse * 180.f), mainCol, COL_PANEL_DN);
        sprBar.drawCircle(cx, cy, r + 3, haloCol);
      }
      sprBar.fillSmoothCircle(cx, cy, r, mainCol, COL_PANEL_DN);
      sprBar.fillSmoothCircle(cx, cy, max(2, r - 3), hotCol, mainCol);
      if (n <= 9) {
        sprBar.setTextFont(1);
        sprBar.setTextDatum(MC_DATUM);
        sprBar.setTextColor(COL_BG, hotCol);
        char bNum[4]; snprintf(bNum, sizeof bNum, "%u", (unsigned)(i + 1));
        sprBar.drawString(bNum, cx, cy + 1);
      }
    } else {
      // Inactive dot: Beat 1 always has a subtle gold border marker; secondary accent slightly brighter
      uint16_t fillC = COL_PANEL;
      uint16_t rimC  = (isBeat1 && cfg.accentOn) ? COL_ACCENT_DARK
                     : (isSec ? rgb565(56, 110, 130) : COL_BORDER);
      sprBar.fillSmoothCircle(cx, cy, baseR, fillC, COL_PANEL_DN);
      sprBar.drawCircle(cx, cy, baseR, rimC);
      if (isBeat1 && cfg.accentOn) sprBar.drawCircle(cx, cy, baseR - 1, rimC);
      if (n <= 9) {
        sprBar.setTextFont(1);
        sprBar.setTextDatum(MC_DATUM);
        sprBar.setTextColor(isBeat1 ? COL_MUTED : COL_DIM, fillC);
        char bNum[4]; snprintf(bNum, sizeof bNum, "%u", (unsigned)(i + 1));
        sprBar.drawString(bNum, cx, cy + 1);
      }
    }
  }

  boardPushSpriteSub(sprBar, 0, DOTS_Y, SCREEN_W, DOTS_H);
}

// ═══ 4. Full Main Screen Redraw ═════════════════════════════════════════════
void uiDrawMainAll(const MetroSettings& cfg, bool running, uint8_t curBeat, float phase, uint32_t nowMs) {
  boardFill(COL_BG);
  uiDrawTopBar(cfg);
  animDrawStage(sprStage, cfg, running, curBeat, phase, nowMs);
  boardPushSprite(sprStage, STAGE_X, STAGE_Y);
  uiDrawControls(cfg, running, false);
  uiDrawBeatDots(cfg, running, curBeat, phase);
}

// ═══ 5. Taktart Picker Overlay (2 rows x 5 big tiles + header + back) ═══════
void uiDrawTimeSigOverlay(const MetroSettings& cfg) {
  boardFill(COL_BG);

  // Header band (y = 0..38)
  sprBar.fillSprite(COL_BG);
  sprBar.setTextFont(4);
  sprBar.setTextDatum(ML_DATUM);
  sprBar.setTextColor(COL_TEXT, COL_BG);
  sprBar.drawString("Taktart", 12, 20);

  // Close / Back pill (x = 228..312, y = 6..34)
  sprBar.fillSmoothRoundRect(228, 6, 84, 28, 8, COL_PANEL_HI, COL_BG);
  sprBar.drawRoundRect(228, 6, 84, 28, 8, COL_BORDER);
  sprBar.setTextFont(2);
  sprBar.setTextDatum(MC_DATUM);
  sprBar.setTextColor(COL_TEXT, COL_PANEL_HI);
  sprBar.drawString("ZURUECK", 270, 20);
  boardPushSpriteSub(sprBar, 0, 0, SCREEN_W, 40);

  // 2 rows x 5 tiles (each tile: w = 58, h = 76; drawn in 2x 38-px halves via sprBar!)
  // Row 0: y = 48..124, Row 1: y = 136..212
  for (int row = 0; row < 2; row++) {
    int ry = (row == 0) ? 48 : 136;
    for (int half = 0; half < 2; half++) {
      int hy = half * 38;
      sprBar.fillSprite(COL_BG);
      for (int col = 0; col < 5; col++) {
        uint8_t idx = row * 5 + col;
        if (idx >= TIME_SIG_COUNT) continue;
        const TimeSig& ts = TIME_SIGS[idx];
        bool sel = (idx == cfg.tsIdx);
        int tx = 8 + col * 62;
        uint16_t bg = sel ? rgb565(26, 62, 84) : COL_PANEL;
        uint16_t bd = sel ? COL_BEAT : COL_BORDER;

        // Draw full tile shifted by -hy into sprBar (320x38)
        sprBar.fillSmoothRoundRect(tx, -hy, 56, 76, 9, bg, COL_BG);
        sprBar.drawRoundRect(tx, -hy, 56, 76, 9, bd);
        if (sel) sprBar.drawRoundRect(tx + 1, 1 - hy, 54, 74, 8, COL_BEAT);

        sprBar.setTextFont(sprBar.textWidth(ts.label, 4) <= 50 ? 4 : 2);
        sprBar.setTextDatum(MC_DATUM);
        sprBar.setTextColor(sel ? COL_BEAT_HOT : COL_TEXT, bg);
        sprBar.drawString(ts.label, tx + 28, 28 - hy);

        sprBar.setTextFont(1);
        sprBar.setTextColor(sel ? COL_TEXT : COL_MUTED, bg);
        sprBar.drawString(ts.desc, tx + 28, 56 - hy);
      }
      boardPushSpriteSub(sprBar, 0, ry + hy, SCREEN_W, 38);
    }
  }
}

// ═══ 6. Settings Overlay (6 tappable rows) ══════════════════════════════════
// Row 0: Klang (Holzblock / Schlagzeug / Klick)
// Row 1: Lautstaerke (Leise / Mittel / Laut)
// Row 2: LED-Blitz (An / Aus)
// Row 3: Dirigenten-Spur (An / Aus)
// Row 4: Helligkeit (25% / 50% / 75% / 100%)
// Row 5: [Display 180°]  |  [Touch kalibrieren]
void uiDrawSettingsOverlay(const MetroSettings& cfg) {
  boardFill(COL_BG);

  // Header (y = 0..34)
  sprBar.fillSprite(COL_BG);
  sprBar.setTextFont(4);
  sprBar.setTextDatum(ML_DATUM);
  sprBar.setTextColor(COL_TEXT, COL_BG);
  sprBar.drawString("Einstellungen", 12, 18);

  sprBar.fillSmoothRoundRect(228, 4, 84, 26, 8, COL_GREEN_DARK, COL_BG);
  sprBar.drawRoundRect(228, 4, 84, 26, 8, COL_GREEN);
  sprBar.setTextFont(2);
  sprBar.setTextDatum(MC_DATUM);
  sprBar.setTextColor(COL_TEXT, COL_GREEN_DARK);
  sprBar.drawString("FERTIG", 270, 17);
  boardPushSpriteSub(sprBar, 0, 0, SCREEN_W, 34);

  auto drawRow = [&](int idx, const char* label, const char* val, uint16_t valCol) {
    int y = 38 + idx * 33;
    sprBar.fillSprite(COL_BG);
    sprBar.fillSmoothRoundRect(8, 0, 304, 29, 7, COL_PANEL, COL_BG);
    sprBar.drawRoundRect(8, 0, 304, 29, 7, COL_BORDER);

    sprBar.setTextFont(2);
    sprBar.setTextDatum(ML_DATUM);
    sprBar.setTextColor(COL_TEXT, COL_PANEL);
    sprBar.drawString(label, 20, 15);

    sprBar.fillSmoothRoundRect(194, 3, 110, 23, 6, COL_PANEL_HI, COL_PANEL);
    sprBar.drawRoundRect(194, 3, 110, 23, 6, valCol);
    sprBar.setTextDatum(MC_DATUM);
    sprBar.setTextColor(valCol, COL_PANEL_HI);
    sprBar.drawString(val, 249, 15);
    boardPushSpriteSub(sprBar, 0, y, SCREEN_W, 30);
  };

  drawRow(0, "Klang",           KIT_NAMES[cfg.soundKit],          COL_ACCENT_HOT);
  drawRow(1, "Lautstaerke",     VOL_NAMES[cfg.volume],            COL_BEAT_HOT);
  drawRow(2, "Notennamen",      NOTE_SYS_NAMES[cfg.noteSys],      COL_GREEN);
  drawRow(3, "Dirigenten-Spur", cfg.showGuide ? "AN" : "AUS",     cfg.showGuide ? COL_BEAT_HOT : COL_MUTED);
  drawRow(4, "Helligk. / LED",  cfg.ledFlash ? BRIGHT_NAMES[cfg.brightness] : "LED AUS", COL_TEXT);

  // Row 5 (y = 203..235): Two utility buttons
  sprBar.fillSprite(COL_BG);
  sprBar.fillSmoothRoundRect(8, 0, 146, 30, 7, COL_PANEL_HI, COL_BG);
  sprBar.drawRoundRect(8, 0, 146, 30, 7, COL_BORDER);
  sprBar.setTextFont(2);
  sprBar.setTextDatum(MC_DATUM);
  sprBar.setTextColor(COL_TEXT, COL_PANEL_HI);
  sprBar.drawString("Bild 180 drehen", 81, 15);

  sprBar.fillSmoothRoundRect(166, 0, 146, 30, 7, COL_PANEL_HI, COL_BG);
  sprBar.drawRoundRect(166, 0, 146, 30, 7, COL_ACCENT_DARK);
  sprBar.setTextColor(COL_ACCENT_HOT, COL_PANEL_HI);
  sprBar.drawString("Touch kalibrieren", 239, 15);
  boardPushSpriteSub(sprBar, 0, 203, SCREEN_W, 31);
}

// ═══ 7. Chromatic Tuner Screen (MAX9814 on GPIO 35 + A4 Reference Tone) ═════
void uiDrawTunerTop(const MetroSettings& cfg, bool refToneOn) {
  sprBar.fillSprite(COL_BG);

  // Back to Metronom pill (x = 4..82, y = 2..27)
  sprBar.fillSmoothRoundRect(4, 2, 78, 25, 8, COL_PANEL_HI, COL_BG);
  sprBar.drawRoundRect(4, 2, 78, 25, 8, COL_BORDER);
  sprBar.fillTriangle(11, 14, 18, 9, 18, 19, COL_TEXT);
  sprBar.setTextFont(2);
  sprBar.setTextDatum(ML_DATUM);
  sprBar.setTextColor(COL_TEXT, COL_PANEL_HI);
  sprBar.drawString("METRO", 22, 15);

  // Center Mode Toggle Pill: [NADEL <>] <-> [EINWEISER <>] (x = 87..227, w = 140)
  bool isMarsh = (cfg.tunerView == TUNER_MARSHALLER);
  uint16_t mBg = isMarsh ? rgb565(42, 52, 32) : rgb565(24, 44, 68);
  uint16_t mBd = isMarsh ? COL_GREEN          : COL_BEAT;
  sprBar.fillSmoothRoundRect(87, 2, 140, 25, 12, mBg, COL_BG);
  sprBar.drawRoundRect(87, 2, 140, 25, 12, mBd);
  sprBar.setTextFont(2);
  sprBar.setTextDatum(ML_DATUM);
  sprBar.setTextColor(COL_TEXT, mBg);
  sprBar.drawString(isMarsh ? "EINWEISER" : "NADEL", 99, 15);
  sprBar.setTextFont(1);
  sprBar.setTextDatum(MR_DATUM);
  sprBar.setTextColor(mBd, mBg);
  sprBar.drawString("<>", 220, 15);

  // Reference Tone A4 / La4 button (x = 232..316, y = 2..27)
  uint16_t tBg = refToneOn ? COL_ACCENT_DARK : COL_PANEL_HI;
  uint16_t tBd = refToneOn ? COL_ACCENT      : COL_BORDER;
  sprBar.fillSmoothRoundRect(232, 2, 84, 25, 8, tBg, COL_BG);
  sprBar.drawRoundRect(232, 2, 84, 25, 8, tBd);
  drawSpeakerIcon(sprBar, 245, 14, refToneOn, refToneOn ? COL_ACCENT_HOT : COL_MUTED, tBg);
  sprBar.setTextFont(1);
  sprBar.setTextDatum(ML_DATUM);
  sprBar.setTextColor(refToneOn ? COL_ACCENT_HOT : COL_TEXT, tBg);
  sprBar.drawString(cfg.noteSys == NOTES_SOLFEGE ? "TON La4" : "TON A4", 260, 15);

  boardPushSpriteSub(sprBar, 0, 0, SCREEN_W, 30);
}

void uiDrawTunerGauge(const MetroSettings& cfg, const TunerResult& tr, bool refToneOn) {
  // Rendered in 5 crisp horizontal bands (y = 32..197, 33 px each) into sprBar (320x40)
  constexpr int GY0 = 32;
  constexpr int BAND_H = 33;
  constexpr int CX = 160;
  constexpr int CY = 186;  // Pivot of semicircular needle
  constexpr float R_OUT = 132.f;
  constexpr float R_IN  = 118.f;
  constexpr float MAX_ANG = 1.06f; // +/- ~61 deg for +/- 50 cents

  bool hasNote = !refToneOn && tr.active;
  uint16_t stateCol = refToneOn ? COL_ACCENT
                    : !hasNote  ? COL_DIM
                    : tr.inTune ? COL_GREEN
                    : (tr.cents < 0.f ? COL_BEAT : COL_CORAL);

  float needleAng = hasNote ? constrain(tr.cents / 50.f, -1.f, 1.f) * MAX_ANG : 0.f;

  for (int band = 0; band < 5; band++) {
    int by = GY0 + band * BAND_H;
    sprBar.fillSprite(COL_BG);

    // Rounded studio card frame
    sprBar.fillSmoothRoundRect(4, GY0 - by, SCREEN_W - 8, 165, 10, COL_PANEL, COL_BG);
    sprBar.drawRoundRect(4, GY0 - by, SCREEN_W - 8, 165, 10, hasNote && tr.inTune ? COL_GREEN : COL_BORDER);

    // ── Scale Arc Ticks (-50 .. +50 cents, step 5) ──
    for (int c = -50; c <= 50; c += 5) {
      float ang = ((float)c / 50.f) * MAX_ANG;
      float sn = sinf(ang), cs = cosf(ang);
      bool major = (c % 25 == 0);
      bool center = (c == 0);
      float r0 = center ? (R_IN - 6.f) : (major ? (R_IN - 3.f) : (R_IN + 2.f));
      float r1 = R_OUT;
      int x0 = CX + (int)lroundf(sn * r0), y0 = CY - (int)lroundf(cs * r0) - by;
      int x1 = CX + (int)lroundf(sn * r1), y1 = CY - (int)lroundf(cs * r1) - by;
      if ((y0 < -8 && y1 < -8) || (y0 > BAND_H + 8 && y1 > BAND_H + 8)) continue;

      uint16_t tkCol = center ? COL_GREEN
                     : (abs(c) <= 5 ? rgb565(28, 120, 88) : (major ? COL_MUTED : COL_BORDER));
      if (center || major) sprBar.drawWideLine(x0, y0, x1, y1, center ? 2.4f : 1.6f, tkCol, COL_PANEL);
      else                 sprBar.drawLine(x0, y0, x1, y1, tkCol);
    }

    // Center green sweet-spot triangle marker at top
    int triY = (CY - (int)R_OUT - 9) - by;
    if (triY >= -12 && triY <= BAND_H + 6) {
      sprBar.fillTriangle(CX - 5, triY, CX + 5, triY, CX, triY + 6,
                          (hasNote && tr.inTune) ? COL_GREEN : rgb565(36, 130, 96));
    }

    // Scale labels (-50, 0, +50) and flat/sharp hints
    sprBar.setTextFont(1);
    sprBar.setTextDatum(MC_DATUM);
    if (by <= 112 && by + BAND_H >= 80) {
      sprBar.setTextColor(hasNote && tr.cents < -4.f ? COL_BEAT_HOT : COL_DIM, COL_PANEL);
      sprBar.drawString("b  zu tief", 44, 96 - by);
      sprBar.setTextColor(hasNote && tr.cents > 4.f ? COL_CORAL : COL_DIM, COL_PANEL);
      sprBar.drawString("zu hoch  #", 276, 96 - by);
    }

    // ── Animated Needle (drawn when tone locked!) ──
    if (hasNote) {
      float sn = sinf(needleAng), cs = cosf(needleAng);
      float nx0 = CX + sn * 34.f, ny0 = CY - cs * 34.f - by;
      float nx1 = CX + sn * (R_OUT - 3.f), ny1 = CY - cs * (R_OUT - 3.f) - by;
      sprBar.drawWideLine(nx0, ny0, nx1, ny1, 2.8f, stateCol, COL_PANEL);
      int tipY = (int)lroundf(ny1);
      if (tipY >= -6 && tipY <= BAND_H + 6) {
        sprBar.fillCircle((int)lroundf(nx1), tipY, 3, COL_TEXT);
      }
    }

    // Compact Note-System toggle badge (top-right inside gauge card: y=37..55, x=254..310)
    if (by <= 60) {
      int py = 37 - by;
      sprBar.fillSmoothRoundRect(254, py, 56, 18, 6, COL_PANEL_HI, COL_PANEL);
      sprBar.drawRoundRect(254, py, 56, 18, 6, COL_BORDER);
      sprBar.setTextFont(1);
      sprBar.setTextDatum(MC_DATUM);
      sprBar.setTextColor(COL_BEAT_HOT, COL_PANEL_HI);
      sprBar.drawString(cfg.noteSys == NOTES_SOLFEGE ? "Do<>H" : "H<>Do", 282, py + 9);
    }

    // ── Center Note Display & Readouts ──
    if (refToneOn) {
      // Pure Reference Sine Tone active!
      sprBar.setTextFont(4);
      sprBar.setTextDatum(MC_DATUM);
      sprBar.setTextColor(COL_ACCENT_HOT, COL_PANEL);
      sprBar.drawString(cfg.noteSys == NOTES_SOLFEGE ? "La4" : "A4", CX, 122 - by);

      char rBuf[32];
      snprintf(rBuf, sizeof rBuf, "Referenzton  %u Hz", (unsigned)cfg.a4Hz);
      sprBar.setTextFont(2);
      sprBar.setTextColor(COL_TEXT, COL_PANEL);
      sprBar.drawString(rBuf, CX, 156 - by);

      sprBar.setTextFont(1);
      sprBar.setTextColor(COL_MUTED, COL_PANEL);
      sprBar.drawString("Mikrofon pausiert (TON zum Stoppen)", CX, 180 - by);
    } else if (hasNote) {
      // Big Note Name + Octave (properly centered for both "H" and "Sol#")
      const char* nName = noteNameFor(tr.noteIdx, cfg.noteSys);
      int nW = sprBar.textWidth(nName, 4);
      int startX = CX - (nW + 12) / 2;
      sprBar.setTextFont(4);
      sprBar.setTextDatum(ML_DATUM);
      sprBar.setTextColor(stateCol, COL_PANEL);
      sprBar.drawString(nName, startX, 122 - by);

      char octBuf[4];
      snprintf(octBuf, sizeof octBuf, "%d", (int)tr.octave);
      sprBar.setTextFont(2);
      sprBar.setTextDatum(ML_DATUM);
      sprBar.setTextColor(COL_TEXT, COL_PANEL);
      sprBar.drawString(octBuf, startX + nW + 3, 126 - by);

      // Frequency + Cents status pill
      char fBuf[36];
      if (tr.inTune) {
        snprintf(fBuf, sizeof fBuf, "%.1f Hz  |  PERFEKT", tr.freqHz);
      } else {
        snprintf(fBuf, sizeof fBuf, "%.1f Hz  |  %+.0f ct", tr.freqHz, tr.cents);
      }
      sprBar.setTextFont(2);
      sprBar.setTextDatum(MC_DATUM);
      sprBar.setTextColor(tr.inTune ? COL_GREEN : COL_TEXT, COL_PANEL);
      sprBar.drawString(fBuf, CX, 162 - by);
    } else {
      // Idle waiting for MAX9814 input
      sprBar.setTextFont(4);
      sprBar.setTextDatum(MC_DATUM);
      sprBar.setTextColor(COL_DIM, COL_PANEL);
      sprBar.drawString("--", CX, 122 - by);

      sprBar.setTextFont(2);
      sprBar.setTextColor(COL_MUTED, COL_PANEL);
      sprBar.drawString("Warte auf Ton...", CX, 156 - by);

      sprBar.setTextFont(1);
      sprBar.setTextColor(COL_DIM, COL_PANEL);
      sprBar.drawString("MAX9814 an GPIO 35 (3.3V / GND / OUT)", CX, 180 - by);
    }

    boardPushSpriteSub(sprBar, 0, by, SCREEN_W, BAND_H);
  }
}

void uiDrawTunerBottom(const MetroSettings& cfg, const TunerResult& tr, bool refToneOn) {
  sprBar.fillSprite(COL_BG);
  sprBar.fillSmoothRoundRect(4, 0, SCREEN_W - 8, 34, 9, COL_PANEL_DN, COL_BG);
  sprBar.drawRoundRect(4, 0, SCREEN_W - 8, 34, 9, COL_BORDER);

  // Left: Live Mic VU Meter (x = 12..162)
  sprBar.setTextFont(1);
  sprBar.setTextDatum(ML_DATUM);
  sprBar.setTextColor(COL_MUTED, COL_PANEL_DN);
  sprBar.drawString("MIC", 12, 17);

  int barX = 36, barY = 11, barW = 122, barH = 12;
  sprBar.fillRoundRect(barX, barY, barW, barH, 3, COL_BG);
  sprBar.drawRoundRect(barX, barY, barW, barH, 3, COL_BORDER);
  if (!refToneOn) {
    int segs = 16;
    int lit  = (int)lroundf(constrain(tr.level, 0.f, 1.f) * segs);
    for (int i = 0; i < segs; i++) {
      int sx = barX + 3 + i * 7;
      uint16_t sc = (i >= 13) ? COL_CORAL : (i >= 9 ? COL_ACCENT : COL_GREEN);
      sprBar.fillRect(sx, barY + 2, 5, barH - 4, (i < lit) ? sc : rgb565(22, 30, 46));
    }
  } else {
    sprBar.setTextFont(1);
    sprBar.setTextDatum(MC_DATUM);
    sprBar.setTextColor(COL_ACCENT, COL_BG);
    sprBar.drawString("AUSGABE AKTIV", barX + barW / 2, barY + 6);
  }

  // Right: Concert Pitch A4 Calibration ([ - ] 440Hz [ + ], x = 168..312)
  sprBar.fillSmoothRoundRect(168, 4, 30, 26, 6, COL_PANEL_HI, COL_PANEL_DN);
  sprBar.drawRoundRect(168, 4, 30, 26, 6, COL_BORDER);
  sprBar.fillRect(178, 16, 10, 2, COL_TEXT);

  char hzBuf[12];
  snprintf(hzBuf, sizeof hzBuf, "%uHz", (unsigned)cfg.a4Hz);
  sprBar.setTextFont(2);
  sprBar.setTextDatum(MC_DATUM);
  sprBar.setTextColor(COL_TEXT, COL_PANEL_DN);
  sprBar.drawString(hzBuf, 239, 17);

  sprBar.fillSmoothRoundRect(280, 4, 30, 26, 6, COL_PANEL_HI, COL_PANEL_DN);
  sprBar.drawRoundRect(280, 4, 30, 26, 6, COL_BORDER);
  sprBar.fillRect(290, 16, 10, 2, COL_TEXT);
  sprBar.fillRect(294, 12, 2, 10, COL_TEXT);

  boardPushSpriteSub(sprBar, 0, DOTS_Y, SCREEN_W, DOTS_H);
}

void uiDrawTunerMarshallerInfo(const MetroSettings& cfg, const TunerResult& tr, bool refToneOn) {
  // Right info column (CTRL_X=212, CTRL_W=104, y=30..198) drawn as 4 crisp cards via sprBar!
  bool hasNote = !refToneOn && tr.active;
  bool isFlat  = hasNote && !tr.inTune && (tr.cents < -4.f);
  bool isSharp = hasNote && !tr.inTune && (tr.cents > 4.f);
  uint16_t stateCol = refToneOn ? COL_ACCENT_HOT
                    : !hasNote  ? COL_DIM
                    : tr.inTune ? COL_GREEN
                    : (isFlat ? COL_BEAT_HOT : COL_CORAL);

  // Card 1: Big Note Name + Octave (y = 30..86, h = 56 in 2x 28-px halves; tap to toggle H/Do)
  for (int half = 0; half < 2; half++) {
    int hy = half * 28;
    sprBar.fillSprite(COL_BG);
    sprBar.fillSmoothRoundRect(0, -hy, CTRL_W, 56, 9, COL_PANEL, COL_BG);
    sprBar.drawRoundRect(0, -hy, CTRL_W, 56, 9, (hasNote && tr.inTune) ? COL_GREEN : COL_BORDER);

    // Subtle top-right H/Do toggle hint inside note card
    sprBar.setTextFont(1);
    sprBar.setTextDatum(TR_DATUM);
    sprBar.setTextColor(COL_DIM, COL_PANEL);
    sprBar.drawString(cfg.noteSys == NOTES_SOLFEGE ? "Do" : "H", CTRL_W - 6, 4 - hy);

    if (refToneOn) {
      sprBar.setTextFont(4);
      sprBar.setTextDatum(MC_DATUM);
      sprBar.setTextColor(COL_ACCENT_HOT, COL_PANEL);
      sprBar.drawString(cfg.noteSys == NOTES_SOLFEGE ? "La4" : "A4", CTRL_W / 2, 31 - hy);
    } else if (hasNote) {
      const char* nm = noteNameFor(tr.noteIdx, cfg.noteSys);
      uint8_t nFont = (sprBar.textWidth(nm, 4) <= 72) ? 4 : 2;
      int nW = sprBar.textWidth(nm, nFont);
      int startX = (CTRL_W - (nW + 10)) / 2;
      sprBar.setTextFont(nFont);
      sprBar.setTextDatum(ML_DATUM);
      sprBar.setTextColor(stateCol, COL_PANEL);
      sprBar.drawString(nm, startX, 31 - hy);

      char ob[4]; snprintf(ob, sizeof ob, "%d", (int)tr.octave);
      sprBar.setTextFont(2);
      sprBar.setTextDatum(ML_DATUM);
      sprBar.setTextColor(COL_TEXT, COL_PANEL);
      sprBar.drawString(ob, startX + nW + 2, 34 - hy);
    } else {
      sprBar.setTextFont(4);
      sprBar.setTextDatum(MC_DATUM);
      sprBar.setTextColor(COL_DIM, COL_PANEL);
      sprBar.drawString("--", CTRL_W / 2, 30 - hy);
    }
    boardPushSpriteSub(sprBar, CTRL_X, 30 + hy, CTRL_W, 28);
  }

  // Card 2: Status Badge ("ZU TIEF ^" / "PERFEKT!" / "ZU HOCH v") (y = 90..124, h = 34)
  sprBar.fillSprite(COL_BG);
  uint16_t stBg = refToneOn ? COL_ACCENT_DARK
                : !hasNote  ? COL_PANEL_DN
                : tr.inTune ? COL_GREEN_DARK
                : (isFlat ? COL_BEAT_DARK : COL_CORAL_DARK);
  uint16_t stBd = refToneOn ? COL_ACCENT
                : !hasNote  ? COL_BORDER
                : tr.inTune ? COL_GREEN
                : (isFlat ? COL_BEAT : COL_CORAL);
  sprBar.fillSmoothRoundRect(0, 0, CTRL_W, 34, 8, stBg, COL_BG);
  sprBar.drawRoundRect(0, 0, CTRL_W, 34, 8, stBd);
  sprBar.setTextFont(2);
  sprBar.setTextDatum(MC_DATUM);
  sprBar.setTextColor(hasNote || refToneOn ? COL_TEXT : COL_MUTED, stBg);
  const char* stTxt = refToneOn ? (cfg.noteSys == NOTES_SOLFEGE ? "TON La4" : "TON A4")
                    : !hasNote  ? "BEREIT"
                    : tr.inTune ? "RICHTIG!"
                    : (isFlat ? "ZU TIEF" : "ZU HOCH");
  sprBar.drawString(stTxt, CTRL_W / 2, 17);
  boardPushSpriteSub(sprBar, CTRL_X, 90, CTRL_W, 34);

  // Card 3: Frequency in Hz (y = 128..160, h = 32)
  sprBar.fillSprite(COL_BG);
  sprBar.fillSmoothRoundRect(0, 0, CTRL_W, 32, 8, COL_PANEL, COL_BG);
  sprBar.drawRoundRect(0, 0, CTRL_W, 32, 8, COL_BORDER);
  char fBuf[18];
  if (refToneOn)     snprintf(fBuf, sizeof fBuf, "%u.0 Hz", (unsigned)cfg.a4Hz);
  else if (hasNote)  snprintf(fBuf, sizeof fBuf, "%.1f Hz", tr.freqHz);
  else               snprintf(fBuf, sizeof fBuf, "GPIO 35");
  sprBar.setTextFont(2);
  sprBar.setTextDatum(MC_DATUM);
  sprBar.setTextColor(hasNote || refToneOn ? COL_TEXT : COL_DIM, COL_PANEL);
  sprBar.drawString(fBuf, CTRL_W / 2, 16);
  boardPushSpriteSub(sprBar, CTRL_X, 128, CTRL_W, 32);

  // Card 4: Compact Cent Deviation Bar (-50..0..+50) (y = 164..198, h = 34)
  sprBar.fillSprite(COL_BG);
  sprBar.fillSmoothRoundRect(0, 0, CTRL_W, 34, 8, COL_PANEL, COL_BG);
  sprBar.drawRoundRect(0, 0, CTRL_W, 34, 8, COL_BORDER);

  // Horizontal track + green center zone
  int tx = 10, tw = CTRL_W - 20, ty = 11;
  sprBar.fillRoundRect(tx, ty, tw, 6, 3, COL_BG);
  sprBar.fillRect(CTRL_W / 2 - 4, ty - 1, 9, 8, rgb565(20, 110, 80));
  if (hasNote) {
    int dotX = CTRL_W / 2 + (int)lroundf(constrain(tr.cents / 50.f, -1.f, 1.f) * (tw / 2 - 4));
    sprBar.fillSmoothCircle(dotX, ty + 3, 5, stateCol, COL_PANEL);
    sprBar.fillCircle(dotX, ty + 3, 2, COL_TEXT);
  }
  char cBuf[16];
  if (hasNote) snprintf(cBuf, sizeof cBuf, "%+.0f ct", tr.cents);
  else         snprintf(cBuf, sizeof cBuf, "b    0    #");
  sprBar.setTextFont(1);
  sprBar.setTextDatum(MC_DATUM);
  sprBar.setTextColor(hasNote ? stateCol : COL_DIM, COL_PANEL);
  sprBar.drawString(cBuf, CTRL_W / 2, 26);
  boardPushSpriteSub(sprBar, CTRL_X, 164, CTRL_W, 34);
}

void uiDrawTunerContent(const MetroSettings& cfg, const TunerResult& tr, bool refToneOn, uint32_t nowMs) {
  if (cfg.tunerView == TUNER_MARSHALLER) {
    bool hasNote = !refToneOn && tr.active;
    animDrawMarshaller(sprStage, hasNote, tr.inTune, tr.cents, refToneOn, nowMs);
    boardPushSprite(sprStage, STAGE_X, STAGE_Y);
    uiDrawTunerMarshallerInfo(cfg, tr, refToneOn);
  } else {
    uiDrawTunerGauge(cfg, tr, refToneOn);
  }
}

void uiDrawTunerAll(const MetroSettings& cfg, const TunerResult& tr, bool refToneOn, uint32_t nowMs) {
  boardFill(COL_BG);
  uiDrawTunerTop(cfg, refToneOn);
  uiDrawTunerContent(cfg, tr, refToneOn, nowMs);
  uiDrawTunerBottom(cfg, tr, refToneOn);
}
