// ===========================================================================
// settings.h -- runtime user configuration, stored in NVS (plan §10)
// ===========================================================================
// WiFi credentials, location, timezone and units used to be compile-time
// #defines in config.h. They now live in NVS and are set from the web UI
// (webconfig.h), for the same reason touch calibration does -- see touch.h:
// re-flashing to change a setting is a poor repair path for something hanging
// on a wall.
//
// The second reason is specific to credentials: a binary built from a header
// full of secrets carries those secrets. `strings app.bin` used to print the
// author's WiFi password. Nothing user-specific is compiled in any more, so the
// same image can be handed to anyone.
#pragma once

#include <Arduino.h>

#include "board.h"   // CYD_TFT_INVERT -- the boot default for Settings::invert

static const uint8_t UNITS_METRIC   = 0;   // C, km/h, hPa
static const uint8_t UNITS_IMPERIAL = 1;   // F, mph, inHg

// Panel language. English is the default because it is the only one an
// unprovisioned device can show: the setup portal runs before this setting has
// ever been read, so whatever it prints has to be readable by someone who has
// not chosen yet.
//
// This selects the PANEL's language and the settings page's, nothing else. The
// bus scene has always drawn Hong Kong stop names in Chinese regardless, since
// those are the names written on the actual bus stop.
static const uint8_t LANG_EN = 0;          // English
static const uint8_t LANG_ZH = 1;          // Traditional Chinese

// ---------------------------------------------------------------------------
// Screen brightness
// ---------------------------------------------------------------------------
// Backlight level, either flat or driven by the light sensor on GPIO34, plus an
// optional window of the day that forces it down regardless. Until now the
// backlight was full on from boot to power cut -- fine on a desk, unpleasant on
// a bedroom wall. plan.md listed auto-dimming and the LDR among the v1
// non-goals; this is that scope taken up.
//
// The two sensor endpoints are stored as raw ADC counts rather than anything
// friendlier because there is no honest way to name them in advance: the
// reading depends on the individual photocell, the room, and which way round
// the divider was populated. They are measured in place, from the live readout
// on the settings page, which is the same argument that keeps the touch
// calibration out of the firmware (see touch.h).
//
// The defaults reproduce exactly what the firmware did before the feature
// existed -- fixed, 100%, no window. An upgrade has none of these keys stored,
// so a device that was working stays working and nothing dims until somebody
// asks it to. Same rule as the invert setting in v2.2.1.
static const uint8_t BRI_FIXED = 0;        // one level, all day
static const uint8_t BRI_AUTO  = 1;        // follow the light sensor

// A floor rather than 0: a panel with the backlight fully off is
// indistinguishable from a broken one, and unlike a dim screen it gives the
// owner nothing to work with.
static const uint8_t BRI_MIN_PCT = 5;
static const uint8_t BRI_MAX_PCT = 100;

// ---------------------------------------------------------------------------
// Panel colour inversion
// ---------------------------------------------------------------------------
// Whether the controller is told to invert every colour it displays. It has to
// be a setting rather than the #define it used to be, because boards sold as
// ESP32-2432S028R do not all agree: same chip, same silkscreen, same pin map,
// and a panel whose controller wants the opposite polarity. On one of those the
// firmware was unusable and unfixable -- every colour came out as its exact
// complement (red->cyan, green->magenta, blue->yellow) and the only remedy was
// to edit board.h and rebuild, which is not something you can ask of someone
// who flashed a published .bin.
//
// CYD_TFT_INVERT stays the default, so nothing changes for a board that was
// already right. What is new is that being wrong is now recoverable from the
// settings page, and recoverable on the setup portal too -- the toggle is in
// the form an unprovisioned device serves, since a first-time user with the
// other panel has wrong colours from the very first screen.
//
// Applied once, straight after tft.init(), because inversion is a mode the
// panel holds. Sprites inherit it for free: it is the controller inverting on
// the way out, not anything the drawing code does.

// ---------------------------------------------------------------------------
// Panel controller
// ---------------------------------------------------------------------------
// Which chip is behind the glass: CYD_PANEL_ST7789 or CYD_PANEL_ILI9341, the
// same vocabulary board.h and the compile-time check use. Boards sold as
// ESP32-2432S028R carry either one, and the wrong driver shows nothing at all
// rather than reporting anything -- so it is the same argument as inversion
// above, one step worse, because a blank panel cannot even tell you the
// address of the page that fixes it. panel.h has the full account of how one
// build drives both.
//
// It is stored and read OUTSIDE the provisioned guard in settings_begin(),
// unlike every other field here. That is deliberate: this is a fact about the
// hardware rather than a preference, and the device that needs it most is a
// brand-new one that has never saved anything. Making it wait for the first
// save would strand exactly the person it exists for.

// ---------------------------------------------------------------------------
// Hong Kong bus / minibus stops (bus scene)
// ---------------------------------------------------------------------------
// Three operators, three genuinely different API models -- not one with a
// parameter -- which is why the identity fields do not overlap:
//
//   KMB / LWB  stopId + route + serviceType + dir
//   CTB        stopId + route + dir
//   GMB        routeId + routeSeq + stopSeq   (direction is IN the URL, so
//              there is nothing to filter client-side)
//
// LWB shares KMB's endpoint entirely and differs only in badge colour -- gold
// rather than red. It is a separate value rather than a flag because that is
// all it needs to be, and because the browser already knows which it picked.
//
// The IDs are resolved in the browser and only the results are stored: the
// device never matches route numbers to stops. That is deliberate (see
// docs/decisions.md) -- HK route variants are renumbered on a daily 05:00
// regeneration, and chasing that on an ESP32 is a maintenance burden the
// browser absorbs for free.
enum BusOperator : uint8_t {
  OP_KMB = 0,
  OP_CTB = 1,
  OP_GMB = 2,
  OP_LWB = 3,     // KMB's endpoint, Long Win's colours
};

struct BusStop {
  BusOperator op = OP_KMB;
  String   route;               // "68X" / "1" / "12A" -- ASCII, drawn in Font 2

  // KMB / LWB / CTB
  String   stopId;              // 16-hex (KMB/LWB) or 6-digit (CTB)
  uint8_t  serviceType = 1;     // KMB/LWB only
  char     dir = 'O';           // 'O'utbound / 'I'nbound; KMB/LWB/CTB only

  // GMB
  uint32_t routeId  = 0;
  uint8_t  routeSeq = 0;
  uint8_t  stopSeq  = 0;

  // Labels. The _tc pair is what the user reads; the _en pair is the fallback
  // for when the baked bitmap is missing -- a stop typed into "Manual entry", a
  // save made with no internet to bake against, or an erased filesystem.
  // Keeping both is what stops any of those from rendering a blank row.
  String   stopTc, stopEn, destTc, destEn;

  bool valid() const;
  bool usesKmbApi() const { return op == OP_KMB || op == OP_LWB; }
};

// One pipe-separated string per slot, because NVS keys are capped at 15 chars
// and twelve fields x four slots would need forty-eight of them. Round-trips
// through the settings page's text field unchanged, which is what makes manual
// entry a real fallback rather than a theoretical one.
String busStop_pack(const BusStop& b);
bool   busStop_unpack(const String& packed, BusStop& out);

// Human-readable, for serial and for the settings page's summary line.
String busStop_describe(const BusStop& b);

// Four stops, shown two to a page. Four rather than three because the scene
// draws two rows, so four fills exactly two pages -- three left the second page
// half empty. Raising it again means widening nothing else: the fetch cadence
// offsets, the page count, the NVS keys and the settings form all derive from
// this. What it does cost is politeness and duty cycle, ~288 requests per slot
// per day on the idle cadence, so it is not free above single digits.
static const int BUS_SLOTS = 4;

// ---------------------------------------------------------------------------
// Scene rotation
// ---------------------------------------------------------------------------
// Which scenes appear, and how long each one holds. Kept here rather than in
// the scene table because both are the owner's preference, not a property of
// the code -- somebody who never looks at air quality should not have to
// re-flash to stop it appearing, which is the same argument that moved WiFi
// credentials out of config.h.
//
// SCENE_SLOTS must equal the number of rows in scenes.cpp's table; a
// static_assert there enforces it, so adding a scene fails the build rather
// than silently losing its settings.
static const int SCENE_SLOTS = 5;

// Bounds for a dwell. Below ~4 s a scene is gone before it can be read; above
// a few minutes the rotation has effectively stopped and the pin gesture is
// the better tool.
static const uint16_t SCENE_DWELL_MIN_S = 4;
static const uint16_t SCENE_DWELL_MAX_S = 600;

struct Settings {
  String  wifiSsid;
  String  wifiPass;
  // Greenwich Observatory -- a placeholder that is obviously not the user's,
  // so an unconfigured device shows visibly wrong data rather than plausible
  // data for someone else's city.
  float   latitude    =  51.4779f;
  float   longitude   =  -0.0015f;
  String  tz          = "UTC0";        // POSIX TZ string, not an IANA name
  uint8_t units       = UNITS_METRIC;
  uint8_t lang        = LANG_EN;
  bool    invert      = CYD_TFT_INVERT;   // panel colour inversion
  uint16_t panel      = CYD_PANEL_DRIVER; // which controller is behind the glass
  // Brightness. See the block above for why the defaults are the old behaviour.
  uint8_t  briMode    = BRI_FIXED;
  uint8_t  briDay     = 100;           // flat level, and the bright end of auto
  uint8_t  briNight   = 20;            // the dark end of auto
  uint8_t  briDim     = 10;            // held inside the window
  bool     dimOn      = false;
  uint16_t dimStart   = 22 * 60;       // minutes since midnight
  uint16_t dimEnd     =  7 * 60;
  // Endpoints for the auto mapping, in raw ADC counts. These two are guesses
  // until measured -- board.h says brighter reads lower, but nothing has ever
  // read this pin, so the numbers are a starting point and the live readout on
  // the settings page is how they get replaced with real ones.
  uint16_t ldrDark    = 3000;
  uint16_t ldrBright  = 500;

  bool    provisioned = false;         // false until the user has saved once
  BusStop buses[BUS_SLOTS];            // all unset by default -- see valid()

  // Defaults match the dwells the scene table shipped with, so a device that
  // has never saved behaves exactly as before.
  bool     sceneOn[SCENE_SLOTS]     = { true, true, true, true, true };
  uint16_t sceneDwellS[SCENE_SLOTS] = { 35, 12, 12, 12, 12 };
};

extern Settings g_settings;

// Load from NVS. Leaves the defaults above in place if nothing is stored.
void settings_begin();

// Persist g_settings and mark the device provisioned.
bool settings_save();

// Persist Settings::panel ALONE, without touching anything else and without
// marking the device provisioned. The boot gesture needs this: it fires on
// devices that have never been configured, and a full settings_save() there
// would write a set of defaults nobody chose and declare them the user's.
bool settings_savePanel();

// Wipe stored settings -- next boot comes up in the setup portal.
void settings_clear();
