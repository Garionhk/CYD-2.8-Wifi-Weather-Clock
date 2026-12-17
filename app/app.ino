// ===========================================================================
// CYD Clock & Weather Station -- application (ESP32-2432S028R, 2.8")
// ===========================================================================
// Five scenes on a continuous rotation, with touch: tap to advance, long press
// to pin, and a 4 s hold to re-run touch calibration (plan §6). Which scenes are
// in the rotation, and how long each holds, come from the settings page.
//
// Board facts come from board.h, display settings from TFT_eSPI's User_Setup.h
// (ST7789, TFT_INVERSION_ON, USE_HSPI_PORT, 40 MHz -- config/User_Setup_
// 2432S028R_ST7789.h.template; the ILI9341 boards use the other template and
// ran 55 MHz, docs/stage0_results.md).
// Display on HSPI, touch on VSPI: separate buses, verified together in 0.2e.
//
// Colour inversion is the one display fact that is NOT settled at compile time:
// boards under this part number ship with either polarity, so User_Setup.h sets
// the default and Settings::invert overrides it below.
//
// Touch calibration is measured on the device and kept in NVS, so it is not a
// firmware constant. See touch.h for why.

#include <WiFi.h>
#include <TFT_eSPI.h>

#include "board.h"
#include "settings.h"
#include "webconfig.h"
#include "theme.h"
#include "uitext.h"
#include "app_data.h"
#include "time_manager.h"
#include "backlight.h"
#include "panel.h"
#include "touch.h"
#include "calibrate.h"
#include "status_strip.h"
#include "scenes.h"
#include "weather.h"
#include "airquality.h"
#include "sun_moon.h"
#include "bus_eta.h"
#include "labels.h"
#include "bus.h"

// Uncomment to hold a page of every baked Chinese label on the panel at boot.
// The bus scene's Chinese is 1-bit bitmaps, and whether the threshold kept the
// interior strokes of a dense glyph is not something a test can assert.
//#define BUS_LABEL_SELFTEST

// The shared globals declared extern in the headers.
TFT_eSPI tft = TFT_eSPI();
AppData  g_data;

// ---------------------------------------------------------------------------
// Compile-time cross-checks: board.h vs the TFT_eSPI library's User_Setup.h
// ---------------------------------------------------------------------------
// Every one of these is a mistake that produces NO error at runtime -- a dead
// panel, or a touch screen stuck at 0 -- so it is worth stopping the build for.
// The Stage 0 display sketch used to carry these; the app is the only sketch
// shipped here now, so they live with it.

// The display must be on HSPI or it takes the bus the touch panel needs.
#ifndef USE_HSPI_PORT
  #error "User_Setup.h is missing '#define USE_HSPI_PORT' -- the display would take VSPI, which touch needs. Copy config/User_Setup_2432S028R_ST7789.h.template into the TFT_eSPI library."
#endif

// The panel controller named by the board profile must be the one TFT_eSPI was
// built for. ILI9341 and ST7789 CYDs are physically indistinguishable, and the
// wrong driver shows a blank, white or garbled screen without ever saying why.
#if !defined(CYD_PANEL_DRIVER)
  #error "board.h did not set CYD_PANEL_DRIVER -- app/board.h is a stale copy. Run tools/sync_shared.sh."
#elif CYD_PANEL_DRIVER == CYD_PANEL_ST7789
  #if !defined(ST7789_DRIVER) && !defined(ST7789_2_DRIVER)
    #error "board.h selects an ST7789 panel but TFT_eSPI's User_Setup.h does not define ST7789_DRIVER. Copy config/User_Setup_2432S028R_ST7789.h.template into the TFT_eSPI library -- or, if this board really is an ILI9341, set CYD_BOARD to CYD_BOARD_2432S028R in config/board.h and re-run tools/sync_shared.sh."
  #endif
#elif CYD_PANEL_DRIVER == CYD_PANEL_ILI9341
  #if !defined(ILI9341_DRIVER) && !defined(ILI9341_2_DRIVER)
    #error "board.h selects an ILI9341 panel but TFT_eSPI's User_Setup.h does not define ILI9341_DRIVER or ILI9341_2_DRIVER. Copy config/User_Setup_2432S028R.h.template into the TFT_eSPI library -- or, if this board is an ST7789, set CYD_BOARD to CYD_BOARD_2432S028R_ST7789 in config/board.h and re-run tools/sync_shared.sh."
  #endif
#else
  #error "board.h set CYD_PANEL_DRIVER to something this sketch does not know about."
#endif

// CGRAM_OFFSET belongs to the small ST7789 panels (135x240, 240x240) whose
// visible area sits inside a bigger controller memory. On this 240x320 it
// shifts the whole image off-centre and clips two edges.
#if defined(ST7789_DRIVER) && defined(CGRAM_OFFSET)
  #error "User_Setup.h defines CGRAM_OFFSET -- that is for the small ST7789 panels and pushes this 240x320 image off-centre. Remove it."
#endif

// Panel geometry, in the portrait orientation both files describe it in.
#if TFT_WIDTH != CYD_PANEL_W || TFT_HEIGHT != CYD_PANEL_H
  #error "User_Setup.h's TFT_WIDTH/TFT_HEIGHT disagree with CYD_PANEL_W/H in board.h -- one of the two files is for a different panel."
#endif

// Pin map. A stale User_Setup.h left over from the other board is the usual
// cause; the display half of it can look almost right and still be wrong.
#if TFT_MOSI != CYD_TFT_MOSI_PIN || TFT_SCLK != CYD_TFT_SCLK_PIN || \
    TFT_CS   != CYD_TFT_CS_PIN   || TFT_DC   != CYD_TFT_DC_PIN
  #error "User_Setup.h's TFT pins disagree with board.h. Copy the matching config/User_Setup_*.h.template into the TFT_eSPI library."
#endif

// Centred one-line message on the content area (boot progress).
//
// On a device that has never been provisioned these come out in English --
// settings_begin has run by now, but there is nothing stored for it to have
// read. That is the right way round: the one person guaranteed to see this
// screen is someone who has not chosen a language yet.
static void bootMessage(UiText msg) {
  tft.fillRect(0, 0, SCREEN_W, CONTENT_H, COL_BG);
  ui_draw(msg, SCREEN_W / 2, CONTENT_H / 2, LBL_CENTRE, COL_TEXT, COL_BG);
}

// How long the station has to stay down before the setup AP is raised alongside
// it. Long enough to ride out a router reboot without the AP appearing and
// vanishing; short enough that a real problem is fixable without a power cycle.
static const uint32_t AP_FALLBACK_MS = 2UL * 60 * 1000;

static bool connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(g_settings.wifiSsid.c_str(), g_settings.wifiPass.c_str());
  Serial.printf("WiFi: connecting to \"%s\"", g_settings.wifiSsid.c_str());
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
    delay(300);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf(" ok  IP %s  RSSI %d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
    return true;
  }
  Serial.println(" TIMEOUT");
  return false;
}

// Full-screen instructions for the setup portal. Everything needed to finish
// setup has to be on the panel itself -- a device that can't reach the network
// can't tell you anything any other way.
static void setupScreen(UiText headline) {
  tft.fillScreen(COL_BG);
  ui_draw(headline, SCREEN_W / 2, 30, LBL_CENTRE, COL_ACCENT, COL_BG);

  ui_draw(T_SETUP_JOIN, SCREEN_W / 2, 70, LBL_CENTRE, COL_DIM, COL_BG);
  tft.setTextColor(COL_TEXT, COL_BG);
  tft.setTextDatum(MC_DATUM);
  font_use(UI_FONT_M);
  tft.drawString(webconfig_apSsid(), SCREEN_W / 2, 95);

  ui_draw(T_SETUP_AUTO, SCREEN_W / 2, 128, LBL_CENTRE, COL_DIM, COL_BG);
  ui_draw(T_SETUP_OR,   SCREEN_W / 2, 144, LBL_CENTRE, COL_DIM, COL_BG);
  tft.setTextColor(COL_TEXT, COL_BG);
  tft.setTextDatum(MC_DATUM);
  font_use(UI_FONT_M);
  tft.drawString("http://" + webconfig_ip(), SCREEN_W / 2, 170);
}

// A finger held through boot forces the setup portal. Sampled with
// touch_readRaw rather than touch_isDown(): the gesture state machine only
// updates on touch_poll(), which has not started running yet. Ten samples so a
// single noise spike can't strand a working device in setup.
static bool touchHeldAtBoot() {
  int rx, ry, z, hits = 0;
  for (int i = 0; i < 10; i++) {
    if (touch_readRaw(rx, ry, z)) hits++;
    delay(20);
  }
  return hits >= 8;
}

// Blocking setup portal, used when nothing has ever been configured.
//
// Unlike calibrate_run(), this deliberately has NO timeout. The appliance rule
// in docs/decisions.md exists because calibration has a useful fallback (the
// default mapping). An unprovisioned device has none: no credentials means no
// WiFi, no NTP and therefore no clock, so there is nothing to fall back TO.
// A screen that says how to fix it is the most useful state available.
static void runSetupPortal() {
  webconfig_beginAP();
  setupScreen(T_SETUP_TITLE);
  Serial.println("setup: waiting for configuration (no timeout by design)");

  while (!webconfig_saved()) {
    webconfig_tick();
    backlight_tick();     // this screen can be up for hours; let it dim
    delay(5);
  }

  bootMessage(T_BOOT_SAVED);
  delay(1500);
  ESP.restart();
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== CYD clock & weather station ===");
  cydPrintBanner();

  // Settings before the first pixel. Two of them describe how the panel is to
  // be driven at all -- the colour inversion applied a few lines down, and the
  // language every message from here on is printed in -- and the calibration
  // wizard that may run in a moment is already one of those messages. Nothing
  // in settings_begin touches the display, so reading NVS this early is free.
  settings_begin();

  cydRgbLedOff();          // active LOW: powers up white and washes out the panel
  // init, the stored panel controller, rotation and the stored colour
  // inversion -- everything the display needs before the first pixel, and two
  // of the four are settings rather than build constants. See panel.h.
  panel_begin();
  tft.fillScreen(COL_BG);
  // Where cydBacklightOn() used to be, and for the same reason -- after init,
  // so nothing is lit until there is something worth lighting. backlight.cpp
  // owns the pin from here: PWM, the light sensor and the dim window.
  backlight_begin();

  // Touch early because the boot gesture below reads it, and that gesture has
  // to be answered before anything draws. The calibration wizard used to be the
  // reason for the hurry; it now waits until the device has been provisioned --
  // see further down for why -- but it still runs ahead of connectWiFi(), so it
  // never sits behind a 15 s network timeout.
  touch_begin();

  // Before the wizard, though -- and before anything else that draws. This is
  // the recovery path for a device whose panel is the controller this build
  // was not made for, and on one of those the calibration wizard is a blank
  // screen asking you to touch crosshairs you cannot see. Costs a normal boot
  // one touch sample. Does not return if the switch fires.
  //
  // It also reports a shorter hold, because it is the only thing watching the
  // panel this early and a finger held at boot has a second meaning: force the
  // setup portal, checked further down. Without this, letting go when the LED
  // starts blinking -- exactly what somebody who wanted the portal should do --
  // would land between the two gestures and do nothing.
  const bool touchAtBoot = panel_bootGesture();

  // Before the setup portal, not after: the portal's /label endpoint writes
  // here, so a first-time user configuring a bus stop needs the filesystem
  // already mounted. The first mount on a device that has never had one formats
  // the partition and takes a couple of seconds, hence the message. The
  // calibration wizard is the one thing that now comes after the portal.
  bootMessage(T_BOOT_STORAGE);
  label_begin();
#ifdef BUS_LABEL_SELFTEST
  label_selfTest(8000);
#endif

  // Forced setup is the recovery path for the one case the settings page can't
  // fix itself: the device is configured for a network that no longer exists,
  // so nothing can reach it.
  if (!g_settings.provisioned || touchAtBoot || touchHeldAtBoot()) {
    runSetupPortal();          // does not return -- restarts after a save
  }

  // Calibration comes after provisioning, not before it, and the ordering is
  // the point rather than an accident of where the call sits.
  //
  // The wizard waits a full minute for a press before giving up (calibrate.h --
  // and it has to, since a wall clock that reboots unattended must not stop on
  // a question nobody is there to answer). Run first, that is a minute in which
  // the setup AP does not exist, and the device looks dead to the one person
  // who is at that moment scanning for CYD-Setup-... on a phone. Worse on a
  // panel showing nothing at all -- the wrong controller, or the wrong
  // inversion -- because then the wizard is a blank screen asking for taps on
  // crosshairs that cannot be seen, and the web page which would fix that is
  // precisely what is being delayed.
  //
  // So: reachable first, accurate second. runSetupPortal() never returns, so an
  // unprovisioned device arrives here only on the boot after its credentials
  // were saved -- which is exactly when somebody is standing over it, having
  // just pressed Save, and is in a position to answer four crosshairs.
  //
  // Still ahead of connectWiFi() though. The wizard should not wait out a
  // network timeout, and gating it on a successful join would leave the panel
  // uncalibrated whenever the router happened to be down.
  if (!touch_hasStoredCalibration()) calibrate_run(true);

  bootMessage(T_BOOT_WIFI);
  if (connectWiFi()) {
    webconfig_beginSTA();
  } else {
    // Failure stays non-fatal, as it always has been: the clock, sun/moon math
    // and touch all work offline. AP_STA means the portal is reachable to fix
    // the credentials while loop()'s reconnect keeps retrying the real network.
    Serial.println("WiFi: no connection -- starting setup AP (clock still runs)");
    webconfig_beginAP();
  }

  bootMessage(T_SYNCING);
  timeManager_begin(g_settings.tz.c_str());
  // Give NTP a few seconds so the clock shows real time on first paint; not
  // fatal if it misses -- the clock renders "----" and fills in once synced.
  struct tm t;
  uint32_t start = millis();
  while (!timeManager_now(t) && millis() - start < 8000) delay(200);

  sunmoon_recompute();     // prints sunrise/sunset/moon to Serial for verification
  tft.fillScreen(COL_BG);
  statusStrip_init();
  sceneManager_begin();
  weather_begin();
  airquality_begin();
  busEta_begin();
  bus_begin();
  Serial.println("running.  tap = next scene | hold = pin | hold 4 s = recalibrate");
}

void loop() {
  // Input first, so a tap is acted on in the same frame it is released.
  TouchEvent ev = touch_poll();
  if (ev == TOUCH_RECALIBRATE) {
    calibrate_run(true);
    // The wizard owns the whole screen, so rebuild everything behind it.
    tft.fillScreen(COL_BG);
    statusStrip_init();
    sceneManager_begin();
  } else if (ev != TOUCH_NONE) {
    sceneManager_handleTouch(ev);
    statusStrip_tick(false);      // reflect pin/freeze immediately, not in 500 ms
  }

  // Settings page: cheap when idle, and the delay(5) below leaves ample slack.
  webconfig_tick();
  if (webconfig_saved()) {
    // Applying WiFi, timezone, location and units live would each need a
    // different refresh path; a restart costs ~3 s and cannot leave the device
    // half-configured.
    bootMessage(T_BOOT_SAVED);
    delay(1500);
    ESP.restart();
  }

  // A finger on the glass brings the screen up if the dim window has it down.
  // Keyed on touch_isDown() rather than a completed tap: whatever you touched
  // the screen to read should be legible while you are still touching it.
  if (touch_isDown()) backlight_wake();

  backlight_tick();
  sceneManager_tick();
  weather_tick();       // fetches when due (first fetch shortly after boot)
  airquality_tick();    // AQI fetch, staggered ~5 s after weather
  busEta_tick();        // bus ETA fetch every 60 s
  bus_tick();           // at most one bus slot per loop -- see bus.cpp

  // Refresh the status strip twice a second (cheap; only changed bits repaint),
  // but five times faster while a finger is down -- that is when the strip is
  // previewing what releasing would do, and a 500 ms lag makes the hint useless.
  static uint32_t lastStrip = 0;
  if (millis() - lastStrip >= (touch_isDown() ? 100u : 500u)) {
    lastStrip = millis();
    statusStrip_tick(false);
  }

  // Lightweight WiFi keep-alive so the strip's bars/time stay live.
  static uint32_t lastWifiTry = 0;
  if (WiFi.status() != WL_CONNECTED && millis() - lastWifiTry >= 10000) {
    lastWifiTry = millis();
    WiFi.reconnect();
  }

  // WiFi lost after a good boot -- a replaced router, or a changed password.
  // Without this the settings page becomes unreachable until someone power
  // cycles the device, which is a poor ask for something mounted on a wall.
  // The grace period keeps a router reboot or a brief dropout from flapping the
  // AP up and down.
  static uint32_t staDownSince = 0;
  if (WiFi.status() != WL_CONNECTED) {
    if (staDownSince == 0) staDownSince = millis();
    if (!webconfig_isAP() && millis() - staDownSince >= AP_FALLBACK_MS) {
      Serial.println("WiFi: down for 2 min -- raising setup AP");
      webconfig_beginAP();
    }
  } else {
    staDownSince = 0;
  }

  // The fallback AP has done its job once the real network comes back. Dropping
  // it frees the radio from AP_STA and returns the clock footer to the LAN IP.
  if (webconfig_isAP() && WiFi.status() == WL_CONNECTED) {
    webconfig_stopAP();
    webconfig_beginSTA();
  }

  // 5 ms keeps touch sampling well inside the debounce window while leaving
  // the CPU mostly idle.
  delay(5);
}

