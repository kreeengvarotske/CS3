[CmdletBinding()]
param(
    [string] $Client,
    [ValidatePattern('^[a-zA-Z0-9][a-zA-Z0-9.-]*$')]
    [string] $Server = '127.0.0.1',
    [ValidateRange(1, 65535)]
    [int] $Port = 17777,
    [switch] $FlatRender,
    [switch] $Windowed,
    [switch] $NoVSync
)

$ErrorActionPreference = 'Stop'
if (!$Client) {
    $Client = Join-Path $PSScriptRoot '..\Game\Saved\Builds\Client-Development\Windows\CS3.exe'
}
if (!(Test-Path -LiteralPath $Client -PathType Leaf)) {
    throw "Packaged client not found at $Client. Build it with Build-Client.ps1."
}
$clientPath = (Resolve-Path -LiteralPath $Client).Path
. "$PSScriptRoot\Game-Display.ps1"
$effects = 't.MaxFPS 0,r.AmbientOcclusionLevels 0,r.DepthOfFieldQuality 0,r.LensFlareQuality 0,' +
    (Get-GameDisplayCommands -NoVSync:$NoVSync)
$arguments = @(
    "${Server}:$Port", '-dx11', '-nosplash', ('-ExecCmds="{0}"' -f $effects)) +
    (Get-GameDisplayArguments -Windowed:$Windowed)
if ($FlatRender) { $arguments += '-RangeFlatRender' }
Start-Process -FilePath $clientPath -WorkingDirectory (Split-Path -Parent $clientPath) -ArgumentList $arguments
