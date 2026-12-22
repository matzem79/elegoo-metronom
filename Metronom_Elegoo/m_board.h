#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   m_board.h — ELEGOO ESP-32 2.8" (E32R28T) Hardware Abstraction Layer
     • ILI9341 / ST7789 auto-detect over SPI2 via esp_lcd (40 MHz DMA strips)
     • Backlight PWM (GPIO 21), RGB LED active-LOW PWM (R=22, G=16, B=17)
     • XPT2046 resistive touch (bit-banged) + 5-point calibration (NVS "wsboard")
     • Battery ADC on GPIO 34 (100k/100k divider -> 2.0, LiPo OCV %)
     • Physical BOOT button (GPIO 0)
   ═══════════════════════════════════════════════════════════════════════════ */

#include "m_config.h"
#include <algorithm>
#include <math.h>
#include <TFT_eSPI.h>
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"

extern TFT_eSPI tft;

// ═══ Display Driver (esp_lcd + 2x DMA ping-pong strips) ═════════════════════
static constexpr int BOARD_STRIP_ROWS = 8; // 320 * 8 * 2 = 5120 bytes per strip

static esp_lcd_panel_handle_t    bPanel = nullptr;
static esp_lcd_panel_io_handle_t bIo    = nullptr;
static uint16_t*                 bStrip[2] = { nullptr, nullptr };
static int                       bStripIdx = 0;
static SemaphoreHandle_t         bStripSem = nullptr;

uint8_t bFlip     = 0;
uint8_t bLcdKind  = 255; // 255 = auto, 0 = ILI9341, 1 = ST7789
uint8_t bLcdFound = 0;
uint8_t bLcdInv   = 0;
uint8_t bLcdMir   = 0;
uint8_t bLcdMhz   = 40;

static bool IRAM_ATTR boardTransDone(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void*) {
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(bStripSem, &woken);
  return woken == pdTRUE;
}

static void boardWaitIdle() {
  if (!bStripSem) return;
  xSemaphoreTake(bStripSem, pdMS_TO_TICKS(100));
  xSemaphoreTake(bStripSem, pdMS_TO_TICKS(100));
  xSemaphoreGive(bStripSem);
  xSemaphoreGive(bStripSem);
}

static void boardApplyOrient() {
  if (!bPanel) return;
  bool mx, my;
  if (bLcdFound == 0) { mx = bFlip != 0; my = bFlip != 0; }      // ILI9341
  else                { mx = bFlip == 0; my = bFlip != 0; }      // ST7789
  if (bLcdMir) mx = !mx;
  esp_lcd_panel_mirror(bPanel, mx, my);
}

static uint8_t boardLcdDetect() {
  esp_lcd_panel_io_handle_t io = nullptr;
  esp_lcd_panel_io_spi_config_t c = {};
  c.dc_gpio_num = PIN_LCD_DC;
  c.cs_gpio_num = PIN_LCD_CS;
  c.pclk_hz = 4 * 1000 * 1000;
  c.lcd_cmd_bits = 8;
  c.lcd_param_bits = 8;
  c.spi_mode = 0;
  c.trans_queue_depth = 2;
  if (esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &c, &io) != ESP_OK) return 255;
  esp_lcd_panel_io_tx_param(io, 0x01, nullptr, 0);
  delay(130);
  uint8_t r = 255, d[4] = {0};
  if (esp_lcd_panel_io_rx_param(io, 0xD3, d, 4) == ESP_OK) {
    for (int i = 0; i < 3; i++) if (d[i] == 0x93 && d[i + 1] == 0x41) r = 0;
    Serial.printf("[lcd] ID 0xD3: %02X %02X %02X %02X\n", d[0], d[1], d[2], d[3]);
  }
  if (r == 255) {
    memset(d, 0, 4);
    if (esp_lcd_panel_io_rx_param(io, 0x04, d, 4) == ESP_OK) {
      uint32_t w = ((uint32_t)d[0] << 24) | ((uint32_t)d[1] << 16) | ((uint32_t)d[2] << 8) | d[3];
      for (int sh = 0; sh <= 8; sh++) if (((w >> sh) & 0xFFFFFF) == 0x858552) r = 1;
      Serial.printf("[lcd] ID 0x04: %02X %02X %02X %02X\n", d[0], d[1], d[2], d[3]);
    }
  }
  esp_lcd_panel_io_del(io);
  return r;
}

static void boardIliInit() {
  static const uint8_t seq[] = {
    0xEF, 3, 0x03, 0x80, 0x02,   0xCF, 3, 0x00, 0xC1, 0x30,   0xED, 4, 0x64, 0x03, 0x12, 0x81,
    0xE8, 3, 0x85, 0x00, 0x78,   0xCB, 5, 0x39, 0x2C, 0x00, 0x34, 0x02,   0xF7, 1, 0x20,   0xEA, 2, 0x00, 0x00,
    0xC0, 1, 0x23,   0xC1, 1, 0x10,   0xC5, 2, 0x3E, 0x28,   0xC7, 1, 0x86,   0xB1, 2, 0x00, 0x13,
    0xB6, 3, 0x08, 0x82, 0x27,   0xF2, 1, 0x00,   0x26, 1, 0x01,
    0xE0, 15, 0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1, 0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00,
    0xE1, 15, 0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1, 0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F, 0
  };
  for (const uint8_t* p = seq; *p; p += 2 + p[1]) {
    esp_lcd_panel_io_tx_param(bIo, p[0], p + 2, p[1]);
  }
}

static inline uint16_t bSwap16(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }

void boardFill(uint16_t col565) {
  if (!bPanel || !bStrip[0]) return;
  uint16_t be = bSwap16(col565);
  for (int i = 0; i < SCREEN_W * BOARD_STRIP_ROWS; i++) {
    bStrip[0][i] = be;
    bStrip[1][i] = be;
  }
  for (int y = 0; y < SCREEN_H; y += BOARD_STRIP_ROWS) {
    int h = min(BOARD_STRIP_ROWS, SCREEN_H - y);
    xSemaphoreTake(bStripSem, portMAX_DELAY);
    esp_lcd_panel_draw_bitmap(bPanel, 0, y, SCREEN_W, y + h, bStrip[bStripIdx]);
    bStripIdx ^= 1;
  }
  boardWaitIdle();
}

// Push a native 16-bit TFT_eSprite rectangle (big-endian pixels) to (x, y, w, h)
void boardPushRect(int x, int y, int w, int h, const uint16_t* src, int srcStride = -1) {
  if (!bPanel || !bStrip[0] || !src || w <= 0 || h <= 0) return;
  if (srcStride < 0) srcStride = w;
  int maxRows = (SCREEN_W * BOARD_STRIP_ROWS) / w;
  if (maxRows < 1) maxRows = 1;
  for (int ry = 0; ry < h; ry += maxRows) {
    int rows = min(maxRows, h - ry);
    xSemaphoreTake(bStripSem, portMAX_DELAY);
    uint16_t* dst = bStrip[bStripIdx];
    if (srcStride == w) {
      memcpy(dst, src + ry * w, (size_t)w * rows * 2);
    } else {
      for (int r = 0; r < rows; r++) {
        memcpy(dst + r * w, src + (ry + r) * srcStride, (size_t)w * 2);
      }
    }
    esp_lcd_panel_draw_bitmap(bPanel, x, y + ry, x + w, y + ry + rows, dst);
    bStripIdx ^= 1;
  }
}

void boardPushSprite(TFT_eSprite& s, int x, int y) {
  const uint16_t* ptr = (const uint16_t*)s.getPointer();
  if (!ptr) return;
  boardPushRect(x, y, s.width(), s.height(), ptr, s.width());
}

void boardPushSpriteSub(TFT_eSprite& s, int dstX, int dstY, int w, int h) {
  const uint16_t* ptr = (const uint16_t*)s.getPointer();
  if (!ptr) return;
  boardPushRect(dstX, dstY, w, h, ptr, s.width());
}

bool boardPanelInit() {
  spi_bus_config_t bus = {};
  bus.sclk_io_num = PIN_LCD_SCLK;
  bus.mosi_io_num = PIN_LCD_MOSI;
  bus.miso_io_num = PIN_LCD_MISO;
  bus.quadwp_io_num = -1;
  bus.quadhd_io_num = -1;
  bus.max_transfer_sz = SCREEN_W * BOARD_STRIP_ROWS * 2 + 64;
  if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;

  uint8_t det = boardLcdDetect();
  bLcdFound = (bLcdKind != 255) ? bLcdKind : (det != 255 ? det : 0);
  Serial.printf("[lcd] %s (%s), %u MHz, inv=%u, mir=%u, flip=%u\n",
                bLcdFound ? "ST7789" : "ILI9341",
                bLcdKind != 255 ? "manual" : (det != 255 ? "detected" : "default"),
                bLcdMhz, bLcdInv, bLcdMir, bFlip);

  esp_lcd_panel_io_spi_config_t io = {};
  io.dc_gpio_num = PIN_LCD_DC;
  io.cs_gpio_num = PIN_LCD_CS;
  io.pclk_hz = (uint32_t)bLcdMhz * 1000 * 1000;
  io.lcd_cmd_bits = 8;
  io.lcd_param_bits = 8;
  io.spi_mode = 0;
  io.trans_queue_depth = 4;
  io.on_color_trans_done = boardTransDone;
  if (esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io, &bIo) != ESP_OK) return false;

  esp_lcd_panel_dev_config_t pc = {};
  pc.reset_gpio_num = PIN_LCD_RST;
  pc.bits_per_pixel = 16;
  pc.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR;
  if (esp_lcd_new_panel_st7789(bIo, &pc, &bPanel) != ESP_OK) return false;

  esp_lcd_panel_reset(bPanel);
  if (bLcdFound == 0) boardIliInit();
  esp_lcd_panel_init(bPanel);
  if (bLcdFound == 1) {
    uint8_t rc[2] = { 0x00, 0xF0 };
    esp_lcd_panel_io_tx_param(bIo, 0xB0, rc, 2);
  }
  esp_lcd_panel_invert_color(bPanel, bLcdInv != 0);
  esp_lcd_panel_swap_xy(bPanel, true);
  boardApplyOrient();

  bStripSem = xSemaphoreCreateCounting(2, 2);
  for (int i = 0; i < 2; i++) {
    bStrip[i] = (uint16_t*)heap_caps_malloc(SCREEN_W * BOARD_STRIP_ROWS * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  }
  if (!bStrip[0] || !bStrip[1]) return false;

  boardFill(COL_BG);
  esp_lcd_panel_disp_on_off(bPanel, true);
  return true;
}

// ═══ Backlight (20 kHz 10-bit PWM with gamma) ═══════════════════════════════
static bool bBlInit = false;
void boardBlWrite(uint8_t v) {
  if (!bBlInit) {
    ledcAttach(PIN_LCD_BL, 20000, 10);
    bBlInit = true;
  }
  float f = powf(v / 255.f, 2.2f);
  uint32_t duty = (uint32_t)(f * 1023.f);
  if (v > 1 && duty < 6) duty = 6;
  ledcWrite(PIN_LCD_BL, duty);
}

// ═══ RGB LED (active LOW on GPIO 22/16/17) ══════════════════════════════════
static bool bLedInit = false;
void boardLed(uint8_t r, uint8_t g, uint8_t b) {
  if (!bLedInit) {
    ledcAttach(PIN_LED_R, 5000, 10);
    ledcAttach(PIN_LED_G, 5000, 10);
    ledcAttach(PIN_LED_B, 5000, 10);
    bLedInit = true;
  }
  // Gently capped brightness so the E32R28T LED is pleasant, not blinding
  ledcWrite(PIN_LED_R, 1023 - (uint32_t)r * 2);
  ledcWrite(PIN_LED_G, 1023 - (uint32_t)g * 2);
  ledcWrite(PIN_LED_B, 1023 - (uint32_t)b * 2);
}

// ═══ Battery Fuel Gauge (GPIO 34, 100k/100k divider) ════════════════════════
struct BattInfo {
  bool    present  = false;
  bool    charging = false;
  float   volts    = 0.f;
  uint8_t pct      = 0;
};
BattInfo batt;

static float boardSocFromV(float v) {
  static const float OCV_V[12] = { 3.30f, 3.50f, 3.61f, 3.69f, 3.73f, 3.77f, 3.80f, 3.84f, 3.90f, 3.97f, 4.06f, 4.18f };
  static const float OCV_P[12] = { 0, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100 };
  if (v <= OCV_V[0]) return 0.f;
  if (v >= OCV_V[11]) return 100.f;
  for (int i = 1; i < 12; i++) {
    if (v < OCV_V[i]) {
      return OCV_P[i - 1] + (OCV_P[i] - OCV_P[i - 1]) * (v - OCV_V[i - 1]) / (OCV_V[i] - OCV_V[i - 1]);
    }
  }
  return 100.f;
}

void boardBattUpdate() {
  uint16_t s[32];
  for (int i = 0; i < 32; i++) {
    s[i] = analogReadMilliVolts(PIN_BATT);
    delayMicroseconds(120);
  }
  std::sort(s, s + 32);
  uint32_t sum = 0;
  for (int i = 4; i < 28; i++) sum += s[i];
  float v = (sum / 24.f) / 1000.f * BATT_DIVIDER;

  batt.present = (v > 2.80f && v < 4.65f);
  if (!batt.present) {
    batt.volts = 0.f;
    batt.pct = 0;
    batt.charging = false;
    return;
  }
  // Exponential smoothing when already initialized
  if (batt.volts < 1.f) batt.volts = v;
  else batt.volts = batt.volts * 0.75f + v * 0.25f;

  batt.charging = (batt.volts > 4.21f);
  // Slight load compensation (~0.05V under active LCD)
  float soc = boardSocFromV(batt.volts + (batt.charging ? 0.f : 0.05f));
  batt.pct = (uint8_t)constrain((int)lroundf(soc), 0, 100);
}

// ═══ XPT2046 Resistive Touch + 5-Point Calibration (shared NVS "wsboard") ═══
struct TouchCal { float a, b, c, d, e, f; uint8_t flip; uint8_t ok; };
static TouchCal bCal = {};

struct TouchEvent {
  uint8_t  type; // 1 = down, 2 = move, 3 = up
  int16_t  x, y;
  uint32_t ms;
};
QueueHandle_t boardTouchQ = nullptr;
volatile bool boardTouchDown = false;
volatile int16_t boardTouchX = 0, boardTouchY = 0;

static uint16_t xptTransfer(uint8_t cmd) {
  for (int i = 7; i >= 0; i--) {
    digitalWrite(PIN_TP_MOSI, (cmd >> i) & 1);
    digitalWrite(PIN_TP_CLK, HIGH);
    delayMicroseconds(1);
    digitalWrite(PIN_TP_CLK, LOW);
  }
  digitalWrite(PIN_TP_MOSI, LOW);
  uint16_t v = 0;
  for (int i = 0; i < 16; i++) {
    digitalWrite(PIN_TP_CLK, HIGH);
    delayMicroseconds(1);
    v = (v << 1) | digitalRead(PIN_TP_MISO);
    digitalWrite(PIN_TP_CLK, LOW);
  }
  return (v >> 3) & 0xFFF;
}

static int med5(int* v) { std::sort(v, v + 5); return v[2]; }

static bool xptReadRaw(int& rx, int& ry) {
  if (digitalRead(PIN_TP_IRQ)) return false;
  digitalWrite(PIN_TP_CS, LOW);
  int z1 = xptTransfer(0xB1);
  int z2 = xptTransfer(0xC1);
  int z  = z1 + 4095 - z2;
  bool ok = z > 350;
  if (ok) {
    int xs[5], ys[5];
    xptTransfer(0xD1);
    for (int i = 0; i < 5; i++) xs[i] = xptTransfer(0xD1);
    xptTransfer(0x91);
    for (int i = 0; i < 5; i++) ys[i] = xptTransfer(0x91);
    rx = med5(xs);
    ry = med5(ys);
  }
  xptTransfer(0xD0);
  digitalWrite(PIN_TP_CS, HIGH);
  return ok && !digitalRead(PIN_TP_IRQ);
}

static bool touchReadXY(int& x, int& y) {
  int rx, ry;
  if (!xptReadRaw(rx, ry)) return false;
  float fx = bCal.a * rx + bCal.b * ry + bCal.c;
  float fy = bCal.d * rx + bCal.e * ry + bCal.f;
  if (bCal.flip != bFlip) {
    fx = 319.f - fx;
    fy = 239.f - fy;
  }
  x = constrain((int)lroundf(fx), 0, 319);
  y = constrain((int)lroundf(fy), 0, 239);
  return true;
}

static void boardTouchTask(void*) {
  bool was = false;
  uint8_t miss = 0;
  int lx = 0, ly = 0;
  float sx = 0, sy = 0;
  for (;;) {
    int x = 0, y = 0;
    bool down = bCal.ok && touchReadXY(x, y);
    uint32_t t = millis();
    if (down) {
      miss = 0;
      if (!was) { sx = x; sy = y; }
      else      { sx += (x - sx) * 0.55f; sy += (y - sy) * 0.55f; }
      x = (int)sx; y = (int)sy;
      boardTouchX = x; boardTouchY = y;
      if (!was) {
        was = true; lx = x; ly = y;
        TouchEvent e = { 1, (int16_t)x, (int16_t)y, t };
        xQueueSend(boardTouchQ, &e, 0);
        boardTouchDown = true;
      } else if (abs(x - lx) >= 3 || abs(y - ly) >= 3) {
        lx = x; ly = y;
        TouchEvent e = { 2, (int16_t)x, (int16_t)y, t };
        xQueueSend(boardTouchQ, &e, 0);
      }
    } else if (was && ++miss >= 3) {
      was = false;
      TouchEvent e = { 3, (int16_t)lx, (int16_t)ly, t };
      xQueueSend(boardTouchQ, &e, 0);
      boardTouchDown = false;
    }
    vTaskDelay(pdMS_TO_TICKS(was ? 8 : 12));
  }
}

void audioTriggerUiClick(); // forward decl from m_audio.h

static bool boardCalibrateTouch() {
  TFT_eSprite cs(&tft);
  cs.setColorDepth(16);
  if (!cs.createSprite(320, 60)) return false;

  static const int16_t TX[5] = { 32, 288, 288, 32, 160 };
  static const int16_t TY[5] = { 30, 30, 210, 210, 120 };
  float RX[5], RY[5];

  auto drawCalScreen = [&](int idx, int attempt, bool done) {
    for (int by = 0; by < 240; by += 60) {
      cs.fillSprite(COL_BG);
      if (done) {
        cs.setTextDatum(MC_DATUM);
        cs.setTextFont(4);
        cs.setTextColor(COL_GREEN, COL_BG);
        cs.drawString("Touch bereit!", 160, 120 - by);
      } else {
        cs.setTextDatum(MC_DATUM);
        cs.setTextFont(2);
        cs.setTextColor(COL_TEXT, COL_BG);
        int ty = (idx == 4) ? 168 : 112;
        cs.drawString(attempt ? "Bitte genauer antippen" : "Kreuz antippen", 160, ty - by);
        cs.setTextColor(COL_MUTED, COL_BG);
        cs.drawString(String(idx + 1) + " / 5", 160, ty + 20 - by);
        int px = TX[idx], py = TY[idx] - by;
        if (py >= -16 && py < 76) {
          cs.drawFastHLine(px - 12, py, 25, COL_ACCENT);
          cs.drawFastVLine(px, py - 12, 25, COL_ACCENT);
          cs.drawCircle(px, py, 6, COL_CORAL);
          cs.fillCircle(px, py, 2, COL_TEXT);
        }
      }
      boardPushSprite(cs, 0, by);
    }
    boardWaitIdle();
  };

  boardBlWrite(200);
  for (int attempt = 0; attempt < 3; attempt++) {
    for (int i = 0; i < 5; i++) {
      drawCalScreen(i, attempt, false);
      int good = 0; long sx = 0, sy = 0;
      uint32_t t0 = millis();
      uint32_t limit = (attempt == 0 && i == 0) ? 20000 : 60000;
      while (good < 8) {
        int rx, ry;
        if (xptReadRaw(rx, ry)) { sx += rx; sy += ry; good++; }
        else { good = 0; sx = sy = 0; }
        if (good == 0 && millis() - t0 > limit) {
          Serial.println("[touch] calibration timeout, skipped");
          cs.deleteSprite();
          return false;
        }
        delay(10);
      }
      RX[i] = sx / 8.f;
      RY[i] = sy / 8.f;
      uint32_t up = millis(), held = up;
      while (millis() - up < 150) {
        if (!digitalRead(PIN_TP_IRQ)) up = millis();
        if (millis() - held > 8000) { cs.deleteSprite(); return false; }
        delay(5);
      }
    }

    double m[3][3] = {}, vx[3] = {}, vy[3] = {};
    for (int i = 0; i < 5; i++) {
      double r[3] = { RX[i], RY[i], 1.0 };
      for (int j = 0; j < 3; j++) {
        for (int k = 0; k < 3; k++) m[j][k] += r[j] * r[k];
        vx[j] += r[j] * TX[i];
        vy[j] += r[j] * TY[i];
      }
    }
    double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
               - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
               + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    if (fabs(det) < 1e-9) continue;

    auto solve = [&](double* v, double* o) {
      for (int c = 0; c < 3; c++) {
        double t[3][3];
        memcpy(t, m, sizeof t);
        for (int r = 0; r < 3; r++) t[r][c] = v[r];
        o[c] = (t[0][0] * (t[1][1] * t[2][2] - t[1][2] * t[2][1])
              - t[0][1] * (t[1][0] * t[2][2] - t[1][2] * t[2][0])
              + t[0][2] * (t[1][0] * t[2][1] - t[1][1] * t[2][0])) / det;
      }
    };
    double ox[3], oy[3];
    solve(vx, ox);
    solve(vy, oy);

    float err = 0;
    for (int i = 0; i < 5; i++) {
      float ex = ox[0] * RX[i] + ox[1] * RY[i] + ox[2] - TX[i];
      float ey = oy[0] * RX[i] + oy[1] * RY[i] + oy[2] - TY[i];
      err = max(err, sqrtf(ex * ex + ey * ey));
    }
    Serial.printf("[touch] calibration max err = %.1f px\n", err);
    if (err > 18.f) continue;

    bCal = { (float)ox[0], (float)ox[1], (float)ox[2],
             (float)oy[0], (float)oy[1], (float)oy[2], bFlip, 1 };
    Preferences q;
    q.begin("wsboard", false);
    q.putBytes("cal", &bCal, sizeof bCal);
    q.end();

    drawCalScreen(0, 0, true);
    delay(500);
    cs.deleteSprite();
    return true;
  }
  cs.deleteSprite();
  return false;
}

void boardTouchInit() {
  pinMode(PIN_TP_CLK, OUTPUT);  digitalWrite(PIN_TP_CLK, LOW);
  pinMode(PIN_TP_MOSI, OUTPUT); digitalWrite(PIN_TP_MOSI, LOW);
  pinMode(PIN_TP_CS, OUTPUT);   digitalWrite(PIN_TP_CS, HIGH);
  pinMode(PIN_TP_MISO, INPUT);
  pinMode(PIN_TP_IRQ, INPUT);
  digitalWrite(PIN_TP_CS, LOW); xptTransfer(0xD0); digitalWrite(PIN_TP_CS, HIGH);

  {
    Preferences q;
    q.begin("wsboard", true);
    if (q.getBytesLength("cal") == sizeof bCal) q.getBytes("cal", &bCal, sizeof bCal);
    q.end();
  }
  bool forceCal = !digitalRead(PIN_BOOT_KEY);
  if (!bCal.ok || forceCal) {
    boardCalibrateTouch();
  }
  boardTouchQ = xQueueCreate(48, sizeof(TouchEvent));
  xTaskCreatePinnedToCore(boardTouchTask, "touch", 4096, nullptr, 3, nullptr, 1);
}

// ═══ BOOT Button Poll (short press -> true) ═════════════════════════════════
bool boardBootShortPress() {
  static bool seenRelease = false, down = false;
  static uint32_t t0 = 0;
  bool pressed = !digitalRead(PIN_BOOT_KEY);
  if (!seenRelease) {
    if (!pressed) seenRelease = true;
    return false;
  }
  if (pressed && !down) {
    down = true;
    t0 = millis();
  } else if (!pressed && down) {
    down = false;
    if (millis() - t0 > 35 && millis() - t0 < 2000) return true;
  }
  return false;
}

// ═══ Board Init & Display Helpers ═══════════════════════════════════════════
void boardFlipToggle() {
  boardWaitIdle();
  bFlip ^= 1;
  Preferences q;
  q.begin("wsboard", false);
  q.putUChar("flip", bFlip);
  q.end();
  boardApplyOrient();
}

void boardForceRecalibrate() {
  Preferences q;
  q.begin("wsboard", false);
  q.remove("cal");
  q.end();
  delay(80);
  ESP.restart();
}

void boardInit() {
  {
    Preferences q;
    q.begin("wsboard", true);
    bFlip    = q.getUChar("flip", 0) ? 1 : 0;
    bLcdKind = q.getUChar("lk", 255);
    bLcdInv  = q.getUChar("li", 0);
    bLcdMir  = q.getUChar("lm", 0);
    bLcdMhz  = q.getUChar("mhz", 40);
    q.end();
    if (bLcdKind > 1) bLcdKind = 255;
    bLcdMhz = constrain(bLcdMhz, 8, 80);
  }
  pinMode(PIN_BOOT_KEY, INPUT_PULLUP);
  for (int p : { PIN_LED_R, PIN_LED_G, PIN_LED_B }) {
    pinMode(p, OUTPUT);
    digitalWrite(p, HIGH); // Active LOW -> off
  }
  analogSetAttenuation(ADC_11db);
  boardBlWrite(0);
  boardPanelInit();
  boardTouchInit();
  boardBattUpdate();
}
