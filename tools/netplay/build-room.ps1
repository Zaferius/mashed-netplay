[CmdletBinding()]
param([string]$OutputDirectory = (Join-Path $PSScriptRoot '..\..\..\build-baseline\phase6'))
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$out = (New-Item -ItemType Directory -Force -Path $OutputDirectory).FullName
$previous = $env:CARGO_TARGET_DIR
Push-Location (Join-Path $repo 'server')
try {
    $env:CARGO_TARGET_DIR = [IO.Path]::GetFullPath((Join-Path $repo '..\build-baseline\room-target'))
    cargo test --locked --release --target x86_64-pc-windows-msvc
    if ($LASTEXITCODE) { throw 'Room unit tests failed' }
    cargo build --locked --release --target x86_64-pc-windows-msvc
    if ($LASTEXITCODE) { throw 'Server compilation failed' }
    Copy-Item -LiteralPath (Join-Path $env:CARGO_TARGET_DIR 'x86_64-pc-windows-msvc\release\MashedServer.exe') -Destination $out
    Get-FileHash -LiteralPath (Join-Path $out 'MashedServer.exe') | Format-List
} finally {
    Pop-Location
    $env:CARGO_TARGET_DIR = $previous
}
