#Requires -Version 7.0
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$PackagedGame,
    [ValidateRange(1024,65535)][int]$Port = 18778
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$game = (Resolve-Path -LiteralPath $PackagedGame).Path
if ([IO.Path]::GetExtension($game) -ne '.exe' -or (Split-Path -Leaf (Split-Path -Parent $game)) -ne 'Win64') {
    throw 'Select the staged Development game executable inside Binaries/Win64.'
}
if (Get-NetUDPEndpoint -LocalPort $Port -ErrorAction SilentlyContinue) { throw "UDP port $Port is already in use." }
$session = & "$PSScriptRoot/../../Common/NewSavedTask.ps1" -TaskName TapClients -Description 'Interactive Lv_Jang listen host and two local game windows' -Command 'SprintTrial.OpenTapClients <staged Binaries/Win64 game executable>' -Artifacts @(
    'server.log, owner.log, observer.log — runtime records',
    'session.json and session signals — executable identity and coordination',
    'Analysis batches are separate sibling TapCompare directories. Keep them with their raw records.'
)
$info = @{ ExecutableSha256 = (Get-FileHash -LiteralPath $game -Algorithm SHA256).Hash; Port = $Port }
$info | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $session 'session.json') -Encoding utf8NoBOM
$children = [Collections.Generic.List[Diagnostics.Process]]::new()
$outcome = 'Stopped'
try {
    foreach ($role in 'server','owner','observer') {
        $address = if ($role -eq 'server') { '/Game/Research/StateSync/Maps/Lv_Jang?listen' } else { "127.0.0.1:${Port}?SprintParticipant=$role" }
        $arguments = @($address, '-SprintPackaged', "-SprintTapRole=$role", ('"-SprintTapSession=' + $session + '"'),
            "-port=$Port", '-MULTIHOME=127.0.0.1', '-NoSplash', '-NoSound', '-NoVSync', '-ExecCmds="t.MaxFPS 60"',
            ('"-abslog=' + (Join-Path $session "$role.log") + '"'))
        if ($role -eq 'server') { $arguments += '-NullRHI' }
        else { $arguments += @('-WINDOWED','-ResX=800','-ResY=600',$(if ($role -eq 'owner') { '-WinX=0' } else { '-WinX=820' }),'-WinY=50') }
        $proc = Start-Process -FilePath $game -WorkingDirectory (Split-Path -Parent $game) -PassThru `
            -WindowStyle $(if ($role -eq 'server') { 'Hidden' } else { 'Normal' }) -ArgumentList $arguments
        $children.Add($proc)
        $deadline = [DateTimeOffset]::UtcNow.AddMinutes(2)
        while (-not (Test-Path -LiteralPath (Join-Path $session "$role.online"))) {
            if (($children | Where-Object HasExited) -or [DateTimeOffset]::UtcNow -gt $deadline) {
                throw "$role did not enter Lv_Jang. Verify the package was built with TapCompare. See $session"
            }
            Start-Sleep -Milliseconds 250
        }
    }
    Write-Output "Ready. Use SprintTrial.TapCompare in the owner game console. Logs: $session"
    while (-not ($children | Where-Object HasExited)) { Start-Sleep -Milliseconds 500 }
    $outcome = 'A game window was closed. The session has ended.'
} catch {
    $outcome = $_.Exception.Message
    throw
} finally {
    Set-Content -LiteralPath (Join-Path $session 'shutdown.txt') -Value $outcome
    foreach ($proc in $children) {
        if (-not $proc.HasExited -and -not $proc.WaitForExit(10000)) { $proc.Kill() }
        $proc.Dispose()
    }
    Add-Content -LiteralPath (Join-Path $session 'README.md') -Value ([Environment]::NewLine + 'Outcome: ' + $outcome)
}
