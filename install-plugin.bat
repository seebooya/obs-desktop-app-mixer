@echo off
chcp 65001 >nul
title seebooya's mixer for OBS
mode con: cols=84 lines=36 2>nul
color 0B
cls

:: Автоматический запрос прав Администратора (нужны для записи в C:\ProgramData\obs-studio\plugins)
set "SELF_BAT=%~f0"
set "SELF_DIR=%~dp0"
set "USER_INPUT_FILE=%~1"
net session >nul 2>&1
if %errorlevel% neq 0 (
    echo.
    echo   +----------------------------------------------------------------------------+
    echo   ^|                          seebooya's mixer for OBS                          ^|
    echo   +----------------------------------------------------------------------------+
    echo   ^|  Запрос прав Администратора для установки плагина в ProgramData...         ^|
    echo   +----------------------------------------------------------------------------+
    if defined USER_INPUT_FILE (
        powershell -NoProfile -Command "Start-Process -FilePath $env:SELF_BAT -ArgumentList ('\"' + $env:USER_INPUT_FILE + '\"') -WorkingDirectory $env:SELF_DIR -Verb RunAs"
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
$ProgressPreference    = "SilentlyContinue"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
[Console]::Title = "seebooya's mixer for OBS - Auto Installer"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$pluginName  = "obs-desktop-app-mixer"
$repoSlug    = "seebooya/obs-desktop-app-mixer"
$apiLatest   = "https://api.github.com/repos/$repoSlug/releases/latest"
$rawLocale   = "https://raw.githubusercontent.com/$repoSlug/main/data/locale"
$httpHeaders = @{ "User-Agent" = "seebooya-obs-mixer-installer" }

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

function Show-Banner([string]$subtitle = "Автоустановщик плагина с GitHub  |  OBS Studio (Windows x64)") {
    Clear-Host
    Write-Host ""
    Write-TopBorder "Cyan"
    Write-BoxCenter "" "White" "Cyan"
    Write-BoxCenter "▄▀▀▄ █▀▀▄ ▄▀▀▀    █▄ ▄█ ▀█▀ ▀▄ ▄▀ █▀▀▀ █▀▀▄" "Cyan" "Cyan"
    Write-BoxCenter "█  █ █▀▀▄ ▀▀▀▄    █ ▀ █  █    █   █▀▀  █▄▄▀" "Cyan" "Cyan"
    Write-BoxCenter "▀▄▄▀ █▄▄▀ ▄▄▄▀    █   █ ▄█▄ ▄▀ ▀▄ █▄▄▄ █ ▀▄" "DarkCyan" "Cyan"
    Write-BoxCenter "" "White" "Cyan"
    Write-BoxCenter "░▒▓█   seebooya's mixer for OBS   █▓▒░" "White" "Cyan"
    Write-BoxCenter $subtitle "Gray" "Cyan"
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

function Find-LocalDll([string]$baseDir) {
    $candidates = @(
        (Join-Path $baseDir "bin\64bit\$pluginName.dll"),
        (Join-Path $baseDir "build_x64\RelWithDebInfo\$pluginName.dll"),
        (Join-Path $baseDir "build_x64\Release\$pluginName.dll"),
        (Join-Path $baseDir "release\$pluginName.dll"),
        (Join-Path $baseDir "$pluginName.dll")
    )
    foreach ($p in $candidates) {
        if (Test-Path -LiteralPath $p) { return $p }
    }
    return $null
}

function Find-LocalReleaseZip([string]$baseDir) {
    $searchDirs = @($baseDir, (Join-Path $baseDir "release"))
    foreach ($d in $searchDirs) {
        if (-not (Test-Path -LiteralPath $d)) { continue }
        $zips = Get-ChildItem -LiteralPath $d -Filter "*mixer*windows*x64*.zip" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending
        if ($zips) { return $zips[0].FullName }
    }
    return $null
}

function Pick-ExistingFileDialog {
    try {
        Add-Type -AssemblyName System.Windows.Forms | Out-Null
        $dlg = New-Object System.Windows.Forms.OpenFileDialog
        $dlg.Title  = "Выберите obs-desktop-app-mixer.dll или архив релиза (.zip)"
        $dlg.Filter = "Файлы плагина (*.dll;*.zip)|*.dll;*.zip|DLL модуль (*.dll)|*.dll|Архив релиза (*.zip)|*.zip|Все файлы (*.*)|*.*"
        $dlg.InitialDirectory = $root
        if ($dlg.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) {
            return $dlg.FileName
        }
    } catch {
        return $null
    }
    return $null
}

function Download-LatestFromGitHub([string]$workDir) {
    $release = Invoke-RestMethod -Uri $apiLatest -Headers $httpHeaders -TimeoutSec 15 -UseBasicParsing
    $tagName = if ($release.tag_name) { [string]$release.tag_name } else { "latest" }

    $zipAsset = $release.assets | Where-Object { $_.name -like "*windows-x64*.zip" } | Select-Object -First 1
    if (-not $zipAsset) {
        $zipAsset = $release.assets | Where-Object { $_.name -like "*.zip" } | Select-Object -First 1
    }
    if ($zipAsset) {
        $outZip = Join-Path $workDir $zipAsset.name
        Write-BoxStatus "[ .. ]" "Cyan" ("Скачиваю релиз $tagName (" + $zipAsset.name + ")...") "Cyan"
        Invoke-WebRequest -Uri $zipAsset.browser_download_url -OutFile $outZip -Headers $httpHeaders -TimeoutSec 90 -UseBasicParsing
        return @{ File = $outZip; Version = $tagName }
    }

    $dllAsset = $release.assets | Where-Object { $_.name -like "*.dll" } | Select-Object -First 1
    if ($dllAsset) {
        $outDll = Join-Path $workDir $dllAsset.name
        Write-BoxStatus "[ .. ]" "Cyan" ("Скачиваю модуль $tagName (" + $dllAsset.name + ")...") "Cyan"
        Invoke-WebRequest -Uri $dllAsset.browser_download_url -OutFile $outDll -Headers $httpHeaders -TimeoutSec 90 -UseBasicParsing
        return @{ File = $outDll; Version = $tagName }
    }

    throw "В последнем релизе на GitHub не найдены файлы плагина (.zip / .dll)."
}

$tempWorkDir = $null

try {
    Show-Banner
    Write-BoxLeft ("Репозиторий: github.com/" + $repoSlug) "DarkGray"
    Write-BoxLeft ("Цель:        " + $dst) "DarkGray"
    Write-ThinBorder
    Write-ProgressLine 10 "Шаг 1/4: Проверка OBS Studio"

    # Шаг 1: Проверяем, запущен ли OBS Studio
    while (Get-Process -Name "obs64","obs32" -ErrorAction SilentlyContinue) {
        Write-BoxStatus "[WARN]" "Yellow" "OBS Studio сейчас запущен! Закройте OBS перед установкой." "Yellow"
        Write-BoxLeft "Закройте OBS Studio и нажмите [Enter] (или [Q] для отмены)..." "Gray"
        Write-BotBorder
        Write-Host ""
        $key = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown")
        if ($key.Character -eq 'q' -or $key.Character -eq 'Q' -or $key.VirtualKeyCode -eq 27) {
            Write-Host "  Установка отменена пользователем." -ForegroundColor Yellow
            return
        }
        Show-Banner
        Write-BoxLeft ("Репозиторий: github.com/" + $repoSlug) "DarkGray"
        Write-BoxLeft ("Цель:        " + $dst) "DarkGray"
        Write-ThinBorder
        Write-ProgressLine 15 "Шаг 1/4: Повторная проверка OBS Studio"
    }
    Write-BoxStatus "[ OK ]" "Green" "OBS Studio не запущен — можно устанавливать." "Gray"

    # Шаг 2: Определяем источник (drag-and-drop -> локальный файл рядом -> автоскачивание с GitHub)
    Write-ProgressLine 30 "Шаг 2/4: Получение файлов плагина"

    $dllPath         = $null
    $localeSrc       = $null
    $chosen          = $null
    $installedVer    = ""
    $inputFile       = $env:USER_INPUT_FILE
    $tempWorkDir     = Join-Path $env:TEMP ("seebooya-obs-mixer-" + [Guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Force -Path $tempWorkDir | Out-Null

    if ($inputFile -and (Test-Path -LiteralPath $inputFile)) {
        $chosen = $inputFile
        Write-BoxStatus "[INFO]" "Cyan" ("Выбран файл: " + [System.IO.Path]::GetFileName($chosen)) "Gray"
    } else {
        $dllPath = Find-LocalDll $root
        if ($dllPath) {
            Write-BoxStatus "[ OK ]" "Green" "Найден локальный файл плагина рядом со скриптом." "Gray"
        } else {
            $autoZip = Find-LocalReleaseZip $root
            if ($autoZip) {
                $chosen = $autoZip
                Write-BoxStatus "[ OK ]" "Green" ("Найден локальный архив: " + [System.IO.Path]::GetFileName($autoZip)) "Gray"
            } else {
                # Автоматически скачиваем последний релиз с GitHub
                Write-ProgressLine 42 "Шаг 2/4: Загрузка последнего релиза с GitHub"
                try {
                    $dl = Download-LatestFromGitHub $tempWorkDir
                    $chosen       = $dl.File
                    $installedVer = $dl.Version
                    Write-BoxStatus "[ OK ]" "Green" ("Загружен релиз " + $installedVer + " с GitHub.") "Gray"
                } catch {
                    Write-BoxStatus "[WARN]" "Yellow" "Не удалось скачать с GitHub (нет сети или недоступен API)." "Yellow"
                    Write-BoxLeft ("Детали: " + $_.Exception.Message) "DarkGray"
                    Write-BoxLeft "[1] Выбрать локальный файл (.dll или .zip) через проводник" "White"
                    Write-BoxLeft "[2] Ввести путь к файлу вручную" "White"
                    if (Test-Path -LiteralPath (Join-Path $root "build-and-install.bat")) {
                        Write-BoxLeft "[3] Запустить локальную сборку (build-and-install.bat)" "Cyan"
                    }
                    Write-BoxLeft "[Q] Выход" "DarkGray"
                    Write-BotBorder
                    Write-Host ""
                    Write-Host "  Выберите действие: " -NoNewline -ForegroundColor Cyan
                    $ans = $Host.UI.RawUI.ReadKey("IncludeKeyDown")
                    Write-Host ""

                    if ($ans.Character -eq '1') {
                        $chosen = Pick-ExistingFileDialog
                    } elseif ($ans.Character -eq '2') {
                        $rawPath = Read-Host "  Введите путь к .dll или .zip файлу"
                        $chosen = $rawPath.Trim('"').Trim()
                    } elseif ($ans.Character -eq '3' -and (Test-Path -LiteralPath (Join-Path $root "build-and-install.bat"))) {
                        & cmd /c "`"$(Join-Path $root 'build-and-install.bat')`""
                        return
                    } else {
                        return
                    }

                    Show-Banner
                    Write-BoxLeft ("Репозиторий: github.com/" + $repoSlug) "DarkGray"
                    Write-BoxLeft ("Цель:        " + $dst) "DarkGray"
                    Write-ThinBorder
                    Write-BoxStatus "[ OK ]" "Green" "OBS Studio не запущен — можно устанавливать." "Gray"
                    Write-ProgressLine 50 "Шаг 2/4: Проверка выбранного файла"
                }
            }
        }
    }

    if ($chosen) {
        if (-not (Test-Path -LiteralPath $chosen)) {
            throw "Указанный файл не найден: $chosen"
        }
        $ext = [System.IO.Path]::GetExtension($chosen).ToLowerInvariant()
        if ($ext -eq ".zip") {
            Write-ProgressLine 60 "Шаг 3/4: Распаковка архива"
            Write-BoxStatus "[ .. ]" "Cyan" ("Распаковка: " + [System.IO.Path]::GetFileName($chosen)) "Cyan"
            $extractDir = Join-Path $tempWorkDir "extracted"
            Expand-Archive -LiteralPath $chosen -DestinationPath $extractDir -Force
            $foundDll = Get-ChildItem -LiteralPath $extractDir -Filter "$pluginName.dll" -Recurse | Select-Object -First 1
            if (-not $foundDll) {
                $foundDll = Get-ChildItem -LiteralPath $extractDir -Filter "*.dll" -Recurse | Select-Object -First 1
            }
            if (-not $foundDll) {
                throw "В архиве не найден файл $pluginName.dll"
            }
            $dllPath = $foundDll.FullName
            $foundLocale = Get-ChildItem -LiteralPath $extractDir -Filter "*.ini" -Recurse | Select-Object -First 1
            if ($foundLocale) {
                $localeSrc = $foundLocale.DirectoryName
            }
        } elseif ($ext -eq ".dll") {
            $dllPath = $chosen
        } else {
            throw "Неподдерживаемый формат файла ($ext). Нужен .dll или .zip."
        }
    }

    if (-not $dllPath -or -not (Test-Path -LiteralPath $dllPath)) {
        Write-BoxStatus "[FAIL]" "Red" "Файл $pluginName.dll не найден." "Red"
        Write-BotBorder
        Wait-ExitKey
        return
    }

    if (-not $localeSrc) {
        $dllDir = Split-Path -Parent $dllPath
        $localeCandidates = @(
            (Join-Path $root "data\locale"),
            (Join-Path (Split-Path -Parent (Split-Path -Parent $dllDir)) "data\locale"),
            (Join-Path $dllDir "data\locale")
        )
        foreach ($lc in $localeCandidates) {
            if ($lc -and (Test-Path -LiteralPath $lc)) {
                $localeSrc = $lc
                break
            }
        }
    }

    $dllInfo = Get-Item -LiteralPath $dllPath
    $dllSizeKb = [math]::Round($dllInfo.Length / 1KB, 1)
    Write-BoxStatus "[ OK ]" "Green" ("Модуль готов: " + $dllInfo.Name + " ($dllSizeKb КБ)") "Gray"

    # Шаг 3: Копирование DLL и локализации в папку плагинов OBS
    Write-ProgressLine 80 "Шаг 3/4: Установка в OBS Studio"
    $dstBin    = Join-Path $dst "bin\64bit"
    $dstLocale = Join-Path $dst "data\locale"
    New-Item -ItemType Directory -Force -Path $dstBin, $dstLocale | Out-Null

    $dstDll = Join-Path $dstBin "$pluginName.dll"
    Copy-Item -LiteralPath $dllPath -Destination $dstDll -Force
    Write-BoxStatus "[ OK ]" "Green" "Установлен DLL -> bin\64bit\$pluginName.dll" "Gray"

    $localeCount = 0
    if ($localeSrc -and (Test-Path -LiteralPath $localeSrc)) {
        $iniFiles = Get-ChildItem -LiteralPath $localeSrc -Filter "*.ini"
        foreach ($f in $iniFiles) {
            Copy-Item -LiteralPath $f.FullName -Destination $dstLocale -Force
            $localeCount++
        }
        Write-BoxStatus "[ OK ]" "Green" ("Установлены локализации: $localeCount файл(а) (EN / RU)") "Gray"
    } else {
        Write-BoxStatus "[ .. ]" "Cyan" "Загружаю локализации (EN / RU) с GitHub..." "Cyan"
        foreach ($locFile in @("ru-RU.ini", "en-US.ini")) {
            try {
                Invoke-WebRequest -Uri "$rawLocale/$locFile" -OutFile (Join-Path $dstLocale $locFile) -Headers $httpHeaders -TimeoutSec 15 -UseBasicParsing
                $localeCount++
            } catch {
                # Offline fallback
            }
        }
        if ($localeCount -gt 0) {
            Write-BoxStatus "[ OK ]" "Green" ("Загружены локализации с GitHub: $localeCount файл(а) (EN / RU)") "Gray"
        } else {
            Write-BoxStatus "[WARN]" "Yellow" "Файлы локализации (*.ini) не найдены — проверьте подключение к сети." "Yellow"
        }
    }

    # Шаг 4: Итог
    $verLabel = if ($installedVer) { " ($installedVer)" } else { "" }
    Write-ProgressLine 100 "Шаг 4/4: Установка завершена!"
    Write-MidBorder "Green"
    Write-BoxCenter "" "Green" "Green"
    Write-BoxCenter ("■  seebooya's mixer for OBS" + $verLabel + " успешно установлен!  ■") "Green" "Green"
    Write-BoxCenter "" "Green" "Green"
    Write-BoxLeft "Как открыть в OBS Studio:" "White" "Green"
    Write-BoxLeft "  1. Запустите OBS Studio" "Gray" "Green"
    Write-BoxLeft "  2. Откройте: Док-панели -> Микшер окон (Рабочий стол)" "Gray" "Green"
    Write-BoxLeft "  3. Добавьте источник «Рабочий стол (Микшер окон)» в сцену" "Gray" "Green"
    Write-BoxCenter "" "Green" "Green"
    Write-BotBorder "Green"
} catch {
    Write-ThinBorder "Red"
    Write-BoxStatus "[FAIL]" "Red" "Произошла ошибка при установке:" "Red"
    Write-BoxLeft $_.Exception.Message "Yellow"
    Write-BotBorder "Red"
} finally {
    if ($tempWorkDir -and (Test-Path -LiteralPath $tempWorkDir)) {
        Remove-Item -LiteralPath $tempWorkDir -Recurse -Force -ErrorAction SilentlyContinue
    }
}

Wait-ExitKey
