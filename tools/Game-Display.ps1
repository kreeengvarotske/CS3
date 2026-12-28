function Resolve-CS3ClientBinary {
    param([Parameter(Mandatory)][string] $ClientExecutable)

    # UE's top-level Windows launcher starts another process. Use the actual Development
    # executable in tests, so our process handle also owns the offscreen renderer.
    $path = (Resolve-Path -LiteralPath $ClientExecutable).ProviderPath
    if ($path -match '[\\/]CS3[\\/]Binaries[\\/]Win64[\\/]CS3\.exe$') { return $path }
    $native = Join-Path (Split-Path -Parent $path) 'CS3\Binaries\Win64\CS3.exe'
    if ((Split-Path -Leaf $path) -ne 'CS3.exe' -or !(Test-Path -LiteralPath $native -PathType Leaf)) {
        throw "Expected a packaged Windows Development client at $ClientExecutable"
    }
    return $native
}

function Get-GameGraphicsArguments {
    param([ValidateSet('DX11', 'DX12')][string] $GraphicsAPI = 'DX11')

    if ($GraphicsAPI -eq 'DX12') { return @('-dx12', '-sm5') }
    return @('-dx11', '-sm5')
}

function Assert-GameGraphicsProfile {
    param(
        [Parameter(Mandatory)][string] $Log,
        [Parameter(Mandatory)][ValidateSet('DX11', 'DX12')][string] $GraphicsAPI
    )

    # Check the initialized RHI, not the command line or the adapter's maximum feature level.
    $expectedRhi = if ($GraphicsAPI -eq 'DX12') { 'D3D12' } else { 'D3D11' }
    $fields = @{}
    foreach ($line in (Get-Content -LiteralPath $Log)) {
        if ($line -match 'LogCsvProfiler:.*Metadata set : (rhiname|rhifeaturelevel|shaderplatform|gpu|gpudriver)="([^"]*)"') {
            $fields[$Matches[1]] = $Matches[2]
        }
    }
    if ($fields.rhiname -ne $expectedRhi -or $fields.rhifeaturelevel -ne 'SM5' -or
        $fields.shaderplatform -ne 'PCD3D_SM5') {
        throw "Expected $expectedRhi SM5 PCD3D_SM5, found '$($fields.rhiname) $($fields.rhifeaturelevel) $($fields.shaderplatform)'. See $Log"
    }
    Write-Host "Verified $expectedRhi SM5 PCD3D_SM5, GPU=$($fields.gpu), driver=$($fields.gpudriver)"
}

function Get-GameDisplayArguments {
    param([switch] $Windowed)

    if ($Windowed) { return @('-windowed', '-ResX=1280', '-ResY=720') }
    return '-Res=0x0wf'
}

function Get-GameDisplayCommands {
    param([switch] $NoVSync)

    $sync = if ($NoVSync) { 0 } else { 1 }
    return "r.VSync $sync,r.DynamicRes.OperationMode 0,r.ScreenPercentage 100," +
        'r.SecondaryScreenPercentage.GameViewport 100,r.AntiAliasingMethod 1,r.FXAA.Quality 5,r.MotionBlurQuality 0,r.SSR.Quality 0'
}
