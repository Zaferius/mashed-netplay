[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$GroupGameBuild,
    [Parameter(Mandatory=$true)][string]$ServerBuild,
    [Parameter(Mandatory=$true)][string]$UiBuild,
    [Parameter(Mandatory=$true)][string]$Runtime,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [string]$ArtworkPath
)
$ErrorActionPreference = 'Stop'
$output = (New-Item -ItemType Directory -Force -Path $OutputDirectory).FullName
$payload = Join-Path $output 'netplay-payload.zip'
python (Join-Path $PSScriptRoot 'package_netplay.py') --game-group $GroupGameBuild --server $ServerBuild --ui $UiBuild --runtime $Runtime --output $payload |
    Tee-Object -FilePath (Join-Path $output 'payload-sha256.txt')
if ($LASTEXITCODE) { throw 'Payload verification failed' }
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$repo = Join-Path $PSScriptRoot '..\..'
$source = Join-Path $repo 'server\installer\Program.cs'
$window = Join-Path $repo 'server\installer\SetupWindow.cs'
if (!$ArtworkPath) {
    $ArtworkPath = Join-Path $repo 'docs\images\readme-cover.jpg'
}
$artwork = (Resolve-Path -LiteralPath $ArtworkPath).Path
$icon = Join-Path $repo 'assets\icon\mflng.ico'
& $compiler /nologo /warn:4 /warnaserror /codepage:65001 /optimize+ /target:winexe /platform:anycpu "/out:$output\MashedNetplaySetup.exe" "/resource:$payload,MashedNetplayPayload" "/resource:$artwork,MashedNetplayArtwork" "/win32icon:$icon" /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.IO.Compression.dll $source $window
if ($LASTEXITCODE) { throw 'Installer compilation failed' }
Get-FileHash -LiteralPath (Join-Path $output 'MashedNetplaySetup.exe')
