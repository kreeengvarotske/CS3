[CmdletBinding()]
param(
    [Parameter(Mandatory, Position = 0)]
    [string] $Path
)

$ErrorActionPreference = 'Stop'
$shots = @(Import-Csv -LiteralPath $Path)
if (!$shots.Count) { throw 'No shots in this recording.' }
if (!$shots[0].PSObject.Properties['Probe']) { throw 'Recording predates the click probe.' }

$matched = 0
$unmatched = 0
$off = 0
$changed = 0
$hitChanged = 0
$source = $null
foreach ($shot in $shots) {
    if ($shot.Probe -eq 'Off') { $off++; continue }
    if ($shot.Probe -eq 'Unmatched') { $unmatched++; continue }
    if ($shot.Probe -notin 'Slate','Synthetic' -or !$shot.Zone -or !$shot.PressZone) {
        throw "Invalid probe row at frame $($shot.Frame)"
    }
    if ($source -and $source -ne $shot.Probe) { throw 'Mixed synthetic and live input.' }
    $source = $shot.Probe
    $matched++
    if ($shot.Zone -ne $shot.PressZone) {
        $changed++
        if ($shot.Zone -eq 'Miss' -or $shot.PressZone -eq 'Miss') { $hitChanged++ }
        Write-Verbose "Frame $($shot.Frame), press $($shot.PressMs) ms: $($shot.PressZone) at press, $($shot.Zone) at frame end"
    }
}

[pscustomobject]@{
    Source = $source
    Shots = $shots.Count
    Matched = $matched
    Unmatched = $unmatched
    Off = $off
    ZoneChanges = $changed
    HitMissChanges = $hitChanged
}
