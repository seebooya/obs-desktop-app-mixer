@echo off
chcp 65001 >nul
title seebooya's mixer for OBS
mode con: cols=84 lines=28 2>nul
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
        Title     = "seebooya's mixer for OBS — Удаление"
        Subtitle  = "Удаление плагина из OBS Studio"
        ObsWarn   = "OBS Studio запущен! Закройте OBS и нажмите [Enter] (или [Q] — выход)."
        Removed   = "Удалена папка: "
        DoneMsg   = "seebooya's mixer for OBS успешно удалён из OBS Studio."
        NotFound  = "Плагин не установлен (папка не найдена)."
        PressExit = "Нажмите любую клавишу для выхода..."
    }
} else {
    $T = @{
        Title     = "seebooya's mixer for OBS - Uninstaller"
        Subtitle  = "Remove plugin from OBS Studio"
        ObsWarn   = "OBS Studio is running! Close OBS and press [Enter] (or [Q] to exit)."
        Removed   = "Removed folder: "
        DoneMsg   = "seebooya's mixer for OBS was removed from OBS Studio."
        NotFound  = "Plugin is not installed (folder not found)."
        PressExit = "Press any key to exit..."
    }
}

[Console]::Title = $T.Title

$pluginName = "obs-desktop-app-mixer"
$dst = Join-Path $env:ProgramData "obs-studio\plugins\$pluginName"
$W   = 76

function Repeat-Char([string]$ch, [int]$count) {
    if ($count -le 0) { return "" }
    return ($ch * $count)
}
function Pad-RightExact([string]$text, [int]$width) {
    if ($text.Length -gt $width) { return $text.Substring(0, $width - 3) + "..." }
    return $text + (" " * ($width - $text.Length))
}
function Write-TopBorder([ConsoleColor]$c = "DarkCyan") { Write-Host ("  " + [char]0x2554 + (Repeat-Char ([char]0x2550) $W) + [char]0x2557) -ForegroundColor $c }
function Write-MidBorder([ConsoleColor]$c = "DarkCyan") { Write-Host ("  " + [char]0x2560 + (Repeat-Char ([char]0x2550) $W) + [char]0x2563) -ForegroundColor $c }
function Write-BotBorder([ConsoleColor]$c = "DarkCyan") { Write-Host ("  " + [char]0x255A + (Repeat-Char ([char]0x2550) $W) + [char]0x255D) -ForegroundColor $c }
function Write-BoxCenter([string]$text, [ConsoleColor]$tc = "White", [ConsoleColor]$bc = "DarkCyan") {
    $l = [math]::Floor(($W - $text.Length) / 2); $r = $W - $text.Length - $l
    Write-Host ("  " + [char]0x2551) -NoNewline -ForegroundColor $bc
    Write-Host ((" " * $l) + $text + (" " * $r)) -NoNewline -ForegroundColor $tc
    Write-Host ([char]0x2551) -ForegroundColor $bc
}
function Write-BoxStatus([string]$badge, [ConsoleColor]$bc, [string]$text, [ConsoleColor]$tc = "White") {
    $body = Pad-RightExact $text ($W - 3 - $badge.Length)
    Write-Host ("  " + [char]0x2551 + "  ") -NoNewline -ForegroundColor DarkCyan
    Write-Host $badge -NoNewline -ForegroundColor $bc
    Write-Host (" " + $body) -NoNewline -ForegroundColor $tc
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

try {
    Show-Banner
    while (Get-Process -Name "obs64","obs32" -ErrorAction SilentlyContinue) {
        Write-BoxStatus "[WARN]" "Yellow" $T.ObsWarn "Yellow"
        Write-BotBorder
        $key = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown")
        if ($key.Character -eq 'q' -or $key.Character -eq 'Q' -or $key.VirtualKeyCode -eq 27) { return }
        Show-Banner
    }

    if (Test-Path -LiteralPath $dst) {
        Remove-Item -LiteralPath $dst -Recurse -Force
        Write-BoxStatus "[ OK ]" "Green" ($T.Removed + $dst) "Gray"
        Write-MidBorder "Green"
        Write-BoxCenter $T.DoneMsg "Green" "Green"
        Write-BotBorder "Green"
    } else {
        Write-BoxStatus "[INFO]" "Cyan" $T.NotFound "Gray"
        Write-BotBorder
    }
} catch {
    Write-BoxStatus "[FAIL]" "Red" $_.Exception.Message "Red"
    Write-BotBorder "Red"
}

Write-Host ""
Write-Host ("  " + $T.PressExit) -ForegroundColor DarkGray
try { $null = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown") } catch { Read-Host | Out-Null }
