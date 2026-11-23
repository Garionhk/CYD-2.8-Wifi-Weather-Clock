#include "panel.h"

#include <TFT_eSPI.h>

#include "theme.h"      // the shared tft
#include "settings.h"
#include "touch.h"

// ---------------------------------------------------------------------------
// The two initialisation sequences, vendored
// ---------------------------------------------------------------------------
// These are TFT_eSPI's own sequences (TFT_Drivers/ILI9341_Init.h, the
// ILI9341_2 alternative branch that this project has always built with, and
// TFT_Drivers/ST7789_Init.h) transcribed into byte tables.
//
// Copied rather than called, because there is nothing to call: the library
// compiles exactly one of them in, and the whole point here is to send the
// other one. Copying has a cost worth naming -- a TFT_eSPI update that fixes
// an init sequence fixes it only for the panel this build was compiled for,
// and the table below silently keeps the old behaviour for the other. In
// exchange the sequence stops depending on which library version happens to be
// installed, which for the panel we CANNOT test on every build is the better
// trade. If you update TFT_eSPI and the patched panel misbehaves, diff these
// tables against the library's headers first.
//
// Format: cmd, len, args...   with 0x80 set in len meaning "a delay in ms
// follows the last argument". PANEL_TBL_END terminates. Neither controller
// uses 0xFF as a command, so it is safe as the sentinel.
static const uint8_t PANEL_TBL_END   = 0xFF;
static const uint8_t PANEL_TBL_DELAY = 0x80;

// ILI9341, the "alternative init sequence" (ILI9341_2_DRIVER). This is the one
// the CYD panels want; see the note at the top of the ILI9341 User_Setup
// template, and TFT_eSPI issue 1172.
static const uint8_t ILI9341_TABLE[] PROGMEM = {
  0xCF, 3, 0x00, 0xC1, 0x30,
  0xED, 4, 0x64, 0x03, 0x12, 0x81,
  0xE8, 3, 0x85, 0x00, 0x78,
  0xCB, 5, 0x39, 0x2C, 0x00, 0x34, 0x02,
  0xF7, 1, 0x20,
  0xEA, 2, 0x00, 0x00,
  0xC0, 1, 0x10,                      // PWCTR1  -- power control
  0xC1, 1, 0x00,                      // PWCTR2
  0xC5, 2, 0x30, 0x30,                // VMCTR1  -- VCOM
  0xC7, 1, 0xB7,                      // VMCTR2
  0x3A, 1, 0x55,                      // PIXFMT  -- 16 bit
  0x36, 1, 0x08,                      // MADCTL  -- rotation 0; overwritten below
  0xB1, 2, 0x00, 0x1A,                // FRMCTR1 -- frame rate
  0xB6, 3, 0x08, 0x82, 0x27,          // DFUNCTR -- display function
  0xF2, 1, 0x00,                      // 3-gamma off
  0x26, 1, 0x01,                      // GAMMASET
  0xE0, 15, 0x0F, 0x2A, 0x28, 0x08, 0x0E, 0x08, 0x54, 0xA9,
            0x43, 0x0A, 0x0F, 0x00, 0x00, 0x00, 0x00,
  0xE1, 15, 0x00, 0x15, 0x17, 0x07, 0x11, 0x06, 0x2B, 0x56,
            0x3C, 0x05, 0x10, 0x0F, 0x3F, 0x3F, 0x0F,
  0x2B, 4, 0x00, 0x00, 0x01, 0x3F,    // RASET -- 0..319
  0x2A, 4, 0x00, 0x00, 0x00, 0xEF,    // CASET -- 0..239
  0x11, 0 | PANEL_TBL_DELAY, 120,     // SLPOUT
  0x29, 0,                            // DISPON
  PANEL_TBL_END
};

// ST7789. Note INVON near the end: these panels are normally-black and the
// library's sequence inverts unconditionally, which is why CYD_TFT_INVERT is 1
// on the ST7789 profile. panel_begin() applies the stored override afterwards
// either way, so this only decides what the first instant looks like.
static const uint8_t ST7789_TABLE[] PROGMEM = {
  0x11, 0 | PANEL_TBL_DELAY, 120,     // SLPOUT
  0x13, 0,                            // NORON
  0x36, 1, TFT_MAD_COLOR_ORDER,       // MADCTL -- overwritten below
  0xB6, 2, 0x0A, 0x82,                // per the JLX240 datasheet
  0xB0, 2, 0x00, 0xE0,                // RAMCTRL -- 5 to 6 bit conversion
  0x3A, 1 | PANEL_TBL_DELAY, 0x55, 10,// COLMOD -- 16 bit
  0xB2, 5, 0x0C, 0x0C, 0x00, 0x33, 0x33,   // PORCTRL
  0xB7, 1, 0x35,                      // GCTRL   -- VGH / VGL
  0xBB, 1, 0x28,                      // VCOMS
  0xC0, 1, 0x0C,                      // LCMCTRL
  0xC2, 2, 0x01, 0xFF,                // VDVVRHEN
  0xC3, 1, 0x10,                      // VRHS
  0xC4, 1, 0x20,                      // VDVSET
  0xC6, 1, 0x0F,                      // FRCTR2
  0xD0, 2, 0xA4, 0xA1,                // PWCTRL1
  0xE0, 14, 0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x32,
            0x44, 0x42, 0x06, 0x0E, 0x12, 0x14, 0x17,   // PVGAMCTRL
  0xE1, 14, 0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x31,
            0x54, 0x47, 0x0E, 0x1C, 0x17, 0x1B, 0x1E,   // NVGAMCTRL
  0x21, 0,                            // INVON
  0x2A, 4, 0x00, 0x00, 0x00, 0xEF,    // CASET -- 0..239
  0x2B, 4 | PANEL_TBL_DELAY, 0x00, 0x00, 0x01, 0x3F, 120,  // RASET -- 0..319
  0x29, 0 | PANEL_TBL_DELAY, 120,     // DISPON
  PANEL_TBL_END
};

static bool patched = false;

static void sendTable(const uint8_t* t) {
  for (;;) {
    const uint8_t cmd = pgm_read_byte(t++);
    if (cmd == PANEL_TBL_END) return;
    const uint8_t len = pgm_read_byte(t++);
    tft.writecommand(cmd);
    for (uint8_t i = 0; i < (len & 0x7F); i++) tft.writedata(pgm_read_byte(t++));
    if (len & PANEL_TBL_DELAY) delay(pgm_read_byte(t++));
  }
}

// The MADCTL byte each controller wants for each rotation -- transcribed from
// TFT_eSPI's ILI9341_Rotation.h and ST7789_Rotation.h. This, and the init
// sequence above, are the whole of what separates the two drivers at run time.
// Rotation 1 is MV|BGR against MX|MV|BGR: one bit, which is why a mismatched
// panel comes out mirrored rather than dead.
static uint8_t madctlFor(uint16_t panelId, uint8_t rot) {
  rot &= 3;
  if (panelId == CYD_PANEL_ST7789) {
    static const uint8_t m[4] = {
      TFT_MAD_COLOR_ORDER,
      TFT_MAD_MX | TFT_MAD_MV | TFT_MAD_COLOR_ORDER,
      TFT_MAD_MX | TFT_MAD_MY | TFT_MAD_COLOR_ORDER,
      TFT_MAD_MV | TFT_MAD_MY | TFT_MAD_COLOR_ORDER,
    };
    return m[rot];
  }
  static const uint8_t m[4] = {
    TFT_MAD_MX | TFT_MAD_COLOR_ORDER,
    TFT_MAD_MV | TFT_MAD_COLOR_ORDER,
    TFT_MAD_MY | TFT_MAD_COLOR_ORDER,
    TFT_MAD_MX | TFT_MAD_MY | TFT_MAD_MV | TFT_MAD_COLOR_ORDER,
  };
  return m[rot];
}

// tft.setRotation() does two things: it writes the compiled-in driver's MADCTL,
// and it swaps _width/_height. The second is what the whole drawing layer reads
// and is identical for both controllers at 240x320, so it is still exactly what
// we want -- only the byte that went out on the wire needs correcting.
static void applyRotation(uint8_t rot) {
  tft.setRotation(rot);
  if (!patched) return;
  tft.writecommand(TFT_MADCTL);
  tft.writedata(madctlFor(g_settings.panel, rot));
}

const char* panel_name(uint16_t panelId) {
  return panelId == CYD_PANEL_ST7789 ? "ST7789" : "ILI9341";
}

bool panel_isPatched() { return patched; }

void panel_begin() {
  tft.init();

  patched = (g_settings.panel != CYD_PANEL_DRIVER);
  if (patched) {
    // A software reset first. tft.init() has just written a full register set
    // meant for the other controller, and some of those addresses mean
    // something different here rather than nothing -- 0xB6 is porch control on
    // the ST7789 and display function control on the ILI9341, to pick the one
    // that overlaps. Starting from reset makes the patch a clean init rather
    // than a correction layered on a wrong one.
    tft.writecommand(TFT_SWRST);
    delay(150);                       // 120 ms is the datasheet figure
    sendTable(g_settings.panel == CYD_PANEL_ST7789 ? ST7789_TABLE : ILI9341_TABLE);
  }

  applyRotation(CYD_ROTATION);

  // The stored inversion override, on top of whichever init sequence just ran.
  // invertDisplay writes INVON or INVOFF outright, so the setting decides on
  // both controllers -- see settings.h for why this is a setting at all.
  tft.invertDisplay(g_settings.invert);

  Serial.printf("panel   : %s%s  rotation %d  invert %s\n",
                panel_name(g_settings.panel),
                patched ? " (runtime patch over a "
                          CYD_PANEL_NAME " build)" : " (compiled in)",
                CYD_ROTATION, g_settings.invert ? "on" : "off");
}

// ---------------------------------------------------------------------------
// The boot gesture
// ---------------------------------------------------------------------------
// Hold a finger on the glass from power-up. At PANEL_SWITCH_WARN_MS the
// on-board LED starts blinking; keep holding to PANEL_SWITCH_HOLD_MS and the
// device switches panel controller and restarts.
//
// The warning blink is doing real work, not decoration. A brief hold at boot
// already means something else -- it forces the setup portal -- and somebody
// told to "hold a finger while it boots" may well hold it for a while to be
// sure. The blink is the point at which the two gestures separate: let go and
// you get the portal, keep holding through four more seconds of a blinking LED
// and you meant this. It is also the only feedback available, since the panel
// this is meant to fix is showing nothing.
//
// And it toggles, so a mistake costs one more eight-second hold.

static void led(bool on) {
  pinMode(CYD_RGB_B_PIN, OUTPUT);
  digitalWrite(CYD_RGB_B_PIN, on ? LOW : HIGH);   // the RGB LED is active LOW
}

bool panel_bootGesture() {
  int rx, ry, z;

  // Waiting for a finger to ARRIVE, rather than demanding one already be down.
  //
  // The first sample lands roughly a second after power-up -- a serial settle,
  // then the panel init's own delays -- and on a configured device that is
  // exactly where it should be: one read, no cost to a normal boot, and the
  // instruction "hold a finger while it boots" produces a finger already there.
  //
  // A device that has never been configured is the other case, and the one this
  // whole mechanism exists for: a first boot showing nothing, to somebody who
  // does not yet know a gesture exists, let alone when to start it. That boot
  // ends in the setup portal and waits there indefinitely, so a few seconds
  // spent looking for a finger costs it nothing. The LED is lit while the
  // window is open -- press while it is on.
  const uint32_t window = g_settings.provisioned ? 0 : PANEL_ARRIVE_WINDOW_MS;
  const uint32_t opened = millis();
  led(window > 0);
  while (!touch_readRaw(rx, ry, z)) {
    if (millis() - opened >= window) { led(false); return false; }
    delay(25);
  }
  led(false);

  const uint32_t start = millis();
  uint8_t misses = 0;

  while (millis() - start < PANEL_SWITCH_HOLD_MS) {
    // Resistive panels drop the odd sample under a steady finger, so a single
    // miss is not a release. Four in a row (100 ms) is.
    if (touch_readRaw(rx, ry, z)) misses = 0;
    else if (++misses >= 4) {
      led(false);
      // Released before the switch point. Was it long enough to have meant the
      // other gesture? The 100 ms of misses that got us here are not hold time.
      const uint32_t held = millis() - start - 100;
      return held >= PANEL_PORTAL_HOLD_MS;
    }

    const uint32_t held = millis() - start;
    if (held >= PANEL_SWITCH_WARN_MS) led((held / 250) & 1);
    delay(25);
  }

  const uint16_t next = (g_settings.panel == CYD_PANEL_ST7789)
                          ? CYD_PANEL_ILI9341 : CYD_PANEL_ST7789;
  Serial.printf("panel   : boot gesture -- switching %s -> %s, restarting\n",
                panel_name(g_settings.panel), panel_name(next));
  g_settings.panel = next;
  settings_savePanel();

  // Three deliberate blinks: "heard you, and it was this that happened". Then
  // hold the LED off so the panel is not washed out on the way back up.
  for (int i = 0; i < 3; i++) { led(true); delay(120); led(false); delay(120); }
  delay(200);
  ESP.restart();
}
