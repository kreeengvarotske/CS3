[CmdletBinding()]
param(
    [string] $Engine = 'D:\CS3\Engine\UE_5.9',
    [ValidateRange(1024, 65535)]
    [int] $Port = 17777,
    [switch] $Emulated,
    [switch] $MovingCheck,
    [switch] $Rounds
)

$ErrorActionPreference = 'Stop'
if ($MovingCheck -and !$Emulated) { throw 'Use -Emulated with -MovingCheck.' }
if ($Rounds -and $MovingCheck) { throw 'Run -Rounds and -MovingCheck separately.' }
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
$common = @('-unattended', '-NullRHI', '-nosound', '-nosplash', '-nop4', '-NoLiveCoding', '-culture=en',
    '-ExecCmds="t.MaxFPS 60"')

function Start-RangeNetworkPeer($Name, $MapOrAddress, $Extra) {
    $peerLog = Join-Path $logs "$Name.log"
    $diagnosticPort = 8200 + $processes.Count
    $arguments = @(('"{0}"' -f $project), $MapOrAddress, ('-abslog="{0}"' -f $peerLog),
        "-ModelContextProtocolPort=$diagnosticPort") + $Extra + $common
    $peer = Start-Process -FilePath $editor -ArgumentList $arguments -PassThru -WindowStyle Hidden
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
    $serverMode = if ($Rounds) { '-NetRoundsCheck' } else { '-NetSandbox' }
    $clientMode = if ($Rounds) { '-NetRoundsCheck' } else { '-NetRangeCheck' }
    $serverLog = Start-RangeNetworkPeer 'server' '/Engine/Maps/Entry?game=/Script/CS3.RangeNetMode' @(
        '-server', "-port=$Port", '-MULTIHOME=127.0.0.1', '-NetRewindCheck', $serverMode)
    Wait-RangeNetworkLog $serverLog "listening on port $Port\b" $processes[0]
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
    if ($Rounds) {
        Wait-RangeNetworkLog $clientA 'Net rounds client PASS slot=0 score=1:2' $processes[1]
        Wait-RangeNetworkLog $clientB 'Net rounds client PASS slot=1 score=1:2' $processes[2]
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
    foreach ($peer in $processes) {
        if (!$peer.HasExited) { Stop-Process -InputObject $peer }
        $peer.Dispose()
    }
}
