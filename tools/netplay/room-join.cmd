@echo off
setlocal
pushd "%~dp0..\..\.." || exit /b 1
if /i not "%~1"=="--pipe" echo Enter a display name and paste the MFL1 invitation into the hidden prompt.
if /i not "%~1"=="--pipe" echo Type play when joined. Use leave to exit the room.
"build-baseline\phase6\MashedServer.exe" join --game "netplay-client-game\MFLng.netplay.exe" %*
set "rc=%errorlevel%"
popd
exit /b %rc%
