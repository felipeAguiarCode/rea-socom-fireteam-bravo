<#
.SYNOPSIS
  Long-run stability test (TEST-QA-012): plays a mission for -Minutes with
  scripted input, reloading the mission-start save state every few minutes,
  and samples the process memory.

.DESCRIPTION
  Pass criteria, fixed before the run (docs/10-testing.md section 2):
    - the process is alive at the end and logged no stop / missing import /
      unsupported instruction;
    - private memory after the warm-up (first 5 minutes) grows by less than
      -MaxGrowthMB over the rest of the run.
  Uses an isolated capture session (captures\<Session>) whose saves\ must hold a
  SOCOM profile (-SaveSource once). Results: captures\<Session>\stability.csv
  and a summary line.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File stability_test.ps1 -Minutes 60 -SaveSource ..\captures\sweep\saves
#>
param(
    [int]$Minutes = 60,
    [string]$Mission = "p331",
    [string]$Session = "stability",
    [string]$SaveSource = "",
    [int]$MaxGrowthMB = 200,
    [string]$Exe = "",
    # Optional mission-start save state (slot file): loaded right after the
    # boot instead of walking the menus.
    [string]$StateFixture = ""
)
$ErrorActionPreference = "Stop"
# Numbers in the CSV and the summary use '.' whatever the Windows locale.
[System.Threading.Thread]::CurrentThread.CurrentCulture = [System.Globalization.CultureInfo]::InvariantCulture
$profileRoot = Split-Path -Parent $PSScriptRoot
$kit = Split-Path -Parent (Split-Path -Parent $profileRoot)
if (-not $Exe) { $Exe = Join-Path $kit "out\socom\bin\Release\socom-ftb.exe" }
$gameRoot = Join-Path $profileRoot "game\ucus98615_v101"
$dir = Join-Path $profileRoot "captures\$Session"
$control = Join-Path $dir "control.txt"
$saves = Join-Path $dir "saves"
foreach ($sub in @("config", "savestates", "logs")) { Remove-Item -Recurse -Force (Join-Path $dir $sub) -ErrorAction SilentlyContinue }
New-Item -ItemType Directory -Force $saves | Out-Null
if ($SaveSource) { Copy-Item (Join-Path $SaveSource "*") $saves -Recurse -Force }
if (-not (Test-Path (Join-Path $saves "UCUS98615"))) { throw "No SOCOM profile in $saves (use -SaveSource)" }
Set-Content -Path $control -Value "" -NoNewline
if ($StateFixture) {
    New-Item -ItemType Directory -Force (Join-Path $dir "savestates") | Out-Null
    Copy-Item $StateFixture (Join-Path $dir "savestates\slot0.sst") -Force
}

function Send([string]$script) {
    foreach ($line in ($script -split ";")) {
        $t = $line.Trim()
        if ($t -match "^WAIT\s+(\d+)$") { Start-Sleep -Milliseconds ([int]$Matches[1]); continue }
        if ($t) { Add-Content -Path $control -Value $t }
    }
}

$env:PSPRECOMP_CONTROL_FILE = $control
$env:PSPRECOMP_SAVEDATA_DIR = $saves
$env:PSPRECOMP_TEST_INPUT_ONLY = "1"
if ($StateFixture) { Remove-Item Env:PSPRECOMP_TEST_MISSION -ErrorAction SilentlyContinue } else { $env:PSPRECOMP_TEST_MISSION = $Mission }
$cmdArgs = "/c `"`"$Exe`" `"$gameRoot`" > `"$dir\stdout.txt`" 2> `"$dir\stderr.txt`"`""
Start-Process -FilePath cmd.exe -ArgumentList $cmdArgs -WorkingDirectory $dir -WindowStyle Hidden | Out-Null
Start-Sleep -Seconds 12
$process = Get-Process socom-ftb -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $Exe } | Select-Object -First 1
if (-not $process) { throw "socom-ftb.exe did not start" }

if ($StateFixture) {
    # The fixture was copied to savestates\slot0.sst before the start.
    Start-Sleep -Seconds 10
    Send "LOADSTATE 0;WAIT 5000;PRESS RIGHT 3;WAIT 700;PRESS CROSS 3;WAIT 2500;PRESS CROSS 3;WAIT 2500"
} else {
    # Boot to the mission (as scripts/mission_sweep.ps1).
    Send "PRESS START 3;WAIT 2500;PRESS CROSS 3;WAIT 2500;PRESS CROSS 3;WAIT 3000;PRESS START 3;WAIT 3000;PRESS START 3;WAIT 3000;PRESS START 3;WAIT 3000"
    Send "PRESS CROSS 3;WAIT 12000"
    Send "PRESS CROSS 3;WAIT 1500;PRESS DOWN 3;WAIT 800;PRESS CROSS 3;WAIT 4000;PRESS CROSS 3;WAIT 3000;PRESS CROSS 3;WAIT 7000"
    $before = @(Get-Content (Join-Path $dir "stderr.txt") -ErrorAction SilentlyContinue).Count
    Send "PRESS CROSS 3"
    # The region intro starts a variable time later; a START sent before it is lost.
    $deadline = (Get-Date).AddSeconds(30)
    while ((Get-Date) -lt $deadline) {
        $lines = @(Get-Content (Join-Path $dir "stderr.txt") -ErrorAction SilentlyContinue)
        if ($lines.Count -gt $before -and ($lines[$before..($lines.Count - 1)] | Select-String -Pattern "module/mpeg\.prx")) { break }
        Start-Sleep -Milliseconds 250
    }
    Start-Sleep -Seconds 3
    Send "PRESS START 3;WAIT 6000;PRESS DOWN 3;WAIT 900;PRESS DOWN 3;WAIT 900;PRESS DOWN 3;WAIT 900;PRESS DOWN 3;WAIT 1500;PRESS CROSS 3;WAIT 2000;PRESS CROSS 3;WAIT 30000"
}

$csv = Join-Path $dir "stability.csv"
Set-Content -Path $csv -Value "minute,alive,private_mb,working_set_mb,handles,threads"
$start = Get-Date
$warm = $null
$last = $null
$cycle = 0
while (((Get-Date) - $start).TotalMinutes -lt $Minutes) {
    $cycle++
    # About 20 s of play: walk, turn, fire, crouch, switch weapons.
    Send "PRESS LY=0 150;WAIT 2600;MOUSE 500 0;WAIT 400;KEY MOUSE1 300;WAIT 1200;KEY C 120;WAIT 1500;KEY C 120;WAIT 800"
    Send "WHEEL DOWN;WAIT 1500;WHEEL UP;WAIT 800;PRESS LY=255 120;WAIT 2200;MOUSE -900 120;WAIT 500;KEY MOUSE1 500;WAIT 3000"
    # Every 5th cycle: back to the mission start (keeps the player alive and
    # exercises save-state loading).
    if (($cycle % 5) -eq 0) { Send "LOADSTATE 0;WAIT 4000" }
    $process.Refresh()
    $alive = -not $process.HasExited
    $minute = [Math]::Round(((Get-Date) - $start).TotalMinutes, 2)
    if ($alive) {
        $private = [Math]::Round($process.PrivateMemorySize64 / 1MB, 1)
        $ws = [Math]::Round($process.WorkingSet64 / 1MB, 1)
        Add-Content -Path $csv -Value ("{0},{1},{2},{3},{4},{5}" -f $minute, 1, $private, $ws, $process.HandleCount, $process.Threads.Count)
        if ($minute -ge 5 -and $null -eq $warm) { $warm = $private }
        $last = $private
    } else {
        Add-Content -Path $csv -Value ("{0},0,,,," -f $minute)
        break
    }
}
$process.Refresh()
$aliveEnd = -not $process.HasExited
if ($aliveEnd) { Stop-Process -Id $process.Id -Force; Start-Sleep -Milliseconds 800 }
$log = @(Get-Content (Join-Path $dir "stderr.txt")) + @(Get-Content (Join-Path $dir "stdout.txt"))
$problems = @($log | Select-String -Pattern "No recompiled function|Runtime stopped|unsupported instruction|BREAK trap|Missing HLE|did not return|SocomFTB error" |
    Select-Object -First 3 | ForEach-Object { $_.Line })
$loads = @($log | Select-String -Pattern "\[savestate\] loaded").Count
$growth = if ($null -ne $warm -and $null -ne $last) { [Math]::Round($last - $warm, 1) } else { $null }
$pass = $aliveEnd -and $problems.Count -eq 0 -and $null -ne $growth -and $growth -lt $MaxGrowthMB
$line = "stability {0}: minutes={1} alive={2} cycles={3} state_loads={4} private_after_warmup={5}MB end={6}MB growth={7}MB problems={8}" -f `
    $(if ($pass) { "PASS" } else { "FAIL" }), [Math]::Round(((Get-Date) - $start).TotalMinutes, 1), $aliveEnd, $cycle, $loads, $warm, $last, $growth, ($problems -join " | ")
Add-Content -Path (Join-Path $dir "stability_summary.txt") -Value $line
Write-Output $line
if ($pass) { exit 0 } else { exit 1 }
