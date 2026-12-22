#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   m_tuner.h — Chromatic Pitch Detector for MAX9814 on GPIO 35 (ADC1_CH7)
     • ESP32 DMA ADC (adc_continuous @ 24 kHz, 12-bit, ADC_ATTEN_DB_12)
     • 2x Boxcar decimation -> 12,000 Hz effective SR (+3 dB SNR, anti-alias)
     • YIN CMNDF pitch detector (50 Hz G1 .. 1500 Hz F#6) + parabolic interp
     • Median-3 glitch filter + smooth needle damping + live RMS level meter
     • Cleanly shares I2S0 with m_audio.h (DAC suspended while mic active)
   ═══════════════════════════════════════════════════════════════════════════ */

#include "m_config.h"
#include "m_audio.h"
#include <math.h>
#include "esp_adc/adc_continuous.h"

static constexpr uint32_t TUNER_ADC_SR = 24000;
static constexpr float    TUNER_EFF_SR = 12000.f; // after 2x boxcar averaging
static constexpr int      TUNER_BUF_N  = 1024;    // 85.3 ms window
static constexpr int      TUNER_WIN    = 512;     // YIN integration window
static constexpr int      TUNER_MINLAG = 8;       // 1500 Hz (F#6)
static constexpr int      TUNER_MAXLAG = 240;     //   50 Hz (G1)

static const char* const NOTE_NAMES_DE[12] = {
  "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "H"
};
static const char* const NOTE_NAMES_SOL[12] = {
  "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si"
};

inline const char* noteNameFor(uint8_t noteIdx, uint8_t noteSys) {
  noteIdx %= 12;
  return (noteSys == NOTES_SOLFEGE) ? NOTE_NAMES_SOL[noteIdx] : NOTE_NAMES_DE[noteIdx];
}

struct TunerResult {
  bool     active;        // true when a valid note is locked (or briefly held)
  bool     lockedNow;     // true on active live detection
  bool     inTune;        // |cents| <= 4.0
  float    freqHz;        // detected frequency (Hz)
  float    cents;         // smoothed cents deviation [-50..+50]
  float    rawCents;      // unsmoothed cents
  float    level;         // normalized input level [0..1] for VU bar
  int8_t   noteIdx;       // 0..11 (C..B)
  int8_t   octave;        // e.g. 2, 3, 4
  uint32_t lastLockMs;    // millis() of last valid detection
};

static volatile bool       tRunReq    = false;
static volatile bool       tRunning   = false;
static TaskHandle_t        tTaskH     = nullptr;
static adc_continuous_handle_t tAdc   = nullptr;
static volatile uint16_t   tA4Hz      = 440;

static TunerResult         tRes       = {};
static portMUX_TYPE        tMux       = portMUX_INITIALIZER_UNLOCKED;

static float median3f(float a, float b, float c) {
  if (a > b) { float t = a; a = b; b = t; }
  if (b > c) { float t = b; b = c; c = t; }
  if (a > b) { float t = a; a = b; b = t; }
  return b;
}

// Core YIN pitch estimator on 1024 samples @ 12 kHz
static float yinDetectPitch(const float* x, float& outConf) {
  static float d[TUNER_MAXLAG + 2];
  d[0] = 1.f;
  float runningSum = 0.f;

  for (int tau = 1; tau <= TUNER_MAXLAG; tau++) {
    float sum = 0.f;
    for (int j = 0; j < TUNER_WIN; j++) {
      float diff = x[j] - x[j + tau];
      sum += diff * diff;
    }
    runningSum += sum;
    d[tau] = (runningSum > 1e-6f) ? (sum * (float)tau / runningSum) : 1.f;
  }

  // Find first dip below threshold (locks onto fundamental, avoids octave jumps)
  constexpr float YIN_THRESH = 0.14f;
  int bestTau = -1;
  for (int tau = TUNER_MINLAG; tau < TUNER_MAXLAG; tau++) {
    if (d[tau] < YIN_THRESH) {
      while (tau + 1 < TUNER_MAXLAG && d[tau + 1] < d[tau]) tau++;
      bestTau = tau;
      break;
    }
  }
  if (bestTau < 0) {
    // Fallback: global minimum if strong periodic tone slightly above threshold
    float minV = 0.24f;
    for (int tau = TUNER_MINLAG; tau < TUNER_MAXLAG; tau++) {
      if (d[tau] < minV && d[tau] <= d[tau - 1] && d[tau] <= d[tau + 1]) {
        minV = d[tau];
        bestTau = tau;
      }
    }
  }
  if (bestTau < TUNER_MINLAG || bestTau >= TUNER_MAXLAG) {
    outConf = 0.f;
    return 0.f;
  }

  outConf = 1.f - d[bestTau];

  // Parabolic interpolation around bestTau for sub-sample precision (<0.5 cent!)
  float s0 = d[bestTau - 1];
  float s1 = d[bestTau];
  float s2 = d[bestTau + 1];
  float denom = 2.f * (s0 - 2.f * s1 + s2);
  float shift = (fabsf(denom) > 1e-6f) ? ((s0 - s2) / denom) : 0.f;
  shift = constrain(shift, -0.5f, 0.5f);

  float betterTau = (float)bestTau + shift;
  return (betterTau > 1.f) ? (TUNER_EFF_SR / betterTau) : 0.f;
}

static bool tunerInitAdc() {
  adc_continuous_handle_cfg_t hcfg = {};
  hcfg.max_store_buf_size = 2048;
  hcfg.conv_frame_size    = 512; // 256 raw samples = 10.67 ms @ 24 kHz
  hcfg.flags.flush_pool   = 1;
  if (adc_continuous_new_handle(&hcfg, &tAdc) != ESP_OK) {
    Serial.println("[tuner] adc_continuous_new_handle FAILED");
    return false;
  }

  adc_digi_pattern_config_t pat = {};
  pat.atten     = ADC_ATTEN_DB_12; // 0..3.1V (ideal for MAX9814 1.25V +/- 1.0V)
  pat.channel   = ADC_CHANNEL_7;   // GPIO 35 on classic ESP32
  pat.unit      = ADC_UNIT_1;
  pat.bit_width = ADC_BITWIDTH_12;

  adc_continuous_config_t ccfg = {};
  ccfg.pattern_num    = 1;
  ccfg.adc_pattern    = &pat;
  ccfg.sample_freq_hz = TUNER_ADC_SR;
  ccfg.conv_mode      = ADC_CONV_SINGLE_UNIT_1;
  ccfg.format         = ADC_DIGI_OUTPUT_FORMAT_TYPE1;

  if (adc_continuous_config(tAdc, &ccfg) != ESP_OK) {
    Serial.println("[tuner] adc_continuous_config FAILED");
    adc_continuous_deinit(tAdc);
    tAdc = nullptr;
    return false;
  }
  if (adc_continuous_start(tAdc) != ESP_OK) {
    Serial.println("[tuner] adc_continuous_start FAILED");
    adc_continuous_deinit(tAdc);
    tAdc = nullptr;
    return false;
  }
  return true;
}

static void tunerDeinitAdc() {
  if (tAdc) {
    adc_continuous_stop(tAdc);
    adc_continuous_deinit(tAdc);
    tAdc = nullptr;
  }
}

static void tunerTask(void*) {
  static uint8_t rawBuf[512];
  static float   ring[TUNER_BUF_N];
  static float   frame[TUNER_BUF_N];
  int ringHead = 0;
  int samplesSinceEval = 0;

  // 2x boxcar decimator state
  bool  hasFirst = false;
  float firstS   = 0.f;

  // Pitch smoothing & median-3 history
  float histF[3] = { 0.f, 0.f, 0.f };
  int   histIdx  = 0;
  float smoothFreq  = 0.f;
  float smoothCents = 0.f;
  float smoothLvl   = 0.f;
  int8_t lastMidi   = -1;

  memset(ring, 0, sizeof ring);

  bool ok = tunerInitAdc();
  tRunning = true;

  while (tRunReq) {
    if (!ok) { vTaskDelay(pdMS_TO_TICKS(20)); continue; }

    uint32_t outLen = 0;
    esp_err_t e = adc_continuous_read(tAdc, rawBuf, sizeof rawBuf, &outLen, 40);
    if (e != ESP_OK || outLen < SOC_ADC_DIGI_RESULT_BYTES) continue;

    const adc_digi_output_data_t* p = (const adc_digi_output_data_t*)rawBuf;
    int nRaw = (int)(outLen / SOC_ADC_DIGI_RESULT_BYTES);

    for (int i = 0; i < nRaw; i++) {
      if (p[i].type1.channel != ADC_CHANNEL_7) continue;
      float s = (float)p[i].type1.data;
      if (!hasFirst) {
        firstS = s;
        hasFirst = true;
      } else {
        ring[ringHead] = 0.5f * (firstS + s);
        ringHead = (ringHead + 1) & (TUNER_BUF_N - 1);
        hasFirst = false;
        samplesSinceEval++;
      }
    }

    // Evaluate pitch every ~512 decimated samples (~42 ms -> ~23 Hz update rate)
    if (samplesSinceEval < 512) continue;
    samplesSinceEval = 0;

    // Linearize ring buffer & remove DC bias (MAX9814 centers around ~1.25V -> ~1600 counts)
    float mean = 0.f;
    for (int i = 0; i < TUNER_BUF_N; i++) {
      float v = ring[(ringHead + i) & (TUNER_BUF_N - 1)];
      frame[i] = v;
      mean += v;
    }
    mean /= (float)TUNER_BUF_N;

    float sumSq = 0.f;
    for (int i = 0; i < TUNER_BUF_N; i++) {
      float ac = frame[i] - mean;
      frame[i] = ac;
      sumSq += ac * ac;
    }
    float rms = sqrtf(sumSq / (float)TUNER_BUF_N);

    // Normalize VU meter [0..1] (MAX9814 outputs ~30..750 counts RMS)
    float lvl = constrain((rms - 14.f) / 480.f, 0.f, 1.f);
    smoothLvl = smoothLvl * 0.55f + lvl * 0.45f;

    uint32_t nowMs = millis();
    float conf = 0.f;
    float freq = 0.f;
    // Gate out quiet room noise & rail-stuck floating pin
    if (rms >= 26.f && mean > 120.f && mean < 3950.f) {
      freq = yinDetectPitch(frame, conf);
    }

    bool valid = (freq >= 52.f && freq <= 1480.f && conf >= 0.76f);
    TunerResult local;
    portENTER_CRITICAL(&tMux);
    local = tRes;
    portEXIT_CRITICAL(&tMux);

    local.level = smoothLvl;
    local.lockedNow = valid;

    if (valid) {
      histF[histIdx] = freq;
      histIdx = (histIdx + 1) % 3;
      float medF = (histF[0] > 0 && histF[1] > 0 && histF[2] > 0)
                   ? median3f(histF[0], histF[1], histF[2])
                   : freq;

      // Reset smoothing immediately on big note jump (> 6%), otherwise smoothly damp
      if (smoothFreq < 1.f || fabsf(medF - smoothFreq) / smoothFreq > 0.06f) {
        smoothFreq = medF;
      } else {
        smoothFreq = smoothFreq * 0.65f + medF * 0.35f;
      }

      float a4 = (float)tA4Hz;
      float midiF = 69.f + 12.f * log2f(smoothFreq / a4);
      int   midi  = (int)lroundf(midiF);
      float cts   = constrain((midiF - (float)midi) * 100.f, -50.f, 50.f);

      if (midi != lastMidi) {
        smoothCents = cts;
        lastMidi = (int8_t)midi;
      } else {
        smoothCents = smoothCents * 0.68f + cts * 0.32f;
      }

      int nIdx = ((midi % 12) + 12) % 12;
      int oct  = (midi / 12) - 1;

      local.active     = true;
      local.freqHz     = smoothFreq;
      local.rawCents   = cts;
      local.cents      = smoothCents;
      local.inTune     = fabsf(smoothCents) <= 4.0f;
      local.noteIdx    = (int8_t)nIdx;
      local.octave     = (int8_t)oct;
      local.lastLockMs = nowMs;
    } else if (local.active && (nowMs - local.lastLockMs > 700)) {
      local.active = false;
      local.inTune = false;
      smoothFreq   = 0.f;
      lastMidi     = -1;
      histF[0] = histF[1] = histF[2] = 0.f;
    }

    portENTER_CRITICAL(&tMux);
    tRes = local;
    portEXIT_CRITICAL(&tMux);
  }

  tunerDeinitAdc();
  tRunning = false;
  tTaskH = nullptr;
  vTaskDelete(nullptr);
}

void tunerSetA4(uint16_t a4Hz) {
  tA4Hz = constrain(a4Hz, A4_MIN, A4_MAX);
}

void tunerStart(uint16_t a4Hz) {
  if (tRunning) return;
  tA4Hz = constrain(a4Hz, A4_MIN, A4_MAX);
  portENTER_CRITICAL(&tMux);
  tRes = {};
  portEXIT_CRITICAL(&tMux);
  // Release I2S0 from DAC before claiming I2S0 for ADC DMA!
  audioSuspend();
  tRunReq = true;
  xTaskCreatePinnedToCore(tunerTask, "tuner", 4096, nullptr, 3, &tTaskH, 0);
  uint32_t t0 = millis();
  while (!tRunning && (millis() - t0 < 250)) delay(2);
}

void tunerStop(bool resumeAudio = true) {
  if (tRunning || tRunReq) {
    tRunReq = false;
    uint32_t t0 = millis();
    while (tRunning && (millis() - t0 < 300)) delay(2);
  }
  if (resumeAudio) {
    audioResume();
  }
}

TunerResult tunerGetResult() {
  TunerResult r;
  portENTER_CRITICAL(&tMux);
  r = tRes;
  portEXIT_CRITICAL(&tMux);
  return r;
}
