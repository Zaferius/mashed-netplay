[CmdletBinding()]
param([string]$OutputDirectory = (Join-Path $PSScriptRoot '..\..\..\build-baseline\phase9'))
$ErrorActionPreference = 'Stop'
$output = (New-Item -ItemType Directory -Force -Path $OutputDirectory).FullName
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$source = Join-Path $PSScriptRoot '..\..\server\ui\Program.cs'
& $compiler /nologo /warn:4 /warnaserror /optimize+ /target:winexe /platform:anycpu "/out:$output\MashedRooms.exe" /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.Web.Extensions.dll $source
if ($LASTEXITCODE) { throw 'Server management UI compilation failed' }
Get-FileHash -LiteralPath (Join-Path $output 'MashedRooms.exe')
