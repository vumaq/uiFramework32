// The screen (uiFramework32): the Waveshare ESP32-S3-Touch-AMOLED-1.8's AMOLED (SH8601, or CO5300 on the V2 board),
// in landscape, double buffered. Core 1 draws the next frame into fb while core 0 sends the finished one to the panel
// (Arduino_GFX only sets the panel up; frames go through this pipelined sender, which byte-swaps the next chunk into
// one DMA buffer while the other is going out, and can send a frame grey).
//
//   ui32::panelStart(v2, brightness);       // at start-up, once Wire knows which board it is
//   ... draw into ui32::fb at ui32::idx(x, y) ...
//   ui32::present();                        // send it (and swap: fbOut is what was sent)
//   ui32::wantBrightness = 128;             // 0-255, applied with the next frame
//   ui32::sendScreenshot(USBSerial);        // the last frame, for tools/screenshot.py
//
// Video (tube32): a smaller frame, sw x sh in the panel's own layout (rows of sw, sh of them), scaled up to the whole
// screen as it's sent (each pixel repeated: the nearest), with no full-size frame drawn at all:
//   ui32::presentScaled(buf, sw, sh, be);   // buf must stay as it is until the next present; be: its pixels are
//                                           //   already big-endian, as the panel takes them (quicker: none to swap)
//   ui32::presentHalf(buf);                 // (NW / 2) x (W / 2): each pixel as four
//   ui32::copyLastFrame(dst);               // the last frame sent, at full size (either kind)
#pragma once
#include <Arduino.h>
#include "esp_heap_caps.h"
#include "driver/spi_master.h"
#include "Arduino_GFX_Library.h"
#include "ui32_pins.h"

#ifndef UI32_FLUSH_CORE
#define UI32_FLUSH_CORE 0  // the core frames are sent from
#endif
#ifndef UI32_QSPI_HZ
#define UI32_QSPI_HZ 40000000  // the panel link's speed
#endif

namespace ui32 {

static const int W = LCD_HEIGHT, H = LCD_WIDTH;  // landscape: 448 x 368
static const int NW = LCD_WIDTH;                 // the panel's own (portrait) row length

// ---- colours (RGB565) ----
static inline constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}
static inline uint16_t mix(uint16_t dst, uint16_t src, uint32_t a) {  // src over dst, a 0-255
  uint32_t a5 = (a + 4) >> 3;  // 0..32
  uint32_t fg = src, bg = dst;
  fg = (fg | fg << 16) & 0x07E0F81F;
  bg = (bg | bg << 16) & 0x07E0F81F;
  bg += (((fg - bg) * a5) >> 5);
  bg &= 0x07E0F81F;
  return (uint16_t)(bg | bg >> 16);
}
static inline uint16_t toGrey(uint16_t c) {
  uint32_t r = (c >> 11) << 3, g = ((c >> 5) & 0x3F) << 2, b = (c & 0x1F) << 3;
  uint32_t y = (r * 77 + g * 150 + b * 29) >> 8;
  return ((y >> 3) << 11) | ((y >> 2) << 5) | (y >> 3);
}

// ---- the frame buffers ----
// landscape (x, y) lives at the panel's row (W-1-x), column y
static inline size_t idx(int x, int y) { return (size_t)(W - 1 - x) * NW + y; }
uint16_t *fb = nullptr;     // being drawn
uint16_t *fbOut = nullptr;  // being sent / last sent
SemaphoreHandle_t bufferFree, frameReady;
uint16_t *volatile frameToSend = nullptr;
volatile bool monoFrame = false;     // send the next frames grey
volatile bool halfFrame = false;     // frameToSend is a smaller frame (presentScaled)
const uint16_t *volatile lastHalf = nullptr;  // the last frame sent, when it was a smaller one
// for a smaller frame: which of its columns each of the panel's is, and which of its rows (times its row length)
uint16_t scaleCol[NW];
uint8_t scaleRep[NW];  // how many of the panel's columns each of its own fills (1 or 2: it's never more than twice)
uint32_t scaleRow[W];
int scaledW = 0, scaledH = 0;
volatile bool scaledBE = false;
volatile int wantBrightness = 0;     // 0-255
volatile uint32_t framesSent = 0, flushUsTotal = 0;
volatile uint32_t fillUsTotal = 0, waitUsTotal = 0;  // of the sending: getting pixels ready, waiting for the link
Arduino_DataBus *bus = nullptr;
Arduino_OLED *display = nullptr;  // SH8601 / CO5300: only for setting the panel up

// ---- sending frames ----
static const int CHUNK = 8192;  // pixels per transfer
spi_device_handle_t panelSpi;
uint16_t *txBuf[2];
int panelColOffset = 0;  // 16 on the V2 (CO5300) panel

bool panelBegin() {
  spi_device_interface_config_t c = {};
  c.command_bits = 8;
  c.address_bits = 24;
  c.mode = 0;
  c.clock_source = SPI_CLK_SRC_DEFAULT;
  c.clock_speed_hz = UI32_QSPI_HZ;
  c.spics_io_num = -1;  // chip select by hand: it stays low for the whole frame
  c.flags = SPI_DEVICE_HALFDUPLEX;
  c.queue_size = 2;
  if (spi_bus_add_device(SPI2_HOST, &c, &panelSpi) != ESP_OK) return false;
  for (int i = 0; i < 2; i++) {
    txBuf[i] = (uint16_t *)heap_caps_aligned_alloc(16, CHUNK * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!txBuf[i]) return false;
  }
  return true;
}

static void panelCmd(uint8_t reg, const uint8_t *data, int n) {  // n <= 4
  spi_transaction_t t = {};
  t.flags = (n ? SPI_TRANS_USE_TXDATA : 0) | SPI_TRANS_MULTILINE_CMD | SPI_TRANS_MULTILINE_ADDR;
  t.cmd = 0x02;
  t.addr = (uint32_t)reg << 8;
  if (n) memcpy(t.tx_data, data, n);
  t.length = n * 8;
  digitalWrite(LCD_CS, LOW);
  spi_device_polling_transmit(panelSpi, &t);
  digitalWrite(LCD_CS, HIGH);
}

static void panelWindow() {
  uint16_t x0 = panelColOffset, x1 = panelColOffset + LCD_WIDTH - 1, y1 = LCD_HEIGHT - 1;
  uint8_t ca[4] = {(uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1};
  uint8_t ra[4] = {0, 0, (uint8_t)(y1 >> 8), (uint8_t)y1};
  panelCmd(0x2A, ca, 4);       // column range
  panelCmd(0x2B, ra, 4);       // row range
  panelCmd(0x2C, nullptr, 0);  // memory write
}

// a pixel of the last frame sent (i: its place in the panel's own layout, as idx gives)
static inline uint16_t lastPixel(size_t i) {
  if (!lastHalf) return fbOut[i];
  uint16_t v = lastHalf[scaleRow[i / NW] + scaleCol[i % NW]];
  return scaledBE ? __builtin_bswap16(v) : v;
}

uint16_t rowIn[NW], rowOut[NW + 2];  // (internal RAM: a smaller frame's row, and it scaled up and swapped)
uint32_t rowFrom = UINT32_MAX;

IRAM_ATTR void sendFrame(const uint16_t *buf, bool mono = false, bool half = false) {
  rowFrom = UINT32_MAX;
  spi_device_acquire_bus(panelSpi, portMAX_DELAY);
  panelWindow();
  static spi_transaction_ext_t tr[2];
  const size_t total = (size_t)W * H;
  size_t done = 0;
  int k = 0, inflight = 0;
  digitalWrite(LCD_CS, LOW);
  while (done < total) {
    int b = k & 1;
    if (inflight == 2) {  // wait for the transfer that used this buffer
      uint32_t w0 = micros();
      spi_transaction_t *r;
      spi_device_get_trans_result(panelSpi, &r, portMAX_DELAY);
      inflight--;
      waitUsTotal += micros() - w0;
    }
    uint32_t f0 = micros();
    size_t n = min((size_t)CHUNK, total - done);
    uint16_t *dst = txBuf[b];
    const uint16_t *src = buf + done;
    if (half)  // a smaller frame: a row at a time (each row of its own read once, in one go, scaled once)
      for (size_t p = done, end = done + n, o = 0; p < end;) {
        size_t row = p / NW, col = p % NW, m = min(end - p, (size_t)NW - col);
        uint32_t from = scaleRow[row];
        if (from != rowFrom) {
          rowFrom = from;
          memcpy(rowIn, buf + from, scaledW * 2);
          if (!scaledBE)
            for (int c = 0; c < scaledW; c++) rowIn[c] = __builtin_bswap16(rowIn[c]);
          if (scaledW * 2 == NW) {  // exactly twice: each pixel as a pair, a word at a time
            uint32_t *o = (uint32_t *)rowOut;
            for (int c = 0; c < scaledW; c++) o[c] = rowIn[c] * 0x10001u;
          } else {  // each pixel once or twice (written twice either way; the next one goes over the second)
            uint16_t *o = rowOut;
            for (int c = 0; c < scaledW; c++) {
              uint16_t v = rowIn[c];
              o[0] = v, o[1] = v;
              o += scaleRep[c];
            }
          }
        }
        memcpy(dst + o, rowOut + col, m * 2);
        o += m, p += m;
      }
    else if (mono)
      for (size_t i = 0; i < n; i++) dst[i] = __builtin_bswap16(toGrey(src[i]));
    else
      for (size_t i = 0; i < n; i++) dst[i] = __builtin_bswap16(src[i]);
    fillUsTotal += micros() - f0;
    spi_transaction_ext_t &t = tr[b];
    memset(&t, 0, sizeof t);
    if (k == 0) {
      t.base.flags = SPI_TRANS_MODE_QIO;
      t.base.cmd = 0x32;
      t.base.addr = 0x003C00;
    } else {  // carry on: no command or address, just pixels
      t.base.flags = SPI_TRANS_MODE_QIO | SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR | SPI_TRANS_VARIABLE_DUMMY;
    }
    t.base.tx_buffer = dst;
    t.base.length = n * 16;
    spi_device_queue_trans(panelSpi, &t.base, portMAX_DELAY);
    inflight++;
    done += n;
    k++;
  }
  while (inflight--) {
    spi_transaction_t *r;
    spi_device_get_trans_result(panelSpi, &r, portMAX_DELAY);
  }
  digitalWrite(LCD_CS, HIGH);
  spi_device_release_bus(panelSpi);
}

void panelBrightness(uint8_t v) {
  spi_device_acquire_bus(panelSpi, portMAX_DELAY);
  panelCmd(0x51, &v, 1);
  spi_device_release_bus(panelSpi);
}

void flushTask(void *) {
  int lastBrightness = -1;
  for (;;) {
    xSemaphoreTake(frameReady, portMAX_DELAY);
    uint32_t t0 = micros();
    sendFrame(frameToSend, monoFrame, halfFrame);
    if (wantBrightness != lastBrightness) {
      lastBrightness = wantBrightness;
      panelBrightness(lastBrightness);
    }
    flushUsTotal += micros() - t0;
    framesSent++;
    xSemaphoreGive(bufferFree);
    vTaskDelay(1);  // let core 0's idle task (and the watchdog) breathe
  }
}

// the frame drawn in fb goes out; fb is then the other buffer (holding the frame before)
void present() {
  xSemaphoreTake(bufferFree, portMAX_DELAY);  // the previous frame has gone out
  uint16_t *done = fb;
  fb = fbOut;
  fbOut = done;
  frameToSend = done;
  halfFrame = false, lastHalf = nullptr;
  xSemaphoreGive(frameReady);
}

// a smaller frame (sw x sh, the panel's layout) goes out at the whole screen's size (fb and fbOut stay as they are)
void presentScaled(const uint16_t *buf, int sw, int sh, bool be = false) {
  xSemaphoreTake(bufferFree, portMAX_DELAY);  // (the frame before has gone: the maps are free to change)
  sw = constrain(sw, NW / 2, NW), sh = constrain(sh, W / 2, W);  // (never more than twice)
  if (sw != scaledW || sh != scaledH) {
    scaledW = sw, scaledH = sh;
    memset(scaleRep, 0, sizeof scaleRep);
    for (int c = 0; c < NW; c++) scaleCol[c] = c * sw / NW, scaleRep[scaleCol[c]]++;
    for (int r = 0; r < W; r++) scaleRow[r] = (uint32_t)(r * sh / W) * sw;
  }
  scaledBE = be;
  frameToSend = (uint16_t *)buf;
  halfFrame = true, lastHalf = buf;
  xSemaphoreGive(frameReady);
}
void presentHalf(const uint16_t *buf, bool be = false) { presentScaled(buf, NW / 2, W / 2, be); }

// the last frame sent, at full size, into dst (W x H pixels, the panel's layout)
void copyLastFrame(uint16_t *dst) {
  if (!lastHalf) {
    memcpy(dst, fbOut, (size_t)W * H * 2);
    return;
  }
  for (size_t row = 0; row < (size_t)W; row++)
    for (size_t col = 0; col < (size_t)NW; col++) dst[row * NW + col] = lastPixel(row * NW + col);
}

// set the panel up (v2: the CO5300 board), allocate the frame buffers and start sending from core 0.
// false if something failed (said on log)
bool panelStart(bool v2, uint8_t brightness, Print &log) {
  bool ok = true;
  bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3, true);
  if (v2) display = new Arduino_CO5300(bus, GFX_NOT_DEFINED, 0, LCD_WIDTH, LCD_HEIGHT, 16, 0, 0, 0);
  else display = new Arduino_SH8601(bus, GFX_NOT_DEFINED, 0, LCD_WIDTH, LCD_HEIGHT);
  if (!display->begin(UI32_QSPI_HZ)) log.println("display init failed"), ok = false;
  display->fillScreen(0);
  display->setBrightness(brightness);
  wantBrightness = brightness;
  panelColOffset = v2 ? 16 : 0;
  if (!panelBegin()) log.println("panel sender init failed"), ok = false;
  size_t bytes = (size_t)W * H * 2;
  fb = (uint16_t *)heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_SPIRAM);
  fbOut = (uint16_t *)heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_SPIRAM);
  if (!fb || !fbOut) log.println("out of PSRAM for frame buffers"), ok = false;
  bufferFree = xSemaphoreCreateBinary();
  frameReady = xSemaphoreCreateBinary();
  xSemaphoreGive(bufferFree);
  xTaskCreatePinnedToCore(flushTask, "flush", 4096, nullptr, 3, nullptr, UI32_FLUSH_CORE);
  return ok;
}

// the last frame sent, over serial: "SHOT <w> <h>", then its RGB565 pixels row by row (tools/screenshot.py)
void sendScreenshot(Stream &out) {
  xSemaphoreTake(bufferFree, portMAX_DELAY);  // fbOut now holds the last frame sent
  out.printf("SHOT %d %d\n", W, H);
  static uint16_t row[W];
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) row[x] = lastPixel(idx(x, y));
    const uint8_t *p = (const uint8_t *)row;
    size_t left = sizeof row;
    while (left) {
      size_t n = out.write(p, left);
      if (!n) delay(1);
      p += n;
      left -= n;
    }
  }
  out.flush();
  xSemaphoreGive(bufferFree);
}

}  // namespace ui32
