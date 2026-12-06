// uiFramework32: the setup chime every board with a screen plays when a 3 s hold opens the settings (a rising
// arpeggio, weather32's demo mode chime), on the Waveshare AMOLED board's ES8311 codec over I2S, with the speaker
// amplifier enabled by GPIO 46. The codec code is weather32's (its audio.h, which also plays this chime).
//
//   ui32::chime::begin();   // in setup(): false if the codec isn't there
//   ui32::chime::play();    // when the hold opens the settings
#pragma once
#include <Wire.h>
#include <ESP_I2S.h>

namespace ui32 {
namespace chime {

const int RATE = 22050, BLOCK = 256;
const uint8_t ES8311 = 0x18;
const int PIN_MCLK = 16, PIN_BCLK = 9, PIN_WS = 45, PIN_DOUT = 8, PIN_DIN = 10, PIN_PA = 46;

I2SClass i2s;
bool ok = false;
volatile int chimeReq = 0;  // bumped for each chime

bool wr(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(ES8311);
  Wire.write(reg);
  Wire.write(v);
  return Wire.endTransmission() == 0;
}

// codec as I2S slave, MCLK = 256 x sample rate from the ESP32, 16-bit I2S, DAC to the speaker output
bool codecInit() {
  bool good = wr(0x00, 0x1F);  // reset
  delay(20);
  good &= wr(0x00, 0x00);
  good &= wr(0x00, 0x80);  // power on, slave
  if (!good) return false;
  wr(0x01, 0x3F);  // clocks on, MCLK from its pin
  wr(0x02, 0x00);  // pre-divide 1, multiply 1
  wr(0x03, 0x10);  // ADC fs mode single speed, OSR 16
  wr(0x04, 0x10);  // DAC OSR 16
  wr(0x05, 0x00);  // ADC, DAC clock dividers 1
  wr(0x06, 0x03);  // BCLK = MCLK / 4
  wr(0x07, 0x00);  // LRCK = MCLK / 256
  wr(0x08, 0xFF);
  wr(0x09, 0x0C);  // DAC input: I2S, 16 bit
  wr(0x0A, 0x0C);  // ADC output: I2S, 16 bit
  wr(0x0B, 0x00);
  wr(0x0C, 0x00);
  wr(0x10, 0x1F);  // analog: references, bias
  wr(0x11, 0x7F);
  wr(0x13, 0x10);  // output drive for the speaker amplifier
  wr(0x1B, 0x0A);
  wr(0x1C, 0x6A);
  wr(0x0D, 0x01);  // power up the analog circuits
  wr(0x0E, 0x02);
  wr(0x12, 0x00);  // DAC on
  wr(0x14, 0x1A);
  wr(0x15, 0x40);
  wr(0x37, 0x08);  // DAC: bypass the equaliser
  wr(0x45, 0x00);
  wr(0x32, 0xBF - 48 * 120 / 100);  // DAC volume: weather32's medium (52%)
  wr(0x31, 0x00);  // unmute
  return true;
}

// a decaying sine: struck with an impulse, rings at freq, falling to 1/e in `decay` seconds
struct Res {
  float y1 = 0, y2 = 0, c = 0;
  bool live = false;
  void strike(float freq, float decay, float amp) {
    float r = expf(-1.0f / (decay * RATE)), w = 2 * PI * freq / RATE;
    c = 2 * r * cosf(w);
    r2 = r * r;
    y1 = amp * sinf(w);
    y2 = 0;
    live = true;
  }
  float r2 = 0;
  inline float tick() {
    if (!live) return 0;
    float y = c * y1 - r2 * y2;
    y2 = y1;
    y1 = y;
    return y;
  }
  void check() {
    if (live && fabsf(y1) < 1e-4f && fabsf(y2) < 1e-4f) live = false;
  }
};

void task(void *) {
  static int16_t buf[BLOCK * 2];
  // C6 E6 G6 C7 rising, then a soft high E7 to finish; each a bell with a glassy octave
  static const float ARP_HZ[5] = {1046.5f, 1318.5f, 1568.0f, 2093.0f, 2637.0f};
  static const float ARP_AT[5] = {0, 0.11f, 0.22f, 0.33f, 0.52f};  // seconds after the start
  static const float ARP_AMP[5] = {0.10f, 0.10f, 0.11f, 0.13f, 0.05f};
  static Res arp[10];
  int seen = chimeReq, next = 5;
  uint32_t t = 0, silent = 0;
  bool paOn = true;
  for (;;) {
    if (chimeReq != seen) seen = chimeReq, next = 0, t = 0;
    bool any = next < 5;
    for (auto &a : arp) a.check(), any |= a.live;
    for (int i = 0; i < BLOCK; i++) {
      if (next < 5 && t++ >= (uint32_t)(ARP_AT[next] * RATE)) {
        arp[next * 2].strike(ARP_HZ[next], next == 3 ? 1.4f : 0.9f, ARP_AMP[next]);
        arp[next * 2 + 1].strike(ARP_HZ[next] * 2.0f, 0.25f, ARP_AMP[next] * 0.3f);
        next++;
      }
      float l = 0;
      for (auto &a : arp) l += a.tick();
      l = l > 1 ? 1 : l < -1 ? -1 : l * (1.5f - 0.5f * l * l);  // soft clip
      buf[i * 2] = buf[i * 2 + 1] = (int16_t)(l * 30000);
    }
    // the amplifier off after a few seconds of silence (no hiss), back on for a chime
    silent = any ? 0 : silent + 1;
    bool wantPa = silent < (uint32_t)(3 * RATE / BLOCK);
    if (wantPa != paOn) digitalWrite(PIN_PA, (paOn = wantPa) ? HIGH : LOW);
    i2s.write((uint8_t *)buf, sizeof buf);  // waits while the DMA buffers are full
  }
}

bool begin() {
  pinMode(PIN_PA, OUTPUT);
  digitalWrite(PIN_PA, LOW);
  i2s.setPins(PIN_BCLK, PIN_WS, PIN_DOUT, PIN_DIN, PIN_MCLK);
  if (!i2s.begin(I2S_MODE_STD, RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) return false;
  if (!codecInit()) return false;
  digitalWrite(PIN_PA, HIGH);
  xTaskCreatePinnedToCore(task, "chime", 4096, nullptr, 4, nullptr, 0);
  ok = true;
  return true;
}

void play() { chimeReq++; }

}  // namespace chime
}  // namespace ui32
