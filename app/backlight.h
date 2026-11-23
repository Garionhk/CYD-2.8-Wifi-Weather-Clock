// ===========================================================================
// backlight.h  --  the panel backlight: PWM, the light sensor, and the dim window
// ===========================================================================
//
// WHAT THIS REPLACES
//   The backlight used to be one digitalWrite at boot -- cydBacklightOn() in
//   board.h, called once and never touched again, so the panel sat at full
//   brightness for ever. That is fine on a desk and unpleasant on a bedroom
//   wall at 3 a.m. board.h said as much when it explained why the pin is driven
//   from code rather than by TFT_eSPI: "it leaves the door open for PWM dimming
//   off the LDR later". This is later.
//
//   board.h keeps cydBacklightOn()/Off() as the documented truth about the pin
//   and its polarity. From backlight_begin() onwards this module owns it, and
//   nothing else may write to it -- LEDC and digitalWrite on one pin disagree.
//
// THE THREE THINGS THAT DECIDE BRIGHTNESS, IN PRIORITY ORDER
//   1. The dim window, if the clock is inside it. A fixed level; the sensor is
//      not consulted at all. "Force a time range to dim" has to mean one
//      predictable level, or a lamp switched on at 2 a.m. would brighten the
//      screen -- which is the whole thing the window exists to prevent.
//   2. Automatic, if the mode is BRI_AUTO. The smoothed sensor reading mapped
//      onto briNight..briDay.
//   3. Otherwise briDay, flat.
//
// WHY IT RAMPS INSTEAD OF JUMPING
//   Not for looks. The LDR sits on the front face, next to the glass, so it
//   sees the panel's own backlight as well as the room. Sensor straight to
//   backlight is a closed loop with gain, and it oscillates: brighter output ->
//   brighter reading -> dimmer output -> dimmer reading -> brighter output. The
//   damping is three separate things and all three are needed -- an EMA on the
//   reading, a deadband so small changes do not re-aim at all, and a ramp slow
//   enough that the loop cannot chase itself round.
//
// WHY ADC1
//   CYD_LDR_PIN is GPIO34, which is ADC1. That is not an accident worth losing:
//   ADC2 stops working the moment WiFi is up, and WiFi is always up here.
// ===========================================================================

#pragma once

#include <Arduino.h>

// Attach the LEDC channel and bring the panel up. Call it where
// cydBacklightOn() used to be -- after the panel is initialised, so nothing is
// lit until there is something to light.
void backlight_begin();

// Re-aim and ramp. Cheap, and safe to call as fast as loop() runs: it does its
// own rate limiting, sampling the sensor five times a second and moving the
// output one percent every 20 ms.
void backlight_tick();

// A finger is on the glass: hold the undimmed level for BL_WAKE_MS.
//
// Called for touch_isDown() rather than for a completed tap, because the screen
// should come up the instant a finger lands. Waiting for the gesture to resolve
// would mean the thing you touched the screen to read only appears after you
// stop touching it.
void backlight_wake();

// For the settings page's live readout, which is how the two sensor endpoints
// below get set to real numbers measured in the room the clock is actually in.
uint16_t backlight_ldrRaw();     // smoothed, the same value the mapping uses
uint8_t  backlight_percent();    // what the panel is showing right now
bool     backlight_dimActive();  // inside the window, and not woken

// PWM. 5 kHz is above hearing, which matters because the backlight transistor
// on some of these boards whistles at audio frequencies. 10 bits is far finer
// than the eye needs and costs nothing.
static const uint32_t BL_PWM_HZ   = 5000;
static const uint8_t  BL_PWM_BITS = 10;

// How long a touch holds the screen up. Long enough to read a bus time, short
// enough that a brush past the panel does not light the room until morning.
static const uint32_t BL_WAKE_MS = 15000;

// Rate limits. The sensor is slow on purpose (see the feedback loop above); the
// ramp is quick enough to feel like a fade rather than a lag -- one percent
// every 20 ms is a two-second sweep across the whole range.
static const uint32_t BL_SAMPLE_MS = 200;
static const uint32_t BL_RAMP_MS   = 20;

// Ignore sensor movement smaller than this, in output percent. Without it the
// last ADC bit of noise keeps re-aiming the ramp and the panel never sits still.
static const uint8_t BL_DEADBAND_PCT = 3;
