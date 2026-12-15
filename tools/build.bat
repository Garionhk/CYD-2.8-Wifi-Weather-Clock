@echo off
setlocal enabledelayedexpansion
REM ---------------------------------------------------------------------------
REM build.bat -- Windows equivalent of tools/build_all.sh / flash.sh compile step.
REM
REM   tools\build.bat            compile the app and export the .bin files
REM   tools\build.bat app        (same; kept for symmetry)
REM
REM Produces release\build\app.ino.merged.bin -- the one file you publish
REM (see flash.md section 2). Needs arduino-cli, the esp32:esp32 core, and the
REM TFT_eSPI / XPT2046_Touchscreen / ArduinoJson libraries.
REM ---------------------------------------------------------------------------

cd /d "%~dp0.."
set "ROOT=%CD%"

REM huge_app, not the default partition scheme: with the web UI, the bus scene
REM and the baked fonts the app is ~1.43 MB and does not fit the default 1.31 MB
REM app slot. huge_app gives it 3 MB. (See tools/build_all.sh for the long note.)
if not defined FQBN set "FQBN=esp32:esp32:esp32:PartitionScheme=huge_app"

REM --- locate arduino-cli ---------------------------------------------------
REM Order: CLI_PATH override -> self-contained Arduino\ (setup-local.bat) ->
REM project-local tools\arduino-cli -> PATH -> Arduino IDE 2.x (user/system)
REM -> Arduino IDE 1.x bundled -> winget shims.
set "CLI=%CLI_PATH%"
if defined CLI if exist "%CLI%" goto :have_cli

REM Self-contained toolchain: cores, libraries and cache all under Arduino\
REM (docs/build-windows-local.md). The env vars keep it away from the global
REM %LOCALAPPDATA%\Arduino15 and Documents\Arduino folders.
if exist "%ROOT%\Arduino\arduino-cli.exe" (
    set "CLI=%ROOT%\Arduino\arduino-cli.exe"
    set "ARDUINO_DIRECTORIES_DATA=%ROOT%\Arduino\data"
    set "ARDUINO_DIRECTORIES_DOWNLOADS=%ROOT%\Arduino\downloads"
    set "ARDUINO_DIRECTORIES_USER=%ROOT%\Arduino\user"
    set "ARDUINO_BUILD_CACHE_PATH=%ROOT%\Arduino\cache"
    goto :have_cli
)

if exist "%~dp0arduino-cli\arduino-cli.exe" (
    set "CLI=%~dp0arduino-cli\arduino-cli.exe"
    goto :have_cli
)

where arduino-cli >nul 2>nul
if not errorlevel 1 (
    for /f "delims=" %%i in ('where arduino-cli') do set "CLI=%%i" & goto :have_cli
)

for %%P in (
    "%LOCALAPPDATA%\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
    "%ProgramFiles%\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
    "%ProgramFiles(x86)%\Arduino\resources\app\lib\backend\resources\arduino-cli.exe"
    "%LOCALAPPDATA%\Microsoft\WinGet\Links\arduino-cli.exe"
) do if exist %%P (
    set "CLI=%%~P"
    goto :have_cli
)

echo arduino-cli not found.
echo Easiest: run tools\setup-local.bat -- it installs everything into Arduino\
echo inside this repo (see docs\build-windows-local.md). Or install it with one of:
echo   winget install --id ArduinoSA.CLI --exact
echo   ...or install Arduino IDE 2.x, which bundles it.
echo Then set up the toolchain once:
echo   arduino-cli core install esp32:esp32
echo   arduino-cli lib install TFT_eSPI XPT2046_Touchscreen ArduinoJson
echo And copy the display config, per flash.md section 1:
echo   copy config\User_Setup_2432S028R_ST7789.h.template ^
%%USERPROFILE%%\Documents\Arduino\libraries\TFT_eSPI\User_Setup.h
exit /b 1

:have_cli

REM --- sync shared headers (Windows port of tools/sync_shared.sh, app only) -
copy /y "config\board.h" "app\board.h" >nul
if errorlevel 1 (
    echo failed to copy config\board.h -^> app\board.h
    exit /b 1
)

echo arduino-cli: %CLI%
echo fqbn       : %FQBN%
echo.

REM --- compile ---------------------------------------------------------------
"%CLI%" compile --fqbn "%FQBN%" --export-binaries --warnings none app
if errorlevel 1 (
    echo.
    echo BUILD FAILED.
    exit /b 1
)

REM --- collect artifacts -----------------------------------------------------
REM Version comes from CHANGELOG.md: the first "## vX.Y.Z" heading is the
REM latest release ("## Unreleased" never matches the "## v" prefix).
set "VER="
for /f "tokens=2" %%V in ('findstr /b /c:"## v" "%ROOT%\CHANGELOG.md"') do if not defined VER set "VER=%%V"
if not defined VER (
    echo warning: could not parse a version from CHANGELOG.md; naming the file "unknown"
    set "VER=unknown"
)

set "SRC=%ROOT%\app\build\esp32.esp32.esp32"
set "MERGED=%SRC%\app.ino.merged.bin"
if not exist "%MERGED%" (
    echo error: %MERGED% not found after a successful build -- unexpected.
    exit /b 1
)

REM The merged image is a full-flash image; its size in MB goes in the name
REM (e.g. 4194304 bytes -> 4mb), matching the flash.md / SHA256SUMS convention:
REM   cyd-clock-weather-v2.4.0-4mb.bin
for %%F in ("%MERGED%") do set /a MB=%%~zF/1048576
set "OUTNAME=cyd-clock-weather-%VER%-%MB%mb.bin"
copy /y "%MERGED%" "%ROOT%\release\%OUTNAME%" >nul
if errorlevel 1 (
    echo failed to write release\%OUTNAME%
    exit /b 1
)

echo.
echo Built artifact:
for %%F in ("%ROOT%\release\%OUTNAME%") do echo   release\%%~nxF  (%%~zF bytes)

echo.
echo SHA256 (append to release\SHA256SUMS when you publish):
certutil -hashfile "%ROOT%\release\%OUTNAME%" SHA256 2>nul | findstr /v hash
echo.
echo Done. This is a full factory-reset image -- flash it at 0x0 to wipe
echo settings by design (see flash.md). To update a device and keep its
echo settings, upload the app-only binary instead: arduino-cli upload app.

endlocal
