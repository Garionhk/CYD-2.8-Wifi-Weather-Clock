@echo off
setlocal
REM ---------------------------------------------------------------------------
REM setup-local.bat -- one-time setup of a self-contained toolchain in Arduino\.
REM
REM   tools\setup-local.bat
REM
REM 1. downloads arduino-cli (Windows 64-bit) into Arduino\ if it is not there,
REM 2. installs the esp32:esp32 core into Arduino\data,
REM 3. installs TFT_eSPI, XPT2046_Touchscreen, ArduinoJson into Arduino\user,
REM 4. copies the ST7789 display config over TFT_eSPI's User_Setup.h.
REM
REM Safe to re-run: it updates what is installed and re-applies step 4 (needed
REM after every TFT_eSPI update). See docs/build-windows-local.md.
REM ---------------------------------------------------------------------------

cd /d "%~dp0.."
set "ROOT=%CD%"
set "LOCAL=%ROOT%\Arduino"
set "ACLI=call "%~dp0arduino-local.bat""
set "ZIPURL=https://downloads.arduino.cc/arduino-cli/arduino-cli_latest_Windows_64bit.zip"

if not exist "%LOCAL%" mkdir "%LOCAL%"

REM --- 1. arduino-cli ----------------------------------------------------------
if exist "%LOCAL%\arduino-cli.exe" (
    echo [1/4] arduino-cli already in Arduino\ -- keeping it.
) else (
    echo [1/4] Downloading arduino-cli from %ZIPURL%
    curl -L --fail -o "%LOCAL%\arduino-cli.zip" "%ZIPURL%"
    if errorlevel 1 goto :download_failed
    tar -xf "%LOCAL%\arduino-cli.zip" -C "%LOCAL%" arduino-cli.exe
    if errorlevel 1 goto :download_failed
    del "%LOCAL%\arduino-cli.zip"
)
%ACLI% version
if errorlevel 1 exit /b 1

REM --- 2. ESP32 core -----------------------------------------------------------
echo.
echo [2/4] Installing the esp32:esp32 core (large download, several minutes)
%ACLI% core update-index
if errorlevel 1 goto :failed
%ACLI% core install esp32:esp32
if errorlevel 1 goto :failed

REM --- 3. libraries ------------------------------------------------------------
echo.
echo [3/4] Installing libraries
%ACLI% lib install TFT_eSPI XPT2046_Touchscreen ArduinoJson
if errorlevel 1 goto :failed

REM --- 4. display config -------------------------------------------------------
echo.
echo [4/4] Installing the TFT_eSPI display config (ST7789, both 2.8in panels)
copy /y "config\User_Setup_2432S028R_ST7789.h.template" "%LOCAL%\user\libraries\TFT_eSPI\User_Setup.h" >nul
if errorlevel 1 goto :failed

echo.
echo Local toolchain ready in %LOCAL%
echo Build with:  tools\build.bat
exit /b 0

:download_failed
echo.
echo Could not download or unpack arduino-cli. Download the Windows 64-bit zip
echo yourself from https://github.com/arduino/arduino-cli/releases and put
echo arduino-cli.exe in %LOCAL%\, then run this script again.
if exist "%LOCAL%\arduino-cli.zip" del "%LOCAL%\arduino-cli.zip"
exit /b 1

:failed
echo.
echo SETUP FAILED -- see the error above, and Troubleshooting in
echo docs\build-windows-local.md.
exit /b 1
