<#
.SYNOPSIS
  Load regression for SOCOM FTB missions (TEST-QA-011, load part).

.DESCRIPTION
  For each mission file stem (p311 ... p343, Instant Action variants such as
  p331_HE), boots socom-ftb.exe with PSPRECOMP_TEST_MISSION set, walks
  title -> main menu -> Campaign -> New Campaign -> briefing -> deploy through
  the live control channel, plays ~25 s of scripted input (walk, mouse turn,
  fire) and records:
    - whether the process is still alive;
    - DX12 frames right after deploy and after the input (PPM);
    - stop / missing-import / unsupported lines from the logs.
  See docs/03-reverse-engineering.md section 6.6 and docs/10-testing.md section 7.

  Uses a dedicated capture session (captures/sweep) with its own emulated
  Memory Stick, so the player's saves are never touched; New Campaign
  overwrites only that session's save. The menu walk assumes the session
  already has a SOCOM profile: pass -SaveSource once with a directory that
  holds one (for example a copy of a test session's saves\UCUS98615 parent).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File mission_sweep.ps1 -SaveSource ..\captures\live\saves
  powershell -ExecutionPolicy Bypass -File mission_sweep.ps1 -Missions "p341,p331_he"
#>
param(
    [string[]]$Missions = @("p311", "p312", "p313", "p314", "p321", "p322", "p323",
                            "p331", "p332", "p333", "p334", "p341", "p342", "p343"),
    [string]$Session = "sweep",
    [string]$SaveSource = ""
)
$ErrorActionPreference = "Stop"
$Missions = @($Missions | ForEach-Object { $_ -split "," } | Where-Object { $_ })

$profileRoot = Split-Path -Parent $PSScriptRoot
$kit = Split-Path -Parent (Split-Path -Parent $profileRoot)
$exe = Join-Path $kit "out\socom\bin\Release\socom-ftb.exe"
$gameRoot = Join-Path $profileRoot "game\ucus98615_v101"
$boot = Join-Path $gameRoot "PSP_GAME\SYSDIR\BOOT.BIN"
$dir = Join-Path $profileRoot "captures\$Session"
$control = Join-Path $dir "control.txt"
$results = Join-Path $dir "results"
foreach ($required in @($exe, $boot)) { if (-not (Test-Path $required)) { throw "Missing $required" } }
New-Item -ItemType Directory -Force $dir, $results | Out-Null
$saves = Join-Path $dir "saves"
if ($SaveSource) {
    New-Item -ItemType Directory -Force $saves | Out-Null
    Copy-Item (Join-Path $SaveSource "*") $saves -Recurse -Force
}
if (-not (Test-Path (Join-Path $saves "UCUS98615"))) {
    throw "No SOCOM profile in $saves. Run once with -SaveSource <dir containing UCUS98615>."
}

function Stop-Game { Get-Process socom-ftb -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep -Milliseconds 800 }

function Send-Commands([string]$script) {
    foreach ($line in ($script -split ";")) {
        $trimmed = $line.Trim()
        if ($trimmed -match "^WAIT\s+(\d+)$") { Start-Sleep -Milliseconds ([int]$Matches[1]); continue }
        if ($trimmed) { Add-Content -Path $control -Value $trimmed }
    }
}

# Waits until stderr gains a line matching $pattern past line $after; the
# region intro starts a variable time after the campaign is confirmed, and a
# START sent before it begins is lost.
function Wait-LogLine([string]$pattern, [int]$after, [int]$timeoutSeconds) {
    $deadline = (Get-Date).AddSeconds($timeoutSeconds)
    while ((Get-Date) -lt $deadline) {
        $lines = @(Get-Content (Join-Path $dir "stderr.txt") -ErrorAction SilentlyContinue)
        if ($lines.Count -gt $after -and ($lines[$after..($lines.Count - 1)] | Select-String -Pattern $pattern)) { return $true }
        Start-Sleep -Milliseconds 250
    }
    return $false
}

function Save-Frame([string]$name) {
    $ppm = Join-Path $results "$name.ppm"
    Remove-Item $ppm -ErrorAction SilentlyContinue
    Add-Content -Path $control -Value "GSNAP $ppm"
    $deadline = (Get-Date).AddSeconds(15)
    while (-not (Test-Path $ppm) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 200 }
    Start-Sleep -Milliseconds 200
    return (Test-Path $ppm)
}

function Start-Game([string]$mission) {
    Stop-Game
    Set-Content -Path $control -Value "" -NoNewline
    $env:PSPRECOMP_CONTROL_FILE = $control
    $env:PSPRECOMP_SAVEDATA_DIR = $saves
    $env:PSPRECOMP_DX12_GE_READBACK = "1"
    $env:PSPRECOMP_TEST_MISSION = $mission
    # Physical keyboard, mouse and pad are ignored: the window takes focus,
    # and typing or a hovering pointer elsewhere would move the menu cursor
    # (2026-12-14: 4 of 14 runs ended on other main-menu items).
    $env:PSPRECOMP_TEST_INPUT_ONLY = "1"
    $arguments ="/c `"`"$exe`" `"$boot`" `"$gameRoot`" > `"$dir\stdout.txt`" 2> `"$dir\stderr.txt`"`""
    Start-Process -FilePath cmd.exe -ArgumentList $arguments -WorkingDirectory $dir -WindowStyle Hidden | Out-Null
    Start-Sleep -Seconds 12
}

$summary = Join-Path $results "summary.txt"
foreach ($mission in $Missions) {
    $started = Get-Date
    Start-Game $mission
    # Intro videos, title, profile load.
    Send-Commands "PRESS START 3;WAIT 2500;PRESS CROSS 3;WAIT 2500;PRESS CROSS 3;WAIT 3000;PRESS START 3;WAIT 3000;PRESS START 3;WAIT 3000;PRESS START 3;WAIT 3000"
    Send-Commands "PRESS CROSS 3;WAIT 12000"
    # Main menu -> Campaign -> New Campaign -> Commander -> saved -> continue.
    Send-Commands "PRESS CROSS 3;WAIT 1500;PRESS DOWN 3;WAIT 800;PRESS CROSS 3;WAIT 4000;PRESS CROSS 3;WAIT 3000;PRESS CROSS 3;WAIT 7000"
    $before = @(Get-Content (Join-Path $dir "stderr.txt") -ErrorAction SilentlyContinue).Count
    Send-Commands "PRESS CROSS 3"
    # Skip the region intro once it is playing, go to the DEPLOY tab and deploy.
    if (Wait-LogLine "module/mpeg\.prx" $before 30) { Start-Sleep -Seconds 3 } else { Start-Sleep -Seconds 4 }
    Send-Commands "PRESS START 3;WAIT 6000;PRESS DOWN 3;WAIT 900;PRESS DOWN 3;WAIT 900;PRESS DOWN 3;WAIT 900;PRESS DOWN 3;WAIT 1500;MARK deploy;PRESS CROSS 3;WAIT 2000;PRESS CROSS 3;WAIT 30000"
    $deploy = Save-Frame "${mission}_deploy"
    Send-Commands "MARK play;PRESS LY=0 180;WAIT 3500;MOUSE 400 0;WAIT 500;PRESS R 20;WAIT 1500;PRESS LY=255 120;WAIT 2500;MOUSE -800 0;WAIT 500;PRESS R 20;WAIT 8000"
    $play = Save-Frame "${mission}_play"
    $alive = [bool](Get-Process socom-ftb -ErrorAction SilentlyContinue)
    Stop-Game
    Copy-Item (Join-Path $dir "stderr.txt") (Join-Path $results "${mission}_stderr.txt") -Force
    Copy-Item (Join-Path $dir "stdout.txt") (Join-Path $results "${mission}_stdout.txt") -Force
    $log = @(Get-Content (Join-Path $results "${mission}_stderr.txt")) + @(Get-Content (Join-Path $results "${mission}_stdout.txt"))
    $redirect = ($log | Select-String "\[test-mission\] requested p" | Select-Object -Last 1).Line
    $problems = $log | Select-String -Pattern "No recompiled function|Runtime stopped|unsupported instruction|BREAK trap|Missing HLE|did not return" |
        Select-Object -First 3 | ForEach-Object { $_.Line.Substring(0, [Math]::Min(160, $_.Line.Length)) }
    $ok = $alive -and $deploy -and $play -and -not $problems -and ($redirect -match "-> $mission")
    $line = "{0} {1} alive={2} deploy_frame={3} play_frame={4} t={5}s redirect='{6}' problems={7}" -f $mission,
        $(if ($ok) { "PASS" } else { "FAIL" }), $alive, $deploy, $play, [int]((Get-Date) - $started).TotalSeconds, $redirect,
        (($problems -join " | ") -replace "`r|`n", " ")
    Add-Content -Path $summary -Value $line
    Write-Output $line
}
