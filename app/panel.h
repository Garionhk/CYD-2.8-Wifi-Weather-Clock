// ===========================================================================
// panel.h  --  which controller is behind the glass, decided at RUN time
// ===========================================================================
//
// WHY THIS EXISTS
//   ESP32-2432S028R is one part number covering two panels: earlier boards
//   carry an ILI9341, later ones an ST7789, behind identical silkscreen, an
//   identical pin map and an identical connector. Nothing readable over this
//   wiring says which one you are holding, and the wrong driver produces no
//   error at all -- just a screen that is blank, white, or noise.
//
//   That is the same argument that made colour inversion a setting in v2.2.1,
//   only worse: with the wrong polarity you can at least SEE the settings page
//   address painted on the panel. With the wrong controller you see nothing.
//
// WHY IT IS POSSIBLE AT ALL
//   TFT_eSPI picks its driver at compile time -- one *_Defines.h, one *_Init.h
//   and one *_Rotation.h, chosen by #elif chains -- so a build has exactly one
//   driver in it and you cannot have both. But the two drivers turn out to
//   differ in almost nothing. Every macro the library's runtime paths use is
//   byte-identical between ILI9341_Defines.h and ST7789_Defines.h:
//
//     CASET 0x2A   PASET 0x2B   RAMWR 0x2C   MADCTL 0x36
//     INVON 0x21   INVOFF 0x20  SWRST  0x01
//     MAD_MY 0x80  MAD_MX 0x40  MAD_MV 0x20  MAD_ML 0x10  MAD_BGR 0x08
//
//   Both are MIPI DCS parts driving 240x320. Across the whole library exactly
//   two things differ at run time:
//
//     1. the initialisation sequence, sent once at tft.init()
//     2. the MADCTL byte setRotation() writes -- 0x28 on the ILI9341 against
//        0x68 on the ST7789 at rotation 1, a difference of one MX bit, which
//        is why a mismatched panel comes out mirrored rather than blank
//
//   (The only other driver-conditional code in TFT_eSPI.cpp is inside
//   readPixel/readRect. Nothing here reads pixels back.)
//
//   So: build with one driver, and if the device says it has the other panel,
//   re-initialise it by hand and fix up MADCTL afterwards. Both sequences are
//   vendored into panel.cpp as byte tables. That is deliberate -- see there.
//
// WHAT THE OWNER DOES
//   Two ways to change it, and both have to work with a screen showing
//   nothing, because that is the entire symptom:
//
//     - The settings page. The setup AP is an OPEN network named CYD-Setup-...,
//       so it can be found by scanning and joined without reading anything off
//       the panel.
//     - A long touch held from boot (panel_bootGesture below), for when WiFi is
//       not an option either. The on-board LED answers, since the panel can't.
// ===========================================================================

#pragma once

#include <Arduino.h>
#include "board.h"

// Panel identities are the CYD_PANEL_* values from board.h -- 7789 and 9341 --
// so the board profile, the stored setting, the compile-time check and the NVS
// record all speak one vocabulary, and a hex dump of NVS is readable.

// tft.init(), then the patch if the stored panel is not the compiled-in one,
// then rotation and colour inversion. Everything the display needs before the
// first pixel, in the order it has to happen. Leaves the backlight alone: the
// caller turns it on afterwards, so none of this is visible.
void panel_begin();

// True when the device is running a panel other than the one this firmware was
// built for -- i.e. when the patch above was applied.
bool panel_isPatched();

// "ST7789" / "ILI9341" for logs and the settings page.
const char* panel_name(uint16_t panelId);

// Blind recovery: a finger held from boot for PANEL_SWITCH_HOLD_MS switches the
// device to the other panel controller and restarts. Call it after touch_begin
// and BEFORE anything that needs the screen -- the touch calibration wizard in
// particular, which is unusable on a panel that shows nothing.
//
// Returns immediately (a few ms) when nobody is touching, so it costs a normal
// boot nothing. Does not return at all when it fires.
//
// On a device that has never been configured it WAITS up to
// PANEL_ARRIVE_WINDOW_MS for a finger to arrive, with the LED lit to say the
// window is open; on a configured one it takes a single sample and returns.
//
// RETURNS whether it saw a deliberate hold that ended before the switch point
// -- which is the other thing a finger held at boot has always meant: force the
// setup portal. This function now owns the only sampling loop running at that
// moment, so it has to report what it saw, or releasing at the LED warning
// would fall between the two gestures and do nothing at all. app.ino ORs it
// with the later touchHeldAtBoot() check, which still catches a finger held
// right through the filesystem mount.
bool panel_bootGesture();

// How long a hold has to last before it counts as "force the setup portal"
// rather than a knuckle on the glass. The user-facing instruction is "hold a
// finger on the panel while it boots", so anything around a second is what
// somebody following it will produce.
static const uint32_t PANEL_PORTAL_HOLD_MS = 1000;

// How long the finger has to stay down, and when the LED starts warning that
// this is about to happen. Both matter: a brief hold at boot already means
// "force the setup portal", so the two gestures have to be told apart by
// somebody who cannot see the screen. The blink at 4 s is where they separate
// -- release for the portal, hold on for the panel switch.
static const uint32_t PANEL_SWITCH_WARN_MS = 4000;
static const uint32_t PANEL_SWITCH_HOLD_MS = 8000;

// How long an unconfigured device waits for a finger to land before giving up
// and getting on with the boot. It is only ever spent on a device heading for
// the setup portal, which then waits for the user indefinitely anyway -- so it
// buys the one person who cannot see the screen, and cannot know when to press,
// a window wide enough to hit. A configured device waits zero.
static const uint32_t PANEL_ARRIVE_WINDOW_MS = 3000;
