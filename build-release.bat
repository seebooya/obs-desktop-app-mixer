@echo off
chcp 65001 >nul
title seebooya's mixer for OBS — Сборка релиза для GitHub
set "SCRIPT_PATH=%~f0"
set "PLUGIN_ROOT=%~dp0"
set "NO_PAUSE=0"
if /i "%~1"=="--no-pause" set "NO_PAUSE=1"

powershell -NoProfile -ExecutionPolicy Bypass -Command "$c = [System.IO.File]::ReadAllText($env:SCRIPT_PATH, [System.Text.Encoding]::UTF8); $m = '#===PS' + '==='; $i = $c.LastIndexOf($m); if ($i -ge 0) { Invoke-Expression $c.Substring($i) }"
if "%NO_PAUSE%"=="0" (
    echo.
    pause
)
exit /b %errorlevel%
#===PS===
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$root = $env:PLUGIN_ROOT.TrimEnd("\")
$buildSpec   = Get-Content -LiteralPath (Join-Path $root "buildspec.json") -Raw | ConvertFrom-Json
$pluginName  = $buildSpec.name
$displayName = if ($buildSpec.displayName) { $buildSpec.displayName } else { $pluginName }
$version     = $buildSpec.version
$publisher   = if ($buildSpec.author) { $buildSpec.author } else { "seebooya" }
$website     = if ($buildSpec.website) { $buildSpec.website } else { "https://github.com/seebooya/obs-desktop-app-mixer" }

$numParts = @(($version -split '-')[0] -split '\.')
while ($numParts.Count -lt 4) { $numParts += '0' }
$numericVersion = ($numParts[0..3] -join '.')

$dllCandidates = @(
    (Join-Path $root "build_x64\Release\$pluginName.dll"),
    (Join-Path $root "build_x64\RelWithDebInfo\$pluginName.dll")
)
$dllPath = $dllCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (-not $dllPath) {
    throw "Собранный $pluginName.dll не найден! Сначала соберите проект (build-and-install.bat или cmake --build)."
}

$releaseRoot   = Join-Path $root "release"
$bundleName    = "$pluginName-$version-windows-x64"
$stageRoot     = Join-Path $releaseRoot "stage-portable"
$stageApp      = Join-Path $stageRoot $pluginName
$zipPath       = Join-Path $releaseRoot "$bundleName.zip"
$installerBase = "$bundleName-installer"
$installerPath = Join-Path $releaseRoot "$installerBase.exe"
$sumsPath      = Join-Path $releaseRoot "SHA256SUMS.txt"

if (Test-Path -LiteralPath $stageRoot) { Remove-Item -LiteralPath $stageRoot -Recurse -Force }
if (Test-Path -LiteralPath $zipPath)   { Remove-Item -LiteralPath $zipPath -Force }
if (Test-Path -LiteralPath $installerPath) { Remove-Item -LiteralPath $installerPath -Force }

$stageBin    = Join-Path $stageApp "bin\64bit"
$stageLocale = Join-Path $stageApp "data\locale"
New-Item -ItemType Directory -Force -Path $stageBin, $stageLocale | Out-Null

# 1. Stage clean portable plugin files (DLL + locales + LICENSE only — zero .bat scripts)
Copy-Item -LiteralPath $dllPath -Destination (Join-Path $stageBin "$pluginName.dll") -Force
Copy-Item -Path (Join-Path $root "data\locale\*.ini") -Destination $stageLocale -Force
$licensePath = Join-Path $root "LICENSE"
if (Test-Path -LiteralPath $licensePath) {
    Copy-Item -LiteralPath $licensePath -Destination (Join-Path $stageApp "LICENSE") -Force
}

# 2. Pack clean portable ZIP (extracts obs-desktop-app-mixer\ directly into C:\ProgramData\obs-studio\plugins\)
Compress-Archive -Path $stageApp -DestinationPath $zipPath -CompressionLevel Optimal -Force

# 3. Build Inno Setup 6 .exe installer if ISCC.exe is installed locally
$iscc = @(
    (Get-Command iscc -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source),
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "${env:ProgramFiles}\Inno Setup 6\ISCC.exe"
) | Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -First 1

$builtInstaller = $false
$issScript = Join-Path $root "cmake\windows\resources\installer-Windows.iss"
if ($iscc -and (Test-Path -LiteralPath $issScript)) {
    Write-Host "  [*] Compiling Inno Setup installer via $iscc..." -ForegroundColor Cyan
    & $iscc `
        "/DMyAppName=$pluginName" `
        "/DMyAppDisplayName=$displayName" `
        "/DMyAppVersion=$version" `
        "/DMyAppNumericVersion=$numericVersion" `
        "/DMyAppPublisher=$publisher" `
        "/DMyAppURL=$website" `
        "/DSourceDir=$stageApp" `
        "/DLicensePath=$licensePath" `
        "/DOutputDir=$releaseRoot" `
        "/DOutputBaseFilename=$installerBase" `
        $issScript
    if ($LASTEXITCODE -eq 0 -and (Test-Path -LiteralPath $installerPath)) {
        $builtInstaller = $true
    }
}

Remove-Item -LiteralPath $stageRoot -Recurse -Force -ErrorAction SilentlyContinue

# 4. Write SHA256SUMS.txt
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
$sumLines  = [System.Collections.Generic.List[string]]::new()
$zipHash   = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
$sumLines.Add("$zipHash  $bundleName.zip")
if ($builtInstaller) {
    $exeHash = (Get-FileHash -LiteralPath $installerPath -Algorithm SHA256).Hash.ToLowerInvariant()
    $sumLines.Add("$exeHash  $installerBase.exe")
}
[IO.File]::WriteAllText($sumsPath, (($sumLines -join "`r`n") + "`r`n"), $utf8NoBom)

Write-Host ""
Write-Host "  [OK] Portable ZIP:      $zipPath" -ForegroundColor Green
Write-Host "       SHA-256:           $zipHash" -ForegroundColor Cyan
if ($builtInstaller) {
    Write-Host "  [OK] Inno Setup EXE:    $installerPath" -ForegroundColor Green
    Write-Host "       SHA-256:           $exeHash" -ForegroundColor Cyan
} else {
    Write-Host "  [INFO] Inno Setup 6 (ISCC.exe) not found locally — .exe installer is built automatically in GitHub Actions." -ForegroundColor Yellow
}
Write-Host "  [OK] Checksums:         $sumsPath" -ForegroundColor Green
