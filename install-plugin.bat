@echo off
chcp 65001 >nul
title seebooya's mixer for OBS
mode con: cols=84 lines=36 2>nul
color 0B
cls

set "SELF_BAT=%~f0"
set "SELF_DIR=%~dp0"
set "USER_INPUT_FILE="
set "INSTALLER_LANG="

:parse_args
if "%~1"=="" goto after_args
if /i "%~1"=="--en" ( set "INSTALLER_LANG=en" & shift & goto parse_args )
if /i "%~1"=="--ru" ( set "INSTALLER_LANG=ru" & shift & goto parse_args )
if not defined USER_INPUT_FILE set "USER_INPUT_FILE=%~1"
shift
goto parse_args
:after_args

net session >nul 2>&1
if %errorlevel% neq 0 (
    echo.
    echo   +----------------------------------------------------------------------------+
    echo   ^|                          seebooya's mixer for OBS                          ^|
    echo   +----------------------------------------------------------------------------+
    echo   ^|  Requesting Administrator privileges... / Запрос прав Администратора...    ^|
    echo   +----------------------------------------------------------------------------+
    set "ELEV_ARGS="
    if defined INSTALLER_LANG set "ELEV_ARGS=--%INSTALLER_LANG%"
    if defined USER_INPUT_FILE (
        if defined ELEV_ARGS (
            set "ELEV_ARGS=%ELEV_ARGS% \"%USER_INPUT_FILE%\""
        ) else (
            set "ELEV_ARGS=\"%USER_INPUT_FILE%\""
        )
    )
    if defined ELEV_ARGS (
        powershell -NoProfile -Command "Start-Process -FilePath $env:SELF_BAT -ArgumentList $env:ELEV_ARGS -WorkingDirectory $env:SELF_DIR -Verb RunAs"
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
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$uiLang = [System.Globalization.CultureInfo]::CurrentUICulture.TwoLetterISOLanguageName.ToLowerInvariant()
$isRu   = ($uiLang -eq "ru")
if ($env:INSTALLER_LANG -eq "en") { $isRu = $false }
if ($env:INSTALLER_LANG -eq "ru") { $isRu = $true }

if ($isRu) {
    $T = @{
        WindowTitle   = "seebooya's mixer for OBS — Автоустановщик"
        Subtitle      = "Автоустановщик плагина с GitHub  |  OBS Studio (Windows x64)"
        RepoLabel     = "Репозиторий: "
        TargetLabel   = "Цель:        "
        Step1         = "Шаг 1/4: Проверка OBS Studio"
        Step1Retry    = "Шаг 1/4: Повторная проверка OBS Studio"
        ObsRunning    = "OBS Studio сейчас запущен! Закройте OBS перед установкой."
        ObsWaitPrompt = "Закройте OBS Studio и нажмите [Enter] (или [Q] для отмены)..."
        Cancelled     = "Установка отменена пользователем."
        ObsClosedOk   = "OBS Studio не запущен — можно устанавливать."
        Step2         = "Шаг 2/4: Получение файлов плагина"
        Step2GitHub   = "Шаг 2/4: Загрузка последнего релиза с GitHub"
        Step2Check    = "Шаг 2/4: Проверка выбранного файла"
        SelectedFile  = "Выбран файл: "
        LocalDllOk    = "Найден локальный файл плагина рядом со скриптом."
        LocalZipOk    = "Найден локальный архив: "
        Downloading   = "Скачиваю релиз {0} ({1})..."
        DownloadDll   = "Скачиваю модуль {0} ({1})..."
        DownloadedOk  = "Загружен релиз {0} с GitHub."
        NoAssetsErr   = "В последнем релизе на GitHub не найдены файлы плагина (.zip / .dll)."
        GhFailWarn    = "Не удалось скачать с GitHub (нет сети или недоступен API)."
        Details       = "Детали: "
        Opt1          = "[1] Выбрать локальный файл (.dll или .zip) через проводник"
        Opt2          = "[2] Ввести путь к файлу вручную"
        Opt3          = "[3] Запустить локальную сборку (build-and-install.bat)"
        OptQ          = "[Q] Выход"
        ChoosePrompt  = "Выберите действие: "
        PathPrompt    = "Введите путь к .dll или .zip файлу"
        FileDialog    = "Выберите obs-desktop-app-mixer.dll или архив релиза (.zip)"
        FileFilter    = "Файлы плагина (*.dll;*.zip)|*.dll;*.zip|DLL модуль (*.dll)|*.dll|Архив релиза (*.zip)|*.zip|Все файлы (*.*)|*.*"
        FileNotFound  = "Указанный файл не найден: "
        Step3Extract  = "Шаг 3/4: Распаковка архива"
        Extracting    = "Распаковка: "
        ZipNoDllErr   = "В архиве не найден файл "
        BadExtErr     = "Неподдерживаемый формат файла ({0}). Нужен .dll или .zip."
        DllMissing    = "Файл {0}.dll не найден."
        ModuleReady   = "Модуль готов: {0} ({1} КБ)"
        Step3Install  = "Шаг 3/4: Установка в OBS Studio"
        DllCopied     = "Установлен DLL -> bin\64bit\{0}.dll"
        LocalesOk     = "Установлены локализации: {0} файл(а) (EN / RU)"
        FetchingLoc   = "Загружаю локализации (EN / RU) с GitHub..."
        FetchedLocOk  = "Загружены локализации с GitHub: {0} файл(а) (EN / RU)"
        NoLocalesWarn = "Файлы локализации (*.ini) не найдены — проверьте подключение к сети."
        Step4Done     = "Шаг 4/4: Установка завершена!"
        SuccessTitle  = "■  seebooya's mixer for OBS{0} успешно установлен!  ■"
        HowToTitle    = "Как открыть в OBS Studio:"
        HowTo1        = "  1. Запустите OBS Studio"
        HowTo2        = "  2. Откройте: Док-панели -> Микшер окон (Рабочий стол)"
        HowTo3        = "  3. Добавьте источник «Рабочий стол (Микшер окон)» в сцену"
        ErrHeader     = "Произошла ошибка при установке:"
        PressExit     = "Нажмите любую клавишу для выхода..."
    }
} else {
    $T = @{
        WindowTitle   = "seebooya's mixer for OBS - Auto Installer"
        Subtitle      = "1-Click GitHub Auto-Installer  |  OBS Studio (Windows x64)"
        RepoLabel     = "Repository:  "
        TargetLabel   = "Install to:  "
        Step1         = "Step 1/4: Checking OBS Studio"
        Step1Retry    = "Step 1/4: Re-checking OBS Studio"
        ObsRunning    = "OBS Studio is currently running! Please close OBS first."
        ObsWaitPrompt = "Close OBS Studio and press [Enter] (or [Q] to cancel)..."
        Cancelled     = "Installation cancelled by user."
        ObsClosedOk   = "OBS Studio is closed — ready to install."
        Step2         = "Step 2/4: Locating files"
        Step2GitHub   = "Step 2/4: Fetching from GitHub"
        Step2Check    = "Step 2/4: Checking file"
        SelectedFile  = "Selected file: "
        LocalDllOk    = "Found local plugin DLL next to installer."
        LocalZipOk    = "Found local archive: "
        Downloading   = "Downloading release {0} ({1})..."
        DownloadDll   = "Downloading module {0} ({1})..."
        DownloadedOk  = "Downloaded release {0} from GitHub."
        NoAssetsErr   = "No plugin assets (.zip / .dll) found in the latest GitHub release."
        GhFailWarn    = "Could not download from GitHub (offline or API unavailable)."
        Details       = "Details: "
        Opt1          = "[1] Browse for a local file (.dll or .zip)"
        Opt2          = "[2] Enter file path manually"
        Opt3          = "[3] Run local build from source (build-and-install.bat)"
        OptQ          = "[Q] Exit"
        ChoosePrompt  = "Select an option: "
        PathPrompt    = "Enter path to .dll or .zip file"
        FileDialog    = "Select obs-desktop-app-mixer.dll or release archive (.zip)"
        FileFilter    = "Plugin files (*.dll;*.zip)|*.dll;*.zip|DLL module (*.dll)|*.dll|Release archive (*.zip)|*.zip|All files (*.*)|*.*"
        FileNotFound  = "File not found: "
        Step3Extract  = "Step 3/4: Extracting archive"
        Extracting    = "Extracting: "
        ZipNoDllErr   = "Archive does not contain "
        BadExtErr     = "Unsupported file type ({0}). Expected .dll or .zip."
        DllMissing    = "File {0}.dll was not found."
        ModuleReady   = "Module ready: {0} ({1} KB)"
        Step3Install  = "Step 3/4: Installing to OBS"
        DllCopied     = "Installed DLL -> bin\64bit\{0}.dll"
        LocalesOk     = "Installed locales: {0} file(s) (EN / RU)"
        FetchingLoc   = "Downloading locales (EN / RU) from GitHub..."
        FetchedLocOk  = "Downloaded locales from GitHub: {0} file(s) (EN / RU)"
        NoLocalesWarn = "Locale files (*.ini) not found — check internet connection."
        Step4Done     = "Step 4/4: Install complete!"
        SuccessTitle  = "■  seebooya's mixer for OBS{0} installed successfully!  ■"
        HowToTitle    = "How to open in OBS Studio:"
        HowTo1        = "  1. Launch OBS Studio"
        HowTo2        = "  2. Open: Docks -> Desktop App Audio Mixer"
        HowTo3        = "  3. Click '+ Add Source to Current Scene'"
        ErrHeader     = "An error occurred during installation:"
        PressExit     = "Press any key to exit..."
    }
}

[Console]::Title = $T.WindowTitle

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
        $dlg.Title  = $T.FileDialog
        $dlg.Filter = $T.FileFilter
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
        Write-BoxStatus "[ .. ]" "Cyan" ($T.Downloading -f $tagName, $zipAsset.name) "Cyan"
        Invoke-WebRequest -Uri $zipAsset.browser_download_url -OutFile $outZip -Headers $httpHeaders -TimeoutSec 90 -UseBasicParsing
        return @{ File = $outZip; Version = $tagName }
    }

    $dllAsset = $release.assets | Where-Object { $_.name -like "*.dll" } | Select-Object -First 1
    if ($dllAsset) {
        $outDll = Join-Path $workDir $dllAsset.name
        Write-BoxStatus "[ .. ]" "Cyan" ($T.DownloadDll -f $tagName, $dllAsset.name) "Cyan"
        Invoke-WebRequest -Uri $dllAsset.browser_download_url -OutFile $outDll -Headers $httpHeaders -TimeoutSec 90 -UseBasicParsing
        return @{ File = $outDll; Version = $tagName }
    }

    throw $T.NoAssetsErr
}

$tempWorkDir = $null

try {
    Show-Banner
    Write-BoxLeft ($T.RepoLabel + "github.com/" + $repoSlug) "DarkGray"
    Write-BoxLeft ($T.TargetLabel + $dst) "DarkGray"
    Write-ThinBorder
    Write-ProgressLine 10 $T.Step1

    while (Get-Process -Name "obs64","obs32" -ErrorAction SilentlyContinue) {
        Write-BoxStatus "[WARN]" "Yellow" $T.ObsRunning "Yellow"
        Write-BoxLeft $T.ObsWaitPrompt "Gray"
        Write-BotBorder
        Write-Host ""
        $key = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown")
        if ($key.Character -eq 'q' -or $key.Character -eq 'Q' -or $key.VirtualKeyCode -eq 27) {
            Write-Host ("  " + $T.Cancelled) -ForegroundColor Yellow
            return
        }
        Show-Banner
        Write-BoxLeft ($T.RepoLabel + "github.com/" + $repoSlug) "DarkGray"
        Write-BoxLeft ($T.TargetLabel + $dst) "DarkGray"
        Write-ThinBorder
        Write-ProgressLine 15 $T.Step1Retry
    }
    Write-BoxStatus "[ OK ]" "Green" $T.ObsClosedOk "Gray"

    Write-ProgressLine 30 $T.Step2

    $dllPath      = $null
    $localeSrc    = $null
    $chosen       = $null
    $installedVer = ""
    $inputFile    = $env:USER_INPUT_FILE
    $tempWorkDir  = Join-Path $env:TEMP ("seebooya-obs-mixer-" + [Guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Force -Path $tempWorkDir | Out-Null

    if ($inputFile -and (Test-Path -LiteralPath $inputFile)) {
        $chosen = $inputFile
        Write-BoxStatus "[INFO]" "Cyan" ($T.SelectedFile + [System.IO.Path]::GetFileName($chosen)) "Gray"
    } else {
        $dllPath = Find-LocalDll $root
        if ($dllPath) {
            Write-BoxStatus "[ OK ]" "Green" $T.LocalDllOk "Gray"
        } else {
            $autoZip = Find-LocalReleaseZip $root
            if ($autoZip) {
                $chosen = $autoZip
                Write-BoxStatus "[ OK ]" "Green" ($T.LocalZipOk + [System.IO.Path]::GetFileName($autoZip)) "Gray"
            } else {
                Write-ProgressLine 42 $T.Step2GitHub
                try {
                    $dl = Download-LatestFromGitHub $tempWorkDir
                    $chosen       = $dl.File
                    $installedVer = $dl.Version
                    Write-BoxStatus "[ OK ]" "Green" ($T.DownloadedOk -f $installedVer) "Gray"
                } catch {
                    Write-BoxStatus "[WARN]" "Yellow" $T.GhFailWarn "Yellow"
                    Write-BoxLeft ($T.Details + $_.Exception.Message) "DarkGray"
                    Write-BoxLeft $T.Opt1 "White"
                    Write-BoxLeft $T.Opt2 "White"
                    if (Test-Path -LiteralPath (Join-Path $root "build-and-install.bat")) {
                        Write-BoxLeft $T.Opt3 "Cyan"
                    }
                    Write-BoxLeft $T.OptQ "DarkGray"
                    Write-BotBorder
                    Write-Host ""
                    Write-Host ("  " + $T.ChoosePrompt) -NoNewline -ForegroundColor Cyan
                    $ans = $Host.UI.RawUI.ReadKey("IncludeKeyDown")
                    Write-Host ""

                    if ($ans.Character -eq '1') {
                        $chosen = Pick-ExistingFileDialog
                    } elseif ($ans.Character -eq '2') {
                        $rawPath = Read-Host ("  " + $T.PathPrompt)
                        $chosen = $rawPath.Trim('"').Trim()
                    } elseif ($ans.Character -eq '3' -and (Test-Path -LiteralPath (Join-Path $root "build-and-install.bat"))) {
                        $langFlag = if ($isRu) { "--ru" } else { "--en" }
                        & cmd /c "`"$(Join-Path $root 'build-and-install.bat')`" $langFlag"
                        return
                    } else {
                        return
                    }

                    Show-Banner
                    Write-BoxLeft ($T.RepoLabel + "github.com/" + $repoSlug) "DarkGray"
                    Write-BoxLeft ($T.TargetLabel + $dst) "DarkGray"
                    Write-ThinBorder
                    Write-BoxStatus "[ OK ]" "Green" $T.ObsClosedOk "Gray"
                    Write-ProgressLine 50 $T.Step2Check
                }
            }
        }
    }

    if ($chosen) {
        if (-not (Test-Path -LiteralPath $chosen)) {
            throw ($T.FileNotFound + $chosen)
        }
        $ext = [System.IO.Path]::GetExtension($chosen).ToLowerInvariant()
        if ($ext -eq ".zip") {
            Write-ProgressLine 60 $T.Step3Extract
            Write-BoxStatus "[ .. ]" "Cyan" ($T.Extracting + [System.IO.Path]::GetFileName($chosen)) "Cyan"
            $extractDir = Join-Path $tempWorkDir "extracted"
            Expand-Archive -LiteralPath $chosen -DestinationPath $extractDir -Force
            $foundDll = Get-ChildItem -LiteralPath $extractDir -Filter "$pluginName.dll" -Recurse | Select-Object -First 1
            if (-not $foundDll) {
                $foundDll = Get-ChildItem -LiteralPath $extractDir -Filter "*.dll" -Recurse | Select-Object -First 1
            }
            if (-not $foundDll) {
                throw ($T.ZipNoDllErr + "$pluginName.dll")
            }
            $dllPath = $foundDll.FullName
            $foundLocale = Get-ChildItem -LiteralPath $extractDir -Filter "*.ini" -Recurse | Select-Object -First 1
            if ($foundLocale) {
                $localeSrc = $foundLocale.DirectoryName
            }
        } elseif ($ext -eq ".dll") {
            $dllPath = $chosen
        } else {
            throw ($T.BadExtErr -f $ext)
        }
    }

    if (-not $dllPath -or -not (Test-Path -LiteralPath $dllPath)) {
        Write-BoxStatus "[FAIL]" "Red" ($T.DllMissing -f $pluginName) "Red"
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
    Write-BoxStatus "[ OK ]" "Green" ($T.ModuleReady -f $dllInfo.Name, $dllSizeKb) "Gray"

    Write-ProgressLine 80 $T.Step3Install
    $dstBin    = Join-Path $dst "bin\64bit"
    $dstLocale = Join-Path $dst "data\locale"
    New-Item -ItemType Directory -Force -Path $dstBin, $dstLocale | Out-Null

    $dstDll = Join-Path $dstBin "$pluginName.dll"
    Copy-Item -LiteralPath $dllPath -Destination $dstDll -Force
    Write-BoxStatus "[ OK ]" "Green" ($T.DllCopied -f $pluginName) "Gray"

    $localeCount = 0
    if ($localeSrc -and (Test-Path -LiteralPath $localeSrc)) {
        $iniFiles = Get-ChildItem -LiteralPath $localeSrc -Filter "*.ini"
        foreach ($f in $iniFiles) {
            Copy-Item -LiteralPath $f.FullName -Destination $dstLocale -Force
            $localeCount++
        }
        Write-BoxStatus "[ OK ]" "Green" ($T.LocalesOk -f $localeCount) "Gray"
    } else {
        Write-BoxStatus "[ .. ]" "Cyan" $T.FetchingLoc "Cyan"
        foreach ($locFile in @("ru-RU.ini", "en-US.ini")) {
            try {
                Invoke-WebRequest -Uri "$rawLocale/$locFile" -OutFile (Join-Path $dstLocale $locFile) -Headers $httpHeaders -TimeoutSec 15 -UseBasicParsing
                $localeCount++
            } catch {
                # Offline fallback
            }
        }
        if ($localeCount -gt 0) {
            Write-BoxStatus "[ OK ]" "Green" ($T.FetchedLocOk -f $localeCount) "Gray"
        } else {
            Write-BoxStatus "[WARN]" "Yellow" $T.NoLocalesWarn "Yellow"
        }
    }

    $verLabel = if ($installedVer) { " ($installedVer)" } else { "" }
    Write-ProgressLine 100 $T.Step4Done
    Write-MidBorder "Green"
    Write-BoxCenter "" "Green" "Green"
    Write-BoxCenter ($T.SuccessTitle -f $verLabel) "Green" "Green"
    Write-BoxCenter "" "Green" "Green"
    Write-BoxLeft $T.HowToTitle "White" "Green"
    Write-BoxLeft $T.HowTo1 "Gray" "Green"
    Write-BoxLeft $T.HowTo2 "Gray" "Green"
    Write-BoxLeft $T.HowTo3 "Gray" "Green"
    Write-BoxCenter "" "Green" "Green"
    Write-BotBorder "Green"
} catch {
    Write-ThinBorder "Red"
    Write-BoxStatus "[FAIL]" "Red" $T.ErrHeader "Red"
    Write-BoxLeft $_.Exception.Message "Yellow"
    Write-BotBorder "Red"
} finally {
    if ($tempWorkDir -and (Test-Path -LiteralPath $tempWorkDir)) {
        Remove-Item -LiteralPath $tempWorkDir -Recurse -Force -ErrorAction SilentlyContinue
    }
}

Wait-ExitKey
