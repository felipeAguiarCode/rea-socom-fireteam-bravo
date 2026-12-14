<#
.SYNOPSIS
  Builds, stages, validates and publishes one versioned SOCOM FTB PC package
  into dists\v<version> (TASK-G7-03, docs/11-packaging.md section 4).

.DESCRIPTION
  Flow: build in out\ -> stage in out\staging\v<version> from an explicit
  allowlist -> validate (allowlist, denylist by name and by content
  signature, manifest without personal paths, smoke tests run from the
  staged folder with another working directory) -> checksums.sha256 last ->
  promote to <DistRoot>\v<version> by rename (same volume) or by copy to
  .v<version>.partial + verify + rename (different volumes).

  A published version is never overwritten: an existing dists\v<version>
  makes the script refuse with exit code 3. One publisher at a time:
  out\staging\.publish.lock is created exclusively (exit code 4 if it
  exists). Any failure removes only this run's staging folder and .partial
  folder; other versions in dists\ are never opened for writing.

  Exit codes: 0 published, 2 bad arguments, 3 version exists, 4 locked,
  5 build failed, 6 validation failed, 7 promotion failed, 8 smoke test failed.

.PARAMETER Version
  SemVer without the leading v, e.g. 1.0.0 or 1.1.0-beta.1.

.PARAMETER DistRoot
  Destination root. Default: the workspace dists\ folder (sibling of the kit
  folder, sdk\).

.PARAMETER BuildDir
  CMake build folder. Default: <kit>\out\socom (the regression-tested one).

.PARAMETER AppSource
  Use an already-built folder (holding socom-ftb.exe and the FFmpeg DLLs)
  instead of building. Used by the publisher's own tests with a synthetic app.

.PARAMETER ValidationReport
  Markdown file with the tests actually executed for this version.

.PARAMETER GameRoot
  Optional game folder for the in-game smoke test from the staged package.

.PARAMETER FailAt
  Test hook: fail on purpose at Build, Stage, Validate, Checksums or Promote.

.PARAMETER ForceCopyPromotion
  Test hook: promote through .partial + copy even on the same volume.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File publish_dist.ps1 -Version 1.0.0 -ValidationReport ..\docs\release\v1.0.0-validation-report.md -GameRoot ..\game\ucus98615_v101
#>
param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$DistRoot = "",
    [string]$BuildDir = "",
    [string]$AppSource = "",
    [string]$ValidationReport = "",
    [string]$ChangeLog = "",
    [string]$GameRoot = "",
    [string]$StagingRoot = "",
    [ValidateSet("", "Build", "Stage", "Validate", "Checksums", "Promote")][string]$FailAt = "",
    [switch]$ForceCopyPromotion,
    [switch]$SkipSmoke,
    # Test hook: files copied into the staging folder before validation, as
    # "<source>=<relative path>", to prove the allowlist/denylist reject them.
    [string[]]$InjectFile = @()
)
$ErrorActionPreference = "Stop"
Set-StrictMode -Version 2.0

$profileRoot = Split-Path -Parent $PSScriptRoot
$kitRoot = Split-Path -Parent (Split-Path -Parent $profileRoot)
$workspaceRoot = Split-Path -Parent $kitRoot
if (-not $DistRoot) { $DistRoot = Join-Path $workspaceRoot "dists" }
if (-not $BuildDir) { $BuildDir = Join-Path $kitRoot "out\socom" }
if (-not $StagingRoot) { $StagingRoot = Join-Path $kitRoot "out\staging" }
if (-not $ValidationReport) { $ValidationReport = Join-Path $profileRoot "docs\release\v$Version-validation-report.md" }
if (-not $ChangeLog) { $ChangeLog = Join-Path $profileRoot "docs\release\CHANGELOG.md" }

function Write-Step([string]$text) { Write-Output ("[publish] " + $text) }

# ---------------------------------------------------------------------------
# Preconditions
if ($Version -notmatch '^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(-[0-9A-Za-z-]+(\.[0-9A-Za-z-]+)*)?$') {
    [Console]::Error.WriteLine("Version '$Version' is not SemVer (e.g. 1.0.0 or 1.1.0-beta.1)")
    exit 2
}
$tag = "v$Version"
$target = Join-Path $DistRoot $tag
foreach ($wrong in @("dist", "DIST")) {
    $other = Join-Path (Split-Path -Parent $DistRoot) $wrong
    if ((Test-Path -LiteralPath $other) -and ((Resolve-Path -LiteralPath $other).Path -ne (Resolve-Path -LiteralPath $DistRoot -ErrorAction SilentlyContinue).Path)) {
        [Console]::Error.WriteLine("A second distribution folder exists ($other); resolve the ambiguity first (ESTRUTURA-LOCAL.md 0.1)")
        exit 2
    }
}
if (Test-Path -LiteralPath $target) {
    [Console]::Error.WriteLine("$target already exists. Published versions are immutable; choose another version.")
    exit 3
}
if (-not (Test-Path -LiteralPath $DistRoot)) { New-Item -ItemType Directory -Path $DistRoot | Out-Null }
New-Item -ItemType Directory -Force -Path $StagingRoot | Out-Null
$lockPath = Join-Path $StagingRoot ".publish.lock"
try {
    $lock = [System.IO.File]::Open($lockPath, [System.IO.FileMode]::CreateNew, [System.IO.FileAccess]::Write, [System.IO.FileShare]::None)
} catch {
    [Console]::Error.WriteLine("Another publication holds $lockPath")
    exit 4
}
$lockText = [System.Text.Encoding]::UTF8.GetBytes("pid=$PID version=$Version started=" + (Get-Date).ToUniversalTime().ToString("o"))
$lock.Write($lockText, 0, $lockText.Length)
$lock.Flush()

$stage = Join-Path $StagingRoot $tag
$partial = Join-Path $DistRoot ".$tag.partial"
$exitCode = 0
$createdPartial = $false

function Fail([int]$code, [string]$message) {
    throw [System.Exception]::new("EXIT$code|$message")
}
function Test-FailAt([string]$stageName) {
    if ($FailAt -eq $stageName) { Fail 9 "simulated failure at $stageName (-FailAt)" }
}

function Get-Sha256([string]$path) {
    return (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Get-RelativePath([string]$root, [string]$path) {
    $rootFull = [System.IO.Path]::GetFullPath($root).TrimEnd('\') + '\'
    $full = [System.IO.Path]::GetFullPath($path)
    return $full.Substring($rootFull.Length).Replace('\', '/')
}

$ffmpegDlls = @("avcodec-61.dll", "avformat-61.dll", "avutil-59.dll", "swresample-5.dll", "swscale-8.dll")
$licenseFiles = @("LICENSE-PSPRecomp.txt", "LICENSE-ThirteenAG-WidescreenFixesPack.txt", "FFmpeg-COPYING.LGPLv2.1.txt", "FFmpeg-SOURCE.txt")
# The complete set of files a package may contain (REQ-PKG-003).
$allowlist = @(
    "README.md", "README_EN.md", "CHANGELOG.md", "build-manifest.json", "validation-report.md", "checksums.sha256",
    "app/socom-ftb.exe", "app/defaults/settings.ini", "app/licenses/THIRD_PARTY.md"
) + ($ffmpegDlls | ForEach-Object { "app/$_" }) + ($licenseFiles | ForEach-Object { "app/licenses/$_" })

try {
    # -----------------------------------------------------------------------
    # Build
    Test-FailAt "Build"
    if (-not $AppSource) {
        Write-Step "configure + build $BuildDir (SOCOM_PORT_VERSION=$Version)"
        $vsDev = "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\Tools\VsDevCmd.bat"
        $cmdFile = Join-Path $StagingRoot "build-$tag.cmd"
        $buildLog = Join-Path $StagingRoot "build-$tag.log"
        Set-Content -LiteralPath $cmdFile -Encoding ASCII -Value @(
            "@echo off",
            "call `"$vsDev`" -arch=x64 -host_arch=x64 >nul 2>nul",
            "cmake -S `"$kitRoot`" -B `"$BuildDir`" -G Ninja -DCMAKE_BUILD_TYPE=Release -DPSPRECOMP_PROFILE=socom_ftb -DPSPRECOMP_BUILD_TESTS=OFF -DPSPRECOMP_BUILD_PROFILE_TESTS=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DSOCOM_PORT_VERSION=$Version || exit /b 1",
            "cmake --build `"$BuildDir`" --target socom_ftb || exit /b 1")
        & cmd.exe /c "`"$cmdFile`" > `"$buildLog`" 2>&1"
        if ($LASTEXITCODE -ne 0) { Fail 5 "build failed, see $buildLog" }
        $AppSource = Join-Path $BuildDir "bin\Release"
    }
    $prebuilt = $PSBoundParameters.ContainsKey("AppSource")
    $exeSource = Join-Path $AppSource "socom-ftb.exe"
    if (-not (Test-Path -LiteralPath $exeSource)) { Fail 5 "missing $exeSource" }

    # -----------------------------------------------------------------------
    # Stage (only allowlisted outputs are copied; nothing is globbed)
    Test-FailAt "Stage"
    if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
    $appDir = Join-Path $stage "app"
    New-Item -ItemType Directory -Force -Path (Join-Path $appDir "defaults"), (Join-Path $appDir "licenses") | Out-Null
    Copy-Item -LiteralPath $exeSource -Destination $appDir
    foreach ($dll in $ffmpegDlls) {
        $source = Join-Path $AppSource $dll
        if (-not (Test-Path -LiteralPath $source)) { Fail 5 "missing $source" }
        Copy-Item -LiteralPath $source -Destination $appDir
    }
    foreach ($license in $licenseFiles) {
        Copy-Item -LiteralPath (Join-Path $profileRoot "licenses\$license") -Destination (Join-Path $appDir "licenses")
    }
    Copy-Item -LiteralPath (Join-Path $profileRoot "THIRD_PARTY.md") -Destination (Join-Path $appDir "licenses\THIRD_PARTY.md")
    foreach ($doc in @("README.md", "README_EN.md")) {
        Copy-Item -LiteralPath (Join-Path $profileRoot "docs\release\package-$doc") -Destination (Join-Path $stage $doc)
    }
    if (-not (Test-Path -LiteralPath $ChangeLog)) { Fail 6 "missing changelog $ChangeLog" }
    Copy-Item -LiteralPath $ChangeLog -Destination (Join-Path $stage "CHANGELOG.md")
    if (-not (Test-Path -LiteralPath $ValidationReport)) { Fail 6 "missing validation report $ValidationReport" }
    Copy-Item -LiteralPath $ValidationReport -Destination (Join-Path $stage "validation-report.md")

    # Defaults are generated by the staged executable itself (single source of
    # defaults), run from another working directory (REQ-PKG-006).
    $stagedExe = Join-Path $appDir "socom-ftb.exe"
    $defaults = Join-Path $appDir "defaults\settings.ini"
    Push-Location ([System.IO.Path]::GetTempPath())
    try {
        $process = Start-Process -FilePath $stagedExe -ArgumentList @("--write-default-settings", "`"$defaults`"") -Wait -PassThru -WindowStyle Hidden
        if ($process.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $defaults)) { Fail 8 "--write-default-settings failed ($($process.ExitCode))" }
        $versionOut = Join-Path $StagingRoot "version-$tag.txt"
        $process = Start-Process -FilePath $stagedExe -ArgumentList @("--version") -Wait -PassThru -WindowStyle Hidden -RedirectStandardOutput $versionOut
        $versionText = Get-Content -LiteralPath $versionOut -Raw
        Remove-Item -LiteralPath $versionOut -Force
        # A prebuilt app (publisher tests) carries its own version string.
        if ($process.ExitCode -ne 0 -or (-not $prebuilt -and $versionText -notmatch [regex]::Escape($Version))) {
            Fail 8 "--version did not report $Version ($versionText)"
        }
    } finally {
        Pop-Location
    }

    # Manifest (schema 1, docs/11 section 4.3). No absolute paths, no user names.
    # Windows PowerShell turns any native stderr line (git's CRLF warnings)
    # into a terminating error under "Stop"; git runs through cmd instead.
    function Invoke-Git([string]$arguments) {
        $output = & cmd.exe /c "git -C `"$kitRoot`" $arguments 2>nul"
        return $output
    }
    $kitCommit = Invoke-Git "rev-parse HEAD"
    $porcelain = @(Invoke-Git "status --porcelain")
    $diffText = (Invoke-Git "diff HEAD") -join "`n"
    $sha = [System.Security.Cryptography.SHA256]::Create()
    $diffId = ([System.BitConverter]::ToString($sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($diffText)))).Replace("-", "").ToLowerInvariant()
    $profileFiles = Get-ChildItem -LiteralPath $profileRoot -Recurse -File | Where-Object {
        $rel = Get-RelativePath $profileRoot $_.FullName
        $rel -match '^(host|scripts|tools|config|licenses|docs)/' -or $rel -match '^(CMakeLists\.txt|README\.md|THIRD_PARTY\.md)$'
    } | Where-Object { $_.FullName -notmatch '\\__pycache__\\' } | Sort-Object FullName
    $profileLines = $profileFiles | ForEach-Object { (Get-Sha256 $_.FullName) + " " + (Get-RelativePath $profileRoot $_.FullName) }
    $profileId = ([System.BitConverter]::ToString($sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes(($profileLines -join "`n"))))).Replace("-", "").ToLowerInvariant()
    $cxx = ""
    foreach ($compilerFile in @(Get-ChildItem -Path (Join-Path $BuildDir "CMakeFiles") -Filter CMakeCXXCompiler.cmake -Recurse -ErrorAction SilentlyContinue)) {
        $line = Select-String -LiteralPath $compilerFile.FullName -Pattern 'set\(CMAKE_CXX_COMPILER_VERSION "([^"]+)"\)' | Select-Object -First 1
        if ($line) { $cxx = "MSVC " + $line.Matches[0].Groups[1].Value; break }
    }
    # Only version numbers leave the cache: the manifest must not carry paths.
    $windowsSdk = ""
    $ninjaVersion = ""
    $cmakeVersion = ""
    $cache = Join-Path $BuildDir "CMakeCache.txt"
    if (Test-Path -LiteralPath $cache) {
        $rc = Select-String -LiteralPath $cache -Pattern '^CMAKE_RC_COMPILER:FILEPATH=.*[/\\](10\.\d+\.\d+\.\d+)[/\\]' | Select-Object -First 1
        if ($rc) { $windowsSdk = $rc.Matches[0].Groups[1].Value }
        $make = Select-String -LiteralPath $cache -Pattern '^CMAKE_MAKE_PROGRAM:FILEPATH=(.+)$' | Select-Object -First 1
        if ($make -and (Test-Path -LiteralPath $make.Matches[0].Groups[1].Value)) {
            $ninjaVersion = ((& $make.Matches[0].Groups[1].Value --version) | Select-Object -First 1).Trim()
        }
        $cmakeParts = foreach ($part in @("MAJOR", "MINOR", "PATCH")) {
            $hit = Select-String -LiteralPath $cache -Pattern "^CMAKE_CACHE_${part}_VERSION:INTERNAL=(\d+)$" | Select-Object -First 1
            if ($hit) { $hit.Matches[0].Groups[1].Value }
        }
        if (@($cmakeParts).Count -eq 3) { $cmakeVersion = $cmakeParts -join "." }
    }
    $fileInfo = @()
    foreach ($rel in @("app/socom-ftb.exe") + ($ffmpegDlls | ForEach-Object { "app/$_" })) {
        $fileInfo += [ordered]@{ path = $rel; sha256 = (Get-Sha256 (Join-Path $stage $rel)); bytes = (Get-Item -LiteralPath (Join-Path $stage $rel)).Length }
    }
    $manifest = [ordered]@{
        schema_version = 1
        product = "SOCOM: U.S. Navy SEALs Fireteam Bravo - PC static recompilation (unofficial)"
        version = $Version
        build_utc = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
        sources = [ordered]@{
            psprecomp_commit = "$kitCommit"
            psprecomp_dirty = ($porcelain.Count -gt 0)
            local_changes_id = "sha256:$diffId"
            profile_tree_id = "sha256:$profileId"
            profile_files = $profileFiles.Count
        }
        toolchain = [ordered]@{ msvc = $cxx; windows_sdk = $windowsSdk; cmake = $cmakeVersion; generator = "Ninja"; ninja = $ninjaVersion; build_type = "Release"; crt = "static (/MT)"; generated_units = "/O2 /Ob1 /w14883, unit span 0x1000" }
        platform = "windows-x64"
        requirements = @("Windows 10 1903+ or Windows 11, x64", "GPU with Direct3D 12", "a SOCOM FTB ISO owned by the user, UCUS-98615 v1.01")
        variant = [ordered]@{ id = "ucus98615_v101"; disc_id = "UCUS98615"; disc_version = "1.01"; boot_bin_sha256 = "e0c59264362281904bd5149325f985a96d1b15269da4ba4fefa9afd66dea961b"; iso_sha256 = "1bd7374ce5cdde045ea8d2b8705a8b46d6926dde683d0c0b1afd93bb4c6499c9" }
        generator = [ordered]@{ tool = "psp_recomp --auto"; load_base = "0x08804000"; unit_span = "0x1000"; corpus_in_package = $false }
        dependencies = @([ordered]@{ name = "FFmpeg"; version = "7.1"; license = "LGPL-2.1-or-later"; linkage = "dynamic"; components = $ffmpegDlls })
        files = $fileInfo
        game_content_in_package = $false
        player_data = "%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101"
        features_present = @(
            "static recompilation of the whole BOOT.BIN (no interpreter, no JIT)",
            "first-start import of the user ISO with SHA-256 validation",
            "keyboard/mouse with direct aim and remapping; XInput controller",
            "Hor+ widescreen, borderless fullscreen, VSync, per-monitor DPI",
            "output resolution, internal scale, anti-aliasing and PC crosshairs (MODS > UI / DISPLAY)",
            "draw distance 1-8x the PSP's view distance and fog (default 8x)",
            "native 60 FPS (one game frame per vblank, measured)",
            "performance counter (F9) and per-frame CSV benchmark (Shift+F9)",
            "save states (12 slots + mission start), mission-failed options",
            "HUD element toggles and presets",
            "gameplay MODS (health, damage, aim assist, ghost teammate)",
            "user mods: texture packs, HUD/settings presets, movie replacement",
            "texture dump and PNG replacement",
            "settings.ini with schema, backup, safe mode, restore defaults")
        gates_passed = @("G0", "G1", "G2", "G3 (objectives completed by the test hook)", "G4 (XInput without hardware)", "G5", "G6", "G7")
        limitations = @(
            "mission objectives were completed through the success path of the game by a test hook, not played by hand",
            "Xbox controller validated by injected XInput states, not physical hardware",
            "no external fidelity reference (emulator or PSP) was compared",
            "multiplayer (Ad Hoc / Infrastructure) is not supported")
        tests_executed = "validation-report.md"
        redistribution = "public; see README (game data is never included)"
    }
    $manifestPath = Join-Path $stage "build-manifest.json"
    [System.IO.File]::WriteAllText($manifestPath, ($manifest | ConvertTo-Json -Depth 6), (New-Object System.Text.UTF8Encoding $false))

    foreach ($injection in $InjectFile) {
        $source, $rel = $injection -split '=', 2
        $dest = Join-Path $stage $rel
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dest) | Out-Null
        Copy-Item -LiteralPath $source -Destination $dest
    }

    # -----------------------------------------------------------------------
    # Validate
    Test-FailAt "Validate"
    Write-Step "validating $stage"
    $problems = @()
    $present = Get-ChildItem -LiteralPath $stage -Recurse -File | ForEach-Object { Get-RelativePath $stage $_.FullName }
    foreach ($rel in $present) {
        if ($allowlist -notcontains $rel) { $problems += "not in allowlist: $rel" }
    }
    foreach ($rel in $allowlist) {
        if ($rel -ne "checksums.sha256" -and $present -notcontains $rel) { $problems += "missing: $rel" }
    }
    $deniedName = '(?i)(\.(iso|cso|7z|zip|zdb|pmf|at3|bnk|zar|raw|tex|prx|elf|sav|sst|ppm|pdb|map|dmp)$|(^|/)(BOOT|EBOOT)\.BIN$|(^|/)generated|(^|/)SAVEDATA/|(^|/)PSP_GAME/)'
    foreach ($rel in $present) {
        if ($rel -match $deniedName) { $problems += "denylisted name: $rel" }
    }
    foreach ($file in Get-ChildItem -LiteralPath $stage -Recurse -File) {
        $rel = Get-RelativePath $stage $file.FullName
        $stream = [System.IO.File]::OpenRead($file.FullName)
        try {
            $head = New-Object byte[] 64
            [void]$stream.Read($head, 0, 64)
            if ($file.Length -gt 0x8006) {
                $stream.Position = 0x8001
                $iso = New-Object byte[] 5
                [void]$stream.Read($iso, 0, 5)
                if ([System.Text.Encoding]::ASCII.GetString($iso) -eq "CD001") { $problems += "ISO9660 signature in $rel" }
            }
        } finally { $stream.Close() }
        if ($head[0] -eq 0x7E -and $head[1] -eq 0x50 -and $head[2] -eq 0x53 -and $head[3] -eq 0x50) { $problems += "~PSP signature in $rel" }
        if ($head[0] -eq 0x00 -and $head[1] -eq 0x50 -and $head[2] -eq 0x53 -and $head[3] -eq 0x46) { $problems += "PARAM.SFO signature in $rel" }
        if ($head[0] -eq 0x7F -and $head[1] -eq 0x45 -and $head[2] -eq 0x4C -and $head[3] -eq 0x46 -and $head[18] -eq 8) { $problems += "MIPS ELF in $rel" }
        if ($head[0] -eq 0x50 -and $head[1] -eq 0x53 -and $head[2] -eq 0x4D -and $head[3] -eq 0x46) { $problems += "PSMF movie in $rel" }
    }
    $personal = @('[A-Za-z]:\\\\', '[A-Za-z]:/', '(?i)\\Users\\', '(?i)/Users/')
    if ($env:USERNAME) { $personal += [regex]::Escape($env:USERNAME) }
    $manifestText = Get-Content -LiteralPath $manifestPath -Raw
    foreach ($pattern in $personal) {
        if ($manifestText -match $pattern) { $problems += "manifest contains a personal or absolute path ($pattern)" }
    }
    foreach ($doc in @("README.md", "README_EN.md", "CHANGELOG.md", "validation-report.md", "app/defaults/settings.ini")) {
        $text = Get-Content -LiteralPath (Join-Path $stage $doc) -Raw
        if ($env:USERNAME -and $text -match [regex]::Escape($env:USERNAME)) { $problems += "$doc contains the user name" }
        if ($text -match '(?i)C:\\Apps\\|C:/Apps/') { $problems += "$doc contains a workspace path" }
    }
    # The executable itself must not carry the developer's paths or user name.
    $exeBytes = [System.IO.File]::ReadAllBytes((Join-Path $stage "app\socom-ftb.exe"))
    foreach ($encoding in @([System.Text.Encoding]::ASCII, [System.Text.Encoding]::Unicode)) {
        $exeText = $encoding.GetString($exeBytes)
        if ($exeText.IndexOf($workspaceRoot, [System.StringComparison]::OrdinalIgnoreCase) -ge 0) { $problems += "socom-ftb.exe embeds the workspace path" }
        if ($env:USERNAME -and $exeText.IndexOf("\" + $env:USERNAME + "\", [System.StringComparison]::OrdinalIgnoreCase) -ge 0) { $problems += "socom-ftb.exe embeds the user name" }
    }
    foreach ($key in @("schema_version", "version", "build_utc", "sources", "toolchain", "platform", "variant", "dependencies", "files", "tests_executed")) {
        if (-not $manifest.Contains($key)) { $problems += "manifest field missing: $key" }
    }
    if ($problems.Count -gt 0) { Fail 6 ("validation failed:`n  " + ($problems -join "`n  ")) }

    if (-not $SkipSmoke -and $GameRoot) {
        Write-Step "in-game smoke test from the staged folder"
        & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "smoke_test_package.ps1") -AppDir $appDir -GameRoot $GameRoot -WorkDir (Join-Path $StagingRoot "smoke-$tag")
        if ($LASTEXITCODE -ne 0) { Fail 8 "in-game smoke test failed (exit $LASTEXITCODE)" }
    }

    # -----------------------------------------------------------------------
    # Checksums, last; then re-read.
    Test-FailAt "Checksums"
    $checksums = Join-Path $stage "checksums.sha256"
    $lines = Get-ChildItem -LiteralPath $stage -Recurse -File | Sort-Object FullName | ForEach-Object {
        (Get-Sha256 $_.FullName) + " *" + (Get-RelativePath $stage $_.FullName)
    }
    [System.IO.File]::WriteAllText($checksums, (($lines -join "`n") + "`n"), (New-Object System.Text.UTF8Encoding $false))
    function Test-Checksums([string]$root) {
        $bad = @()
        foreach ($line in Get-Content -LiteralPath (Join-Path $root "checksums.sha256")) {
            if (-not $line) { continue }
            $hash, $name = $line -split ' \*', 2
            $file = Join-Path $root $name
            if (-not (Test-Path -LiteralPath $file)) { $bad += "missing $name"; continue }
            if ((Get-Sha256 $file) -ne $hash) { $bad += "mismatch $name" }
        }
        $listed = @(Get-Content -LiteralPath (Join-Path $root "checksums.sha256") | Where-Object { $_ } | ForEach-Object { ($_ -split ' \*', 2)[1] })
        foreach ($rel in (Get-ChildItem -LiteralPath $root -Recurse -File | ForEach-Object { Get-RelativePath $root $_.FullName })) {
            if ($rel -ne "checksums.sha256" -and $listed -notcontains $rel) { $bad += "unlisted $rel" }
        }
        return $bad
    }
    $bad = @(Test-Checksums $stage)
    if ($bad.Count -gt 0) { Fail 6 ("checksum re-read failed: " + ($bad -join ", ")) }

    # -----------------------------------------------------------------------
    # Promote without overwriting.
    Test-FailAt "Promote"
    if (Test-Path -LiteralPath $target) { Fail 3 "$target appeared during the run; refusing to overwrite" }
    $sameVolume = ([System.IO.Path]::GetPathRoot([System.IO.Path]::GetFullPath($stage))) -eq ([System.IO.Path]::GetPathRoot([System.IO.Path]::GetFullPath($DistRoot)))
    if ($sameVolume -and -not $ForceCopyPromotion) {
        Write-Step "promoting by rename -> $target"
        [System.IO.Directory]::Move($stage, $target)
    } else {
        Write-Step "promoting through $partial (copy + verify + rename)"
        if (Test-Path -LiteralPath $partial) { Fail 7 "$partial exists (left by another run); remove it after checking it" }
        $createdPartial = $true
        Copy-Item -LiteralPath $stage -Destination $partial -Recurse
        $bad = @(Test-Checksums $partial)
        if ($bad.Count -gt 0) { Fail 7 ("copy verification failed: " + ($bad -join ", ")) }
        [System.IO.Directory]::Move($partial, $target)
        $createdPartial = $false
        Remove-Item -LiteralPath $stage -Recurse -Force
    }
    $bad = @(Test-Checksums $target)
    if ($bad.Count -gt 0) { Fail 7 ("post-promotion verification failed: " + ($bad -join ", ")) }
    Write-Step "published $target"
} catch {
    $message = $_.Exception.Message
    if ($message -match '(?s)^EXIT(\d+)\|(.*)$') {
        $exitCode = [int]$Matches[1]
        $message = $Matches[2]
    } else {
        $exitCode = 1
    }
    Write-Output ("[publish] FAILED: " + $message)
    if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue }
    if ($createdPartial -and (Test-Path -LiteralPath $partial)) { Remove-Item -LiteralPath $partial -Recurse -Force -ErrorAction SilentlyContinue }
} finally {
    $lock.Close()
    Remove-Item -LiteralPath $lockPath -Force -ErrorAction SilentlyContinue
}
exit $exitCode
