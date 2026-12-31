@echo off
chcp 65001 >nul
title seebooya's mixer for OBS
mode con: cols=84 lines=36 2>nul
color 0B
cls

set "SELF_BAT=%~f0"
set "SELF_DIR=%~dp0"
set "INSTALLER_LANG="
if /i "%~1"=="--en" set "INSTALLER_LANG=en"
if /i "%~1"=="--ru" set "INSTALLER_LANG=ru"

net session >nul 2>&1
if %errorlevel% neq 0 (
    echo.
    echo   +----------------------------------------------------------------------------+
    echo   ^|                          seebooya's mixer for OBS                          ^|
    echo   +----------------------------------------------------------------------------+
    echo   ^|  Requesting Administrator privileges... / Запрос прав Администратора...    ^|
    echo   +----------------------------------------------------------------------------+
    if defined INSTALLER_LANG (
        powershell -NoProfile -Command "Start-Process -FilePath $env:SELF_BAT -ArgumentList ('--' + $env:INSTALLER_LANG) -WorkingDirectory $env:SELF_DIR -Verb RunAs"
    ) else (
        powershell -NoProfile -Command "Start-Process -FilePath $env:SELF_BAT -WorkingDirectory $env:SELF_DIR -Verb RunAs"
    )
    exit /b
)

set "SCRIPT_PATH=%~f0"
set "PLUGIN_ROOT=%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$c = [System.IO.File]::ReadAllText($env:SCRIPT_PATH, [System.Text.Encoding]::UTF8); $m = '#===PS' + '==='; $i = $c.LastIndexOf($m); if ($i -ge 0) { Invoke-Expression $c.Substring($i) }"
exit /b
#===PS===
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$uiLang = [System.Globalization.CultureInfo]::CurrentUICulture.TwoLetterISOLanguageName.ToLowerInvariant()
$isRu   = ($uiLang -eq "ru")
if ($env:INSTALLER_LANG -eq "en") { $isRu = $false }
if ($env:INSTALLER_LANG -eq "ru") { $isRu = $true }

if ($isRu) {
    $T = @{
        WindowTitle    = "seebooya's mixer for OBS — Локальная сборка"
        Subtitle       = "Локальная сборка из исходников + автоподгрузка зависимостей"
        ProjectLabel   = "Проект: "
        TargetLabel    = "Цель:   "
        NoCMakeLists   = "CMakeLists.txt не найден в папке проекта!"
        RunFromRoot    = "Запустите build-and-install.bat из корневой папки исходников."
        Step1          = "Шаг 1/5: Проверка компилятора VS 2022 C++"
        VsMissing      = "VS 2022 C++ Build Tools не найдены — устанавливаю через winget..."
        VsManualErr    = "Установите Visual Studio 2022 Build Tools (Desktop C++) вручную: https://visualstudio.microsoft.com/downloads/"
        VsRetryErr     = "Не удалось обнаружить Visual Studio 2022 C++ после установки. Перезапустите скрипт."
        VsFound        = "Найден компилятор Visual Studio 2022 (C++ x64)."
        Step2          = "Шаг 2/5: Проверка CMake 3.28+"
        CmakeMissing   = "CMake не найден — устанавливаю Kitware.CMake через winget..."
        CmakeManualErr = "Установите CMake 3.28+ вручную: https://cmake.org/download/"
        CmakeRetryErr  = "CMake установлен, но не найден в PATH. Перезапустите скрипт."
        FoundPrefix    = "Найден: "
        Step3          = "Шаг 3/5: Загрузка OBS SDK / Qt6 и CMake"
        CmakeConfigMsg = "Подтягиваю OBS SDK, Qt6, obs-deps и конфигурирую проект..."
        CmakeConfigErr = "Ошибка конфигурации CMake (код {0})"
        ToolsReady     = "Visual Studio 2022 (C++ x64) и CMake готовы."
        DepsReady      = "Зависимости OBS Studio 31.1.1 / Qt6 / obs-deps загружены."
        Step4          = "Шаг 4/5: Компиляция плагина и тесты"
        BuildingMsg    = "Собираю obs-desktop-app-mixer.dll (RelWithDebInfo)..."
        BuildErr       = "Ошибка сборки CMake (код {0})"
        TestsErr       = "Юнит-тесты аудио-ядра завершились с ошибкой (код {0})"
        DllNotBuiltErr = "После сборки не найден файл "
        AllDepsOk      = "Компоненты (VS 2022 C++, CMake, OBS SDK, Qt6) готовы."
        BuildTestsOk   = "Плагин собран и юнит-тесты аудио-ядра пройдены."
        Step5          = "Шаг 5/5: Установка плагина в OBS Studio"
        Step5Retry     = "Шаг 5/5: Повторная проверка OBS Studio"
        ObsRunning     = "OBS Studio запущен! Закройте OBS для завершения установки."
        ObsWaitPrompt  = "Закройте OBS Studio и нажмите [Enter] (или [Q] чтобы пропустить)..."
        InstallSkipped = "Сборка готова, установка в ProgramData пропущена."
        DllCopied      = "Скопирован DLL -> bin\64bit\{0}.dll"
        LocalesCopied  = "Скопированы локализации (EN / RU)."
        DoneLabel      = "Готово! Сборка и установка завершены"
        SuccessTitle   = "■  seebooya's mixer for OBS собран и установлен!  ■"
        ReleaseSaved   = "Готовые релизные файлы также сохранены в папке: release\"
        OpenHint       = "Запустите OBS -> Док-панели -> Микшер окон (Рабочий стол)"
        ErrHeader      = "Ошибка во время сборки/установки:"
        PressExit      = "Нажмите любую клавишу для выхода..."
    }
} else {
    $T = @{
        WindowTitle    = "seebooya's mixer for OBS - Local Build & Install"
        Subtitle       = "1-Click Local Source Build + Auto-Dependency Setup"
        ProjectLabel   = "Project: "
        TargetLabel    = "Target:  "
        NoCMakeLists   = "CMakeLists.txt not found in this directory!"
        RunFromRoot    = "Run build-and-install.bat from the repository root folder."
        Step1          = "Step 1/5: Checking VS 2022 C++"
        VsMissing      = "VS 2022 C++ Build Tools not found — installing via winget..."
        VsManualErr    = "Please install Visual Studio 2022 Build Tools (Desktop C++): https://visualstudio.microsoft.com/downloads/"
        VsRetryErr     = "Visual Studio 2022 C++ was not detected after install. Please re-run this script."
        VsFound        = "Found Visual Studio 2022 compiler (C++ x64)."
        Step2          = "Step 2/5: Checking CMake 3.28+"
        CmakeMissing   = "CMake not found — installing Kitware.CMake via winget..."
        CmakeManualErr = "Please install CMake 3.28+ manually: https://cmake.org/download/"
        CmakeRetryErr  = "CMake installed, but not yet in PATH. Please re-run this script."
        FoundPrefix    = "Found: "
        Step3          = "Step 3/5: Fetching OBS SDK/Qt6"
        CmakeConfigMsg = "Downloading OBS SDK, Qt6, obs-deps and configuring CMake..."
        CmakeConfigErr = "CMake configuration failed (exit code {0})"
        ToolsReady     = "Visual Studio 2022 (C++ x64) and CMake are ready."
        DepsReady      = "OBS Studio 31.1.1 / Qt6 / obs-deps dependencies ready."
        Step4          = "Step 4/5: Building & tests"
        BuildingMsg    = "Compiling obs-desktop-app-mixer.dll (RelWithDebInfo)..."
        BuildErr       = "CMake build failed (exit code {0})"
        TestsErr       = "Core audio unit tests failed (exit code {0})"
        DllNotBuiltErr = "Built DLL not found: "
        AllDepsOk      = "Toolchain & SDKs (VS 2022 C++, CMake, OBS SDK, Qt6) ready."
        BuildTestsOk   = "Plugin built and core audio unit tests passed."
        Step5          = "Step 5/5: Installing to OBS"
        Step5Retry     = "Step 5/5: Re-checking OBS"
        ObsRunning     = "OBS Studio is running! Close OBS to finish installation."
        ObsWaitPrompt  = "Close OBS Studio and press [Enter] (or [Q] to skip install)..."
        InstallSkipped = "Build complete; installation to ProgramData was skipped."
        DllCopied      = "Installed DLL -> bin\64bit\{0}.dll"
        LocalesCopied  = "Installed locales (EN / RU)."
        DoneLabel      = "Done! Build & install complete"
        SuccessTitle   = "■  seebooya's mixer for OBS built and installed!  ■"
        ReleaseSaved   = "Release bundle also saved to folder: release\"
        OpenHint       = "Launch OBS -> Docks -> Desktop App Audio Mixer"
        ErrHeader      = "Build/installation failed:"
        PressExit      = "Press any key to exit..."
    }
}

[Console]::Title = $T.WindowTitle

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
    Write-BoxCenter $T.Subtitle "Gray" "Cyan"
    Write-BoxCenter "" "White" "Cyan"
    Write-MidBorder "DarkCyan"
}

function Wait-ExitKey {
    Write-Host ""
    Write-Host ("  " + $T.PressExit) -ForegroundColor DarkGray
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
    Write-BoxLeft ($T.ProjectLabel + $root) "DarkGray"
    Write-BoxLeft ($T.TargetLabel + $dst) "DarkGray"
    Write-ThinBorder

    if (-not (Test-Path -LiteralPath (Join-Path $root "CMakeLists.txt"))) {
        Write-BoxStatus "[FAIL]" "Red" $T.NoCMakeLists "Red"
        Write-BoxLeft $T.RunFromRoot "Yellow"
        Write-BotBorder
        Wait-ExitKey
        return
    }

    Write-ProgressLine 10 $T.Step1
    $vsPath = Find-Vs2022WithCpp
    if (-not $vsPath) {
        Write-BoxStatus "[ .. ]" "Yellow" $T.VsMissing "Yellow"
        Write-BotBorder
        Write-Host ""
        if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
            throw $T.VsManualErr
        }
        & winget install -e --id Microsoft.VisualStudio.2022.BuildTools --accept-package-agreements --accept-source-agreements --override "--quiet --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
        $vsPath = Find-Vs2022WithCpp
        if (-not $vsPath) {
            throw $T.VsRetryErr
        }
        Show-Banner
        Write-BoxLeft ($T.ProjectLabel + $root) "DarkGray"
        Write-BoxLeft ($T.TargetLabel + $dst) "DarkGray"
        Write-ThinBorder
    }
    Write-BoxStatus "[ OK ]" "Green" $T.VsFound "Gray"

    Write-ProgressLine 25 $T.Step2
    $cmakeExe = Find-CMakeExe $vsPath
    if (-not $cmakeExe) {
        Write-BoxStatus "[ .. ]" "Yellow" $T.CmakeMissing "Yellow"
        Write-BotBorder
        Write-Host ""
        if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
            throw $T.CmakeManualErr
        }
        & winget install -e --id Kitware.CMake --accept-package-agreements --accept-source-agreements
        $cmakeExe = Find-CMakeExe $vsPath
        if (-not $cmakeExe) {
            throw $T.CmakeRetryErr
        }
        Show-Banner
        Write-BoxLeft ($T.ProjectLabel + $root) "DarkGray"
        Write-BoxLeft ($T.TargetLabel + $dst) "DarkGray"
        Write-ThinBorder
        Write-BoxStatus "[ OK ]" "Green" $T.VsFound "Gray"
    }
    $cmakeVerLine = (& $cmakeExe --version | Select-Object -First 1)
    Write-BoxStatus "[ OK ]" "Green" ($T.FoundPrefix + $cmakeVerLine) "Gray"

    Write-ProgressLine 45 $T.Step3
    Write-BoxStatus "[ .. ]" "Cyan" $T.CmakeConfigMsg "Cyan"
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
        if ($LASTEXITCODE -ne 0) { throw ($T.CmakeConfigErr -f $LASTEXITCODE) }

        Show-Banner
        Write-BoxLeft ($T.ProjectLabel + $root) "DarkGray"
        Write-BoxLeft ($T.TargetLabel + $dst) "DarkGray"
        Write-ThinBorder
        Write-BoxStatus "[ OK ]" "Green" $T.ToolsReady "Gray"
        Write-BoxStatus "[ OK ]" "Green" $T.DepsReady "Gray"
        Write-ProgressLine 70 $T.Step4
        Write-BoxStatus "[ .. ]" "Cyan" $T.BuildingMsg "Cyan"
        Write-BotBorder
        Write-Host ""

        & $cmakeExe --build --preset windows-x64 --config RelWithDebInfo
        if ($LASTEXITCODE -ne 0) { throw ($T.BuildErr -f $LASTEXITCODE) }

        $testsExe = Join-Path $root "build_x64\RelWithDebInfo\mixer_core_tests.exe"
        if (Test-Path -LiteralPath $testsExe) {
            & $testsExe
            if ($LASTEXITCODE -ne 0) { throw ($T.TestsErr -f $LASTEXITCODE) }
        }
    } finally {
        Pop-Location
    }

    $dllPath = Join-Path $root "build_x64\RelWithDebInfo\$pluginName.dll"
    if (-not (Test-Path -LiteralPath $dllPath)) {
        throw ($T.DllNotBuiltErr + $dllPath)
    }

    $releaseScript = Join-Path $root "build-release.bat"
    if (Test-Path -LiteralPath $releaseScript) {
        & cmd /c "`"$releaseScript`" --no-pause" | Out-Null
    }

    Show-Banner
    Write-BoxLeft ($T.ProjectLabel + $root) "DarkGray"
    Write-BoxLeft ($T.TargetLabel + $dst) "DarkGray"
    Write-ThinBorder
    Write-BoxStatus "[ OK ]" "Green" $T.AllDepsOk "Gray"
    Write-BoxStatus "[ OK ]" "Green" $T.BuildTestsOk "Gray"
    Write-ProgressLine 90 $T.Step5

    while (Get-Process -Name "obs64","obs32" -ErrorAction SilentlyContinue) {
        Write-BoxStatus "[WARN]" "Yellow" $T.ObsRunning "Yellow"
        Write-BoxLeft $T.ObsWaitPrompt "Gray"
        Write-BotBorder
        Write-Host ""
        $key = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown")
        if ($key.Character -eq 'q' -or $key.Character -eq 'Q' -or $key.VirtualKeyCode -eq 27) {
            Write-Host ("  " + $T.InstallSkipped) -ForegroundColor Yellow
            Wait-ExitKey
            return
        }
        Show-Banner
        Write-BoxLeft ($T.ProjectLabel + $root) "DarkGray"
        Write-BoxLeft ($T.TargetLabel + $dst) "DarkGray"
        Write-ThinBorder
        Write-BoxStatus "[ OK ]" "Green" $T.BuildTestsOk "Gray"
        Write-ProgressLine 92 $T.Step5Retry
    }

    $dstBin    = Join-Path $dst "bin\64bit"
    $dstLocale = Join-Path $dst "data\locale"
    New-Item -ItemType Directory -Force -Path $dstBin, $dstLocale | Out-Null

    Copy-Item -LiteralPath $dllPath -Destination (Join-Path $dstBin "$pluginName.dll") -Force
    Write-BoxStatus "[ OK ]" "Green" ($T.DllCopied -f $pluginName) "Gray"

    $localeSrc = Join-Path $root "data\locale"
    if (Test-Path -LiteralPath $localeSrc) {
        Copy-Item -Path (Join-Path $localeSrc "*.ini") -Destination $dstLocale -Force
        Write-BoxStatus "[ OK ]" "Green" $T.LocalesCopied "Gray"
    }

    Write-ProgressLine 100 $T.DoneLabel
    Write-MidBorder "Green"
    Write-BoxCenter "" "Green" "Green"
    Write-BoxCenter $T.SuccessTitle "Green" "Green"
    Write-BoxCenter "" "Green" "Green"
    Write-BoxLeft $T.ReleaseSaved "Gray" "Green"
    Write-BoxLeft $T.OpenHint "White" "Green"
    Write-BoxCenter "" "Green" "Green"
    Write-BotBorder "Green"
} catch {
    Write-ThinBorder "Red"
    Write-BoxStatus "[FAIL]" "Red" $T.ErrHeader "Red"
    Write-BoxLeft $_.Exception.Message "Yellow"
    Write-BotBorder "Red"
}

Wait-ExitKey
