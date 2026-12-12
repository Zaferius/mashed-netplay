[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$GameBuild,
    [Parameter(Mandatory=$true)][string]$GroupGameBuild,
    [Parameter(Mandatory=$true)][string]$ServerBuild,
    [Parameter(Mandatory=$true)][string]$UiBuild,
    [Parameter(Mandatory=$true)][string]$Runtime,
    [Parameter(Mandatory=$true)][string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
$output = (New-Item -ItemType Directory -Force -Path $OutputDirectory).FullName
$payload = Join-Path $output 'netplay-payload.zip'
python (Join-Path $PSScriptRoot 'package_netplay.py') --game $GameBuild --game-group $GroupGameBuild --server $ServerBuild --ui $UiBuild --runtime $Runtime --output $payload |
    Tee-Object -FilePath (Join-Path $output 'payload-sha256.txt')
if ($LASTEXITCODE) { throw 'Payload verification failed' }
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$source = Join-Path $PSScriptRoot '..\..\server\installer\Program.cs'
& $compiler /nologo /warn:4 /warnaserror /optimize+ /target:winexe /platform:anycpu "/out:$output\MashedNetplaySetup.exe" "/resource:$payload,MashedNetplayPayload" /r:System.Windows.Forms.dll /r:System.IO.Compression.dll $source
if ($LASTEXITCODE) { throw 'Installer compilation failed' }
Get-FileHash -LiteralPath (Join-Path $output 'MashedNetplaySetup.exe')
