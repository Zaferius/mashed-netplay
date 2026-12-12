@echo off
setlocal
pushd "%~dp0..\..\..\netplay-client-game" || exit /b 1
set "MFL_NETPLAY_ROLE=C"
if not defined MFL_NETPLAY_SHARED_KEYBOARD set "MFL_NETPLAY_SHARED_KEYBOARD=1"
if not defined MFL_NETPLAY_HOST_PORT set "MFL_NETPLAY_HOST_PORT=35781"
if not defined MFL_NETPLAY_CLIENT_PORT set "MFL_NETPLAY_CLIENT_PORT=35782"
set "MFL_NETPLAY_TEST_INPUT="
set "MFL_QUICK_BATTLE_SMOKE="
set "LOCALAPPDATA=%CD%\netplay-profile"
if not exist "%LOCALAPPDATA%" mkdir "%LOCALAPPDATA%"
"%CD%\MFLng.netplay.exe"
exit /b %ERRORLEVEL%
