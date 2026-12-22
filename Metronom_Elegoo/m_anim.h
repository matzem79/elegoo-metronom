#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   m_anim.h — Hero Stage Animations (204x168 native 16-bit RGB565 sprite)
     • Option 1: Drummer (Schlagzeuger) — Beat 1 on left accent drum,
       Beats 2..N on right snare/tom with anticipation/strike/rebound & IK
     • Option 2: Conductor (Dirigent) — Authentic classical conducting
       patterns (Schlagfiguren) for 1/4, 2/4, 2/2, 3/4, 4/4, 5/4, 6/8,
       7/8, 9/8, 12/8 with gravity-ictus curves, 2-bone IK & baton trail
   ═══════════════════════════════════════════════════════════════════════════ */

#include "m_config.h"
#include <TFT_eSPI.h>
#include <math.h>

// ─── 3D Pole-Vector 2-Bone Arm IK (projected to 2D) ─────────────────────────
// Models natural 3D foreshortening + a gravity/outward pole vector so arms
// NEVER flip overhead or twist inside-out when crossing in front of the torso.
static void solveArm3D(float sx, float sy, float wx, float wy, float wz,
                       float l1, float l2, float px, float py, float pz,
                       float& ex, float& ey) {
  float dx = wx - sx, dy = wy - sy, dz = wz;
  float d = sqrtf(dx * dx + dy * dy + dz * dz);
  float minD = fabsf(l1 - l2) + 2.f;
  float maxD = l1 + l2 - 0.8f;
  if (d < minD) d = minD;
  if (d > maxD) {
    float s = maxD / d;
    dx *= s; dy *= s; dz *= s;
    d = maxD;
  }
  float ux = dx / d, uy = dy / d, uz = dz / d;
  // Distance along S->W to the elbow projection point
  float a = (l1 * l1 - l2 * l2 + d * d) / (2.f * d);
  float hSq = l1 * l1 - a * a;
  float h = (hSq > 0.f) ? sqrtf(hSq) : 0.f;

  // Project pole vector perpendicular to S->W
  float dot = px * ux + py * uy + pz * uz;
  float rx = px - dot * ux;
  float ry = py - dot * uy;
  float rz = pz - dot * uz;
  float rlen = sqrtf(rx * rx + ry * ry + rz * rz);
  if (rlen < 0.001f) { rx = 0.f; ry = 1.f; rz = 0.f; rlen = 1.f; }
  rx /= rlen; ry /= rlen; rz /= rlen;

  ex = sx + ux * a + rx * h;
  ey = sy + uy * a + ry * h;
}

static inline float smoothstepf(float e0, float e1, float x) {
  float t = constrain((x - e0) / (e1 - e0), 0.f, 1.f);
  return t * t * (3.f - 2.f * t);
}

static inline float lerpf(float a, float b, float t) {
  return a + (b - a) * t;
}

// ─── Conductor Pattern Data ─────────────────────────────────────────────────
struct Pt2 { float x, y; };

struct ConductShape {
  uint8_t n;
  Pt2 ictus[12]; // Beat strike positions (index 0 = Beat 1)
  Pt2 apex[12];  // Rebound apex between beat i and (i+1)%n
};

static const ConductShape& getConductShape(ConductPattern p) {
  // Coordinates in 204x168 stage. Conductor stands at cx=108 facing the viewer
  // (conductor's right shoulder at x=90, y=84).
  // Classic German Schlagfiguren (dirigierenlernen.de):
  //   • Beat 1 ALWAYS drops straight DOWN from top (x=86, y=26) to the Schlagebene (x=86, y=126)
  //   • "Innen" (conductor's left) = viewer's RIGHT (x > 86)
  //   • "Außen" (conductor's right) = viewer's LEFT (x < 86)
  //   • Last beat (Auftakt) bounces straight UP to (86, 26) to prepare Beat 1!
  static const ConductShape S_1 = {
    1,
    { {86, 126} },
    { {86,  34} }
  };
  static const ConductShape S_2 = {
    2,
    { {86, 126}, {82, 98} },
    { {54,  92}, {86, 34} } // 1 down -> J-bounce out -> 2 in -> straight UP -> straight down to 1
  };
  static const ConductShape S_3 = {
    3,
    { {86, 126}, {36, 114}, {86, 94} },
    { {58,  92}, {62,  82}, {86, 34} } // 1 down -> 2 out -> 3 center -> high UP -> straight down to 1
  };
  static const ConductShape S_4 = {
    4,
    { {86, 126}, {134, 114}, {36, 112}, {86, 94} },
    { {112, 94}, { 86,  86}, {62,  80}, {86, 34} } // 1 down -> 2 in -> 3 wide out -> 4 up -> down to 1
  };
  static const ConductShape S_5 = {
    5,
    { {86, 126}, {112, 118}, {136, 112}, {38, 112}, {86, 94} },
    { {100, 98}, {125,  94}, { 86,  86}, {62,  80}, {86, 34} } // 3+2: 1 down, 2-3 in, 4 out, 5 up
  };
  static const ConductShape S_6 = {
    6,
    { {86, 126}, {112, 118}, {138, 112}, {56, 116}, {34, 104}, {86, 92} },
    { {100, 98}, {126,  94}, { 96,  86}, {44,  90}, {60,  78}, {86, 34} } // 1 down, 2-3 in, 4-5 out, 6 up
  };
  static const ConductShape S_7 = {
    7,
    { {86, 126}, {112, 118}, {138, 112}, {60, 116}, {36, 104}, {58, 92}, {86, 90} },
    { {100, 98}, {126,  94}, { 96,  86}, {48,  92}, {46,  82}, {72, 76}, {86, 34} }
  };
  static const ConductShape S_9 = {
    9, // Subdivided 3-pattern (3 down, 3 out, 3 up)
    { {86, 126}, {82, 118}, {76, 112},  {48, 116}, {34, 108}, {48, 96},  {76, 90}, {86, 82}, {86, 72} },
    { {84, 106}, {79, 102}, {62,  94},  {40,  96}, {40,  88}, {64, 80},  {82, 74}, {86, 64}, {86, 32} }
  };
  static const ConductShape S_12 = {
    12, // Subdivided 4-pattern (3 down, 3 in, 3 out, 3 up)
    { {86, 126}, {94, 120}, {104, 116},
      {118, 116}, {130, 112}, {138, 104},
      { 64, 114}, { 46, 110}, { 36, 102},
      { 72,  92}, { 84,  84}, { 86,  74} },
    { {90, 108}, {99, 104}, {112, 98},
      {125, 100}, {135,  94}, {100, 84},
      { 54,  96}, { 40,  90}, { 54, 80},
      { 78,  76}, { 86,  64}, { 86, 32} }
  };

  switch (p) {
    case PAT_1:  return S_1;
    case PAT_2:  return S_2;
    case PAT_3:  return S_3;
    case PAT_4:  return S_4;
    case PAT_5:  return S_5;
    case PAT_6:  return S_6;
    case PAT_7:  return S_7;
    case PAT_9:  return S_9;
    case PAT_12: return S_12;
  }
  return S_4;
}

// Evaluate baton tip position with authentic gravity-bounce physics:
// brisk parabolic rebound from ictus[i] up to true apex[i], then crisp gravity drop into ictus[j].
static Pt2 evalConductPos(const ConductShape& sh, uint8_t beatIdx, float phase) {
  uint8_t i = beatIdx % sh.n;
  uint8_t j = (i + 1) % sh.n;
  Pt2 p0 = sh.ictus[i];
  Pt2 p1 = sh.apex[i];
  Pt2 p2 = sh.ictus[j];

  if (phase < 0.50f) {
    float k  = phase / 0.50f;
    float ky = 1.f - (1.f - k) * (1.f - k); // fast launch upward, soft float at apex
    float kx = smoothstepf(0.f, 1.f, k);
    return { lerpf(p0.x, p1.x, kx), lerpf(p0.y, p1.y, ky) };
  } else {
    float k  = (phase - 0.50f) / 0.50f;
    float ky = k * k;                       // gravity drop accelerating straight into next ictus!
    float kx = smoothstepf(0.f, 1.f, k);
    return { lerpf(p1.x, p2.x, kx), lerpf(p1.y, p2.y, ky) };
  }
}

// ─── Baton Trail Ring Buffer ────────────────────────────────────────────────
static constexpr int TRAIL_LEN = 22;
struct TrailPt { float x, y; bool accent; bool valid; };
static TrailPt cTrail[TRAIL_LEN] = {};
static int cTrailHead = 0;

void animResetTrail() {
  for (int i = 0; i < TRAIL_LEN; i++) cTrail[i].valid = false;
  cTrailHead = 0;
}

// ─── Shared Stage Background & Corner Info ──────────────────────────────────
static void drawStageFrame(TFT_eSprite& s, const MetroSettings& cfg, bool running,
                           uint8_t curBeat, float phase) {
  const TimeSig& ts = TIME_SIGS[cfg.tsIdx];
  s.fillSprite(COL_BG);
  s.fillSmoothRoundRect(0, 0, STAGE_W, STAGE_H, 10, COL_PANEL, COL_BG);
  s.drawRoundRect(0, 0, STAGE_W, STAGE_H, 10, COL_BORDER);

  // Subtle top spotlight cone
  uint16_t spotCol = s.alphaBlend(22, COL_PANEL_HI, COL_PANEL);
  if (running && phase < 0.28f) {
    float pulse = 1.f - phase / 0.28f;
    uint16_t tint = (curBeat == 0 && cfg.accentOn) ? COL_ACCENT : COL_BEAT;
    spotCol = s.alphaBlend((uint8_t)(pulse * 42.f), tint, COL_PANEL);
  }
  s.fillCircle(STAGE_W / 2, 72, 68, spotCol);

  // Subtle top-left Italian tempo label & top-right beat / switch hint
  s.setTextFont(1);
  s.setTextDatum(TL_DATUM);
  s.setTextColor(COL_MUTED, COL_PANEL);
  s.drawString(tempoItalian(cfg.bpm), 9, 7);

  char bBuf[16];
  if (running) snprintf(bBuf, sizeof bBuf, "%u/%u", (unsigned)(curBeat + 1), (unsigned)ts.num);
  else         snprintf(bBuf, sizeof bBuf, "%s", ts.desc);
  s.setTextDatum(TR_DATUM);
  s.setTextColor((running && curBeat == 0 && cfg.accentOn) ? COL_ACCENT : COL_MUTED, COL_PANEL);
  s.drawString(bBuf, STAGE_W - 9, 7);
}

// ═══════════════════════════════════════════════════════════════════════════
// MODE 1: DRUMMER (Männchen am Schlagzeug)
//   • Beat 1       -> Left Drum (big warm gold/crimson accent drum)
//   • Beats 2..N   -> Right Drum (crisp cyan/silver snare drum)
// ═══════════════════════════════════════════════════════════════════════════
static void drawDrummerStage(TFT_eSprite& s, const MetroSettings& cfg, bool running,
                             uint8_t curBeat, float phase, uint32_t nowMs) {
  const TimeSig& ts = TIME_SIGS[cfg.tsIdx];
  drawStageFrame(s, cfg, running, curBeat, phase);

  // Stage floor
  uint16_t floorCol = rgb565(26, 22, 34);
  s.fillRect(2, 138, STAGE_W - 4, 28, floorCol);
  s.drawFastHLine(2, 138, STAGE_W - 4, COL_BORDER);

  // Determine impact intensities & drum bounce
  bool isOne   = running && (curBeat == 0);
  bool isOther = running && (curBeat > 0);
  float hit1   = (isOne   && phase < 0.34f) ? (1.f - phase / 0.34f) : 0.f;
  float hit2   = (isOther && phase < 0.34f) ? (1.f - phase / 0.34f) : 0.f;
  float bounce1 = hit1 * hit1 * 3.5f;
  float bounce2 = hit2 * hit2 * 3.0f;

  // Center bass drum silhouette (pulses gently on Beat 1!)
  int kickR = 25 + (int)(hit1 * 2.2f);
  s.fillCircle(102, 134, kickR, rgb565(32, 38, 56));
  s.drawCircle(102, 134, kickR, rgb565(100, 116, 145));
  s.fillCircle(102, 134, kickR - 5, rgb565(22, 28, 44));
  s.drawCircle(102, 134, kickR - 5, (hit1 > 0.2f && cfg.accentOn) ? COL_ACCENT : rgb565(64, 78, 102));

  // Compute drummer head bob & torso lean
  float idleWave = sinf((nowMs % 2400) * (6.2832f / 2400.f));
  float leanX = running ? (isOne ? -4.5f * (0.4f + 0.6f * hit1) : 3.5f * (0.4f + 0.6f * hit2))
                        : (idleWave * 1.5f);
  float bobY  = running ? (sinf(phase * 3.14159f) * -3.5f + (hit1 * 2.5f + hit2 * 1.8f))
                        : (idleWave * 1.5f);

  float bodyX = 102.f + leanX * 0.55f;
  float bodyY = 82.f + bobY * 0.35f;
  float headX = 102.f + leanX;
  float headY = 54.f + bobY;

  // Drum throne stem
  s.fillRect(99, 116, 6, 34, rgb565(75, 86, 108));

  // Torso (stylized drummer jacket)
  uint16_t shirtCol = rgb565(56, 78, 128);
  uint16_t shirtHi  = rgb565(82, 112, 172);
  s.fillSmoothRoundRect((int)(bodyX - 15), (int)(bodyY - 6), 30, 38, 9, shirtCol, COL_PANEL);
  s.fillRect((int)(bodyX - 4), (int)(bodyY - 4), 8, 30, shirtHi); // subtle center stripe

  // Neck & Head
  uint16_t skinCol = rgb565(248, 206, 170);
  uint16_t hairCol = rgb565(58, 42, 34);
  s.fillRect((int)(headX - 4), (int)(headY + 11), 8, 8, skinCol);
  s.fillSmoothCircle((int)headX, (int)headY, 13, skinCol, COL_PANEL);

  // Headphones (band + earcups)
  s.drawSmoothArc((int)headX, (int)headY - 1, 15, 13, 105, 255, rgb565(50, 60, 82), COL_PANEL, true);
  uint16_t hpCol = (hit1 > 0.25f && cfg.accentOn) ? COL_ACCENT : (hit2 > 0.25f ? COL_BEAT : COL_BEAT_DARK);
  s.fillSmoothRoundRect((int)(headX - 17), (int)(headY - 5), 5, 11, 2, hpCol, COL_PANEL);
  s.fillSmoothRoundRect((int)(headX + 13), (int)(headY - 5), 5, 11, 2, hpCol, COL_PANEL);

  // Stylized spiky hair tuft
  s.fillCircle((int)(headX - 4), (int)(headY - 10), 5, hairCol);
  s.fillCircle((int)(headX + 3), (int)(headY - 11), 5, hairCol);
  s.fillCircle((int)(headX + 8), (int)(headY - 8), 4, hairCol);

  // Expressive eyes (look toward the active drum!)
  int eyeShift = running ? (isOne ? -2 : 2) : 0;
  s.fillCircle((int)headX - 4 + eyeShift, (int)headY - 1, 2, COL_BG);
  s.fillCircle((int)headX + 4 + eyeShift, (int)headY - 1, 2, COL_BG);
  s.drawPixel((int)headX - 5 + eyeShift, (int)headY - 2, COL_TEXT);
  s.drawPixel((int)headX + 3 + eyeShift, (int)headY - 2, COL_TEXT);

  // Smile (enthusiastic grin on Beat 1!)
  if (hit1 > 0.35f) {
    s.fillCircle((int)headX, (int)headY + 6, 3, rgb565(180, 60, 60));
  } else {
    s.drawFastHLine((int)headX - 3, (int)headY + 5, 7, rgb565(145, 75, 65));
    s.drawPixel((int)headX - 4, (int)headY + 4, rgb565(145, 75, 65));
    s.drawPixel((int)headX + 4, (int)headY + 4, rgb565(145, 75, 65));
  }

  // ── Drum 1 (LEFT — Beat 1 Accent Drum: warm crimson/gold shell) ─────────
  int d1x = 52, d1y = 114 + (int)bounce1;
  uint16_t d1Shell = cfg.accentOn ? rgb565(190, 48, 52) : rgb565(140, 96, 40);
  uint16_t d1Rim   = cfg.accentOn ? COL_ACCENT : COL_TEXT;
  uint16_t d1Head  = (hit1 > 0.05f)
                     ? s.alphaBlend((uint8_t)(hit1 * 230.f), cfg.accentOn ? COL_ACCENT_HOT : COL_BEAT_HOT, rgb565(245, 236, 214))
                     : rgb565(235, 226, 204);
  // Stand legs
  s.drawWideLine(d1x - 16, d1y + 30, d1x - 24, 158, 2.2f, rgb565(120, 134, 158), floorCol);
  s.drawWideLine(d1x + 16, d1y + 30, d1x + 22, 158, 2.2f, rgb565(120, 134, 158), floorCol);
  // Shell body
  s.fillRect(d1x - 26, d1y, 52, 34, d1Shell);
  s.fillEllipse(d1x, d1y + 34, 26, 8, d1Shell);
  s.drawEllipse(d1x, d1y + 34, 26, 8, d1Rim);
  // Chrome tension lugs
  for (int lx : { -20, -7, 7, 20 }) {
    s.drawFastVLine(d1x + lx, d1y + 6, 26, rgb565(220, 226, 235));
    s.fillRect(d1x + lx - 1, d1y + 16, 3, 5, d1Rim);
  }
  // Subtle "1" badge on front shell
  s.setTextFont(2);
  s.setTextDatum(MC_DATUM);
  s.setTextColor(cfg.accentOn ? COL_ACCENT_HOT : COL_TEXT, d1Shell);
  s.drawString("1", d1x, d1y + 20);
  // Top drumhead
  s.fillEllipse(d1x, d1y, 26, 10, d1Rim);
  s.fillEllipse(d1x, d1y, 23, 8, d1Head);

  // ── Drum 2 (RIGHT — Beats 2..N Snare/Tom: sleek cyan/silver shell) ──────
  int d2x = 152, d2y = 116 + (int)bounce2;
  uint16_t d2Shell = rgb565(24, 104, 132);
  uint16_t d2Rim   = COL_BEAT;
  uint16_t d2Head  = (hit2 > 0.05f)
                     ? s.alphaBlend((uint8_t)(hit2 * 230.f), COL_BEAT_HOT, rgb565(225, 240, 248))
                     : rgb565(215, 230, 240);
  // Snare tripod stand
  s.drawWideLine(d2x, d2y + 26, d2x, 150, 3.0f, rgb565(130, 144, 168), floorCol);
  s.drawWideLine(d2x, 148, d2x - 16, 159, 2.2f, rgb565(120, 134, 158), floorCol);
  s.drawWideLine(d2x, 148, d2x + 16, 159, 2.2f, rgb565(120, 134, 158), floorCol);
  // Shell body
  s.fillRect(d2x - 23, d2y, 46, 24, d2Shell);
  s.fillEllipse(d2x, d2y + 24, 23, 7, d2Shell);
  s.drawEllipse(d2x, d2y + 24, 23, 7, d2Rim);
  for (int lx : { -17, -6, 6, 17 }) {
    s.drawFastVLine(d2x + lx, d2y + 5, 18, rgb565(210, 224, 236));
  }
  // Top drumhead
  s.fillEllipse(d2x, d2y, 23, 9, d2Rim);
  s.fillEllipse(d2x, d2y, 20, 7, d2Head);

  // ── Impact Shockwaves & Sparks ──────────────────────────────────────────
  if (hit1 > 0.08f) {
    float p = 1.f - hit1; // 0..1 expanding
    uint16_t ringCol = cfg.accentOn ? COL_ACCENT : COL_BEAT;
    s.drawEllipse(d1x, d1y, 12 + (int)(p * 24), 4 + (int)(p * 10), ringCol);
    for (int k = 0; k < 5; k++) {
      float a = -2.6f + k * 0.52f;
      float r0 = 12.f + p * 12.f, r1 = r0 + 7.f * hit1;
      s.drawLine((int)(d1x + cosf(a) * r0), (int)(d1y - 4 + sinf(a) * r0),
                 (int)(d1x + cosf(a) * r1), (int)(d1y - 4 + sinf(a) * r1), COL_ACCENT_HOT);
    }
  }
  if (hit2 > 0.08f) {
    float p = 1.f - hit2;
    s.drawEllipse(d2x, d2y, 10 + (int)(p * 20), 4 + (int)(p * 8), COL_BEAT);
    for (int k = 0; k < 4; k++) {
      float a = -2.4f + k * 0.56f;
      float r0 = 10.f + p * 10.f, r1 = r0 + 6.f * hit2;
      s.drawLine((int)(d2x + cosf(a) * r0), (int)(d2y - 4 + sinf(a) * r0),
                 (int)(d2x + cosf(a) * r1), (int)(d2y - 4 + sinf(a) * r1), COL_BEAT_HOT);
    }
  }

  // ── Drumstick Kinematics (Anticipation -> Strike -> Rebound) ────────────
  uint8_t nextBeat = (curBeat + 1) % ts.num;

  // Left stick tip (strikes Drum 1 on Beat 1)
  float lTipX = 56.f, lTipY = 86.f + idleWave * 2.f;
  if (running) {
    if (curBeat == 0 && phase < 0.36f) {
      // Strike & elastic rebound off Drum 1
      float r = smoothstepf(0.f, 0.36f, phase);
      lTipX = lerpf(54.f, 60.f, r);
      lTipY = lerpf((float)d1y - 1.f, 84.f, powf(r, 0.65f));
    } else if (nextBeat == 0 && phase >= 0.45f) {
      // Dramatic anticipation lift then snap down onto Drum 1!
      if (phase < 0.84f) {
        float u = smoothstepf(0.45f, 0.84f, phase);
        lTipX = lerpf(60.f, 44.f, u);
        lTipY = lerpf(84.f, 52.f, u);
      } else {
        float u = (phase - 0.84f) / 0.16f;
        u = u * u; // accelerating strike!
        lTipX = lerpf(44.f, 54.f, u);
        lTipY = lerpf(52.f, (float)d1y - 1.f, u);
      }
    } else {
      // Ready hover above Drum 1
      lTipX = 60.f;
      lTipY = 84.f + sinf(phase * 3.14159f) * -3.f;
    }
  }

  // Right stick tip (strikes Drum 2 on Beats 2..N)
  float rTipX = 148.f, rTipY = 86.f - idleWave * 2.f;
  if (running) {
    if (curBeat > 0 && phase < 0.34f) {
      // Strike & crisp rebound off Drum 2
      float r = smoothstepf(0.f, 0.34f, phase);
      rTipX = lerpf(150.f, 144.f, r);
      rTipY = lerpf((float)d2y - 1.f, 86.f, powf(r, 0.65f));
    } else if (nextBeat > 0 && phase >= 0.48f) {
      // Lift then snap down onto Drum 2!
      if (phase < 0.85f) {
        float u = smoothstepf(0.48f, 0.85f, phase);
        rTipX = lerpf(144.f, 158.f, u);
        rTipY = lerpf(86.f, 60.f, u);
      } else {
        float u = (phase - 0.85f) / 0.15f;
        u = u * u;
        rTipX = lerpf(158.f, 150.f, u);
        rTipY = lerpf(60.f, (float)d2y - 1.f, u);
      }
    } else {
      rTipX = 144.f;
      rTipY = 86.f + sinf(phase * 3.14159f) * -3.f;
    }
  }

  // Compute wrist positions back from stick tips (drumstick length ~28 px)
  float lShX = bodyX - 14.f, lShY = bodyY + 1.f;
  float rShX = bodyX + 14.f, rShY = bodyY + 1.f;

  float lWrX = lerpf(lShX - 4.f, lTipX, 0.42f) + 8.f;
  float lWrY = lerpf(lShY + 18.f, lTipY, 0.48f);
  float rWrX = lerpf(rShX + 4.f, rTipX, 0.42f) - 8.f;
  float rWrY = lerpf(rShY + 18.f, rTipY, 0.48f);

  float lElX, lElY, rElX, rElY;
  solveArm3D(lShX, lShY, lWrX, lWrY, 10.f, 18.f, 18.f, -0.75f, 0.65f, -0.10f, lElX, lElY);
  solveArm3D(rShX, rShY, rWrX, rWrY, 10.f, 18.f, 18.f,  0.75f, 0.65f, -0.10f, rElX, rElY);

  // Draw Left Arm + Stick
  s.drawWideLine(lShX, lShY, lElX, lElY, 5.2f, shirtHi, COL_PANEL);
  s.drawWideLine(lElX, lElY, lWrX, lWrY, 4.4f, skinCol, COL_PANEL);
  s.drawWideLine(lWrX + 3.f, lWrY + 2.f, lTipX, lTipY, 2.4f, rgb565(228, 186, 122), COL_PANEL);
  s.fillCircle((int)lTipX, (int)lTipY, 2, COL_TEXT);
  s.fillCircle((int)lWrX, (int)lWrY, 3, skinCol);

  // Draw Right Arm + Stick
  s.drawWideLine(rShX, rShY, rElX, rElY, 5.2f, shirtHi, COL_PANEL);
  s.drawWideLine(rElX, rElY, rWrX, rWrY, 4.4f, skinCol, COL_PANEL);
  s.drawWideLine(rWrX - 3.f, rWrY + 2.f, rTipX, rTipY, 2.4f, rgb565(228, 186, 122), COL_PANEL);
  s.fillCircle((int)rTipX, (int)rTipY, 2, COL_TEXT);
  s.fillCircle((int)rWrX, (int)rWrY, 3, skinCol);
}

// ═══════════════════════════════════════════════════════════════════════════
// MODE 2: CONDUCTOR (Männchen als Dirigent)
//   • Authentic classical conducting patterns (Schlagfiguren) for every Taktart
//   • Beat 1 ALWAYS straight down from top to bottom (von oben nach unten!)
//   • 2-bone IK right arm + glowing baton trail + optional faint guide curve
// ═══════════════════════════════════════════════════════════════════════════
static void drawConductorStage(TFT_eSprite& s, const MetroSettings& cfg, bool running,
                               uint8_t curBeat, float phase, uint32_t nowMs) {
  const TimeSig& ts = TIME_SIGS[cfg.tsIdx];
  const ConductShape& sh = getConductShape(ts.pattern);
  drawStageFrame(s, cfg, running, curBeat, phase);

  // ── Optional Faint Guide Curve (Dirigenten-Spur) ────────────────────────
  if (cfg.showGuide) {
    uint16_t guideCol = rgb565(42, 58, 88);
    uint16_t guide1   = rgb565(88, 72, 34);
    for (uint8_t b = 0; b < sh.n; b++) {
      uint16_t segCol = (b == sh.n - 1) ? guide1 : guideCol; // Prep into Beat 1 highlighted subtly
      Pt2 prev = evalConductPos(sh, b, 0.f);
      for (int st = 1; st <= 10; st++) {
        Pt2 pt = evalConductPos(sh, b, st / 10.f);
        if ((st & 1) == 0) s.drawLine((int)prev.x, (int)prev.y, (int)pt.x, (int)pt.y, segCol);
        prev = pt;
      }
    }
    // Small numbered Ictus target markers (show up to 6 cleanly; for 7/9/12 show key beats)
    for (uint8_t b = 0; b < sh.n; b++) {
      bool showNum = (sh.n <= 6) || (b == 0) || (ts.secAccent && (b + 1 == ts.secAccent));
      int ix = (int)sh.ictus[b].x, iy = (int)sh.ictus[b].y;
      bool isCur = running && (curBeat == b) && (phase < 0.35f);
      uint16_t mkCol = (b == 0) ? (isCur ? COL_ACCENT : rgb565(120, 92, 36))
                                : (isCur ? COL_BEAT   : rgb565(58, 78, 110));
      s.fillCircle(ix, iy, isCur ? 4 : 2, mkCol);
      if (showNum) {
        s.setTextFont(1);
        s.setTextDatum(MC_DATUM);
        s.setTextColor(isCur ? COL_TEXT : COL_DIM, COL_PANEL);
        char nb[4]; snprintf(nb, sizeof nb, "%u", (unsigned)(b + 1));
        s.drawString(nb, ix, iy + ((b == 0) ? 10 : -9));
      }
    }
  }

  // ── Compute Current Baton Tip Position ──────────────────────────────────
  float idleWave = sinf((nowMs % 2800) * (6.2832f / 2800.f));
  Pt2 tip;
  if (running) {
    tip = evalConductPos(sh, curBeat, phase);
    cTrail[cTrailHead] = { tip.x, tip.y, (curBeat == 0 && cfg.accentOn), true };
    cTrailHead = (cTrailHead + 1) % TRAIL_LEN;
  } else {
    // Poised conductor ready position (baton raised gracefully at top-center)
    tip = { 86.f + idleWave * 3.f, 44.f + cosf((nowMs % 2800) * (6.2832f / 2800.f)) * 2.5f };
  }

  // ── Conductor Figure (Maestro in Tuxedo / Frack) ────────────────────────
  float cx = 108.f;
  float headBob = (running && curBeat == 0 && phase < 0.30f) ? (1.f - phase / 0.30f) * 3.f : 0.f;
  float torsoLean = running ? constrain((tip.x - 86.f) * 0.035f, -3.f, 3.f) : 0.f;
  float hx = cx + torsoLean * 1.0f;
  float hy = 56.f + headBob;

  // Shoulders & Tuxedo Torso
  uint16_t tuxCol   = rgb565(22, 26, 38);
  uint16_t tuxArmHi = rgb565(40, 48, 68);
  uint16_t tuxFore  = rgb565(52, 62, 86);
  uint16_t tuxLapel = rgb565(46, 54, 74);
  uint16_t skinCol  = rgb565(246, 206, 174);
  s.fillSmoothRoundRect((int)(cx + torsoLean - 18), 75, 36, 74, 12, tuxCol, COL_PANEL);
  // Crisp white shirt V-front
  s.fillTriangle((int)(cx + torsoLean - 7), 77, (int)(cx + torsoLean + 7), 77,
                 (int)(cx + torsoLean), 103, COL_TEXT);
  // Lapels
  s.drawLine((int)(cx + torsoLean - 8), 77, (int)(cx + torsoLean - 1), 105, tuxLapel);
  s.drawLine((int)(cx + torsoLean + 8), 77, (int)(cx + torsoLean + 1), 105, tuxLapel);
  // White Maestro Bowtie (Fliege!)
  int bx = (int)(cx + torsoLean), by = 79;
  s.fillTriangle(bx - 6, by - 3, bx - 6, by + 3, bx, by, COL_TEXT);
  s.fillTriangle(bx + 6, by - 3, bx + 6, by + 3, bx, by, COL_TEXT);
  s.fillCircle(bx, by, 1, COL_ACCENT);

  // Neck & Head
  s.fillRect((int)hx - 4, (int)hy + 11, 8, 8, skinCol);
  s.fillSmoothCircle((int)hx, (int)hy, 12, skinCol, COL_PANEL);
  // Silver-grey Maestro hair (side tufts + combed top)
  uint16_t hairCol = rgb565(188, 198, 214);
  s.fillCircle((int)hx - 10, (int)hy - 3, 5, hairCol);
  s.fillCircle((int)hx + 10, (int)hy - 3, 5, hairCol);
  s.fillSmoothRoundRect((int)hx - 11, (int)hy - 13, 22, 7, 3, hairCol, COL_PANEL);
  // Eyes tracking baton tip subtly
  int lookX = constrain((int)((tip.x - hx) / 28.f), -2, 2);
  int lookY = constrain((int)((tip.y - hy) / 36.f), -1, 2);
  s.fillCircle((int)hx - 4 + lookX, (int)hy - 1 + lookY, 1, COL_BG);
  s.fillCircle((int)hx + 4 + lookX, (int)hy - 1 + lookY, 1, COL_BG);
  // Gentle maestro smile
  s.drawFastHLine((int)hx - 3, (int)hy + 5, 7, rgb565(150, 90, 80));

  // Left arm (viewer's right — relaxed expressive phrasing hand)
  float lShX = cx + torsoLean + 16.f, lShY = 84.f;
  float lLift = running ? (sinf(phase * 3.14159f) * 5.f + (curBeat == 0 ? 6.f : 0.f)) : idleWave * 2.f;
  float lHandX = lShX + 12.f + (curBeat == 0 ? 2.f : 0.f);
  float lHandY = 112.f - lLift;
  float lElX, lElY;
  solveArm3D(lShX, lShY, lHandX, lHandY, 12.f, 22.f, 21.f, 0.70f, 0.70f, -0.15f, lElX, lElY);
  s.drawWideLine(lShX, lShY, lElX, lElY, 5.4f, tuxArmHi, COL_PANEL);
  s.drawWideLine(lElX, lElY, lHandX, lHandY, 4.6f, tuxFore, COL_PANEL);
  s.fillCircle((int)lHandX, (int)lHandY, 3, skinCol);

  // Subtle Music Stand (Notenpult) at bottom foreground
  s.fillSmoothRoundRect(74, 146, 68, 20, 3, rgb565(34, 42, 60), COL_PANEL);
  s.fillRect(79, 149, 27, 14, rgb565(220, 224, 232)); // left sheet page
  s.fillRect(110, 149, 27, 14, rgb565(228, 232, 240)); // right sheet page
  for (int ly = 152; ly <= 160; ly += 3) {
    s.drawFastHLine(82, ly, 21, rgb565(140, 148, 165));
    s.drawFastHLine(113, ly, 21, rgb565(140, 148, 165));
  }

  // ── Glowing Baton Trail (drawn behind baton, in front of body!) ─────────
  if (running) {
    for (int k = 1; k < TRAIL_LEN; k++) {
      int idxA = (cTrailHead + k - 1) % TRAIL_LEN;
      int idxB = (cTrailHead + k) % TRAIL_LEN;
      if (!cTrail[idxA].valid || !cTrail[idxB].valid) continue;
      // Skip large jumps (e.g. mode switch)
      float ddx = cTrail[idxB].x - cTrail[idxA].x, ddy = cTrail[idxB].y - cTrail[idxA].y;
      if (ddx * ddx + ddy * ddy > 1600.f) continue;
      float frac = (float)k / (float)TRAIL_LEN; // 0 = oldest, 1 = newest
      uint16_t baseCol = cTrail[idxB].accent ? COL_ACCENT : COL_BEAT;
      uint16_t segCol  = s.alphaBlend((uint8_t)(frac * frac * 220.f), baseCol, COL_PANEL);
      float wd = 1.0f + frac * 2.0f;
      s.drawWideLine(cTrail[idxA].x, cTrail[idxA].y, cTrail[idxB].x, cTrail[idxB].y, wd, segCol, COL_PANEL);
    }
  }

  // ── Right Arm (Natural 3D Pole-Vector IK) + Taktstock (Baton) ───────────
  // Natural conducting grip: baton extends gently upward/along the stroke from
  // the hand (never spinning radially around the shoulder), while the elbow
  // stays comfortably below & outward from the shoulder with 3D foreshortening.
  float rShX = cx + torsoLean - 16.f, rShY = 84.f;

  // Smooth, branchless baton vector (hand -> tip): leans gently with lateral stroke
  // and points naturally upward/forward (never flips upside down or jumps!)
  float centerBias = 1.f - constrain(fabsf(tip.x - 86.f) / 45.f, 0.f, 1.f);
  float bDx = constrain((tip.x - 86.f) * 0.28f, -15.f, 15.f) + 5.f * centerBias;
  float bDy = constrain(-14.f + (tip.y - 96.f) * 0.13f, -21.f, -8.f);
  float bLen = sqrtf(bDx * bDx + bDy * bDy);
  if (bLen > 22.f) {
    bDx *= 22.f / bLen; bDy *= 22.f / bLen;
  }
  float rWrX = tip.x - bDx;
  float rWrY = tip.y - bDy;

  // Hand depth in front of torso (foreshortens smoothly when crossing center chest)
  float dist2D = hypotf(rWrX - rShX, rWrY - rShY);
  float rWrZ = constrain(22.f - dist2D * 0.32f, 6.f, 22.f);

  float rElX, rElY;
  // Pole vector (-0.68, +0.72, -0.12): elbow ALWAYS hangs naturally down & slightly outward!
  solveArm3D(rShX, rShY, rWrX, rWrY, rWrZ, 28.f, 28.f, -0.68f, 0.72f, -0.12f, rElX, rElY);

  // Upper sleeve, elbow joint, slightly brighter foreground forearm & crisp white cuff
  s.drawWideLine(rShX, rShY, rElX, rElY, 5.6f, tuxArmHi, COL_PANEL);
  s.fillCircle((int)rElX, (int)rElY, 3, tuxArmHi);
  s.drawWideLine(rElX, rElY, rWrX, rWrY, 4.8f, tuxFore, COL_PANEL);
  // Crisp white shirt cuff just before wrist
  float cuffX = lerpf(rElX, rWrX, 0.86f), cuffY = lerpf(rElY, rWrY, 0.86f);
  s.drawWideLine(cuffX, cuffY, rWrX, rWrY, 4.6f, COL_TEXT, COL_PANEL);
  s.fillCircle((int)rWrX, (int)rWrY, 3, skinCol);

  // Crisp White Taktstock (Baton) with cork handle & glowing tip
  s.drawWideLine(rWrX, rWrY, tip.x, tip.y, 2.0f, COL_TEXT, COL_PANEL);
  float gX = lerpf(rWrX, tip.x, 0.22f), gY = lerpf(rWrY, tip.y, 0.22f);
  s.drawWideLine(rWrX, rWrY, gX, gY, 3.0f, rgb565(204, 152, 92), COL_PANEL);

  // Glowing Baton Tip + Ictus Flash on the exact Beat!
  bool beatOneGlow = running && (curBeat == 0) && cfg.accentOn;
  uint16_t tipCol = beatOneGlow ? COL_ACCENT_HOT : COL_BEAT_HOT;
  if (running && phase < 0.28f) {
    float flash = 1.f - phase / 0.28f;
    uint16_t haloCol = beatOneGlow ? COL_ACCENT : COL_BEAT;
    s.drawCircle((int)tip.x, (int)tip.y, 5 + (int)((1.f - flash) * 11.f), haloCol);
    s.fillCircle((int)tip.x, (int)tip.y, 4, tipCol);
  } else {
    s.fillCircle((int)tip.x, (int)tip.y, 3, tipCol);
  }
}

void animDrawStage(TFT_eSprite& s, const MetroSettings& cfg, bool running,
                   uint8_t curBeat, float phase, uint32_t nowMs) {
  if (cfg.viewMode == VIEW_DRUMMER) {
    drawDrummerStage(s, cfg, running, curBeat, phase, nowMs);
  } else {
    drawConductorStage(s, cfg, running, curBeat, phase, nowMs);
  }
}

// ═══════════════════════════════════════════════════════════════════════════
// TUNER MODE 2: AIRCRAFT MARSHALLER (Flugzeug-Einweiser mit Leuchtstäben)
//   • Zu tief (flat, cents < -4)  -> winkt mit beiden Stäben nach OBEN (hoch!)
//   • Zu hoch (sharp, cents > +4) -> drückt mit beiden Stäben nach UNTEN (runter!)
//   • Richtig (|cents| <= 4)      -> ikonisches Überkopf-X ("STOP / PERFEKT!")
//   • Idle / Referenzton          -> steht bereit mit Leuchtstäben an der Hüfte
// ═══════════════════════════════════════════════════════════════════════════
static void drawChevronUp(TFT_eSprite& s, int cx, int cy, int w, uint16_t col) {
  s.drawWideLine(cx - w, cy + w / 2, cx, cy - w / 2, 2.2f, col, COL_PANEL);
  s.drawWideLine(cx, cy - w / 2, cx + w, cy + w / 2, 2.2f, col, COL_PANEL);
}

static void drawChevronDown(TFT_eSprite& s, int cx, int cy, int w, uint16_t col) {
  s.drawWideLine(cx - w, cy - w / 2, cx, cy + w / 2, 2.2f, col, COL_PANEL);
  s.drawWideLine(cx, cy + w / 2, cx + w, cy - w / 2, 2.2f, col, COL_PANEL);
}

void animDrawMarshaller(TFT_eSprite& s, bool hasNote, bool inTune, float cents,
                        bool refToneOn, uint32_t nowMs) {
  s.fillSprite(COL_BG);
  uint16_t borderCol = (hasNote && inTune) ? COL_GREEN
                     : (refToneOn ? COL_ACCENT : COL_BORDER);
  s.fillSmoothRoundRect(0, 0, STAGE_W, STAGE_H, 10, COL_PANEL, COL_BG);
  s.drawRoundRect(0, 0, STAGE_W, STAGE_H, 10, borderCol);

  // Subtle tarmac / runway floor at bottom
  uint16_t tarmacCol = rgb565(24, 30, 44);
  s.fillRect(2, 144, STAGE_W - 4, 22, tarmacCol);
  s.drawFastHLine(2, 144, STAGE_W - 4, COL_BORDER);
  // Dashed runway center guide stripes
  for (int rx = 18; rx < STAGE_W - 18; rx += 28) {
    s.fillRect(rx, 154, 14, 3, rgb565(64, 76, 98));
  }

  // Ambient spotlight glow behind character
  bool isFlat  = hasNote && !inTune && (cents < -4.f);
  bool isSharp = hasNote && !inTune && (cents > 4.f);
  uint16_t glowCol = s.alphaBlend(22, COL_PANEL_HI, COL_PANEL);
  if (hasNote && inTune) glowCol = s.alphaBlend(44, COL_GREEN, COL_PANEL);
  else if (isFlat)       glowCol = s.alphaBlend(32, COL_BEAT, COL_PANEL);
  else if (isSharp)      glowCol = s.alphaBlend(32, COL_CORAL, COL_PANEL);
  else if (refToneOn)    glowCol = s.alphaBlend(34, COL_ACCENT, COL_PANEL);
  s.fillCircle(102, 86, 60, glowCol);

  // Corner hint
  s.setTextFont(1);
  s.setTextDatum(TL_DATUM);
  s.setTextColor(COL_DIM, COL_PANEL);
  s.drawString("EINWEISER", 9, 7);

  // Animation phase timers
  float idleSway = sinf((nowMs % 2400) * (6.2832f / 2400.f));
  float sev = hasNote ? constrain((fabsf(cents) - 4.f) / 38.f, 0.25f, 1.f) : 0.f;
  // Faster gesture when further off pitch
  uint32_t periodMs = (uint32_t)lerpf(740.f, 430.f, sev);
  float gestPh = (float)(nowMs % periodMs) / (float)periodMs; // 0..1
  float gestWave = 0.5f - 0.5f * cosf(gestPh * 6.2832f);      // 0..1..0 smooth

  // Directional floating chevrons (▲ for too flat -> tune UP, ▼ for too sharp -> tune DOWN)
  if (isFlat) {
    int shift = (int)(gestPh * 26.f);
    for (int k = 0; k < 2; k++) {
      int cy = 112 - ((shift + k * 14) % 28);
      uint8_t a = (uint8_t)constrain((1.f - fabsf((float)cy - 98.f) / 18.f) * 235.f, 40.f, 235.f);
      uint16_t ac = s.alphaBlend(a, COL_BEAT_HOT, COL_PANEL);
      drawChevronUp(s, 22, cy, 8, ac);
      drawChevronUp(s, STAGE_W - 22, cy, 8, ac);
    }
  } else if (isSharp) {
    int shift = (int)(gestPh * 26.f);
    for (int k = 0; k < 2; k++) {
      int cy = 84 + ((shift + k * 14) % 28);
      uint8_t a = (uint8_t)constrain((1.f - fabsf((float)cy - 98.f) / 18.f) * 235.f, 40.f, 235.f);
      uint16_t ac = s.alphaBlend(a, COL_CORAL, COL_PANEL);
      drawChevronDown(s, 22, cy, 8, ac);
      drawChevronDown(s, STAGE_W - 22, cy, 8, ac);
    }
  }

  // ── Character Body (High-Vis Vest + Aviation Earmuffs) ──────────────────
  float cx = 102.f;
  float bobY = (hasNote && inTune) ? (sinf((nowMs % 520) * (6.2832f / 520.f)) * -2.8f)
             : (isFlat  ? -gestWave * 2.5f
             : (isSharp ?  gestWave * 2.5f
             : (idleSway * 1.2f)));

  float torsoY = 92.f + bobY * 0.6f;
  float headY  = 66.f + bobY;

  // Legs (dark trousers standing firmly on tarmac)
  uint16_t pantsCol = rgb565(30, 38, 56);
  uint16_t bootCol  = rgb565(18, 22, 32);
  s.drawWideLine(cx - 8, torsoY + 34, cx - 10, 149, 7.f, pantsCol, COL_PANEL);
  s.drawWideLine(cx + 8, torsoY + 34, cx + 10, 149, 7.f, pantsCol, COL_PANEL);
  s.fillSmoothRoundRect((int)(cx - 17), 146, 12, 6, 2, bootCol, tarmacCol);
  s.fillSmoothRoundRect((int)(cx + 5),  146, 12, 6, 2, bootCol, tarmacCol);

  // High-visibility safety vest (Neon lime-yellow + silver reflective stripes!)
  uint16_t vestCol   = rgb565(196, 226, 46);
  uint16_t vestShade = rgb565(146, 174, 34);
  uint16_t reflCol   = rgb565(228, 236, 245);
  uint16_t shirtCol  = rgb565(42, 54, 78);
  uint16_t skinCol   = rgb565(248, 206, 170);

  s.fillSmoothRoundRect((int)(cx - 16), (int)torsoY, 32, 39, 8, vestCol, COL_PANEL);
  // Dark center zipper / shirt V
  s.fillTriangle((int)cx - 6, (int)torsoY, (int)cx + 6, (int)torsoY, (int)cx, (int)torsoY + 12, shirtCol);
  s.drawFastVLine((int)cx, (int)torsoY + 12, 26, vestShade);
  // Horizontal & vertical reflective stripes
  s.fillRect((int)(cx - 15), (int)torsoY + 24, 30, 4, reflCol);
  s.fillRect((int)(cx - 11), (int)torsoY + 3,  4, 22, reflCol);
  s.fillRect((int)(cx + 7),  (int)torsoY + 3,  4, 22, reflCol);

  // Neck & Head
  s.fillRect((int)cx - 4, (int)headY + 10, 8, 8, skinCol);
  s.fillSmoothCircle((int)cx, (int)headY, 12, skinCol, COL_PANEL);

  // Aviation cap / hair + high-vis yellow/black earmuffs!
  s.fillSmoothRoundRect((int)cx - 11, (int)headY - 12, 22, 6, 3, rgb565(36, 48, 72), COL_PANEL);
  s.fillRect((int)cx - 12, (int)headY - 8, 24, 2, rgb565(56, 72, 104)); // cap visor
  s.drawSmoothArc((int)cx, (int)headY - 2, 14, 12, 105, 255, rgb565(32, 38, 52), COL_PANEL, true);
  uint16_t muffCol = (hasNote && inTune) ? COL_GREEN : COL_ACCENT;
  s.fillSmoothRoundRect((int)cx - 16, (int)headY - 5, 5, 11, 2, muffCol, COL_PANEL);
  s.fillSmoothRoundRect((int)cx + 12, (int)headY - 5, 5, 11, 2, muffCol, COL_PANEL);

  // Eyes & Expression
  int lookY = isFlat ? -2 : (isSharp ? 2 : 0);
  s.fillCircle((int)cx - 4, (int)headY - 1 + lookY, 2, COL_BG);
  s.fillCircle((int)cx + 4, (int)headY - 1 + lookY, 2, COL_BG);
  s.drawPixel((int)cx - 5, (int)headY - 2 + lookY, COL_TEXT);
  s.drawPixel((int)cx + 3, (int)headY - 2 + lookY, COL_TEXT);

  if (hasNote && inTune) {
    // Big happy grin!
    s.fillCircle((int)cx, (int)headY + 5, 3, rgb565(180, 62, 62));
    s.fillRect((int)cx - 4, (int)headY + 2, 9, 3, skinCol);
  } else if (isFlat || isSharp) {
    // Concentrated "adjusting" mouth
    s.drawFastHLine((int)cx - 3, (int)headY + 6, 7, rgb565(145, 78, 68));
  } else {
    // Friendly idle smile
    s.drawFastHLine((int)cx - 3, (int)headY + 5, 7, rgb565(145, 78, 68));
    s.drawPixel((int)cx - 4, (int)headY + 4, rgb565(145, 78, 68));
    s.drawPixel((int)cx + 4, (int)headY + 4, rgb565(145, 78, 68));
  }

  // ── Symmetric Left & Right Arms + Glowing Marshalling Wands ─────────────
  float lShX = cx - 15.f, rShX = cx + 15.f;
  float shY  = torsoY + 6.f;

  // Target wrist offsets (mirror symmetric around cx!) & wand tip offsets
  float wrDx, wrY, tipDx, tipDy;
  uint16_t wandCol, wandCore;

  if (hasNote && inTune) {
    // ICONIC AIRCRAFT MARSHALLER "STOP / PERFEKT!" -> Crossed green wands overhead (X)
    wrDx = 11.f;
    wrY  = 66.f + bobY;
    // Wands cross cleanly over head at (cx, 44)!
    tipDx = -24.f; // left wrist (cx-11) -> tip goes +24 right to (cx+13); mirrored for right!
    tipDy = -26.f;
    wandCol  = COL_GREEN;
    wandCore = rgb565(180, 255, 210);
  } else if (isFlat) {
    // TOO FLAT -> Wave BOTH wands enthusiastically UPWARD ("HOCH!")
    wrDx  = lerpf(36.f, 24.f, gestWave);
    wrY   = lerpf(104.f, 68.f - 6.f * sev, gestWave);
    tipDx = lerpf(14.f, -8.f, gestWave); // arcs upward & slightly inward
    tipDy = lerpf(-18.f, -26.f, gestWave);
    wandCol  = COL_BEAT;
    wandCore = COL_BEAT_HOT;
  } else if (isSharp) {
    // TOO SHARP -> Pump BOTH wands firmly DOWNWARD ("RUNTER!")
    wrDx  = lerpf(35.f, 40.f, gestWave);
    wrY   = lerpf(90.f, 120.f + 5.f * sev, gestWave);
    tipDx = lerpf(20.f, 16.f, gestWave); // extends outward & downward
    tipDy = lerpf(4.f, 22.f, gestWave);
    wandCol  = COL_CORAL;
    wandCore = rgb565(255, 190, 170);
  } else if (refToneOn) {
    // Reference tone active: holds right wand up gently like a tuning fork, left relaxed
    wrDx  = 32.f;
    wrY   = 112.f + idleSway * 2.f;
    tipDx = 14.f;
    tipDy = -18.f;
    wandCol  = COL_ACCENT;
    wandCore = COL_ACCENT_HOT;
  } else {
    // Idle waiting for tone: relaxed ready stance, dimmed orange wands at waist
    wrDx  = 30.f;
    wrY   = 118.f + idleSway * 2.f;
    tipDx = 14.f;
    tipDy = 16.f;
    wandCol  = COL_ACCENT_DARK;
    wandCore = COL_ACCENT;
  }

  float lWrX = cx - wrDx, lWrY = wrY;
  float rWrX = cx + wrDx, rWrY = wrY;

  // For crossed X (inTune), left tip goes inward (+right) and right tip goes inward (-left).
  // For other poses, tipDx > 0 means outward from body!
  float lTipX = lWrX - tipDx, lTipY = lWrY + tipDy;
  float rTipX = rWrX + tipDx, rTipY = rWrY + tipDy;

  float lElX, lElY, rElX, rElY;
  // Natural 3D Pole-Vector IK: elbows ALWAYS bend comfortably outward & downward!
  solveArm3D(lShX, shY, lWrX, lWrY, 12.f, 24.f, 24.f, -0.82f, 0.56f, -0.10f, lElX, lElY);
  solveArm3D(rShX, shY, rWrX, rWrY, 12.f, 24.f, 24.f,  0.82f, 0.56f, -0.10f, rElX, rElY);

  // Draw Left & Right Arms (navy long-sleeve shirt under safety vest)
  uint16_t sleeveCol = rgb565(48, 62, 92);
  s.drawWideLine(lShX, shY, lElX, lElY, 5.4f, sleeveCol, COL_PANEL);
  s.drawWideLine(lElX, lElY, lWrX, lWrY, 4.6f, sleeveCol, COL_PANEL);
  s.drawWideLine(rShX, shY, rElX, rElY, 5.4f, sleeveCol, COL_PANEL);
  s.drawWideLine(rElX, rElY, rWrX, rWrY, 4.6f, sleeveCol, COL_PANEL);

  // Draw Glowing Marshalling Wands (Leuchtstäbe with dark handle + luminous tube!)
  auto drawWand = [&](float wx, float wy, float tx, float ty) {
    float hx = lerpf(wx, tx, 0.22f), hy = lerpf(wy, ty, 0.22f);
    // Soft outer glow when active
    if (hasNote || refToneOn) {
      s.drawWideLine(hx, hy, tx, ty, 7.6f, s.alphaBlend(85, wandCol, COL_PANEL), COL_PANEL);
    }
    s.drawWideLine(hx, hy, tx, ty, 4.6f, wandCol, COL_PANEL);
    s.drawWideLine(hx, hy, tx, ty, 2.0f, wandCore, COL_PANEL);
    // Dark rubber handle in hand
    s.drawWideLine(wx, wy, hx, hy, 4.0f, rgb565(26, 30, 42), COL_PANEL);
    s.fillCircle((int)wx, (int)wy, 3, skinCol);
  };
  drawWand(lWrX, lWrY, lTipX, lTipY);
  drawWand(rWrX, rWrY, rTipX, rTipY);

  // Celebratory sparkles around the crossed green X when IN TUNE!
  if (hasNote && inTune) {
    float sp = sinf((nowMs % 600) * (6.2832f / 600.f));
    int sy = (int)(44.f + bobY);
    int r = (sp > 0.f) ? 4 : 2;
    auto drawStar = [&](int x, int y, int sz, uint16_t col) {
      s.drawFastHLine(x - sz, y, sz * 2 + 1, col);
      s.drawFastVLine(x, y - sz, sz * 2 + 1, col);
    };
    drawStar((int)cx, sy - 16, r + 1, COL_ACCENT_HOT);
    drawStar((int)cx - 26, sy - 6, r, rgb565(180, 255, 210));
    drawStar((int)cx + 26, sy - 6, r, rgb565(180, 255, 210));
  }
}
