# Building the firmware on Windows

`tools\build.bat` is the Windows counterpart of `tools/build_all.sh`: it compiles
the app and drops a ready-to-flash, named `.bin` into `release\`. Everything in
[flash.md](../flash.md) still applies; this page covers only what is different
on a PC.

> **Prefer to keep everything inside the repo?** Run `tools\setup-local.bat`
> instead of §1 below: it installs arduino-cli, the ESP32 core and the
> libraries into `Arduino\` in this repo, nothing system-wide. See
> [build-windows-local.md](build-windows-local.md).

## 1. One-time setup

### Get arduino-cli

Any **one** of these works — `build.bat` finds it on its own:

| Option | How |
| --- | --- |
| Arduino IDE 2.x (easiest) | Install it from [arduino.cc](https://www.arduino.cc/en/software). It bundles `arduino-cli`; nothing else to install. |
| winget | `winget install --id ArduinoSA.CLI --exact` (then open a **new** terminal) |
| Portable copy | Download the Windows zip from the [arduino-cli releases](https://github.com/arduino/arduino-cli/releases) and put `arduino-cli.exe` in `tools\arduino-cli\` inside this repo. That folder is git-ignored. |

`build.bat` looks in this order: the `CLI_PATH` environment variable →
`Arduino\arduino-cli.exe` (the [local setup](build-windows-local.md)) →
`tools\arduino-cli\arduino-cli.exe` → anything on `PATH` → the copy inside
Arduino IDE 2.x (`%LOCALAPPDATA%\Programs\Arduino IDE\…` or
`%ProgramFiles%\Arduino IDE\…`) → the winget link folder.

If you only have the copy inside Arduino IDE, call it by its full path for the
setup commands below, e.g.:

```bat
"%LOCALAPPDATA%\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe" version
```

### Install the ESP32 core and the libraries

Open **Command Prompt** (not PowerShell — see the note at the end) and run:

```bat
arduino-cli core update-index
```

```bat
arduino-cli core install esp32:esp32
```

```bat
arduino-cli lib install TFT_eSPI XPT2046_Touchscreen ArduinoJson
```

If you already installed these through the Arduino IDE (Boards Manager /
Library Manager), skip this step — the IDE and the CLI share the same folders.

### Install the display config (the step that catches everyone)

TFT_eSPI is configured by a header **inside the library**. First find your
sketchbook folder — on many PCs OneDrive has moved `Documents`, so do not guess:

```bat
arduino-cli config get directories.user
```

Then copy the template over the library's `User_Setup.h` (replace the path with
what the command above printed, plus `\libraries\TFT_eSPI\User_Setup.h`). Run
this from the repo folder:

```bat
copy /y config\User_Setup_2432S028R_ST7789.h.template "%USERPROFILE%\Documents\Arduino\libraries\TFT_eSPI\User_Setup.h"
```

The ST7789 build drives **both** 2.8" panels (ILI9341 boards are switched at run
time from the settings page). **Repeat this after every TFT_eSPI update** — the
update silently overwrites `User_Setup.h`. If you forget, the build stops with
an error telling you so; it will not produce a broken binary.

For the 2.4" board or an ILI9341-native build, see
[flash.md §1](../flash.md#install-the-display-config--the-step-that-catches-everyone).

## 2. Build

From the repo folder, in Command Prompt:

```bat
tools\build.bat
```

Or just double-click `tools\build.bat` in Explorer — but run it from a terminal
the first time so the window does not close before you can read any error.

It will:

1. copy `config\board.h` into `app\` (the Windows version of `sync_shared.sh`),
2. compile `app` with `esp32:esp32:esp32:PartitionScheme=huge_app`,
3. take the version from the top `## vX.Y.Z` heading in `CHANGELOG.md`,
4. copy the merged image to `release\cyd-clock-weather-vX.Y.Z-4mb.bin`
   (overwriting any file of that name), and
5. print its SHA-256 for `release\SHA256SUMS`.

A successful run ends like this:

```
Built artifact:
  release\cyd-clock-weather-v2.4.0-4mb.bin  (4194304 bytes)

SHA256 (append to release\SHA256SUMS when you publish):
<64 hex characters>
```

The raw build output stays in `app\build\esp32.esp32.esp32\`.

> The hash will not match the published one even for the same source — builds
> embed paths and timestamps, so they are not byte-for-byte reproducible across
> machines. Publish the hash of the file you actually upload.

### Overrides

Both are optional environment variables, set in the same Command Prompt before
running the script:

```bat
set CLI_PATH=C:\tools\arduino-cli.exe
```

```bat
set FQBN=esp32:esp32:esp32:PartitionScheme=huge_app
```

An `FQBN` override **replaces** the default entirely — always keep
`PartitionScheme=huge_app` in it, or the app no longer fits.

## 3. Flash it

`build.bat` does not upload. Plug in **one** USB cable (micro-USB *or* USB-C,
never both), then find the port:

```bat
arduino-cli board list
```

It shows up as `COM3`, `COM4`, … If no COM port appears, install the
[CH340 driver](https://www.wch-ic.com/downloads/CH341SER_ZIP.html) or try a
different cable (charge-only cables are common).

### Update a board and keep its settings

Uploads the app only; WiFi, location, bus stops and touch calibration survive.
Replace `COM3` with your port:

```bat
arduino-cli upload -p COM3 --fqbn esp32:esp32:esp32:PartitionScheme=huge_app,UploadSpeed=115200 app
```

`UploadSpeed=115200` avoids the CH340 failing at the default 921600
(`Changing baud rate to 921600` … `Invalid head of packet`). You can try
without it, or with `460800`, for a faster upload.

### Fresh install (wipes all settings)

The `.bin` in `release\` is a full 4 MB factory image. Flash it at `0x0` with
esptool, the [Espressif Flash Download Tool](https://www.espressif.com/en/support/download/other-tools)
or ESP Web Tools in Chrome/Edge — see [flash.md §4](../flash.md#4-instructions-for-the-person-flashing).
With esptool (`pip install esptool`):

```bat
esptool --port COM3 erase-flash
```

```bat
esptool --port COM3 --baud 460800 write-flash 0x0 release\cyd-clock-weather-v2.4.0-4mb.bin
```

## Troubleshooting

- **`arduino-cli not found`** — none of the locations above had it. Install one
  of the options in §1, or `set CLI_PATH=` to the full path of `arduino-cli.exe`.
- **Error mentioning `User_Setup.h`, `USE_HSPI_PORT` or pins** — the TFT_eSPI
  config is missing or was reset by a library update. Redo the copy in §1.
- **`text section exceeds available space`** — you set `FQBN` without
  `PartitionScheme=huge_app`. Run `set FQBN=` to clear it.
- **Run it from Command Prompt.** In PowerShell, type `.\tools\build.bat`
  instead (PowerShell does not run scripts from the current folder by bare
  name); `set` there does not set environment variables — use
  `$env:FQBN = "..."`.
- **Repo path containing `!`** — `build.bat` uses delayed expansion, which
  mangles `!` in paths. Move the repo to a folder without one.
