@echo off
setlocal
REM ---------------------------------------------------------------------------
REM arduino-local.bat -- run the repo-local arduino-cli in Arduino\.
REM
REM   tools\arduino-local.bat <any arduino-cli arguments>
REM
REM Points arduino-cli at folders inside <repo>\Arduino\ instead of
REM %LOCALAPPDATA%\Arduino15 and Documents\Arduino, so the cores, libraries,
REM downloads and build cache all live in the repo folder and nothing is
REM installed system-wide. See docs/build-windows-local.md.
REM ---------------------------------------------------------------------------

set "LOCAL=%~dp0..\Arduino"
for %%I in ("%LOCAL%") do set "LOCAL=%%~fI"

if not exist "%LOCAL%\arduino-cli.exe" (
    echo %LOCAL%\arduino-cli.exe not found.
    echo Run tools\setup-local.bat first, or see docs\build-windows-local.md.
    exit /b 1
)

REM Environment variables override any global arduino-cli.yaml.
set "ARDUINO_DIRECTORIES_DATA=%LOCAL%\data"
set "ARDUINO_DIRECTORIES_DOWNLOADS=%LOCAL%\downloads"
set "ARDUINO_DIRECTORIES_USER=%LOCAL%\user"
set "ARDUINO_BUILD_CACHE_PATH=%LOCAL%\cache"

"%LOCAL%\arduino-cli.exe" %*
exit /b %errorlevel%
