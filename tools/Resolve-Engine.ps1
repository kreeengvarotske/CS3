function Resolve-CS3Engine {
    param([string] $Engine)

    # Never silently replace a path explicitly chosen by the developer or the build agent.
    if ($Engine) {
        $candidates = @($Engine)
    } elseif ($env:UE_ENGINE_ROOT) {
        $candidates = @($env:UE_ENGINE_ROOT)
    } else {
        $candidates = @(
            Get-ItemPropertyValue -LiteralPath 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -Name '5.9' -ErrorAction SilentlyContinue
            Get-ItemPropertyValue -LiteralPath 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.9' -Name InstalledDirectory -ErrorAction SilentlyContinue
            Join-Path $env:ProgramFiles 'Epic Games\UE_5.9'
        )
    }

    foreach ($candidate in $candidates) {
        if (!$candidate) { continue }
        $versionFile = Join-Path $candidate 'Engine\Build\Build.version'
        if (!(Test-Path -LiteralPath $versionFile -PathType Leaf)) { continue }
        $version = Get-Content -LiteralPath $versionFile -Raw | ConvertFrom-Json
        if ($version.MajorVersion -eq 5 -and $version.MinorVersion -eq 9) {
            return (Resolve-Path -LiteralPath $candidate).ProviderPath
        }
    }
    throw "UE 5.9 not found. Use -Engine or UE_ENGINE_ROOT with the folder containing Engine. Checked: $($candidates -join ', ')"
}
