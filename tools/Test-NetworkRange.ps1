[CmdletBinding()]
param(
    [string] $Engine,
    [ValidateRange(1024, 65535)]
    [int] $Port = 17777,
    [switch] $Emulated,
    [switch] $MovingCheck,
    [switch] $Rounds,
    [switch] $Bomb,
    [switch] $NoKit,
    [string] $ClientExecutable,
    [switch] $ClientBenchmark,
    [switch] $FlatRender,
    [ValidateSet('DX11', 'DX12')]
    [string] $GraphicsAPI = 'DX11'
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\Game-Display.ps1"
if (!$ClientBenchmark -and $PSBoundParameters.ContainsKey('GraphicsAPI')) {
    throw 'Use -GraphicsAPI with -Rounds -ClientBenchmark. The other tests use NullRHI.'
}
if ($MovingCheck -and !$Emulated) { throw 'Use -Emulated with -MovingCheck.' }
if (($Rounds -and ($MovingCheck -or $Bomb)) -or ($Bomb -and $MovingCheck)) {
    throw 'Select only one scenario using -Rounds, -MovingCheck, or -Bomb.'
}
if ($NoKit -and !$Bomb) { throw 'Use -NoKit with -Bomb.' }
if ($ClientBenchmark -and !$Rounds) { throw 'Use -Rounds with -ClientBenchmark.' }
if ($FlatRender -and !$ClientBenchmark) { throw 'Use -ClientBenchmark with -FlatRender.' }
if ($ClientExecutable) { $ClientExecutable = Resolve-CS3ClientBinary $ClientExecutable }
. "$PSScriptRoot\Resolve-Engine.ps1"
$Engine = Resolve-CS3Engine $Engine
$game = (Resolve-Path "$PSScriptRoot\..\Game").Path
$project = Join-Path $game 'CS3.uproject'
$build = Join-Path $Engine 'Engine\Build\BatchFiles\Build.bat'
$editor = Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
if (!(Test-Path -LiteralPath $build) -or !(Test-Path -LiteralPath $editor)) {
    throw "Specify the UE installation folder using -Engine. Checked $Engine"
}
& $build CS3Editor Win64 Development "-Project=$project" -WaitMutex
if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)" }

$logs = Join-Path $game "Saved\Logs\Network-$([guid]::NewGuid())"
New-Item -ItemType Directory -Path $logs | Out-Null
$processes = [Collections.Generic.List[Diagnostics.Process]]::new()
$common = @('-unattended', '-nosound', '-nosplash', '-nop4', '-NoLiveCoding', '-culture=en')

function Start-RangeNetworkPeer($Name, $MapOrAddress, $Extra) {
    $peerLog = Join-Path $logs "$Name.log"
    $diagnosticPort = 8200 + $processes.Count
    $peerExe = $editor
    $projectArgument = @(('"{0}"' -f $project))
    if ($ClientExecutable -and $Name -ne 'server') {
        $peerExe = $ClientExecutable
        $projectArgument = @('CS3')
    }
    $graphics = @('-NullRHI', '-ExecCmds="t.MaxFPS 60"')
    if ($ClientBenchmark -and $Name -eq 'client-a') {
        $graphics = @('-RenderOffscreen', '-windowed', '-ResX=1280', '-ResY=720', '-NetClientBenchmark',
            '-ExecCmds="t.MaxFPS 0,r.VSync 0,r.AmbientOcclusionLevels 0,r.SSR.Quality 0,r.DepthOfFieldQuality 0,r.LensFlareQuality 0"') +
            (Get-GameGraphicsArguments $GraphicsAPI)
        if ($FlatRender) { $graphics += '-RangeFlatRender' }
    }
    $arguments = $projectArgument + @($MapOrAddress, ('-abslog="{0}"' -f $peerLog),
        "-ModelContextProtocolPort=$diagnosticPort") + $Extra + $common + $graphics
    $peer = Start-Process -FilePath $peerExe -ArgumentList $arguments -PassThru -WindowStyle Hidden
    $processes.Add($peer)
    return $peerLog
}

function Wait-RangeNetworkLog($Log, $Pattern, $Process) {
    $deadline = [DateTime]::UtcNow.AddSeconds(150)
    while ([DateTime]::UtcNow -lt $deadline) {
        if ((Test-Path -LiteralPath $Log) -and (Select-String -Quiet -LiteralPath $Log -Pattern $Pattern)) { return }
        if ($Process.HasExited) { throw "Process exited while waiting for '$Pattern'. See $Log" }
        Start-Sleep -Milliseconds 250
    }
    throw "Timed out waiting for '$Pattern'. See $Log"
}

try {
    $serverMode = if ($Bomb) { '-NetBombCheck' } elseif ($Rounds) { '-NetRoundsCheck' } else { '-NetSandbox' }
    $clientMode = if ($Bomb) { '-NetBombCheck' } elseif ($Rounds) { '-NetRoundsCheck' } else { '-NetRangeCheck' }
    $kitOption = if ($NoKit) { @('-NetNoKit') } else { @() }
    $serverLog = Start-RangeNetworkPeer 'server' '/Engine/Maps/Entry?game=/Script/CS3.RangeNetMode' @(
        @('-server', "-port=$Port", '-MULTIHOME=127.0.0.1', '-NetRewindCheck', $serverMode) + $kitOption)
    Wait-RangeNetworkLog $serverLog "listening on port $Port\b" $processes[0]
    Wait-RangeNetworkLog $serverLog 'Net arena server cover PASS' $processes[0]
    $profileA = @('-game', $clientMode)
    $profileB = @('-game', $clientMode)
    if ($Emulated) {
        $profileA += @('-PktLag=90', '-PktIncomingLagMin=90', '-PktIncomingLagMax=90', '-PktLoss=3', '-PktIncomingLoss=3')
        $profileB += @('-PktLag=25', '-PktIncomingLagMin=25', '-PktIncomingLagMax=25', '-PktLoss=7', '-PktIncomingLoss=7')
    }
    if ($MovingCheck) {
        $profileA += '-NetMovingCheck'
        $profileB += '-NetMovingCheck'
    }
    $clientA = Start-RangeNetworkPeer 'client-a' "127.0.0.1:$Port" $profileA
    Wait-RangeNetworkLog $serverLog 'Net range joined slot=0' $processes[0]
    $clientB = Start-RangeNetworkPeer 'client-b' "127.0.0.1:$Port" $profileB
    if ($Bomb) {
        Wait-RangeNetworkLog $clientA 'Net arena client cover PASS slot=0' $processes[1]
        Wait-RangeNetworkLog $clientB 'Net arena client cover PASS slot=1' $processes[2]
        Wait-RangeNetworkLog $clientA 'Net bomb client PASS slot=0 score=1:1 reset=1' $processes[1]
        Wait-RangeNetworkLog $clientB 'Net bomb client PASS slot=1 score=1:1 reset=1' $processes[2]
        $defuseSeconds = if ($NoKit) { 10 } else { 5 }
        foreach ($pattern in @('Net bomb action round=1 slot=0 duration=3', 'Net bomb planted round=1 fuse=40',
            'Net round result round=1 winner=0 reason=detonation score=1:0', 'Net bomb planted round=2 fuse=40',
            "Net bomb action round=2 slot=1 duration=$defuseSeconds", 'Net bomb cancelled round=2 slot=1',
            'Net round result round=2 winner=1 reason=defusal score=1:1')) {
            Wait-RangeNetworkLog $serverLog $pattern $processes[0]
        }
        Get-ChildItem -LiteralPath $logs -Filter '*.log' | Select-String 'Net bomb |Net round result' |
            ForEach-Object { $_.Line }
        Write-Host "Network bomb PASS. Logs at $logs"
        return
    }
    if ($Rounds) {
        Wait-RangeNetworkLog $clientA 'Net rounds client PASS slot=0 score=1:2' $processes[1]
        Wait-RangeNetworkLog $clientB 'Net rounds client PASS slot=1 score=1:2' $processes[2]
        if ($ClientBenchmark) {
            Wait-RangeNetworkLog $clientA 'Net client benchmark fps=' $processes[1]
            Assert-GameGraphicsProfile -Log $clientA -GraphicsAPI $GraphicsAPI
            if ($FlatRender) { Wait-RangeNetworkLog $clientA 'Net renderer lighting=flat' $processes[1] }
            (Select-String -LiteralPath $clientA -Pattern 'Net client benchmark fps=' | Select-Object -Last 1).Line
        }
        foreach ($result in @('round=1 winner=0 reason=elimination score=1:0',
            'round=2 winner=1 reason=elimination score=1:1', 'round=3 winner=1 reason=time score=1:2')) {
            Wait-RangeNetworkLog $serverLog "Net round result $result" $processes[0]
        }
        Get-ChildItem -LiteralPath $logs -Filter '*.log' | Select-String 'Net rounds? ' |
            ForEach-Object { $_.Line }
        Write-Host "Network rounds PASS. Logs at $logs"
        return
    }
    Wait-RangeNetworkLog $clientA 'Net range client PASS' $processes[1]
    Wait-RangeNetworkLog $clientB 'Net range client PASS' $processes[2]
    $required = @('server movement slot=0', 'server movement slot=1', 'server quiet walk slot=0',
        'server quiet walk slot=1', 'server hit attacker=0 victim=1')
    if ($MovingCheck) { $required += 'Net rewind compare live=0 rewind=1 applied=1' }
    else { $required += 'server hit attacker=0 victim=1 .* hp=0' }
    foreach ($pattern in $required) {
        Wait-RangeNetworkLog $serverLog $pattern $processes[0]
    }
    $resultPattern = 'hp=(\d+) ap=(\d+)'
    $serverResult = Select-String -LiteralPath $serverLog -Pattern "server hit attacker=0 victim=1 .* $resultPattern" |
        Select-Object -Last 1
    foreach ($clientLog in @($clientA, $clientB)) {
        $clientResult = Select-String -LiteralPath $clientLog -Pattern "client PASS .* $resultPattern" |
            Select-Object -Last 1
        if (!$clientResult -or $clientResult.Matches[0].Groups[1].Value -ne $serverResult.Matches[0].Groups[1].Value -or
            $clientResult.Matches[0].Groups[2].Value -ne $serverResult.Matches[0].Groups[2].Value) {
            throw "Client state differs from the server. See $clientLog and $serverLog"
        }
    }
    Get-ChildItem -LiteralPath $logs -Filter '*.log' | Select-String 'Net range (joined|server movement|server quiet walk|server hit|client PASS)|Net rewind compare' |
        ForEach-Object { $_.Line }
    Write-Host "Network range PASS. Logs at $logs"
}
finally {
    # Stop clients first so they cannot keep running after the server disappears.
    $cleanupFailures = @()
    for ($i = $processes.Count - 1; $i -ge 0; $i--) {
        $peer = $processes[$i]
        try {
            if (!$peer.HasExited) { Stop-Process -InputObject $peer }
            if (!$peer.WaitForExit(5000)) { $cleanupFailures += $peer.Id }
        } catch {
            if (!$peer.HasExited) { $cleanupFailures += $peer.Id }
        } finally {
            $peer.Dispose()
        }
    }
    if ($cleanupFailures.Count) { throw "Test processes still running: $($cleanupFailures -join ', ')" }
}
