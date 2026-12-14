<#
.SYNOPSIS
  In-game smoke test of a staged or published package (TEST-WS-001/002,
  REQ-PKG-006): runs app\socom-ftb.exe from another working directory with
  isolated player data, boots through the intro to the title screen and
  checks that the game is alive, rendered a frame and logged no stop.

.DESCRIPTION
  With -IsoPath the run also covers the first-start import: the ISO is
  passed on the command line, imported into <WorkDir>\game and played from
  there (the ISO is opened read-only; its hash is compared before and after).
  Without it, -GameRoot names an already prepared game folder.

  Exit codes: 0 pass, 1 fail.
#>
param(
    [Parameter(Mandatory = $true)][string]$AppDir,
    [string]$GameRoot = "",
    [string]$IsoPath = "",
    [Parameter(Mandatory = $true)][string]$WorkDir,
    [int]$Seconds = 45
)
$ErrorActionPreference = "Stop"
$exe = Join-Path $AppDir "socom-ftb.exe"
if (-not (Test-Path -LiteralPath $exe)) { Write-Output "smoke: missing $exe"; exit 1 }
if (Test-Path -LiteralPath $WorkDir) { Remove-Item -LiteralPath $WorkDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path (Join-Path $WorkDir "saves") | Out-Null
$control = Join-Path $WorkDir "control.txt"
Set-Content -LiteralPath $control -Value "" -NoNewline
$stdout = Join-Path $WorkDir "stdout.txt"
$stderr = Join-Path $WorkDir "stderr.txt"
$snap = Join-Path $WorkDir "title.ppm"

$isoHashBefore = ""
if ($IsoPath) {
    $isoHashBefore = (Get-FileHash -LiteralPath $IsoPath -Algorithm SHA256).Hash
    $arguments = @("`"$IsoPath`"")
} elseif ($GameRoot) {
    $arguments = @("`"$GameRoot`"")
} else {
    Write-Output "smoke: give -GameRoot or -IsoPath"
    exit 1
}

$env:PSPRECOMP_SAVEDATA_DIR = Join-Path $WorkDir "saves"
$env:PSPRECOMP_CONTROL_FILE = $control
$env:PSPRECOMP_TEST_INPUT_ONLY = "1"
$env:PSPRECOMP_DX12_GE_READBACK = "1"
Remove-Item Env:PSPRECOMP_TEST_MISSION -ErrorAction SilentlyContinue
Remove-Item Env:PSPRECOMP_CONFIG -ErrorAction SilentlyContinue

# Another working directory than the package (the system drive root).
$cwd = [System.IO.Path]::GetPathRoot($env:SystemRoot)
$started = Get-Date
$process = Start-Process -FilePath $exe -ArgumentList $arguments -WorkingDirectory $cwd -PassThru `
    -RedirectStandardOutput $stdout -RedirectStandardError $stderr
$importSeconds = 0
if ($IsoPath) {
    # The import runs before the game window opens.
    $deadline = (Get-Date).AddSeconds(300)
    while ((Get-Date) -lt $deadline -and -not $process.HasExited) {
        if (Test-Path -LiteralPath (Join-Path $WorkDir "game\PSP_GAME\SYSDIR\BOOT.BIN")) { break }
        Start-Sleep -Milliseconds 500
    }
    $importSeconds = [int]((Get-Date) - $started).TotalSeconds
}
Start-Sleep -Seconds 20
Add-Content -LiteralPath $control -Value "PRESS START 3"
Start-Sleep -Seconds 4
Add-Content -LiteralPath $control -Value "PRESS CROSS 3"
Start-Sleep -Seconds ([Math]::Max(5, $Seconds - 24))
Add-Content -LiteralPath $control -Value "GSNAP $snap"
$deadline = (Get-Date).AddSeconds(15)
while (-not (Test-Path -LiteralPath $snap) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 250 }
Start-Sleep -Milliseconds 300
$alive = -not $process.HasExited
if ($alive) { Stop-Process -Id $process.Id -Force; Start-Sleep -Milliseconds 800 }

$log = @()
foreach ($file in @($stdout, $stderr)) { if (Test-Path -LiteralPath $file) { $log += Get-Content -LiteralPath $file } }
$problems = @($log | Select-String -Pattern "No recompiled function|unsupported instruction|BREAK trap|Missing HLE|SocomFTB error|Runtime stopped: [^D]" |
    Select-Object -First 3 | ForEach-Object { $_.Line })
$snapOk = (Test-Path -LiteralPath $snap) -and ((Get-Item -LiteralPath $snap).Length -gt 1000)
$isoOk = $true
if ($IsoPath) {
    $isoOk = (Get-FileHash -LiteralPath $IsoPath -Algorithm SHA256).Hash -eq $isoHashBefore
}
$logDir = Join-Path $WorkDir "logs"
$runtimeLog = Join-Path $logDir "socom-ftb.log"
$logOk = Test-Path -LiteralPath $runtimeLog
$pass = $alive -and $snapOk -and $isoOk -and $logOk -and $problems.Count -eq 0
Write-Output ("smoke: {0} alive={1} frame={2} iso_unchanged={3} runtime_log={4} import_s={5} problems={6}" -f `
    $(if ($pass) { "PASS" } else { "FAIL" }), $alive, $snapOk, $isoOk, $logOk, $importSeconds, ($problems -join " | "))
if ($pass) { exit 0 } else { exit 1 }
