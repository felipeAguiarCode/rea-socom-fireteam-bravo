<#
.SYNOPSIS
  Tests of the publisher (TEST-PKG-001..010, TEST-WS-006) against a temporary
  dists\ and staging folder; the real dists\ is never touched.

.DESCRIPTION
  Uses an already built app folder (-AppSource, default out\socom\bin\Release)
  so no compilation happens. Each case prints PASS/FAIL; exit code 0 only if
  all pass.
#>
param(
    [string]$AppSource = "",
    [string]$WorkRoot = ""
)
$ErrorActionPreference = "Stop"
$profileRoot = Split-Path -Parent $PSScriptRoot
$kitRoot = Split-Path -Parent (Split-Path -Parent $profileRoot)
if (-not $AppSource) { $AppSource = Join-Path $kitRoot "out\socom\bin\Release" }
if (-not $WorkRoot) { $WorkRoot = Join-Path $kitRoot "out\publish-tests" }
$publisher = Join-Path $PSScriptRoot "publish_dist.ps1"
if (Test-Path -LiteralPath $WorkRoot) { Remove-Item -LiteralPath $WorkRoot -Recurse -Force }
$dists = Join-Path $WorkRoot "dists"
$staging = Join-Path $WorkRoot "staging"
$fixtures = Join-Path $WorkRoot "fixtures"
New-Item -ItemType Directory -Force -Path $dists, $staging, $fixtures | Out-Null

$report = Join-Path $fixtures "validation-report.md"
Set-Content -LiteralPath $report -Value "# Synthetic validation report (publisher tests only)"
$results = @()

function Publish([string]$version, [string[]]$extra) {
    $arguments = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $publisher, "-Version", $version,
                   "-AppSource", $AppSource, "-DistRoot", $dists, "-StagingRoot", $staging,
                   "-ValidationReport", $report, "-SkipSmoke") + $extra
    # Refusals are written to stderr on purpose; capture them, do not throw.
    $previous = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    $output = & powershell @arguments 2>&1
    $code = $LASTEXITCODE
    $ErrorActionPreference = $previous
    return @{ code = $code; output = ($output -join "`n") }
}

function Snapshot-Hashes([string]$root) {
    if (-not (Test-Path -LiteralPath $root)) { return "" }
    return (Get-ChildItem -LiteralPath $root -Recurse -File | Sort-Object FullName | ForEach-Object {
        (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash + " " + $_.FullName.Substring($root.Length)
    }) -join "`n"
}

function No-Residue() {
    $left = @(Get-ChildItem -LiteralPath $staging -Force | Where-Object { $_.Name -notlike "build-*" -and $_.Name -notlike "version-*" })
    $partials = @(Get-ChildItem -LiteralPath $dists -Force -Filter ".*.partial")
    return ($left.Count -eq 0 -and $partials.Count -eq 0)
}

function Record([string]$id, [bool]$ok, [string]$detail) {
    $line = "{0} {1} {2}" -f $id, $(if ($ok) { "PASS" } else { "FAIL" }), $detail
    Write-Output $line
    $script:results += $line
}

# TEST-PKG-001/003/007: publish vA; only allowlisted files; manifest clean; checksums re-verify.
$a = Publish "1.0.0-test.1" @()
$vA = Join-Path $dists "v1.0.0-test.1"
$files = @(Get-ChildItem -LiteralPath $vA -Recurse -File -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName.Substring($vA.Length + 1).Replace('\', '/') })
$expected = @("README.md", "README_EN.md", "CHANGELOG.md", "build-manifest.json", "validation-report.md", "checksums.sha256",
              "app/socom-ftb.exe", "app/defaults/settings.ini", "app/licenses/THIRD_PARTY.md",
              "app/avcodec-61.dll", "app/avformat-61.dll", "app/avutil-59.dll", "app/swresample-5.dll", "app/swscale-8.dll",
              "app/licenses/LICENSE-PSPRecomp.txt", "app/licenses/LICENSE-ThirteenAG-WidescreenFixesPack.txt",
              "app/licenses/FFmpeg-COPYING.LGPLv2.1.txt", "app/licenses/FFmpeg-SOURCE.txt")
$extraFiles = @($files | Where-Object { $expected -notcontains $_ })
$missing = @($expected | Where-Object { $files -notcontains $_ })
Record "TEST-PKG-001" ($a.code -eq 0 -and $extraFiles.Count -eq 0 -and $missing.Count -eq 0) "exit=$($a.code) files=$($files.Count) extra=$($extraFiles -join ',') missing=$($missing -join ',')"
$manifestText = ""
if (Test-Path -LiteralPath (Join-Path $vA "build-manifest.json")) { $manifestText = Get-Content -LiteralPath (Join-Path $vA "build-manifest.json") -Raw }
$manifestClean = $manifestText -and ($manifestText -notmatch '[A-Za-z]:\\\\') -and (-not $env:USERNAME -or $manifestText -notmatch [regex]::Escape($env:USERNAME))
Record "TEST-PKG-003" $manifestClean "manifest without absolute paths or user name"
$checksumOk = $true
$listed = 0
foreach ($line in Get-Content -LiteralPath (Join-Path $vA "checksums.sha256") -ErrorAction SilentlyContinue) {
    if (-not $line) { continue }
    $hash, $name = $line -split ' \*', 2
    $listed++
    if ($name -eq "checksums.sha256") { $checksumOk = $false }
    if ((Get-FileHash -LiteralPath (Join-Path $vA $name) -Algorithm SHA256).Hash.ToLowerInvariant() -ne $hash) { $checksumOk = $false }
}
Record "TEST-PKG-007" ($checksumOk -and $listed -eq ($files.Count - 1)) "listed=$listed (all files but itself)"

# TEST-WS-001/002: the published app runs from its folder with another working directory.
$versionOut = Join-Path $fixtures "version.txt"
$process = Start-Process -FilePath (Join-Path $vA "app\socom-ftb.exe") -ArgumentList "--version" -WorkingDirectory ([System.IO.Path]::GetPathRoot($env:SystemRoot)) -Wait -PassThru -WindowStyle Hidden -RedirectStandardOutput $versionOut
$versionText = Get-Content -LiteralPath $versionOut -Raw -ErrorAction SilentlyContinue
Record "TEST-WS-002" ($process.ExitCode -eq 0 -and $versionText -match "SOCOM") "exit=$($process.ExitCode) '$(($versionText -split "`n")[0])'"

# TEST-PKG-005: republishing the same version is refused and changes nothing.
$before = Snapshot-Hashes $dists
$again = Publish "1.0.0-test.1" @()
Record "TEST-PKG-005" ($again.code -eq 3 -and (Snapshot-Hashes $dists) -eq $before -and (No-Residue)) "exit=$($again.code)"

# TEST-PKG-004: publishing vB leaves vA byte-identical; both coexist.
$beforeA = Snapshot-Hashes $vA
$b = Publish "1.0.1-test.1" @()
Record "TEST-PKG-004" ($b.code -eq 0 -and (Snapshot-Hashes $vA) -eq $beforeA -and (Test-Path -LiteralPath (Join-Path $dists "v1.0.1-test.1"))) "exit=$($b.code)"

# TEST-PKG-009: a held lock refuses a second publisher.
$lock = Join-Path $staging ".publish.lock"
Set-Content -LiteralPath $lock -Value "held by test"
$locked = Publish "1.0.2-test.1" @()
Remove-Item -LiteralPath $lock -Force
Record "TEST-PKG-009" ($locked.code -eq 4 -and -not (Test-Path -LiteralPath (Join-Path $dists "v1.0.2-test.1"))) "exit=$($locked.code)"

# TEST-PKG-006: a failure at each stage leaves no version folder, no .partial, no staging.
foreach ($stageName in @("Build", "Stage", "Validate", "Checksums", "Promote")) {
    $before = Snapshot-Hashes $dists
    $failed = Publish "1.0.3-test.1" @("-FailAt", $stageName)
    $clean = -not (Test-Path -LiteralPath (Join-Path $dists "v1.0.3-test.1")) -and (No-Residue) -and ((Snapshot-Hashes $dists) -eq $before)
    Record "TEST-PKG-006/$stageName" ($failed.code -ne 0 -and $clean) "exit=$($failed.code)"
}

# TEST-PKG-002: denylisted names and signatures are rejected (fixtures are synthetic, not game data).
$fakeIso = Join-Path $fixtures "image.bin"
$bytes = New-Object byte[] 0x9000
[System.Text.Encoding]::ASCII.GetBytes("CD001").CopyTo($bytes, 0x8001)
[System.IO.File]::WriteAllBytes($fakeIso, $bytes)
$fakePsp = Join-Path $fixtures "psp.bin"
$psp = New-Object byte[] 64
([byte[]](0x7E, 0x50, 0x53, 0x50)).CopyTo($psp, 0)
[System.IO.File]::WriteAllBytes($fakePsp, $psp)
$fakeElf = Join-Path $fixtures "elf.bin"
$elf = New-Object byte[] 64
([byte[]](0x7F, 0x45, 0x4C, 0x46)).CopyTo($elf, 0)
$elf[18] = 8
[System.IO.File]::WriteAllBytes($fakeElf, $elf)
$plain = Join-Path $fixtures "plain.txt"
Set-Content -LiteralPath $plain -Value "not allowed"
$cases = @(
    @{ name = "name BOOT.BIN"; inject = "$plain=app/BOOT.BIN" },
    @{ name = "ISO signature"; inject = "$fakeIso=app/data.dat" },
    @{ name = "~PSP signature"; inject = "$fakePsp=app/x.dat" },
    @{ name = "MIPS ELF"; inject = "$fakeElf=app/y.dat" },
    @{ name = "extra file"; inject = "$plain=app/notes.txt" },
    @{ name = "generated corpus"; inject = "$plain=app/generated/generated_unit_0000.cpp" }
)
foreach ($case in $cases) {
    $rejected = Publish "1.0.4-test.1" @("-InjectFile", $case.inject)
    $clean = -not (Test-Path -LiteralPath (Join-Path $dists "v1.0.4-test.1")) -and (No-Residue)
    Record ("TEST-PKG-002/" + $case.name) ($rejected.code -eq 6 -and $clean) "exit=$($rejected.code)"
}

# TEST-PKG-010: promotion through .partial (forced, as across volumes).
$copy = Publish "1.0.5-test.1" @("-ForceCopyPromotion")
Record "TEST-PKG-010" ($copy.code -eq 0 -and (No-Residue) -and (Test-Path -LiteralPath (Join-Path $dists "v1.0.5-test.1\checksums.sha256"))) "exit=$($copy.code)"

# TEST-WS-006: dists holds only version folders.
$nonVersion = @(Get-ChildItem -LiteralPath $dists -Force | Where-Object { -not $_.PSIsContainer -or $_.Name -notmatch '^v\d+\.\d+\.\d+' })
Record "TEST-WS-006" ($nonVersion.Count -eq 0) "entries=$((Get-ChildItem -LiteralPath $dists -Force).Name -join ',')"

$failedCount = @($results | Where-Object { $_ -match ' FAIL ' }).Count
Write-Output ("publisher tests: {0} passed, {1} failed" -f ($results.Count - $failedCount), $failedCount)
if ($failedCount -eq 0) { exit 0 } else { exit 1 }
