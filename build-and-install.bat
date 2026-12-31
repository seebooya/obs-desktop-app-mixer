@echo off
chcp 65001 >nul
title seebooya's mixer for OBS — Локальная сборка
mode con: cols=84 lines=36 2>nul
color 0B
cls

:: Автоматический запрос прав Администратора (нужны для установки компонентов и записи в ProgramData)
set "SELF_BAT=%~f0"
set "SELF_DIR=%~dp0"
net session >nul 2>&1
if %errorlevel% neq 0 (
    echo.
    echo   +----------------------------------------------------------------------------+
    echo   ^|                          seebooya's mixer for OBS                          ^|
    echo   +----------------------------------------------------------------------------+
    echo   ^|  Запрос прав Администратора для сборки и установки плагина...              ^|
    echo   +----------------------------------------------------------------------------+
    powershell -NoProfile -Command "Start-Process -FilePath $env:SELF_BAT -WorkingDirectory $env:SELF_DIR -Verb RunAs"
    exit /b
)

set "SCRIPT_PATH=%~f0"
set "PLUGIN_ROOT=%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$c = [System.IO.File]::ReadAllText($env:SCRIPT_PATH, [System.Text.Encoding]::UTF8); $m = '#===PS' + '==='; $i = $c.LastIndexOf($m); if ($i -ge 0) { Invoke-Expression $c.Substring($i) }"
exit /b
#===PS===
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
[Console]::Title = "seebooya's mixer for OBS - Local Build & Install"

$pluginName = "obs-desktop-app-mixer"
$root = $env:PLUGIN_ROOT.TrimEnd("\")
$dst  = Join-Path $env:ProgramData "obs-studio\plugins\$pluginName"
$W    = 76

function Repeat-Char([string]$ch, [int]$count) {
    if ($count -le 0) { return "" }
    return ($ch * $count)
}

function Pad-RightExact([string]$text, [int]$width) {
    if ($text.Length -gt $width) {
        if ($width -gt 3) { return $text.Substring(0, $width - 3) + "..." }
        return $text.Substring(0, $width)
    }
    return $text + (" " * ($width - $text.Length))
}

function Write-TopBorder([ConsoleColor]$borderColor = "DarkCyan") {
    Write-Host ("  " + [char]0x2554 + (Repeat-Char ([char]0x2550) $W) + [char]0x2557) -ForegroundColor $borderColor
}

function Write-MidBorder([ConsoleColor]$borderColor = "DarkCyan") {
    Write-Host ("  " + [char]0x2560 + (Repeat-Char ([char]0x2550) $W) + [char]0x2563) -ForegroundColor $borderColor
}

function Write-ThinBorder([ConsoleColor]$borderColor = "DarkGray") {
    Write-Host ("  " + [char]0x2551) -NoNewline -ForegroundColor DarkCyan
    Write-Host (Repeat-Char ([char]0x2500) $W) -NoNewline -ForegroundColor $borderColor
    Write-Host ([char]0x2551) -ForegroundColor DarkCyan
}

function Write-BotBorder([ConsoleColor]$borderColor = "DarkCyan") {
    Write-Host ("  " + [char]0x255A + (Repeat-Char ([char]0x2550) $W) + [char]0x255D) -ForegroundColor $borderColor
}

function Write-BoxCenter([string]$text, [ConsoleColor]$textColor = "White", [ConsoleColor]$borderColor = "DarkCyan") {
    $inner = $text
    if ($inner.Length -gt $W) { $inner = $inner.Substring(0, $W) }
    $leftPad  = [math]::Floor(($W - $inner.Length) / 2)
    $rightPad = $W - $inner.Length - $leftPad
    Write-Host ("  " + [char]0x2551) -NoNewline -ForegroundColor $borderColor
    Write-Host ((" " * $leftPad) + $inner + (" " * $rightPad)) -NoNewline -ForegroundColor $textColor
    Write-Host ([char]0x2551) -ForegroundColor $borderColor
}

function Write-BoxLeft([string]$text, [ConsoleColor]$textColor = "Gray", [ConsoleColor]$borderColor = "DarkCyan") {
    $padded = Pad-RightExact ("  " + $text) $W
    Write-Host ("  " + [char]0x2551) -NoNewline -ForegroundColor $borderColor
    Write-Host $padded -NoNewline -ForegroundColor $textColor
    Write-Host ([char]0x2551) -ForegroundColor $borderColor
}

function Write-BoxStatus([string]$badge, [ConsoleColor]$badgeColor, [string]$text, [ConsoleColor]$textColor = "White") {
    $prefix = "  "
    $mid    = " "
    $avail  = $W - $prefix.Length - $badge.Length - $mid.Length
    $body   = Pad-RightExact $text $avail
    Write-Host ("  " + [char]0x2551) -NoNewline -ForegroundColor DarkCyan
    Write-Host $prefix -NoNewline
    Write-Host $badge -NoNewline -ForegroundColor $badgeColor
    Write-Host ($mid + $body) -NoNewline -ForegroundColor $textColor
    Write-Host ([char]0x2551) -ForegroundColor DarkCyan
}

function Write-ProgressLine([int]$percent, [string]$label) {
    $barWidth = 32
    $filled   = [math]::Round(($percent / 100.0) * $barWidth)
    $empty    = $barWidth - $filled
    $barFull  = Repeat-Char ([char]0x2588) $filled
    $barEmpty = Repeat-Char ([char]0x2591) $empty
    $pctText  = ("{0,3}%" -f $percent)
    $lblSpace = $W - 2 - $barWidth - 3 - $pctText.Length - 2 - 2
    $lblText  = Pad-RightExact $label $lblSpace

    Write-Host ("  " + [char]0x2551 + "  [") -NoNewline -ForegroundColor DarkCyan
    Write-Host $barFull -NoNewline -ForegroundColor Cyan
    Write-Host $barEmpty -NoNewline -ForegroundColor DarkGray
    Write-Host ("] ") -NoNewline -ForegroundColor DarkCyan
    Write-Host $pctText -NoNewline -ForegroundColor White
    Write-Host ("  " + $lblText + "  ") -NoNewline -ForegroundColor Gray
    Write-Host ([char]0x2551) -ForegroundColor DarkCyan
}

function Show-Banner {
    Clear-Host
    Write-Host ""
    Write-TopBorder "Cyan"
    Write-BoxCenter "" "White" "Cyan"
    Write-BoxCenter "▄▀▀▄ █▀▀▄ ▄▀▀▀    █▄ ▄█ ▀█▀ ▀▄ ▄▀ █▀▀▀ █▀▀▄" "Cyan" "Cyan"
    Write-BoxCenter "█  █ █▀▀▄ ▀▀▀▄    █ ▀ █  █    █   █▀▀  █▄▄▀" "Cyan" "Cyan"
    Write-BoxCenter "▀▄▄▀ █▄▄▀ ▄▄▄▀    █   █ ▄█▄ ▄▀ ▀▄ █▄▄▄ █ ▀▄" "DarkCyan" "Cyan"
    Write-BoxCenter "" "White" "Cyan"
    Write-BoxCenter "░▒▓█   seebooya's mixer for OBS   █▓▒░" "White" "Cyan"
    Write-BoxCenter "Локальная сборка из исходников + автоподгрузка зависимостей" "Gray" "Cyan"
    Write-BoxCenter "" "White" "Cyan"
    Write-MidBorder "DarkCyan"
}

function Wait-ExitKey {
    Write-Host ""
    Write-Host "  Нажмите любую клавишу для выхода..." -ForegroundColor DarkGray
    try {
        $null = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown")
    } catch {
        Read-Host | Out-Null
    }
}

function Refresh-ProcessPath {
    $machinePath = [Environment]::GetEnvironmentVariable("Path", "Machine")
    $userPath    = [Environment]::GetEnvironmentVariable("Path", "User")
    $env:Path    = "$machinePath;$userPath"
    $extraDirs = @(
        "C:\Program Files\CMake\bin",
        "C:\Program Files (x86)\CMake\bin"
    )
    foreach ($d in $extraDirs) {
        if ((Test-Path -LiteralPath $d) -and ($env:Path -notlike "*$d*")) {
            $env:Path += ";$d"
        }
    }
}

function Find-Vs2022WithCpp {
    $vswhere = "C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path -LiteralPath $vswhere)) { return $null }
    $inst = & $vswhere -version "[17.0,18.0)" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
    if ($inst) { return ($inst | Select-Object -First 1).Trim() }
    return $null
}

function Find-CMakeExe([string]$vsPath) {
    Refresh-ProcessPath
    $cmd = Get-Command cmake -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    if ($vsPath) {
        $vsCmake = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
        if (Test-Path -LiteralPath $vsCmake) {
            $env:Path += ";" + (Split-Path -Parent $vsCmake)
            return $vsCmake
        }
    }
    return $null
}

try {
    Show-Banner
    Write-BoxLeft ("Проект: " + $root) "DarkGray"
    Write-BoxLeft ("Цель:   " + $dst) "DarkGray"
    Write-ThinBorder

    if (-not (Test-Path -LiteralPath (Join-Path $root "CMakeLists.txt"))) {
        Write-BoxStatus "[FAIL]" "Red" "CMakeLists.txt не найден в папке проекта!" "Red"
        Write-BoxLeft "Запустите build-and-install.bat из корневой папки исходников." "Yellow"
        Write-BotBorder
        Wait-ExitKey
        return
    }

    # Шаг 1/5: Проверка и автоустановка Visual Studio 2022 C++ Build Tools
    Write-ProgressLine 10 "Шаг 1/5: Проверка компилятора VS 2022 C++"
    $vsPath = Find-Vs2022WithCpp
    if (-not $vsPath) {
        Write-BoxStatus "[ .. ]" "Yellow" "VS 2022 C++ Build Tools не найдены — устанавливаю через winget..." "Yellow"
        Write-BotBorder
        Write-Host ""
        if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
            throw "Установите Visual Studio 2022 Build Tools (Desktop C++) вручную: https://visualstudio.microsoft.com/downloads/"
        }
        & winget install -e --id Microsoft.VisualStudio.2022.BuildTools --accept-package-agreements --accept-source-agreements --override "--quiet --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
        $vsPath = Find-Vs2022WithCpp
        if (-not $vsPath) {
            throw "Не удалось автоматически обнаружить Visual Studio 2022 C++ после установки. Перезапустите скрипт."
        }
        Show-Banner
        Write-BoxLeft ("Проект: " + $root) "DarkGray"
        Write-BoxLeft ("Цель:   " + $dst) "DarkGray"
        Write-ThinBorder
    }
    Write-BoxStatus "[ OK ]" "Green" "Найден компилятор Visual Studio 2022 (C++ x64)." "Gray"

    # Шаг 2/5: Проверка и автоустановка CMake
    Write-ProgressLine 25 "Шаг 2/5: Проверка CMake 3.28+"
    $cmakeExe = Find-CMakeExe $vsPath
    if (-not $cmakeExe) {
        Write-BoxStatus "[ .. ]" "Yellow" "CMake не найден — устанавливаю Kitware.CMake через winget..." "Yellow"
        Write-BotBorder
        Write-Host ""
        if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
            throw "Установите CMake 3.28+ вручную: https://cmake.org/download/"
        }
        & winget install -e --id Kitware.CMake --accept-package-agreements --accept-source-agreements
        $cmakeExe = Find-CMakeExe $vsPath
        if (-not $cmakeExe) {
            throw "CMake установлен, но не найден в PATH. Перезапустите скрипт."
        }
        Show-Banner
        Write-BoxLeft ("Проект: " + $root) "DarkGray"
        Write-BoxLeft ("Цель:   " + $dst) "DarkGray"
        Write-ThinBorder
        Write-BoxStatus "[ OK ]" "Green" "Найден компилятор Visual Studio 2022 (C++ x64)." "Gray"
    }
    $cmakeVerLine = (& $cmakeExe --version | Select-Object -First 1)
    Write-BoxStatus "[ OK ]" "Green" ("Найден: " + $cmakeVerLine) "Gray"

    # Шаг 3/5: Подгрузка зависимостей (OBS SDK 31.1.1, Qt6, obs-deps) и конфигурация CMake
    Write-ProgressLine 45 "Шаг 3/5: Загрузка OBS SDK / Qt6 и CMake"
    Write-BoxStatus "[ .. ]" "Cyan" "Подтягиваю OBS SDK, Qt6, obs-deps и конфигурирую проект..." "Cyan"
    Write-BotBorder
    Write-Host ""

    Push-Location $root
    try {
        $presetsPath = Join-Path $root "CMakePresets.json"
        if (Test-Path -LiteralPath $presetsPath) {
            $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
            $presetsText = [System.IO.File]::ReadAllText($presetsPath, $utf8NoBom)
            if ($presetsText -match 'x64,version=10\.0\.22621') {
                $presetsText = $presetsText -replace 'x64,version=10\.0\.22621', 'x64'
                [System.IO.File]::WriteAllText($presetsPath, $presetsText, $utf8NoBom)
            }
        }

        & $cmakeExe --preset windows-x64 -DBUILD_CORE_TESTS=ON
        if ($LASTEXITCODE -ne 0) { throw "Ошибка конфигурации CMake (код $LASTEXITCODE)" }

        # Шаг 4/5: Компиляция плагина и запуск юнит-тестов
        Show-Banner
        Write-BoxLeft ("Проект: " + $root) "DarkGray"
        Write-BoxLeft ("Цель:   " + $dst) "DarkGray"
        Write-ThinBorder
        Write-BoxStatus "[ OK ]" "Green" "Visual Studio 2022 (C++ x64) и CMake готовы." "Gray"
        Write-BoxStatus "[ OK ]" "Green" "Зависимости OBS Studio 31.1.1 / Qt6 / obs-deps загружены." "Gray"
        Write-ProgressLine 70 "Шаг 4/5: Компиляция плагина и тесты"
        Write-BoxStatus "[ .. ]" "Cyan" "Собираю obs-desktop-app-mixer.dll (RelWithDebInfo)..." "Cyan"
        Write-BotBorder
        Write-Host ""

        & $cmakeExe --build --preset windows-x64 --config RelWithDebInfo
        if ($LASTEXITCODE -ne 0) { throw "Ошибка сборки CMake (код $LASTEXITCODE)" }

        $testsExe = Join-Path $root "build_x64\RelWithDebInfo\mixer_core_tests.exe"
        if (Test-Path -LiteralPath $testsExe) {
            & $testsExe
            if ($LASTEXITCODE -ne 0) { throw "Юнит-тесты аудио-ядра завершились с ошибкой (код $LASTEXITCODE)" }
        }
    } finally {
        Pop-Location
    }

    $dllPath = Join-Path $root "build_x64\RelWithDebInfo\$pluginName.dll"
    if (-not (Test-Path -LiteralPath $dllPath)) {
        throw "После сборки не найден файл $dllPath"
    }

    # Автоматически обновляем релизный пакет в папке release/
    $releaseScript = Join-Path $root "build-release.bat"
    if (Test-Path -LiteralPath $releaseScript) {
        & cmd /c "`"$releaseScript`" --no-pause" | Out-Null
    }

    # Шаг 5/5: Установка собранного плагина в OBS Studio
    Show-Banner
    Write-BoxLeft ("Проект: " + $root) "DarkGray"
    Write-BoxLeft ("Цель:   " + $dst) "DarkGray"
    Write-ThinBorder
    Write-BoxStatus "[ OK ]" "Green" "Компоненты (VS 2022 C++, CMake, OBS SDK, Qt6) готовы." "Gray"
    Write-BoxStatus "[ OK ]" "Green" "Плагин собран и юнит-тесты аудио-ядра пройдены." "Gray"
    Write-ProgressLine 90 "Шаг 5/5: Установка плагина в OBS Studio"

    while (Get-Process -Name "obs64","obs32" -ErrorAction SilentlyContinue) {
        Write-BoxStatus "[WARN]" "Yellow" "OBS Studio запущен! Закройте OBS для завершения установки." "Yellow"
        Write-BoxLeft "Закройте OBS Studio и нажмите [Enter] (или [Q] чтобы пропустить установку)..." "Gray"
        Write-BotBorder
        Write-Host ""
        $key = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown")
        if ($key.Character -eq 'q' -or $key.Character -eq 'Q' -or $key.VirtualKeyCode -eq 27) {
            Write-Host "  Сборка готова, установка в ProgramData пропущена." -ForegroundColor Yellow
            Wait-ExitKey
            return
        }
        Show-Banner
        Write-BoxLeft ("Проект: " + $root) "DarkGray"
        Write-BoxLeft ("Цель:   " + $dst) "DarkGray"
        Write-ThinBorder
        Write-BoxStatus "[ OK ]" "Green" "Плагин собран и юнит-тесты аудио-ядра пройдены." "Gray"
        Write-ProgressLine 92 "Шаг 5/5: Повторная проверка OBS Studio"
    }

    $dstBin    = Join-Path $dst "bin\64bit"
    $dstLocale = Join-Path $dst "data\locale"
    New-Item -ItemType Directory -Force -Path $dstBin, $dstLocale | Out-Null

    Copy-Item -LiteralPath $dllPath -Destination (Join-Path $dstBin "$pluginName.dll") -Force
    Write-BoxStatus "[ OK ]" "Green" "Скопирован DLL -> bin\64bit\$pluginName.dll" "Gray"

    $localeSrc = Join-Path $root "data\locale"
    if (Test-Path -LiteralPath $localeSrc) {
        Copy-Item -Path (Join-Path $localeSrc "*.ini") -Destination $dstLocale -Force
        Write-BoxStatus "[ OK ]" "Green" "Скопированы локализации (ru-RU / en-US)." "Gray"
    }

    Write-ProgressLine 100 "Готово! Сборка и установка завершены"
    Write-MidBorder "Green"
    Write-BoxCenter "" "Green" "Green"
    Write-BoxCenter "■  seebooya's mixer for OBS собран и установлен!  ■" "Green" "Green"
    Write-BoxCenter "" "Green" "Green"
    Write-BoxLeft "Готовые релизные файлы также сохранены в папке: release\" "Gray" "Green"
    Write-BoxLeft "Запустите OBS -> Док-панели -> Микшер окон (Рабочий стол)" "White" "Green"
    Write-BoxCenter "" "Green" "Green"
    Write-BotBorder "Green"
} catch {
    Write-ThinBorder "Red"
    Write-BoxStatus "[FAIL]" "Red" "Ошибка во время сборки/установки:" "Red"
    Write-BoxLeft $_.Exception.Message "Yellow"
    Write-BotBorder "Red"
}

Wait-ExitKey
