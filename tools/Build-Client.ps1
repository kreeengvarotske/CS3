[CmdletBinding()]
param(
    [string] $Engine,
    [string] $Output,
    [ValidateSet('Development', 'Shipping')]
    [string] $Configuration = 'Development'
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\Resolve-Engine.ps1"
$Engine = Resolve-CS3Engine $Engine
$game = (Resolve-Path "$PSScriptRoot\..\Game").Path
$project = Join-Path $game 'CS3.uproject'
$automation = Join-Path $Engine 'Engine\Build\BatchFiles\RunUAT.bat'
if (!(Test-Path -LiteralPath $automation)) {
    throw "Specify the UE installation folder using -Engine. Checked $Engine"
}
if (!$Output) { $Output = Join-Path $game "Saved\Builds\Client-$Configuration" }
$Output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
New-Item -ItemType Directory -Force -Path $Output | Out-Null

$arguments = @('BuildCookRun', "-project=$project", '-platform=Win64', "-clientconfig=$Configuration",
    '-map=/Engine/Maps/Entry', '-build', '-cook', '-stage', '-pak', '-archive', "-archivedirectory=$Output",
    '-unattended', '-nop4', '-utf8output')
& $automation @arguments
if ($LASTEXITCODE -ne 0) { throw "Packaging failed with exit code $LASTEXITCODE" }
$client = Join-Path $Output 'Windows\CS3.exe'
if (!(Test-Path -LiteralPath $client)) { throw "Client executable missing at $client" }
Write-Host "Client built at $client"
