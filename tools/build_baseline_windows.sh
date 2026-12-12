#!/usr/bin/env bash
set -euo pipefail

unset MFL_CI_SMOKE MFL_CI_PLAYER2 MFL_CI_TRACE MFL_CI_NETPLAY MFL_CI_NETPLAY_GROUP
variant=${MFL_BUILD_VARIANT:-fixes}
case "$variant" in
    fixes) export FIXES=all ;;
    off) unset FIXES ;;
    smoke) export FIXES=all MFL_CI_SMOKE=1 ;;
    player2) export FIXES=all MFL_CI_PLAYER2=1 ;;
    player2-smoke) export FIXES=all MFL_CI_PLAYER2=1 MFL_CI_SMOKE=1 ;;
    trace) export FIXES=all MFL_CI_TRACE=1 MFL_CI_SMOKE=1 ;;
    netplay) export FIXES=all MFL_CI_NETPLAY=1 MFL_CI_SMOKE=1 ;;
    netplay-group) export FIXES=all MFL_CI_NETPLAY=1 MFL_CI_NETPLAY_GROUP=1 MFL_CI_SMOKE=1 ;;
    *) printf 'Usage: build_baseline_windows.cmd [fixes|off|smoke|player2|player2-smoke|trace|netplay|netplay-group]\n' >&2; exit 2 ;;
esac

for tool in python3 i686-w64-mingw32-gcc as objcopy objdump nm cl.exe rc.exe; do
    command -v "$tool" >/dev/null || { printf 'Missing build tool: %s\n' "$tool" >&2; exit 1; }
done

# Some versions of the MSYS2 packages expose binutils without the triplet.
mkdir -p ../tools/x86-bin
for tool in gcc g++ as ld ar nm objcopy objdump strip ranlib dlltool windres; do
    if ! command -v "i686-w64-mingw32-$tool" >/dev/null; then
        ln -sf "$(command -v "$tool.exe")" "../tools/x86-bin/i686-w64-mingw32-$tool.exe"
    fi
done
export PATH="$(realpath ../tools/x86-bin):$PATH"

mkdir -p ../build-baseline
build=$(realpath ../build-baseline)
export RW_DLL="$(realpath "${MFL_RW_DLL:-../test-game/mflrw.dll}")"
if [[ ! -f "$RW_DLL" ]]; then
    printf 'Missing pinned mflrw.dll at %s\n' "$RW_DLL" >&2
    exit 1
fi

git show HEAD:data/link/MFLng.manifest > "$build/mflng.manifest"
printf '1 24 "%s"\n1 ICON "%s"\n' \
    "$(cygpath -m "$build/mflng.manifest")" \
    "$(cygpath -m "$PWD/assets/icon/mflng.ico")" > "$build/mflng.rc"
MSYS2_ARG_CONV_EXCL='*' rc.exe /nologo /fo "$(cygpath -w "$build/mflng.res")" "$(cygpath -w "$build/mflng.rc")"

python3 tools/ci/private_layout.py .
export CC=v143 LIB_CRT=v143md MSVCW_NATIVE=1 AUDIO_DLL=1 LINKFLAGS=/manifest:no PYTHONHASHSEED=1
export RES="$build/mflng.res" OBJCACHE="$build/objcache"
export JOBS="${MFL_BUILD_JOBS:-4}"
work=$(mktemp -d "$build/$variant.XXXXXXXX")
printf 'Build work directory %s\n' "$work"
{
    printf '%s\n' "MSVC tools $VCToolsVersion"
    i686-w64-mingw32-gcc --version | sed -n '1p'
    python3 --version
    tools/delink/link_ci.sh "$work"
    python3 tools/ci/pe_check.py "$work/ours.exe" --rwdll "$RW_DLL" \
        --manifest "$build/mflng.manifest" --icon assets/icon/mflng.ico
} 2>&1 | tee "$work.log"
output="$build/$variant"
mkdir -p "$output"
if [[ "$variant" == player2 || "$variant" == player2-smoke ]]; then
    mkdir -p "$work/backend"
    backend_path=$(cygpath -w "$work/backend")
    MSYS2_ARG_CONV_EXCL='*' cl.exe /nologo /LD /TC /std:c11 /W3 /WX /O2 /MT /I src \
        "/Fo$backend_path/" "/Fe$backend_path/mfl_player2.dll" \
        netplay/player2_backend.c netplay/player2_input.c netplay/loopback_input.c /link ws2_32.lib
    cp "$work/backend/mfl_player2.dll" "$output/"
fi
if [[ "$variant" == netplay || "$variant" == netplay-group ]]; then
    defs=()
    if [[ "$variant" == netplay-group ]]; then defs+=(/DMFL_FIX_DEVELOPER_NETPLAY_GROUP=1); fi
    mkdir -p "$work/backend"
    backend_path=$(cygpath -w "$work/backend")
    MSYS2_ARG_CONV_EXCL='*' cl.exe /nologo /LD /TC /std:c11 /W3 /WX /O2 /MT \
        /I src "${defs[@]}" "/Fo$backend_path/" "/Fe$backend_path/mfl_race_link.dll" netplay/race_link.c /link ws2_32.lib
    cp "$work/backend/mfl_race_link.dll" "$output/"
fi
cp "$work/ours.exe" "$work/ours.map" "$output/"
cp "$work.log" "$build/$variant-build.log"
printf 'Built %s/ours.exe\n' "$output"
