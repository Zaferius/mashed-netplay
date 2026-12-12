@echo off
setlocal
pushd "%~dp0..\..\.." || exit /b 1
if /i not "%~1"=="--pipe" echo Enter a display name and a room name. Copy the MFL1 code privately.
if /i not "%~1"=="--pipe" echo Type play after the guest joins. Use status to inspect the room and stop to close it.
"build-baseline\phase6\MashedServer.exe" host --capacity 2 --game "netplay-host-game\MFLng.netplay.exe" %*
set "rc=%errorlevel%"
popd
exit /b %rc%
