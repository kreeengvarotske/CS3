$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\Game-Display.ps1"
. "$PSScriptRoot\Resolve-Engine.ps1"

function Assert-DiagnosticFailure([scriptblock] $Run, [string] $Pattern) {
    try { & $Run } catch {
        if ($_.Exception.Message -like $Pattern) { return }
        throw
    }
    throw "Expected failure: $Pattern"
}

$file = [IO.Path]::GetTempFileName()
try {
    if (((Get-GameGraphicsArguments) -join ' ') -ne '-dx11 -sm5' -or
        ((Get-GameGraphicsArguments DX12) -join ' ') -ne '-dx12 -sm5') {
        throw 'Incorrect RHI arguments'
    }
    Assert-DiagnosticFailure { Resolve-CS3Engine $file } 'UE 5.9 not found*'
    $metadata = @(
        'LogInit: Command Line: -dx12 -sm5'
        'LogCsvProfiler: Display: Metadata set : rhiname="D3D11"'
        'LogCsvProfiler: Display: Metadata set : rhifeaturelevel="SM5"'
        'LogCsvProfiler: Display: Metadata set : shaderplatform="PCD3D_SM5"'
    )
    $metadata | Set-Content -LiteralPath $file
    Assert-GameGraphicsProfile -Log $file -GraphicsAPI DX11
    Assert-DiagnosticFailure { Assert-GameGraphicsProfile -Log $file -GraphicsAPI DX12 } 'Expected D3D12*'
    ($metadata -replace 'PCD3D_SM5','PCD3D_SM6') | Set-Content -LiteralPath $file
    Assert-DiagnosticFailure { Assert-GameGraphicsProfile -Log $file -GraphicsAPI DX11 } 'Expected D3D11*'

    $header = 'Sequence,Source,Axis,Delta,Samples,Frame,EventCycles,ReceivedCycles,RotationCycles,CameraCycles,CyclesPerSecond'
    $first = '1,Controller,X,-100,1,7,90,100,103,105,1000'
    $second = '2,Controller,X,-80,1,7,101,102,103,105,1000'
    $missing = '3,Controller,Y,20,1,0,130,131,0,0,1000'
    $header,$first,$second,$missing | Set-Content -LiteralPath $file
    $stats = & "$PSScriptRoot\Measure-InputTiming.ps1" $file
    if ($stats.Events -ne 3 -or $stats.Missing -ne 1 -or $stats.ControllerToCameraMs.P50 -ne 3 -or
        $stats.ControllerToCameraMs.P95 -ne 5 -or $stats.ControllerToRotationMs.P99 -ne 3) {
        throw 'Invalid controller timing summary'
    }
    foreach ($invalid in @(
        ($second -replace 'Controller','Synthetic')
        ($second -replace '103,105','103,102')
        ($second -replace '1000$','0')
        ($second -replace '^2,','4,')
    )) {
        $header,$first,$invalid | Set-Content -LiteralPath $file
        Assert-DiagnosticFailure { & "$PSScriptRoot\Measure-InputTiming.ps1" $file } 'Invalid controller timeline*'
    }
    'Render diagnostics tests passed'
} finally {
    Remove-Item -LiteralPath $file
}
