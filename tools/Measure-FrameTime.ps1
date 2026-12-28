[CmdletBinding()]
param(
    [Parameter(Mandatory, Position = 0)]
    [string] $Path,
    [string] $Column = 'FrameTimeMs'
)

$ErrorActionPreference = 'Stop'
$samples = [System.Collections.Generic.List[double]]::new()
Import-Csv -LiteralPath $Path | ForEach-Object {
    $field = $_.PSObject.Properties[$Column]
    if ($null -eq $field) { throw "Missing column '$Column' in $Path" }

    $value = 0.0
    $valid = [double]::TryParse($field.Value, [Globalization.NumberStyles]::Float,
        [Globalization.CultureInfo]::InvariantCulture, [ref] $value)
    if (!$valid -or $value -le 0 -or [double]::IsInfinity($value) -or [double]::IsNaN($value)) {
        throw "Invalid frame time in '$Column' at sample $($samples.Count + 1)"
    }
    $samples.Add($value)
}

$count = $samples.Count
if (!$count) { throw "No samples in $Path" }
$samples.Sort()
$middle = [int][Math]::Floor($count / 2)
$median = $samples[$middle]
if ($count % 2 -eq 0) {
    $median = ($samples[$middle - 1] + $median) / 2
}

# Nearest rank uses one-based positions.
$rank = [int][Math]::Ceiling(0.99 * $count)
$total = ($samples | Measure-Object -Sum).Sum
[pscustomobject]@{
    Frames = $count
    Seconds = $total / 1000
    AverageFPS = 1000 * $count / $total
    MedianMs = $median
    P95Ms = $samples[([int][Math]::Ceiling(0.95 * $count) - 1)]
    P99Ms = $samples[$rank - 1]
    MaxMs = $samples[$count - 1]
}
