// The long press that opens a board's settings (uiFramework32): hold the screen (or a button) for 3 seconds. Past
// 0.4 s it's no longer a tap, and the screen fades to a fifth of its brightness as the hold goes on, so you know
// it's counting; at 3 s it fires, and letting go then does nothing.
//
//   ui32::Hold hold;                        // one per touch screen or button
//   // every time the touch is read:
//   switch (hold.update(down, allowed)) {  // allowed: whether a hold may count now (not a touch that only wakes
//     case ui32::Hold::HELD: ...            //   the screen, not with the settings already open)
//     case ui32::Hold::LET_GO: ...          // let go before 3 s: a tap (or, with hold.heldMs(), a shorter hold)
//   }
//   // while working out the brightness:
//   b = hold.fade(b);                       // fading as it's held (b unchanged otherwise)
//
// What a hold does (a chime, the setup network, a settings screen) is up to the project.
#pragma once
#include <Arduino.h>

namespace ui32 {

struct Hold {
  uint32_t holdMs = 3000;   // how long it's held to fire
  uint32_t tapMs = 400;     // longer than this, it isn't a tap: the fade starts
  float fadeTo = 0.2f;      // the brightness it fades to, as a share of where it was

  enum Event { NONE, HELD, LET_GO };

  // down: a finger on it (or the button pressed); allowed: whether a hold counts now
  Event update(bool down, bool allowed, uint32_t now = millis()) {
    if (down) {
      if (!downAt) downAt = now ? now : 1, fired = false;  // (never 0, which means up)
      counting = allowed && !fired;
      if (counting && since(now) >= holdMs) {
        fired = true;
        counting = false;
        return HELD;
      }
      return NONE;
    }
    if (!downAt) return NONE;
    lastMs = since(now);
    downAt = 0;
    counting = false;
    return fired ? NONE : LET_GO;  // (after a hold, letting go does nothing)
  }

  // held past a tap, on its way to firing (the screen fades, and a tap underway is cancelled)
  bool holding(uint32_t now = millis()) const { return counting && downAt && since(now) >= tapMs; }
  // 0 at the start of the hold to 1 as it fires
  float progress(uint32_t now = millis()) const {
    return holding(now) ? min(1.0f, (float)since(now) / holdMs) : 0;
  }
  // a brightness, faded for the hold so far (at least 1, so it never goes dark)
  int fade(int b, uint32_t now = millis()) const {
    return holding(now) ? max(1, (int)lroundf(b * (1 - (1 - fadeTo) * progress(now)))) : b;
  }
  bool down() const { return downAt != 0; }
  uint32_t heldMs() const { return lastMs; }  // after LET_GO: how long it was down

 private:
  // how long it's been down, never less than 0 (the time read before it went down can be a moment earlier)
  uint32_t since(uint32_t now) const {
    int32_t d = (int32_t)(now - downAt);
    return d > 0 ? d : 0;
  }
  volatile uint32_t downAt = 0;
  volatile bool counting = false;
  bool fired = false;
  uint32_t lastMs = 0;
};

}  // namespace ui32
