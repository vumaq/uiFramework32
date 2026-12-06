// The setup network's password (uiFramework32), for a board that makes up its own: empty for an open network, else
// 8-63 characters (WPA2). A new board makes one up (8 lowercase letters and digits, leaving out the ones easily
// mixed up: 0 o, 1 l i), which its screen shows while the network is open. One typed on the settings page is never
// shown anywhere; flashing the board over USB replaces it with a new one of the board's own (afterUsbFlash).
//
//   ui32::loadApPass(store);         // at start-up, after store.begin(...)
//   if (updater::flashedOverUsb(store)) ui32::afterUsbFlash();
//   ui32::apPass, ui32::apPassMade   // the password now, and whether the board made it up (the screen may show it)
//
// (A board with a fixed password, like valve32's, doesn't use this: see ui32_setup.h.)
#pragma once
#include <Arduino.h>
#include <Preferences.h>

namespace ui32 {

char apPass[64] = "";
bool apPassMade = false;  // the board made it up (newApPass): the screen may show it. One typed on the page it doesn't
Preferences *apStore = nullptr;
static const char AP_PASS_CHARS[] = "abcdefghjkmnpqrstuvwxyz23456789";

bool validApPass(const char *p) {
  size_t n = strlen(p);
  if (n < 8 || n > 63) return false;
  for (; *p; p++)
    if (*p < 0x21 || *p > 0x7E) return false;
  return true;
}

void saveApPass(const char *p, bool made = false) {
  strlcpy(apPass, p, sizeof apPass);
  apPassMade = made;
  if (!apStore) return;
  apStore->putString("appass", apPass);
  apStore->putBool("apmade", made);
}

void newApPass() {
  char p[9];
  for (int i = 0; i < 8; i++) p[i] = AP_PASS_CHARS[esp_random() % (sizeof AP_PASS_CHARS - 1)];
  p[8] = 0;
  saveApPass(p, true);
}

void loadApPass(Preferences &store) {
  apStore = &store;
  if (!store.isKey("appass")) newApPass();  // a new board: a password of its own
  store.getString("appass", apPass, sizeof apPass);
  if (apPass[0] && !validApPass(apPass)) apPass[0] = 0;
  if (store.isKey("apmade")) apPassMade = store.getBool("apmade", false);
  else {  // (from before this was kept) one of its own is 8 of AP_PASS_CHARS
    apPassMade = strlen(apPass) == 8;
    for (const char *c = apPass; *c; c++) apPassMade &= strchr(AP_PASS_CHARS, *c) != nullptr;
  }
}

// flashed over USB: a password typed on the page (which may be forgotten) gives way to a new one of its own
bool afterUsbFlash() {
  if (!apPass[0] || apPassMade) return false;
  newApPass();
  return true;
}

}  // namespace ui32
