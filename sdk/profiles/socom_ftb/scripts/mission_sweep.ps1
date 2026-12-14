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

# Only the instance this script starts (the build's own exe) is touched: a
# copy the player runs from another folder (out\socom\user_play) stays open.
$exeFull = [System.IO.Path]::GetFullPath($exe)
function Get-SweepGame {
    Get-Process socom-ftb -ErrorAction SilentlyContinue | Where-Object {
        try { $_.Path -and [System.IO.Path]::GetFullPath($_.Path) -eq $exeFull } catch { $false }
    }
}
function Stop-Game { Get-SweepGame | Stop-Process -Force; Start-Sleep -Milliseconds 800 }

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
    Remove-Item (Join-Path $dir "stderr.txt") -ErrorAction SilentlyContinue
    Set-Content -Path $control -Value "MARK boot"
    $arguments ="/c `"`"$exe`" `"$boot`" `"$gameRoot`" > `"$dir\stdout.txt`" 2> `"$dir\stderr.txt`"`""
    Start-Process -FilePath cmd.exe -ArgumentList $arguments -WorkingDirectory $dir -WindowStyle Hidden | Out-Null
    $deadline = (Get-Date).AddSeconds(60)
    while (-not (Find-LogLine "control\] vblank=\d+ MARK boot" 0) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 100 }
    if (-not (Find-LogLine "control\] vblank=\d+ MARK boot" 0)) { throw "The game did not answer the control channel within 60 s" }
}

function Find-LogLine([string]$pattern, [int]$after) {
    $lines = @(Get-Content (Join-Path $dir "stderr.txt") -ErrorAction SilentlyContinue)
    if ($lines.Count -le $after) { return $null }
    return ($lines[$after..($lines.Count - 1)] | Select-String -Pattern $pattern | Select-Object -Last 1)
}

# The two high bytes of a guest word as text. PEEKF prints words as floats
# with 6 significant digits; the top 16 bits survive that, which is enough to
# tell front-end strings apart ("MAIN MENU" -> "IN", "DEPLOY..." -> "PL").
function Read-WordTail([string]$address) {
    $before = @(Get-Content (Join-Path $dir "stderr.txt") -ErrorAction SilentlyContinue).Count
    Add-Content -Path $control -Value "PEEKF $address 1"
    $deadline = (Get-Date).AddSeconds(5)
    while ((Get-Date) -lt $deadline) {
        $hit = Find-LogLine ("\[peek\].*" + $address + "=(\S+)") $before
        if ($hit) {
            $value = 0.0
            if (-not [double]::TryParse($hit.Matches[0].Groups[1].Value, [System.Globalization.NumberStyles]::Float,
                    [System.Globalization.CultureInfo]::InvariantCulture, [ref]$value)) { return "" }
            $bytes = [BitConverter]::GetBytes([single]$value)
            $tail = ""
            foreach ($b in @($bytes[2], $bytes[3])) { $tail += $(if ($b -ge 32 -and $b -lt 127) { [char]$b } else { "?" }) }
            return $tail
        }
        Start-Sleep -Milliseconds 100
    }
    return ""
}

# Title screen -> main menu, read from the game instead of timed: the
# Memory Stick dialogs, the intro texts and the title took a varying time,
# and a timed walk then pressed CROSS on the main menu, which opens INSTANT
# ACTION's "complete a Campaign mission first" dialog and eats the DOWN
# (2026-12-14: 7 of 14 runs ended there or in SETTINGS). CROSS confirms the
# dialogs and START GAME until the front-end subtitle reads "DEPLOY TO
# INSTANT ACTION MISSION": the main menu, cursor on INSTANT ACTION.
function Enter-Campaign {
    $deadline = (Get-Date).AddSeconds(120)
    while ((Read-WordTail "0x08D88CD8") -ne "PL") {
        if ((Get-Date) -gt $deadline) { return $false }
        Send-Commands "PRESS CROSS 3;WAIT 2500"
    }
    Start-Sleep -Milliseconds 1500
    # DOWN moves the cursor to CAMPAIGN. If DOWN did not move it, a dialog
    # is open: CROSS closes it and DOWN is tried again.
    for ($try = 0; $try -lt 5; $try++) {
        Send-Commands "PRESS DOWN 3;WAIT 900"
        if ((Read-WordTail "0x08D88CD8") -ne "PL") { Send-Commands "PRESS CROSS 3"; return $true }
        Send-Commands "PRESS CROSS 3;WAIT 1500"
    }
    return $false
}
$summary = Join-Path $results "summary.txt"
foreach ($mission in $Missions) {
    $started = Get-Date
    Start-Game $mission
    # Memory Stick dialogs, intro, title -> main menu -> CAMPAIGN.
    $menu = Enter-Campaign
    # Campaign -> New Campaign -> Commander -> saved -> continue.
    Send-Commands "WAIT 4000;PRESS CROSS 3;WAIT 3000;PRESS CROSS 3;WAIT 7000"
    $before = @(Get-Content (Join-Path $dir "stderr.txt") -ErrorAction SilentlyContinue).Count
    Send-Commands "PRESS CROSS 3"
    # Skip the region intro once it is playing, go to the DEPLOY tab and deploy.
    if (Wait-LogLine "module/mpeg\.prx" $before 30) { Start-Sleep -Seconds 3 } else { Start-Sleep -Seconds 4 }
    # Still timed: no log line or front-end text marks the briefing (its
    # subtitle word reads 0x3D during the intro and on the briefing alike).
    # 9 s after START, not 6: with 6 the intro once ate three of the four
    # DOWNs and CROSS opened MISSION INTEL (2026-12-14).
    Send-Commands "PRESS START 3;WAIT 9000;PRESS DOWN 3;WAIT 900;PRESS DOWN 3;WAIT 900;PRESS DOWN 3;WAIT 900;PRESS DOWN 3;WAIT 1500;MARK deploy;PRESS CROSS 3;WAIT 2000;PRESS CROSS 3;WAIT 30000"
    $deploy = Save-Frame "${mission}_deploy"
    Send-Commands "MARK play;PRESS LY=0 180;WAIT 3500;MOUSE 400 0;WAIT 500;PRESS R 20;WAIT 1500;PRESS LY=255 120;WAIT 2500;MOUSE -800 0;WAIT 500;PRESS R 20;WAIT 8000"
    $play = Save-Frame "${mission}_play"
    $alive = [bool](Get-SweepGame)
    Stop-Game
    Copy-Item (Join-Path $dir "stderr.txt") (Join-Path $results "${mission}_stderr.txt") -Force
    Copy-Item (Join-Path $dir "stdout.txt") (Join-Path $results "${mission}_stdout.txt") -Force
    $log = @(Get-Content (Join-Path $results "${mission}_stderr.txt")) + @(Get-Content (Join-Path $results "${mission}_stdout.txt"))
    $redirect = ($log | Select-String "\[test-mission\] requested p" | Select-Object -Last 1).Line
    $problems = $log | Select-String -Pattern "No recompiled function|Runtime stopped|unsupported instruction|BREAK trap|Missing HLE|did not return" |
        Select-Object -First 3 | ForEach-Object { $_.Line.Substring(0, [Math]::Min(160, $_.Line.Length)) }
    # The mission really started: the level-start view copy ran
    # (socom_draw_distance.inc logs it with the draw distance it applied).
    # Without this check a walk that stopped in the briefing still passed.
    $view = ($log | Select-String "\[draw-distance\] mission start" | Select-Object -Last 1).Line
    $view = if ($view -match "(factor=\S+ far=\S+)") { $Matches[1] } else { "none" }
    $ok = $alive -and $deploy -and $play -and -not $problems -and ($redirect -match "-> $mission") -and $view -ne "none"
    $line = "{0} {1} alive={2} menu={3} deploy_frame={4} play_frame={5} t={6}s redirect='{7}' view='{8}' problems={9}" -f $mission,
        $(if ($ok) { "PASS" } else { "FAIL" }), $alive, $menu, $deploy, $play, [int]((Get-Date) - $started).TotalSeconds,
        $redirect, $view, (($problems -join " | ") -replace "`r|`n", " ")
    Add-Content -Path $summary -Value $line
    Write-Output $line
}
