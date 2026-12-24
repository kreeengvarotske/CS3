[CmdletBinding()]
param(
    [string] $Client = "$PSScriptRoot\..\Game\Saved\Builds\Client-Development\Windows\CS3.exe",
    [ValidatePattern('^[a-zA-Z0-9][a-zA-Z0-9.-]*$')]
    [string] $Server = '127.0.0.1',
    [ValidateRange(1, 65535)]
    [int] $Port = 17777,
    [switch] $FlatRender
)

$ErrorActionPreference = 'Stop'
if (!(Test-Path -LiteralPath $Client -PathType Leaf)) {
    throw "Packaged client not found at $Client. Build it with Build-Client.ps1."
}
$clientPath = (Resolve-Path -LiteralPath $Client).Path
$effects = 't.MaxFPS 0,r.VSync 0,r.AmbientOcclusionLevels 0,r.SSR.Quality 0,r.DepthOfFieldQuality 0,r.LensFlareQuality 0'
$arguments = @(
    "${Server}:$Port", '-dx11', '-windowed', '-ResX=1280', '-ResY=720', '-nosplash', ('-ExecCmds="{0}"' -f $effects))
if ($FlatRender) { $arguments += '-RangeFlatRender' }
Start-Process -FilePath $clientPath -WorkingDirectory (Split-Path -Parent $clientPath) -ArgumentList $arguments
