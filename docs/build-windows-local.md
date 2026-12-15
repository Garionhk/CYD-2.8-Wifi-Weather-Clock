# Building on Windows with a self-contained (local) toolchain

This is an alternative to the setup in [build-windows.md](build-windows.md).
Instead of installing arduino-cli, the ESP32 core and the libraries into your
user profile (`%LOCALAPPDATA%\Arduino15`, `Documents\Arduino`), **everything
goes into one folder inside this repo**:

```
<repo>\Arduino\
  arduino-cli.exe      the CLI itself
  data\                ESP32 core, compiler, esptool        (was %LOCALAPPDATA%\Arduino15)
  user\libraries\      TFT_eSPI, XPT2046_Touchscreen, ArduinoJson (was Documents\Arduino)
  downloads\           download cache
  cache\               compile cache
```

Why use it:

- Nothing is installed system-wide; no admin rights, no `PATH` changes.
- It does not touch, and is not affected by, an Arduino IDE you may already
  have — its own `User_Setup.h` cannot be overwritten by an IDE library update.
- To remove it, delete the `Arduino\` folder. To move it, move the repo.

`Arduino\` is git-ignored (it grows to a few GB), so it is never committed.

## 1. One-time setup

Open **Command Prompt** in the repo folder and run:

```bat
tools\setup-local.bat
```

It will:

1. download arduino-cli (Windows 64-bit, from `downloads.arduino.cc`) into
   `Arduino\` — skipped if `Arduino\arduino-cli.exe` already exists,
2. install the `esp32:esp32` core into `Arduino\data` (large; several minutes),
3. install `TFT_eSPI`, `XPT2046_Touchscreen` and `ArduinoJson` into
   `Arduino\user\libraries`,
4. copy `config\User_Setup_2432S028R_ST7789.h.template` over
   `Arduino\user\libraries\TFT_eSPI\User_Setup.h`.

`curl` and `tar`, which it uses for step 1, ship with Windows 10 (1803+) and 11.

### Doing it by hand instead

If the download is blocked (proxy, firewall), get the **Windows 64-bit zip**
from the [arduino-cli releases](https://github.com/arduino/arduino-cli/releases),
create the `Arduino\` folder in the repo, put `arduino-cli.exe` in it, and run
`tools\setup-local.bat` again — it skips the download and does steps 2–4.

You can also run each step yourself. Always go through
`tools\arduino-local.bat`, never the bare `arduino-cli.exe`: the wrapper is
what points arduino-cli at the `Arduino\` subfolders. Run without it, the
.exe falls back to the global folders.

```bat
tools\arduino-local.bat core update-index
```

```bat
tools\arduino-local.bat core install esp32:esp32
```

```bat
tools\arduino-local.bat lib install TFT_eSPI XPT2046_Touchscreen ArduinoJson
```

```bat
copy /y config\User_Setup_2432S028R_ST7789.h.template Arduino\user\libraries\TFT_eSPI\User_Setup.h
```

The display config is the step that catches everyone: TFT_eSPI is configured
by a header inside the library, and **every TFT_eSPI update overwrites it**.
After updating libraries, re-run `tools\setup-local.bat` (or the `copy` line
above). If you forget, the build stops with an error — it will not produce a
broken binary.

For the 2.4" board or an ILI9341-native build, copy the matching template
instead — see [flash.md §1](../flash.md#install-the-display-config--the-step-that-catches-everyone).

## 2. Build

Same as before:

```bat
tools\build.bat
```

`build.bat` looks for `Arduino\arduino-cli.exe` **before** any other copy
(only a `CLI_PATH` override comes first), and when it finds it, it uses the
`Arduino\` folders automatically. The first lines of output confirm which one
it picked:

```
arduino-cli: D:\Github\CYD-2.8-Wifi-Weather-Clock\Arduino\arduino-cli.exe
```

The result is the same as in [build-windows.md §2](build-windows.md#2-build):
`release\cyd-clock-weather-vX.Y.Z-4mb.bin` plus its SHA-256. The `FQBN`
override described there works the same way.

## 3. Flash it

Use `tools\arduino-local.bat` wherever build-windows.md says `arduino-cli`.

Find the port (plug in **one** USB cable):

```bat
tools\arduino-local.bat board list
```

### Update a board and keep its settings

Replace `COM3` with your port:

```bat
tools\arduino-local.bat upload -p COM3 --fqbn esp32:esp32:esp32:PartitionScheme=huge_app,UploadSpeed=115200 app
```

### Fresh install (wipes all settings)

No `pip install esptool` needed: the ESP32 core already brought one along in
`Arduino\data\packages\esp32\tools\esptool_py\<version>\esptool.exe`. Find
the exact path with:

```bat
dir /s /b Arduino\data\packages\esp32\tools\esptool.exe
```

Then, using that path (the version folder will differ):

```bat
Arduino\data\packages\esp32\tools\esptool_py\5.1.0\esptool.exe --port COM3 erase-flash
```

```bat
Arduino\data\packages\esp32\tools\esptool_py\5.1.0\esptool.exe --port COM3 --baud 460800 write-flash 0x0 release\cyd-clock-weather-v2.4.0-4mb.bin
```

(Older esptool versions spell these `erase_flash` / `write_flash`.)

## What is still installed outside the repo

- **The CH340 USB driver**, if your PC needs it to show a COM port — a driver
  cannot live in a folder. See [build-windows.md §3](build-windows.md#3-flash-it).
- **Nothing else.** arduino-cli may still create an empty
  `%LOCALAPPDATA%\Arduino15` folder on first run; it holds nothing you need.

## Troubleshooting

- **`Arduino\arduino-cli.exe not found`** — run `tools\setup-local.bat`, or
  put the .exe there by hand (§1).
- **`build.bat` uses a different arduino-cli** — you have `CLI_PATH` set in
  this window. Clear it with `set CLI_PATH=`.
- **Error mentioning `User_Setup.h`, `USE_HSPI_PORT` or pins** — the display
  config is missing from `Arduino\user\libraries\TFT_eSPI\`. Re-run
  `tools\setup-local.bat`.
- **Core install fails with "path too long" / file-not-found errors** — the
  ESP32 toolchain has very deep folders. Keep the repo at a short path (like
  `D:\Github\...`), or enable Windows long paths (Group Policy:
  *Enable Win32 long paths*).
- **Start over** — delete the `Arduino\` folder and run
  `tools\setup-local.bat` again.
- **Repo path containing `!`** — `build.bat` cannot handle it; move the repo.
- **PowerShell** — type `.\tools\setup-local.bat`, `.\tools\build.bat`,
  `.\tools\arduino-local.bat ...` (with the leading `.\`).
