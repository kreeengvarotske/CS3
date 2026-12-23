[CmdletBinding()]
param(
    [string] $Engine = 'D:\CS3\Engine\UE_5.9',
    [switch] $Check,
    [ValidateRange(0, 1000)]
    [int] $MaxFPS = 0
)

$ErrorActionPreference = 'Stop'
$game = (Resolve-Path "$PSScriptRoot\..\Game").Path
$project = Join-Path $game 'CS3.uproject'
$build = Join-Path $Engine 'Engine\Build\BatchFiles\Build.bat'
$editor = Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
if (!(Test-Path -LiteralPath $build) -or !(Test-Path -LiteralPath $editor)) {
    throw "Specify the UE installation folder using -Engine. Checked $Engine"
}
& $build CS3Editor Win64 Development "-Project=$project" -WaitMutex
if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)" }

$options = @($project, '-game', '-dx11', '-culture=en', '-NoLiveCoding', '-windowed',
    '-ResX=1280', '-ResY=720', '-nosplash', '-nop4', "-ExecCmds=t.MaxFPS $MaxFPS")
if (!$Check) {
    & $editor @options
    if ($LASTEXITCODE -ne 0) { throw "Range exited with code $LASTEXITCODE" }
    return
}

$log = Join-Path $game "Saved\Logs\RangeCheck-$([guid]::NewGuid()).log"
$options += @('-RangeCheck', '-unattended', '-RenderOffscreen', '-nosound', "-abslog=$log")
& $editor @options
if ($LASTEXITCODE -ne 0) { throw "Unreal failed ($LASTEXITCODE). See $log" }
$lines = Get-Content -LiteralPath $log
if (!($lines -match 'LogTemp: Display: RangeCheck PASS') -or ($lines -match ': Error:')) {
    throw "Range verification failed. See $log"
}
$capture = $lines | Select-String 'Capture SAVED: 120 samples (.+)$' | Select-Object -Last 1
if (!$capture) { throw "Capture missing. See $log" }
$name = Split-Path -Leaf $capture.Matches[0].Groups[1].Value
$base = Join-Path $game "Saved\Measurements\$name"
$shots = Import-Csv -LiteralPath "$base-shots.csv"
if (($shots.Zone -join ',') -ne 'Head,Torso,Miss' -or ($shots.Sample -join ',') -ne '20,40,60') {
    throw "Unexpected shot results. See $base-shots.csv"
}
$stats = & "$PSScriptRoot\Measure-FrameTime.ps1" -Path "$base-frames.csv"
if ($stats.Frames -ne 120) { throw "Expected 120 frames. See $base-frames.csv" }
Write-Host "RangeCheck PASS. Measurements: $base"
$stats
