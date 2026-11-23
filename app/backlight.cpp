#include "backlight.h"

#include "board.h"
#include "settings.h"
#include "time_manager.h"

static uint8_t  curPct    = 0;      // what is actually on the pin
static uint8_t  targetPct = 0;      // what the ramp is heading for
static uint16_t ldrSmooth = 0;
static bool     primed    = false;
static uint32_t wakeUntil = 0;
static bool     dimNow    = false;

static void writePct(uint8_t pct) {
  const uint32_t full = (1u << BL_PWM_BITS) - 1;
  ledcWrite(CYD_TFT_BL_PIN, (uint32_t)pct * full / 100);
}

// Eight samples because one ADC reading off this pin rattles by tens of counts.
static uint16_t readLdr() {
  uint32_t acc = 0;
  for (int i = 0; i < 8; i++) acc += analogRead(CYD_LDR_PIN);
  return (uint16_t)(acc / 8);
}

// The smoothed reading mapped onto briNight..briDay.
//
// Interpolating between two stored endpoints, rather than assuming a direction,
// is what makes this work whichever way round the sensor is wired. board.h says
// "brighter = lower reading" but that was written from the datasheet and never
// measured on a board, so ldrDark may sit above or below ldrBright and both
// have to give the same answer. They do: the two differences change sign
// together, so the ratio does not.
static uint8_t autoPct() {
  const int32_t dark   = g_settings.ldrDark;
  const int32_t bright = g_settings.ldrBright;
  const int32_t lo     = g_settings.briNight;
  const int32_t hi     = g_settings.briDay;

  // Equal endpoints have no direction to interpolate along. The settings page
  // rejects them; this is the belt to that braces, since the alternative is a
  // divide by zero on a wall clock.
  if (dark == bright) return (uint8_t)hi;

  int32_t pct = lo + ((int32_t)ldrSmooth - dark) * (hi - lo) / (bright - dark);
  const int32_t bot = lo < hi ? lo : hi;
  const int32_t top = lo < hi ? hi : lo;
  if (pct < bot) pct = bot;
  if (pct > top) pct = top;
  return (uint8_t)pct;
}

// Minutes since midnight, and a window that may run backwards through it.
static bool inDimWindow() {
  if (!g_settings.dimOn) return false;

  const uint16_t s = g_settings.dimStart;
  const uint16_t e = g_settings.dimEnd;
  if (s == e) return false;        // zero length reads as "off", not "always"

  // No NTP yet means no idea what time it is, and guessing would dim the panel
  // at the one moment somebody is standing in front of it setting the clock up.
  struct tm t;
  if (!timeManager_now(t)) return false;

  const uint16_t m = (uint16_t)(t.tm_hour * 60 + t.tm_min);
  return (s < e) ? (m >= s && m < e)      // 09:00 -> 17:00
                 : (m >= s || m < e);     // 22:00 -> 07:00, across midnight
}

static uint8_t computeTarget() {
  // A touch suspends the window rather than cancelling it: when the hold
  // expires the next tick puts the screen straight back down.
  dimNow = inDimWindow() && (int32_t)(millis() - wakeUntil) >= 0;
  if (dimNow) return g_settings.briDim;
  if (g_settings.briMode == BRI_AUTO) return autoPct();
  return g_settings.briDay;
}

void backlight_begin() {
  if (!ledcAttach(CYD_TFT_BL_PIN, BL_PWM_HZ, BL_PWM_BITS))
    Serial.printf("backlight: LEDC attach failed on GPIO%d\n", CYD_TFT_BL_PIN);

  ldrSmooth = readLdr();
  primed    = true;
  targetPct = computeTarget();

  // Straight to the target, no fade. This runs in the middle of setup(), and
  // the ramp only turns while loop() does -- fading in from here would leave
  // the panel dark through WiFi, NTP and the first fetch, which looks exactly
  // like the dead board this whole file is trying not to produce.
  curPct = targetPct;
  writePct(curPct);

  Serial.printf("backlight: %s, ldr %u -> %u%%\n",
                g_settings.briMode == BRI_AUTO ? "auto" : "fixed",
                ldrSmooth, curPct);
}

void backlight_wake() { wakeUntil = millis() + BL_WAKE_MS; }

uint16_t backlight_ldrRaw()    { return ldrSmooth; }
uint8_t  backlight_percent()   { return curPct; }
bool     backlight_dimActive() { return dimNow; }

void backlight_tick() {
  const uint32_t now = millis();

  static uint32_t lastSample = 0;
  if (now - lastSample >= BL_SAMPLE_MS) {
    lastSample = now;

    const uint16_t raw = readLdr();
    // Quarter-weight EMA. Combined with the deadband below and the ramp, this
    // is what keeps the sensor from chasing the backlight it can see.
    ldrSmooth = (uint16_t)((int32_t)ldrSmooth + ((int32_t)raw - ldrSmooth) / 4);

    const bool    wasDim = dimNow;
    const uint8_t want   = computeTarget();
    const int     drift  = (int)want - (int)targetPct;

    // The deadband is measured against the target, not the last reading, so a
    // slow dusk still gets through: the gap widens until it crosses the band
    // and then the aim moves. Entering or leaving the window skips the band
    // outright -- that is a decision, not noise.
    if (dimNow != wasDim || drift >= BL_DEADBAND_PCT || drift <= -BL_DEADBAND_PCT) {
      targetPct = want;
      Serial.printf("backlight: ldr %u -> %u%%%s\n",
                    ldrSmooth, targetPct, dimNow ? "  (dim window)" : "");
    }
  }

  static uint32_t lastRamp = 0;
  if (curPct != targetPct && now - lastRamp >= BL_RAMP_MS) {
    lastRamp = now;
    curPct += (targetPct > curPct) ? 1 : -1;
    writePct(curPct);
  }
}
