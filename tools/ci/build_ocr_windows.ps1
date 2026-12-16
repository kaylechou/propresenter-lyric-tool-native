# Build ocr/ for Windows CI: official tesseract release installer,
# extracted (not installed) so the runner stays clean.
#
# Layout produced (resolveTesseract, Windows): ocr/tesseract.exe +
# ocr/*.dll (same dir, Windows loader finds them) ; tessdata/ and
# LICENSE files are added afterwards by fetch_ocr_data.py.
# ocr/ is gitignored and CI-generated; never commit these binaries.
$ErrorActionPreference = "Stop"
# Native tools (7z/choco) writing to stderr must not abort the script;
# exit codes are checked explicitly below.
$PSNativeCommandUseErrorActionPreference = $false
Set-StrictMode -Version Latest

$Version = if ($env:OCR_TESSERACT_VERSION) { $env:OCR_TESSERACT_VERSION } else { "5.5.3" }
$InstallerName = if ($env:OCR_WIN_INSTALLER) { $env:OCR_WIN_INSTALLER } else { "tesseract-ocr-w64-setup-5.5.3.20260724.exe" }
$ExpectedSize = if ($env:OCR_WIN_INSTALLER_SIZE) { [int64]$env:OCR_WIN_INSTALLER_SIZE } else { 26573224 }
$Url = "https://github.com/tesseract-ocr/tesseract/releases/download/$Version/$InstallerName"

$Work = Join-Path $env:RUNNER_TEMP "ocr-win"
New-Item -ItemType Directory -Force -Path $Work | Out-Null
$Installer = Join-Path $Work $InstallerName

Write-Host "Downloading $Url"
Invoke-WebRequest -Uri $Url -OutFile $Installer -UseBasicParsing
$Size = (Get-Item $Installer).Length
$Hash = (Get-FileHash $Installer -Algorithm SHA256).Hash.ToLower()
Write-Host "installer: $Size B sha256=$Hash"
if ($Size -ne $ExpectedSize) {
    throw "installer size mismatch: got $Size B, expected $ExpectedSize B (pinned asset changed?)"
}

function Find-TesseractExe {
    param([string]$Root)
    if (-not (Test-Path $Root)) { return $null }
    $hits = Get-ChildItem -Path $Root -Recurse -Filter "tesseract.exe" -File |
        Where-Object { $_.FullName -notmatch '\$PLUGINSDIR' } |
        Sort-Object { $_.FullName.Length }
    if ($hits) { return $hits[0] }
    return $null
}

# Preferred: extract the NSIS installer with 7-Zip (preinstalled on
# GitHub Windows images; choco fallback if the image ever drops it).
$Stage = Join-Path $Work "extract"
New-Item -ItemType Directory -Force -Path $Stage | Out-Null
$SevenZipPath = $null
$SevenZipCmd = Get-Command 7z -ErrorAction SilentlyContinue
if ($SevenZipCmd) { $SevenZipPath = $SevenZipCmd.Path }
if (-not $SevenZipPath) {
    $Candidate = "C:\Program Files\7-Zip\7z.exe"
    if (Test-Path $Candidate) { $SevenZipPath = $Candidate }
}
if (-not $SevenZipPath) {
    Write-Host "7z not found, installing via choco"
    choco install 7zip -y --no-progress | Out-Host
    $SevenZipPath = "C:\Program Files\7-Zip\7z.exe"
    if (-not (Test-Path $SevenZipPath)) { throw "7z.exe still not found after choco install" }
}
Write-Host "Extracting with $SevenZipPath"
& $SevenZipPath x $Installer "-o$Stage" -y | Out-Host
# 7z exit 1 = warning (common for NSIS payloads); the real test is
# whether tesseract.exe came out, checked below.
if ($LASTEXITCODE -gt 1) { throw "7z extraction failed, exit $LASTEXITCODE" }
$Exe = Find-TesseractExe $Stage

if (-not $Exe) {
    # Fallback: NSIS silent install into a staging dir. /D must be the
    # last argument and unquoted (RUNNER_TEMP has no spaces).
    Write-Host "::warning::7z extraction yielded no tesseract.exe, falling back to silent install"
    $Stage = Join-Path $Work "install"
    New-Item -ItemType Directory -Force -Path $Stage | Out-Null
    $proc = Start-Process -FilePath $Installer -ArgumentList "/S", "/D=$Stage" -Wait -PassThru
    if ($proc.ExitCode -ne 0) { throw "silent install failed, exit $($proc.ExitCode)" }
    $Exe = Find-TesseractExe $Stage
}
if (-not $Exe) { throw "tesseract.exe not found under $Stage after extraction/install" }
Write-Host "found $($Exe.FullName)"

# Copy exe + every DLL beside it (leptonica + image codecs + runtimes).
# Other tools in the installer (training etc.) are deliberately left out.
$OcrDir = Join-Path (Get-Location) "ocr"
New-Item -ItemType Directory -Force -Path $OcrDir | Out-Null
Copy-Item $Exe.FullName (Join-Path $OcrDir "tesseract.exe") -Force
$dlls = Get-ChildItem -Path $Exe.DirectoryName -Filter "*.dll" -File
foreach ($dll in $dlls) {
    Copy-Item $dll.FullName (Join-Path $OcrDir $dll.Name) -Force
}
Write-Host "ocr/: tesseract.exe + $($dlls.Count) DLLs (before prune)"
# Prune to tesseract.exe transitive import closure: installer also
# carries training-tool DLLs (ICU data/pango/cairo, 104 MB total).
python (Join-Path (Get-Location) "tools/ci/pe_deps.py") $OcrDir
if ($LASTEXITCODE -ne 0) { throw "pe_deps.py prune failed" }
Get-ChildItem $OcrDir | ForEach-Object { Write-Host "  $($_.Name) $($_.Length) B" }
if ((Get-Item (Join-Path $OcrDir "tesseract.exe")).Length -eq 0) {
    throw "ocr/tesseract.exe is empty"
}
if ($dlls.Count -eq 0) {
    Write-Host "::warning::no DLLs beside tesseract.exe in installer (static build?); --version smoke will prove it runs"
}
