<#
.SYNOPSIS
  Mirrors the public source tree into a separate folder that holds the
  GitHub repository (rea-socom-fireteam-bravo), after validating it
  (docs/11-packaging.md section 6.5).

.DESCRIPTION
  The workspace is not a Git repository and the kit (sdk\) keeps its own
  history pointing at the upstream PSPRecomp, so the public repository is a
  snapshot made by this script; commit and push happen in -Destination.

  Exported:
    - workspace root: README.md, LICENSE, .gitignore, CLAUDE.md,
      ESTRUTURA-LOCAL.md, PROMPT-PLANEJAMENTO.md, and the .preview\ and
      .github\ folders (README screenshots and clip, issue forms);
    - sdk\: every file Git would see in the kit (tracked plus untracked
      files not ignored by sdk\.gitignore, so the generated corpus,
      game\, analysis\, captures\ and out\ never leave), minus profiles\vcs\
      (the upstream GTA VCS profile) and docs\VCS_*.md.

  Validation, before anything is copied (exit 1 on any problem):
    - denylist by name (ISO, game data, PRX/ELF, BOOT.BIN, saves, save
      states, raw snapshots, generated\, PSP_GAME\, SAVEDATA\);
    - content signatures (ISO9660 CD001, ~PSP, PARAM.SFO, MIPS ELF, PSMF);
    - no file above 50 MB;
    - text files without the Windows user name, a C:\Users\ path or the
      Git e-mail of this machine.

  Mirroring: files are copied when new or changed; files in -Destination
  that are no longer exported are deleted. -Destination\.git is never
  touched.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File export_source.ps1 -Destination "C:\Apps\socom\rea-socom-fireteam-bravo"
#>
param(
    [Parameter(Mandatory = $true)][string]$Destination,
    [switch]$ValidateOnly
)
$ErrorActionPreference = "Stop"
Set-StrictMode -Version 2.0

$profileRoot = Split-Path -Parent $PSScriptRoot
$kitRoot = Split-Path -Parent (Split-Path -Parent $profileRoot)
$workspaceRoot = Split-Path -Parent $kitRoot
$kitName = Split-Path -Leaf $kitRoot

$destFull = [System.IO.Path]::GetFullPath($Destination).TrimEnd('\')
if ($destFull.StartsWith($workspaceRoot.TrimEnd('\') + '\', [System.StringComparison]::OrdinalIgnoreCase) -or
    $destFull -ieq $workspaceRoot.TrimEnd('\')) {
    [Console]::Error.WriteLine("Destination must be outside the workspace ($workspaceRoot)")
    exit 2
}

# ---------------------------------------------------------------------------
# File list: relative paths with '/' separators.
$files = New-Object System.Collections.Generic.List[string]
foreach ($name in @("README.md", "LICENSE", ".gitignore", "CLAUDE.md", "ESTRUTURA-LOCAL.md", "PROMPT-PLANEJAMENTO.md")) {
    if (-not (Test-Path -LiteralPath (Join-Path $workspaceRoot $name))) {
        [Console]::Error.WriteLine("missing root file: $name")
        exit 1
    }
    $files.Add($name)
}
foreach ($dir in @(".preview", ".github")) {
    $full = Join-Path $workspaceRoot $dir
    if (Test-Path -LiteralPath $full) {
        foreach ($f in Get-ChildItem -LiteralPath $full -Recurse -File -Force) {
            $files.Add($f.FullName.Substring($workspaceRoot.TrimEnd('\').Length + 1).Replace('\', '/'))
        }
    }
}
# Git writes CRLF warnings to stderr; run it through cmd so Windows
# PowerShell does not turn them into errors.
$kitList = & cmd.exe /c "git -C `"$kitRoot`" -c core.quotepath=off ls-files --cached --others --exclude-standard 2>nul"
if ($LASTEXITCODE -ne 0 -or -not $kitList) {
    [Console]::Error.WriteLine("git ls-files failed in $kitRoot")
    exit 1
}
foreach ($rel in $kitList) {
    if (-not $rel) { continue }
    if ($rel -match '^profiles/vcs/' -or $rel -match '^docs/VCS_[^/]*\.md$') { continue }
    if (-not (Test-Path -LiteralPath (Join-Path $kitRoot $rel))) { continue }   # tracked but deleted locally
    $files.Add("$kitName/$rel")
}

function Get-SourcePath([string]$rel) {
    return Join-Path $workspaceRoot ($rel.Replace('/', '\'))
}

# ---------------------------------------------------------------------------
# Validation.
$problems = New-Object System.Collections.Generic.List[string]
$deniedName = '(?i)(\.(iso|cso|7z|zip|zdb|pmf|at3|bnk|zar|raw|tex|prx|elf|sav|sst|ppm|pdb|map|dmp|ilk|obj|exe)$|(^|/)(BOOT|EBOOT)\.BIN$|(^|/)generated/|(^|/)SAVEDATA/|(^|/)PSP_GAME/|(^|/)(game|analysis|captures|progress|out)/)'
$textExt = '(?i)\.(md|txt|ps1|cmd|bat|py|cpp|hpp|h|c|inc|in|cmake|toml|ini|csv|json|yml|yaml|java|manifest|rc|gitignore)$|(^|/)(LICENSE|CMakeLists\.txt|\.gitignore)$'
$personal = New-Object System.Collections.Generic.List[string]
if ($env:USERNAME) { $personal.Add("\Users\" + $env:USERNAME); $personal.Add("/Users/" + $env:USERNAME) }
$gitEmail = (& cmd.exe /c "git config --global user.email 2>nul")
if ($gitEmail) { $personal.Add($gitEmail.Trim()) }
$totalBytes = [long]0
foreach ($rel in $files) {
    $path = Get-SourcePath $rel
    $info = Get-Item -LiteralPath $path -Force
    $totalBytes += $info.Length
    if ($rel -match $deniedName -and $rel -notmatch '(?i)^[^/]+/profiles/socom_ftb/third_party/ffmpeg/') { $problems.Add("denylisted name: $rel") }
    if ($info.Length -gt 50MB) { $problems.Add("larger than 50 MB: $rel") }
    $stream = [System.IO.File]::OpenRead($path)
    try {
        $head = New-Object byte[] 64
        [void]$stream.Read($head, 0, 64)
        if ($info.Length -gt 0x8006) {
            $stream.Position = 0x8001
            $iso = New-Object byte[] 5
            [void]$stream.Read($iso, 0, 5)
            if ([System.Text.Encoding]::ASCII.GetString($iso) -eq "CD001") { $problems.Add("ISO9660 signature: $rel") }
        }
    } finally { $stream.Close() }
    if ($head[0] -eq 0x7E -and $head[1] -eq 0x50 -and $head[2] -eq 0x53 -and $head[3] -eq 0x50) { $problems.Add("~PSP signature: $rel") }
    if ($head[0] -eq 0x00 -and $head[1] -eq 0x50 -and $head[2] -eq 0x53 -and $head[3] -eq 0x46) { $problems.Add("PARAM.SFO signature: $rel") }
    if ($head[0] -eq 0x7F -and $head[1] -eq 0x45 -and $head[2] -eq 0x4C -and $head[3] -eq 0x46 -and $head[18] -eq 8) { $problems.Add("MIPS ELF: $rel") }
    if ($head[0] -eq 0x50 -and $head[1] -eq 0x53 -and $head[2] -eq 0x4D -and $head[3] -eq 0x46) { $problems.Add("PSMF movie: $rel") }
    if ($rel -match $textExt) {
        $text = [System.IO.File]::ReadAllText($path)
        foreach ($needle in $personal) {
            if ($text.IndexOf($needle, [System.StringComparison]::OrdinalIgnoreCase) -ge 0) { $problems.Add("personal data ($needle): $rel") }
        }
    }
}
$summary = "export: {0} files, {1:N1} MB" -f $files.Count, ($totalBytes / 1MB)
if ($problems.Count -gt 0) {
    Write-Output "$summary; validation FAILED:"
    $problems | ForEach-Object { Write-Output "  $_" }
    exit 1
}
Write-Output "$summary; validation passed"
if ($ValidateOnly) { exit 0 }

# ---------------------------------------------------------------------------
# Mirror into -Destination (never touching its .git).
New-Item -ItemType Directory -Force -Path $destFull | Out-Null
$wanted = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
$copied = 0
foreach ($rel in $files) {
    [void]$wanted.Add($rel)
    $src = Get-SourcePath $rel
    $dst = Join-Path $destFull ($rel.Replace('/', '\'))
    $same = $false
    if (Test-Path -LiteralPath $dst) {
        $a = Get-Item -LiteralPath $src -Force
        $b = Get-Item -LiteralPath $dst -Force
        if ($a.Length -eq $b.Length -and (Get-FileHash -LiteralPath $src).Hash -eq (Get-FileHash -LiteralPath $dst).Hash) { $same = $true }
    }
    if (-not $same) {
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dst) | Out-Null
        Copy-Item -LiteralPath $src -Destination $dst -Force
        $copied++
    }
}
$removed = 0
foreach ($f in Get-ChildItem -LiteralPath $destFull -Recurse -File -Force) {
    $rel = $f.FullName.Substring($destFull.Length + 1).Replace('\', '/')
    if ($rel -match '^\.git/') { continue }
    if (-not $wanted.Contains($rel)) { Remove-Item -LiteralPath $f.FullName -Force; $removed++ }
}
# Empty folders left behind (deepest first), outside .git.
Get-ChildItem -LiteralPath $destFull -Recurse -Directory -Force |
    Where-Object { $_.FullName -notmatch '\\\.git(\\|$)' } |
    Sort-Object { $_.FullName.Length } -Descending |
    ForEach-Object { if (-not (Get-ChildItem -LiteralPath $_.FullName -Force)) { Remove-Item -LiteralPath $_.FullName -Force } }
Write-Output ("mirrored to {0}: {1} copied, {2} removed" -f $destFull, $copied, $removed)
exit 0
