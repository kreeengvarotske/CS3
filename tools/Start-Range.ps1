[CmdletBinding()]
param(
    [string] $Engine,
    [string] $ClientExecutable,
    [switch] $Check,
    [switch] $ShowWindow,
    [switch] $Benchmark,
    [switch] $InstancedMeshes,
    [switch] $FlatRender,
    [switch] $LowEffects,
    [switch] $ClickProbe,
    [switch] $AutoRecord,
    [switch] $Windowed,
    [switch] $NoVSync,
    [ValidateSet('DX11', 'DX12')]
    [string] $GraphicsAPI = 'DX11',
    [switch] $InputTiming,
    [ValidateRange(25, 100)]
    [int] $BenchmarkScreenPercentage = 100,
    [ValidateRange(0.001, 0.5)]
    [double] $Sensitivity = 0.05,
    [ValidateRange(0, 1000)]
    [int] $MaxFPS = 0
)

$ErrorActionPreference = 'Stop'
if ($Benchmark -and ($Check -or $AutoRecord -or $ClickProbe)) {
    throw 'Run -Benchmark separately from -Check, -AutoRecord and -ClickProbe.'
}
if ($PSBoundParameters.ContainsKey('BenchmarkScreenPercentage') -and !$Benchmark) {
    throw 'Use -BenchmarkScreenPercentage with -Benchmark.'
}
if ($ShowWindow -and !$Check) { throw 'Use -ShowWindow with -Check.' }
if ($InputTiming -and $Benchmark) { throw 'Run -InputTiming separately from -Benchmark.' }
if (($Windowed -or $NoVSync) -and ($Benchmark -or ($Check -and !$ShowWindow))) {
    throw 'Window and VSync options require an interactive launch or -Check -ShowWindow.'
}
. "$PSScriptRoot\Game-Display.ps1"
if ($ClientExecutable) {
    if ($Engine) { throw 'Choose either -ClientExecutable or -Engine.' }
    $executable = Resolve-CS3ClientBinary $ClientExecutable
    $game = (Resolve-Path -LiteralPath (Join-Path (Split-Path -Parent $executable) '..\..')).ProviderPath
    $project = 'CS3'
} else {
    . "$PSScriptRoot\Resolve-Engine.ps1"
    $Engine = Resolve-CS3Engine $Engine
    $game = (Resolve-Path "$PSScriptRoot\..\Game").Path
    $project = Join-Path $game 'CS3.uproject'
    $build = Join-Path $Engine 'Engine\Build\BatchFiles\Build.bat'
    $executable = Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
    if (!(Test-Path -LiteralPath $build) -or !(Test-Path -LiteralPath $executable)) {
        throw "Specify the UE installation folder using -Engine. Checked $Engine"
    }
    & $build CS3Editor Win64 Development "-Project=$project" -WaitMutex
    if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)" }
}

$commands = "t.MaxFPS $MaxFPS"
$displayArguments = @('-windowed', '-ResX=1280', '-ResY=720')
if ((!$Check -and !$Benchmark) -or $ShowWindow) {
    $commands += ',' + (Get-GameDisplayCommands -NoVSync:$NoVSync)
    $displayArguments = Get-GameDisplayArguments -Windowed:$Windowed
} elseif ($Benchmark) {
    $commands += ",r.VSync 0,r.ScreenPercentage $BenchmarkScreenPercentage"
}
if ($ShowWindow) {
    $displaySettings = [ordered]@{
        'r.VSync' = [int](!$NoVSync)
        'r.DynamicRes.OperationMode' = 0
        'r.ScreenPercentage' = 100
        'r.SecondaryScreenPercentage.GameViewport' = 100
        'r.AntiAliasingMethod' = 1
        'r.FXAA.Quality' = 5
        'r.MotionBlurQuality' = 0
        'r.SSR.Quality' = 0
    }
    $commands += ',' + ($displaySettings.Keys -join ',')
}
if ($LowEffects) {
    $commands += ',r.AmbientOcclusionLevels 0,r.SSR.Quality 0,r.DepthOfFieldQuality 0,r.LensFlareQuality 0,r.MotionBlurQuality 0,r.SceneColorFringeQuality 0'
}
$options = @($project, '-game', '-culture=en', '-NoLiveCoding',
    '-nosplash', '-nop4', "-ExecCmds=$commands") + $displayArguments + (Get-GameGraphicsArguments $GraphicsAPI)
if ($InputTiming -or $Check) { $options += '-RangeInputTiming' }
if ($InstancedMeshes) { $options += '-RangeInstancedMeshes' }
if ($FlatRender) { $options += '-RangeFlatRender' }
if (!$Check -and !$Benchmark) {
    if ($ClickProbe) { $options += '-ClickProbe' }
    if ($AutoRecord) { $options += '-RangeAutoRecord' }
    $options += "-RangeSensitivity=$($Sensitivity.ToString([Globalization.CultureInfo]::InvariantCulture))"
    & $executable @options | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Range exited with code $LASTEXITCODE" }
    return
}

$log = Join-Path $game "Saved\Logs\RangeCheck-$([guid]::NewGuid()).log"
$mode = if ($Benchmark) { '-RangeBench' } else { '-RangeCheck' }
$options += @($mode, '-nosound', "-abslog=$log")
if (!$ShowWindow) { $options += @('-unattended', '-RenderOffscreen') }
& $executable @options | Out-Host
if ($LASTEXITCODE -ne 0) { throw "Unreal failed ($LASTEXITCODE). See $log" }
Assert-GameGraphicsProfile -Log $log -GraphicsAPI $GraphicsAPI
$lines = Get-Content -LiteralPath $log
$expectedLighting = if ($FlatRender) { 'flat' } else { 'standard' }
if (!($lines -match "Range renderer lighting=$expectedLighting$")) {
    throw "Expected range renderer lighting=$expectedLighting. See $log"
}
if ($ShowWindow) {
    foreach ($setting in $displaySettings.GetEnumerator()) {
        $expectedValue = [regex]::Escape(('{0} = "{1}"' -f $setting.Key, $setting.Value))
        if (!($lines -match "$expectedValue\s+LastSetBy:")) {
            throw "Unexpected display setting $($setting.Key). See $log"
        }
    }
}
if ($Benchmark) {
    $capture = $lines | Select-String 'Capture SAVED: (\d+) samples (.+)$' | Select-Object -Last 1
    if (!$capture -or ($lines -match ': Error:')) { throw "Benchmark failed. See $log" }
    $name = Split-Path -Leaf $capture.Matches[0].Groups[2].Value
    $path = Join-Path $game "Saved\Measurements\$name-frames.csv"
    $stats = & "$PSScriptRoot\Measure-FrameTime.ps1" -Path $path
    if ($stats.Frames -ne [int]$capture.Matches[0].Groups[1].Value -or $stats.Seconds -lt 11.99) {
        throw "Incomplete benchmark. See $path"
    }
    Write-Host "LowEffects=$LowEffects FlatRender=$FlatRender InstancedMeshes=$InstancedMeshes ScreenPercentage=$BenchmarkScreenPercentage MaxFPS=$MaxFPS Measurements=$path"
    $stageTimes = $lines | Select-String 'Range stage times (.+)$' | Select-Object -Last 1
    if ($stageTimes) { Write-Host $stageTimes.Matches[0].Groups[1].Value }
    $stats
    return
}
$limits = @($lines | ForEach-Object { if ($_ -match 'LogTemp: Display: RangeCap (\d+)$') { [int]$Matches[1] } })
if ($limits.Count -ne 4 -or (($limits | Sort-Object) -join ',') -ne '0,60,120,240') {
    throw "F6 did not cycle through all limits. See $log"
}
if (!($lines -match 'LogTemp: Display: RangeCheck PASS') -or ($lines -match ': Error:')) {
    throw "Range verification failed. See $log"
}
$capture = $lines | Select-String 'Capture SAVED: 120 samples (.+)$' | Select-Object -Last 1
if (!$capture) { throw "Capture missing. See $log" }
$name = Split-Path -Leaf $capture.Matches[0].Groups[1].Value
$base = Join-Path $game "Saved\Measurements\$name"
$timing = & "$PSScriptRoot\Measure-InputTiming.ps1" -Path "$base-input.csv"
if ($timing.Source -ne 'Synthetic' -or $timing.Events -ne 14 -or $timing.Missing -ne 0 -or
    !($lines -match 'Range input timeline events=14 dropped=0')) {
    throw "Incomplete synthetic input timeline. See $base-input.csv"
}
$shots = Import-Csv -LiteralPath "$base-shots.csv"
if (($shots.PressZone -join ',') -ne 'Head,Torso,Miss,Miss,Head,' -or
    ($shots.Probe -join ',') -ne 'Synthetic,Synthetic,Synthetic,Synthetic,Synthetic,Unmatched' -or
    [Math]::Abs([double]$shots[3].PressYaw - 4) -gt 0.0001 -or
    [Math]::Abs([double]$shots[4].PressYaw) -gt 0.0001 -or
    [double]$shots[3].PressMs -gt [double]$shots[4].PressMs) {
    throw "Click probe mismatch. See $base-shots.csv"
}
if (($shots.Zone -join ',') -ne 'Head,Torso,Miss,Head,Head,Miss' -or ($shots.Sample -join ',') -ne '20,40,60,65,65,120') {
    throw "Unexpected shot results. See $base-shots.csv"
}
$stats = & "$PSScriptRoot\Measure-FrameTime.ps1" -Path "$base-frames.csv"
if ($stats.Frames -ne 120) { throw "Expected 120 frames. See $base-frames.csv" }
$rows = Import-Csv -LiteralPath "$base-frames.csv"
$events = @(Import-Csv -LiteralPath "$base-input.csv")
if ([double]$events[3].Delta -ne -100 -or [double]$events[4].Delta -ne -80 -or
    $events[3].Frame -ne $rows[64].Frame -or $events[4].Frame -ne $rows[64].Frame -or
    $events[-1].Frame -ne $rows[119].Frame) {
    throw "Mouse timeline lost a batched event or the last camera. See $base-input.csv"
}
if ([int]$rows[64].SamplesX -ne 2 -or [double]$rows[64].MouseX -ne -180 -or
    [int]$rows[64].Presses -ne 2 -or [int]$rows[119].Presses -ne 1 -or
    ($rows | Measure-Object -Property Presses -Sum).Sum -ne 6) {
    throw "Batched mouse events or final click missing. See $base-frames.csv"
}
foreach ($shot in $shots) {
    if ($rows[([int]$shot.Sample - 1)].Frame -ne $shot.Frame) { throw 'Shot and input frames differ' }
}
foreach ($row in $rows) {
    if ([Math]::Abs([double]$row.MaxFPS - $MaxFPS) -gt 0.01) { throw 'Unexpected frame limit' }
    if ([Math]::Abs([double]$row.MouseX * [double]$row.DegreesPerUnit - [double]$row.YawDelta) -gt 0.0001 -or
        [Math]::Abs([double]$row.MouseY * [double]$row.DegreesPerUnit - [double]$row.PitchDelta) -gt 0.0001) {
        throw "Unexpected rotation at frame $($row.Frame)"
    }
}
$fine = @($rows | Where-Object { [double]$_.MouseX -eq -10 })
if ($fine.Count -ne 8 -or ($fine | Where-Object { [Math]::Abs([double]$_.YawDelta + 0.51) -gt 0.0001 })) {
    throw 'Fine sensitivity check failed'
}
Write-Host "RangeCheck PASS. Measurements: $base"
$stats
