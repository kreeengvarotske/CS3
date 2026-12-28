[CmdletBinding()]
param([Parameter(Mandatory, Position = 0)][string] $Path)

$ErrorActionPreference = 'Stop'
$toRotation = [Collections.Generic.List[double]]::new()
$toCamera = [Collections.Generic.List[double]]::new()
$events = 0
$missing = 0
$source = $null
$frequency = 0
$previous = 0
Import-Csv -LiteralPath $Path | ForEach-Object {
    $events++
    $received = [uint64]$_.ReceivedCycles
    $rotation = [uint64]$_.RotationCycles
    $camera = [uint64]$_.CameraCycles
    if ($events -eq 1) {
        $source = $_.Source
        $frequency = [double]$_.CyclesPerSecond
    }
    if ($_.Source -notin 'Synthetic','Controller' -or $_.Source -ne $source -or
        $_.Axis -notin 'X','Y' -or [int]$_.Sequence -ne $events -or !$received -or $received -lt $previous -or
        $frequency -le 0 -or [double]::IsInfinity($frequency) -or [double]::IsNaN($frequency) -or [double]$_.CyclesPerSecond -ne $frequency -or
        ($rotation -and $rotation -lt $received) -or ($camera -and (!$rotation -or $camera -lt $rotation))) {
        throw "Invalid controller timeline at event $events in $Path"
    }
    $previous = $received
    if (!$camera) {
        $missing++
    } else {
        $toRotation.Add(1000.0 * ($rotation - $received) / $frequency)
        $toCamera.Add(1000.0 * ($camera - $received) / $frequency)
    }
}
if (!$events) { throw "No non-zero mouse axis events in $Path" }

function Get-ControllerPercentiles($Values) {
    if (!$Values.Count) { return $null }
    $Values.Sort()
    [pscustomobject]@{
        P50 = $Values[([int][Math]::Ceiling(0.50 * $Values.Count) - 1)]
        P95 = $Values[([int][Math]::Ceiling(0.95 * $Values.Count) - 1)]
        P99 = $Values[([int][Math]::Ceiling(0.99 * $Values.Count) - 1)]
    }
}

# ReceivedCycles is controller entry, not physical mouse motion. No GPU or display time here.
[pscustomobject]@{
    Source = $source
    Events = $events
    Missing = $missing
    ControllerToRotationMs = Get-ControllerPercentiles $toRotation
    ControllerToCameraMs = Get-ControllerPercentiles $toCamera
}
