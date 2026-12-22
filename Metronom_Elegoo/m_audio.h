#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   m_audio.h — Low-latency percussive metronome synthesizer for ELEGOO E32R28T
     • ESP32 internal DAC CH1 (GPIO 26) via dac_continuous @ 22050 Hz
     • FM8002E speaker amp power control on GPIO 4 (LOW = active, HIGH = off)
     • 3 kits: Holzblock (woodblock), Schlagzeug (tom/kick + snare), Klick
     • ~5.8 ms chunk latency (128 samples), zero amp wake pop while running
   ═══════════════════════════════════════════════════════════════════════════ */

#include "m_config.h"
#include <math.h>
#include "driver/dac_continuous.h"

static constexpr uint32_t AUDIO_SR    = 22050;
static constexpr size_t   AUDIO_CHUNK = 128; // 5.8 ms latency

static dac_continuous_handle_t aDac = nullptr;
static bool aReady = false;
static float* aSinTbl = nullptr;

// Lock-free trigger mailbox between main loop / timer and audio task
struct AudioTrigger {
  volatile uint32_t seq;
  volatile uint8_t  kind;   // 0 = normal beat, 1 = accent beat 1, 2 = ui tap
  volatile uint8_t  kit;    // SoundKit
  volatile uint8_t  volIdx; // 0, 1, 2
};
static AudioTrigger aTrig = { 0, 0, 0, 2 };
static volatile bool     aKeepAmpAwake = false; // true while metronome is playing & unmuted
static volatile bool     aSuspendReq   = false; // release I2S0/DAC so ADC DMA (Tuner) can own I2S0
static volatile bool     aSuspended    = false;
static volatile uint16_t aRefToneHz    = 0;     // continuous pure sine reference tone (e.g. A4 = 440 Hz)
static volatile uint8_t  aRefToneVol   = 2;

static bool audioCreateDac() {
  if (aDac) return true;
  dac_continuous_config_t cfg = {};
  cfg.chan_mask = DAC_CHANNEL_MASK_CH1; // GPIO 26 on ESP32
  cfg.desc_num  = 4;
  cfg.buf_size  = 256;
  cfg.freq_hz   = AUDIO_SR;
  cfg.offset    = 0;
  cfg.clk_src   = DAC_DIGI_CLK_SRC_DEFAULT;
  cfg.chan_mode = DAC_CHANNEL_MODE_SIMUL;
  aReady = (dac_continuous_new_channels(&cfg, &aDac) == ESP_OK)
        && (dac_continuous_enable(aDac) == ESP_OK);
  if (!aReady) {
    if (aDac) { dac_continuous_del_channels(aDac); aDac = nullptr; }
    Serial.println("[audio] DAC init FAILED");
  }
  return aReady;
}

static void audioDestroyDac() {
  digitalWrite(PIN_AUDIO_EN, HIGH);
  if (aDac) {
    dac_continuous_disable(aDac);
    dac_continuous_del_channels(aDac);
    aDac = nullptr;
  }
  aReady = false;
}

struct PercVoice {
  bool    active;
  uint8_t mode;    // 0 = wood, 1 = drum_accent, 2 = drum_snare, 3 = digital_click, 4 = ui_tap
  float   t;       // elapsed seconds
  float   dur;     // total voice duration
  float   ph1;     // primary phase [0..1024)
  float   ph2;     // overtone phase [0..1024)
  float   fStart;  // start frequency
  float   fEnd;    // end frequency (for drum pitch sweep)
  float   fOver;   // overtone frequency
  float   gain;    // master amplitude
  float   noiseG;  // snare noise mix
};

static inline float fastSin(float ph) {
  int i = ((int)ph) & 1023;
  return aSinTbl[i];
}

static void audioTask(void*) {
  static uint8_t dacBuf[AUDIO_CHUNK];
  aSinTbl = (float*)malloc(1024 * sizeof(float));
  for (int i = 0; i < 1024; i++) aSinTbl[i] = sinf(i * 6.2831853f / 1024.f);

  PercVoice v[2] = {};
  uint8_t nextV = 0;
  uint32_t seenSeq = 0;
  uint32_t silentChunks = 999;
  bool ampOn = false;
  uint32_t lfsr = 0xACE1u;
  float lp = 0.f;
  float refPh = 0.f;
  float refAmp = 0.f;

  static const float VOL_GAIN[3] = { 0.28f, 0.58f, 0.92f };

  for (;;) {
    // Handle clean I2S0 handoff to Tuner ADC DMA
    if (aSuspendReq) {
      if (!aSuspended) {
        v[0].active = v[1].active = false;
        refAmp = 0.f;
        ampOn = false;
        audioDestroyDac();
        aSuspended = true;
      }
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    } else if (aSuspended) {
      audioCreateDac();
      aSuspended = false;
      silentChunks = 999;
    }

    uint32_t seq = aTrig.seq;
    if (seq != seenSeq) {
      seenSeq = seq;
      uint8_t kind   = aTrig.kind;
      uint8_t kit    = aTrig.kit;
      uint8_t volIdx = min<uint8_t>((uint8_t)aTrig.volIdx, 2);
      float   g      = VOL_GAIN[volIdx];

      PercVoice& pv = v[nextV];
      nextV ^= 1;
      pv = {};
      pv.active = true;
      pv.t = 0.f;

      if (kind == 2) {
        // Subtle UI tap click
        pv.mode   = 4;
        pv.dur    = 0.012f;
        pv.fStart = 1850.f;
        pv.fEnd   = 1400.f;
        pv.gain   = 0.22f * g;
      } else if (kit == KIT_WOOD) {
        // Acoustic resonant woodblock (fundamental + 2.76x wood bar overtone)
        bool acc  = (kind == 1);
        pv.mode   = 0;
        pv.dur    = acc ? 0.055f : 0.045f;
        pv.fStart = acc ? 1480.f : 920.f;
        pv.fEnd   = pv.fStart * 0.97f;
        pv.fOver  = pv.fStart * 2.76f;
        pv.gain   = (acc ? 1.00f : 0.78f) * g;
      } else if (kit == KIT_DRUMS) {
        if (kind == 1) {
          // Beat 1: Punchy low tom / kick tuned so the 2.8" speaker projects it clearly
          pv.mode   = 1;
          pv.dur    = 0.135f;
          pv.fStart = 310.f;
          pv.fEnd   = 118.f;
          pv.fOver  = 236.f;
          pv.gain   = 1.05f * g;
          pv.noiseG = 0.28f;
        } else {
          // Beats 2..N: Crisp snare / high tom with snappy noise burst
          pv.mode   = 2;
          pv.dur    = 0.075f;
          pv.fStart = 420.f;
          pv.fEnd   = 225.f;
          pv.fOver  = 640.f;
          pv.gain   = 0.80f * g;
          pv.noiseG = 0.65f;
        }
      } else {
        // Digital quartz metronome click
        bool acc  = (kind == 1);
        pv.mode   = 3;
        pv.dur    = 0.022f;
        pv.fStart = acc ? 1760.f : 1047.f;
        pv.fEnd   = pv.fStart;
        pv.gain   = (acc ? 0.92f : 0.72f) * g;
      }
      silentChunks = 0;
    }

    uint16_t refHz = aRefToneHz;
    bool refWant   = (refHz > 0) || (refAmp > 0.002f);
    bool anyActive = v[0].active || v[1].active || refWant;
    bool wantAmp   = anyActive || aKeepAmpAwake;

    if (wantAmp && !ampOn) {
      digitalWrite(PIN_AUDIO_EN, LOW); // Wake FM8002E amp
      ampOn = true;
      silentChunks = 0;
    }

    if (!anyActive) {
      if (ampOn) {
        // Feed silence (128) while amp stays awake, or shut down ~260 ms after stopping
        memset(dacBuf, 128, sizeof dacBuf);
        if (aReady) dac_continuous_write(aDac, dacBuf, sizeof dacBuf, nullptr, 40);
        else vTaskDelay(pdMS_TO_TICKS(6));
        if (!aKeepAmpAwake && ++silentChunks > 45) {
          digitalWrite(PIN_AUDIO_EN, HIGH); // Shutdown FM8002E (no hiss, saves battery)
          ampOn = false;
        }
      } else {
        vTaskDelay(pdMS_TO_TICKS(4));
      }
      continue;
    }

    // Synthesize chunk
    constexpr float dt = 1.f / (float)AUDIO_SR;
    for (size_t i = 0; i < AUDIO_CHUNK; i++) {
      // Fast white noise via LFSR
      lfsr = (lfsr >> 1) ^ (-(int32_t)(lfsr & 1u) & 0xB400u);
      float rnd = ((float)(lfsr & 0xFFFF) / 32768.f) - 1.f;

      float mix = 0.f;
      for (int k = 0; k < 2; k++) {
        PercVoice& pv = v[k];
        if (!pv.active) continue;
        float t = pv.t;
        if (t >= pv.dur) { pv.active = false; continue; }

        float s = 0.f;
        if (pv.mode == 0) {
          // Woodblock: razor-sharp 1 ms attack + resonant dual-mode decay + knock transient
          float env  = (t < 0.001f) ? (t / 0.001f) : expf(-(t - 0.001f) * 85.f);
          float env2 = expf(-t * 165.f);
          float knock = (t < 0.0022f) ? rnd * (1.f - t / 0.0022f) * 0.45f : 0.f;
          pv.ph1 += pv.fStart * (1024.f * dt);
          pv.ph2 += pv.fOver  * (1024.f * dt);
          if (pv.ph1 >= 1024.f) pv.ph1 -= 1024.f;
          if (pv.ph2 >= 1024.f) pv.ph2 -= 1024.f;
          s = (fastSin(pv.ph1) * 0.78f + fastSin(pv.ph2) * 0.28f * env2 + knock) * env;
        } else if (pv.mode == 1) {
          // Drum Beat 1 (Tom/Kick): fast exponential pitch sweep + beater click + warm harmonic
          float pEnv = expf(-t * 58.f);
          float freq = pv.fEnd + (pv.fStart - pv.fEnd) * pEnv;
          float env  = (t < 0.0012f) ? (t / 0.0012f) : expf(-(t - 0.0012f) * 24.f);
          float click = (t < 0.003f) ? rnd * (1.f - t / 0.003f) * pv.noiseG : 0.f;
          pv.ph1 += freq * (1024.f * dt);
          pv.ph2 += (freq * 1.98f) * (1024.f * dt);
          if (pv.ph1 >= 1024.f) pv.ph1 -= 1024.f;
          if (pv.ph2 >= 1024.f) pv.ph2 -= 1024.f;
          s = (fastSin(pv.ph1) * 0.75f + fastSin(pv.ph2) * 0.28f * expf(-t * 48.f) + click) * env;
        } else if (pv.mode == 2) {
          // Drum Beat 2..N (Snare / High Tom): crisp shell tone + snappy snare wires noise
          float pEnv = expf(-t * 75.f);
          float freq = pv.fEnd + (pv.fStart - pv.fEnd) * pEnv;
          float bodyEnv  = (t < 0.001f) ? (t / 0.001f) : expf(-(t - 0.001f) * 52.f);
          float snareEnv = expf(-t * 68.f);
          pv.ph1 += freq * (1024.f * dt);
          if (pv.ph1 >= 1024.f) pv.ph1 -= 1024.f;
          s = fastSin(pv.ph1) * 0.52f * bodyEnv + rnd * pv.noiseG * snareEnv;
        } else if (pv.mode == 3) {
          // Digital quartz click: soft-clipped sine (bright harmonics, ultra clean)
          float env = (t < 0.0008f) ? (t / 0.0008f) : expf(-(t - 0.0008f) * 145.f);
          pv.ph1 += pv.fStart * (1024.f * dt);
          if (pv.ph1 >= 1024.f) pv.ph1 -= 1024.f;
          float w = fastSin(pv.ph1) * 1.6f;
          if (w > 0.85f) w = 0.85f;
          if (w < -0.85f) w = -0.85f;
          s = w * env;
        } else {
          // Subtle UI tap
          float env = expf(-t * 280.f);
          pv.ph1 += pv.fStart * (1024.f * dt);
          if (pv.ph1 >= 1024.f) pv.ph1 -= 1024.f;
          s = fastSin(pv.ph1) * env;
        }

        mix += s * pv.gain;
        pv.t = t + dt;
      }

      // Continuous pure sine reference tone (Stimmton A4 etc.)
      if (refWant) {
        float targetAmp = (refHz > 0) ? (0.58f * VOL_GAIN[min<uint8_t>((uint8_t)aRefToneVol, 2)]) : 0.f;
        refAmp += (targetAmp - refAmp) * 0.0045f; // smooth ~10 ms fade
        if (refHz > 0) {
          refPh += (float)refHz * (1024.f * dt);
          if (refPh >= 1024.f) refPh -= 1024.f;
        }
        mix += fastSin(refPh) * refAmp;
      }

      // Gentle low-pass to keep the 8-bit DAC clean and smooth
      lp += (mix - lp) * 0.72f;
      int out = 128 + (int)(lp * 96.f); // kept safely below clipping on the loud E32R28T amp
      dacBuf[i] = (uint8_t)constrain(out, 12, 244);
    }

    if (aReady) {
      uint32_t w0 = micros();
      esp_err_t e = dac_continuous_write(aDac, dacBuf, sizeof dacBuf, nullptr, 40);
      if (e != ESP_OK || micros() - w0 < 1000) vTaskDelay(pdMS_TO_TICKS(5));
    } else {
      vTaskDelay(pdMS_TO_TICKS(6));
    }
  }
}

void audioInit() {
  pinMode(PIN_AUDIO_EN, OUTPUT);
  digitalWrite(PIN_AUDIO_EN, HIGH); // Start muted (amp shutdown)
  audioCreateDac();
  xTaskCreatePinnedToCore(audioTask, "audio", 3072, nullptr, 4, nullptr, 0);
}

void audioSuspend() {
  aRefToneHz = 0;
  aKeepAmpAwake = false;
  aSuspendReq = true;
  uint32_t t0 = millis();
  while (!aSuspended && (millis() - t0 < 250)) delay(2);
}

void audioResume() {
  aSuspendReq = false;
  uint32_t t0 = millis();
  while (aSuspended && (millis() - t0 < 250)) delay(2);
}

void audioSetRefTone(uint16_t freqHz, uint8_t volIdx) {
  aRefToneVol = volIdx;
  aRefToneHz  = freqHz;
}

void audioSetRunning(bool keepAwake) {
  aKeepAmpAwake = keepAwake;
}

void audioTriggerBeat(bool accent, uint8_t kit, uint8_t volIdx) {
  aTrig.kind   = accent ? 1 : 0;
  aTrig.kit    = kit;
  aTrig.volIdx = volIdx;
  aTrig.seq++;
}

void audioTriggerUiClick() {
  aTrig.kind = 2;
  aTrig.seq++;
}
