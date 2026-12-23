$ErrorActionPreference = 'Stop'
$file = [IO.Path]::GetTempFileName()
try {
    function Assert-FrameStats($values, $median, $p99) {
        @('FrameTimeMs') + $values | Set-Content -LiteralPath $file
        $result = & "$PSScriptRoot/Measure-FrameTime.ps1" -Path $file
        if ($result.Frames -ne $values.Count -or $result.MedianMs -ne $median -or $result.P99Ms -ne $p99) {
            throw "Unexpected statistics: $result"
        }
    }
    Assert-FrameStats @('4.25') 4.25 4.25
    Assert-FrameStats @(9, 2, 4) 4 9
    Assert-FrameStats (100..1) 50.5 99
    foreach ($bad in @('0', '-1', 'NaN', 'Infinity', 'n/a')) {
        try {
            Assert-FrameStats @(1, $bad) 1 1
            throw "Accepted invalid sample $bad"
        } catch {
            if ($_.Exception.Message -notlike 'Invalid frame time*') { throw }
        }
    }
    'Frame time tests passed'
} finally {
    Remove-Item -LiteralPath $file
}
