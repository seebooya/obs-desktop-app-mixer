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
$buildSpec = Get-Content -LiteralPath (Join-Path $root "buildspec.json") -Raw | ConvertFrom-Json
$pluginName = $buildSpec.name
$version    = $buildSpec.version

$dllCandidates = @(
    (Join-Path $root "build_x64\RelWithDebInfo\$pluginName.dll"),
    (Join-Path $root "build_x64\Release\$pluginName.dll")
)
$dllPath = $dllCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (-not $dllPath) {
    throw "Собранный $pluginName.dll не найден! Сначала соберите проект (build-and-install.bat или cmake --build)."
}

$releaseRoot = Join-Path $root "release"
$bundleName  = "seebooya-obs-mixer-v$version-windows-x64"
$stageDir    = Join-Path $releaseRoot $bundleName
$zipPath     = Join-Path $releaseRoot "$bundleName.zip"
$shaPath     = "$zipPath.sha256"

if (Test-Path -LiteralPath $stageDir) {
    Remove-Item -LiteralPath $stageDir -Recurse -Force
}
if (Test-Path -LiteralPath $zipPath) {
    Remove-Item -LiteralPath $zipPath -Force
}

$stageBin    = Join-Path $stageDir "bin\64bit"
$stageLocale = Join-Path $stageDir "data\locale"
New-Item -ItemType Directory -Force -Path $stageBin, $stageLocale | Out-Null

# 1. Копируем DLL, локализации и автоустановщики в релизную папку
Copy-Item -LiteralPath $dllPath -Destination (Join-Path $stageBin "$pluginName.dll") -Force
Copy-Item -Path (Join-Path $root "data\locale\*.ini") -Destination $stageLocale -Force
Copy-Item -LiteralPath (Join-Path $root "install-plugin.bat") -Destination (Join-Path $stageDir "install-plugin.bat") -Force
if (Test-Path -LiteralPath (Join-Path $root "uninstall-plugin.bat")) {
    Copy-Item -LiteralPath (Join-Path $root "uninstall-plugin.bat") -Destination (Join-Path $stageDir "uninstall-plugin.bat") -Force
}
if (Test-Path -LiteralPath (Join-Path $root "LICENSE")) {
    Copy-Item -LiteralPath (Join-Path $root "LICENSE") -Destination (Join-Path $stageDir "LICENSE") -Force
}

# 2. Генерируем краткую инструкцию README.txt внутри релизного архива
$quickReadme = @"
========================================================================
  seebooya's mixer for OBS (v$version) — Windows 10/11 x64
========================================================================

БЫСТРАЯ УСТАНОВКА (1 КЛИК):
  1. Закройте OBS Studio.
  2. Распакуйте весь архив в любую папку.
  3. Запустите install-plugin.bat и подтвердите права Администратора.
  4. Откройте OBS Studio. В док-панели «Источники» нажмите «+» и выберите
     «Рабочий стол (Микшер окон)» (обязательно! без него звук окон не попадёт в стрим).
  5. Откройте Док-панели -> Микшер окон (Рабочий стол).

УДАЛЕНИЕ:
  Закройте OBS Studio и запустите uninstall-plugin.bat.

QUICK INSTALL (ENGLISH):
  1. Close OBS Studio.
  2. Extract the entire archive to any folder.
  3. Run install-plugin.bat (confirm Administrator prompt).
  4. Open OBS Studio. In the "Sources" dock, click "+" and select
     "Desktop Audio (App Mixer)" (required! otherwise window audio won't reach your stream).
  5. Open Docks -> Desktop App Audio Mixer.
========================================================================
"@
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText((Join-Path $stageDir "README.txt"), $quickReadme, $utf8NoBom)

# 3. Упаковываем готовый ZIP для GitHub Releases
Compress-Archive -Path (Join-Path $stageDir "*") -DestinationPath $zipPath -CompressionLevel Optimal -Force

# 4. Также сохраняем отдельный DLL и автоустановщик рядом в release/
Copy-Item -LiteralPath $dllPath -Destination (Join-Path $releaseRoot "$pluginName.dll") -Force
Copy-Item -LiteralPath (Join-Path $root "install-plugin.bat") -Destination (Join-Path $releaseRoot "install-plugin.bat") -Force

# 5. Считаем SHA-256 контрольную сумму для GitHub Release Notes
$hash = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
[System.IO.File]::WriteAllText($shaPath, "$hash  $bundleName.zip`r`n", $utf8NoBom)

Write-Host ""
Write-Host "  [OK] Релизный архив с автоустановщиком: $zipPath" -ForegroundColor Green
Write-Host "  [OK] Отдельный DLL:                     $releaseRoot\$pluginName.dll" -ForegroundColor Green
Write-Host "  [OK] Автоустановщик для DLL:            $releaseRoot\install-plugin.bat" -ForegroundColor Green
Write-Host "  [OK] SHA-256:                           $hash" -ForegroundColor Cyan
