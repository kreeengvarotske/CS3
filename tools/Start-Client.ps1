[CmdletBinding()]
param(
    [string] $Client,
    [ValidatePattern('^[a-zA-Z0-9][a-zA-Z0-9.-]*$')]
    [string] $Server = '127.0.0.1',
    [ValidateRange(1, 65535)]
    [int] $Port = 17777,
    [switch] $FlatRender,
    [switch] $Windowed,
    [switch] $NoVSync,
    [ValidateSet('DX11', 'DX12')]
    [string] $GraphicsAPI = 'DX11',
    [ValidateRange(0, 1000)]
    [int] $MaxFPS = 0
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
$effects = "t.MaxFPS $MaxFPS,r.AmbientOcclusionLevels 0,r.DepthOfFieldQuality 0,r.LensFlareQuality 0," +
    (Get-GameDisplayCommands -NoVSync:$NoVSync)
$arguments = @(
    "${Server}:$Port", '-nosplash', ('-ExecCmds="{0}"' -f $effects)) +
    (Get-GameGraphicsArguments $GraphicsAPI) +
    (Get-GameDisplayArguments -Windowed:$Windowed)
if ($FlatRender) { $arguments += '-RangeFlatRender' }
Start-Process -FilePath $clientPath -WorkingDirectory (Split-Path -Parent $clientPath) -ArgumentList $arguments
