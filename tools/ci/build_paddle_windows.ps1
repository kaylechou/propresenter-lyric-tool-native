# Build bundled paddle_ocr.exe for Windows CI: fetch pinned PP-OCRv4
# ONNX models + ONNX Runtime (fetch_paddle_ocr.py, sha256-checked),
# compile tools/ci/paddle_ocr.cpp with MSVC, stage into ocr/paddle/.
# Layout (core resolvePaddleOcr, Windows):
#   ocr/paddle/paddle_ocr.exe + onnxruntime.dll + VC runtime DLLs
#   ocr/paddle/models/{det,rec}.onnx + ppocr_keys_v1.txt
#   ocr/LICENSE-{paddleocr,rapidocr,onnxruntime}.txt
# VC runtime DLLs must sit beside paddle_ocr.exe: the loader does not
# search the app root (parent dir) for a subdir exe, and user machines
# may not have the VC redistributable installed.
$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $false
Set-StrictMode -Version Latest

$Root = (Get-Location).Path
$Work = Join-Path $env:RUNNER_TEMP "paddle-win"
New-Item -ItemType Directory -Force -Path $Work | Out-Null

python (Join-Path $Root "tools/ci/fetch_paddle_ocr.py") `
    --dest (Join-Path $Root "ocr") --work $Work --platform windows
if ($LASTEXITCODE -ne 0) { throw "fetch_paddle_ocr.py failed" }
$OrtRoot = (Get-Content (Join-Path $Work "ort-root.txt") -Raw).Trim()
Write-Host "onnxruntime root: $OrtRoot"

# Locate MSVC via vswhere (preinstalled on GitHub Windows images).
$VsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $VsWhere)) { throw "vswhere.exe not found" }
$VsPath = & $VsWhere -latest -products * `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
    -property installationPath
if (-not $VsPath) { throw "no VS install with VC tools found" }
$VcVars = Join-Path $VsPath "VC\Auxiliary\Build\vcvars64.bat"
Write-Host "vcvars: $VcVars"

$PaddleDir = Join-Path $Root "ocr\paddle"
New-Item -ItemType Directory -Force -Path $PaddleDir | Out-Null
$Exe = Join-Path $PaddleDir "paddle_ocr.exe"
$Src = Join-Path $Root "tools\ci\paddle_ocr.cpp"
# /MT static CRT for our exe; onnxruntime.dll still needs VC runtime
# DLLs (copied below). /utf-8 for the Chinese comments/strings.
# Compile via a temp .bat: vcvars + cl quoting through pwsh -> cmd
# inline strings is fragile with spaces in paths.
$Bat = Join-Path $Work "build_paddle.bat"
@"
@echo off
call "$VcVars" >nul
if errorlevel 1 exit /b 1
cl /nologo /O2 /EHsc /std:c++17 /utf-8 /MT /I"$OrtRoot\include" /I"$Work" "$Src" /link "$OrtRoot\lib\onnxruntime.lib" /OUT:"$Exe"
exit /b %ERRORLEVEL%
"@ | Set-Content -Path $Bat -Encoding ascii
cmd /c "`"$Bat`""
if ($LASTEXITCODE -ne 0) { throw "cl paddle_ocr.cpp failed" }
if (-not (Test-Path $Exe) -or (Get-Item $Exe).Length -eq 0) {
    throw "paddle_ocr.exe missing/empty after compile"
}

Copy-Item (Join-Path $OrtRoot "lib\onnxruntime.dll") $PaddleDir -Force

# VC runtime DLLs from the VS redistributable dir (newest version dir).
$RedistRoot = Join-Path $VsPath "VC\Redist\MSVC"
$CrtDir = Get-ChildItem $RedistRoot -Directory |
    Sort-Object Name -Descending |
    ForEach-Object { Join-Path $_.FullName "x64\Microsoft.VC143.CRT" } |
    Where-Object { Test-Path $_ } |
    Select-Object -First 1
if (-not $CrtDir) {
    $CrtDir = Get-ChildItem $RedistRoot -Recurse -Directory -Filter "Microsoft.VC*.CRT" |
        Where-Object { $_.FullName -match "\\x64\\" } |
        Select-Object -First 1 -ExpandProperty FullName
}
if (-not $CrtDir) { throw "VC redist CRT dir not found under $RedistRoot" }
Write-Host "VC CRT dir: $CrtDir"
foreach ($dll in @("vcruntime140.dll", "vcruntime140_1.dll",
                   "msvcp140.dll", "msvcp140_1.dll")) {
    $srcDll = Join-Path $CrtDir $dll
    if (-not (Test-Path $srcDll)) { throw "missing VC runtime DLL: $srcDll" }
    Copy-Item $srcDll $PaddleDir -Force
    # ocr/ root too: pdftoppm.exe there needs the same runtime and the
    # loader will not look in the app root either.
    Copy-Item $srcDll (Join-Path $Root "ocr") -Force
}

Get-ChildItem $PaddleDir -Recurse -File | ForEach-Object {
    Write-Host "  paddle $($_.FullName.Substring($Root.Length)) $($_.Length) B"
}
& $Exe --version
if ($LASTEXITCODE -ne 0) { throw "paddle_ocr --version failed" }
