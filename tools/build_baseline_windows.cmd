@echo off
setlocal
cd /d "%~dp0.."
if errorlevel 1 exit /b 1
if not defined MFL_MSYS2 set "MFL_MSYS2=%CD%\..\tools\msys64"
if not exist "%MFL_MSYS2%\usr\bin\bash.exe" (
    echo MSYS2 bash.exe is missing at "%MFL_MSYS2%".
    exit /b 1
)
if not defined MFL_VS_ROOT (
    for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "MFL_VS_ROOT=%%I"
)
if not defined MFL_VS_ROOT (
    echo No MSVC x86 installation was found.
    exit /b 1
)
if defined MFL_VCTOOLS_VERSION (
    call "%MFL_VS_ROOT%\VC\Auxiliary\Build\vcvarsamd64_x86.bat" -vcvars_ver=%MFL_VCTOOLS_VERSION%
) else (
    call "%MFL_VS_ROOT%\VC\Auxiliary\Build\vcvarsamd64_x86.bat"
)
if errorlevel 1 exit /b 1
set "MSYSTEM=MINGW32"
set "MSYS2_PATH_TYPE=inherit"
set "CHERE_INVOKING=1"
set "MFL_BUILD_VARIANT=%~1"
"%MFL_MSYS2%\usr\bin\bash.exe" -lc "bash tools/build_baseline_windows.sh"
exit /b %ERRORLEVEL%
