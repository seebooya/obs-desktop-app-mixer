@echo off
chcp 65001 >nul
title seebooya's mixer for OBS — Удаление
mode con: cols=84 lines=28 2>nul
color 0B
cls

set "SELF_BAT=%~f0"
set "SELF_DIR=%~dp0"
net session >nul 2>&1
if %errorlevel% neq 0 (
    echo.
    echo   +----------------------------------------------------------------------------+
    echo   ^|                          seebooya's mixer for OBS                          ^|
    echo   +----------------------------------------------------------------------------+
    echo   ^|  Запрос прав Администратора для удаления плагина из ProgramData...         ^|
    echo   +----------------------------------------------------------------------------+
    powershell -NoProfile -Command "Start-Process -FilePath $env:SELF_BAT -WorkingDirectory $env:SELF_DIR -Verb RunAs"
    exit /b
)

set "SCRIPT_PATH=%~f0"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$c = [System.IO.File]::ReadAllText($env:SCRIPT_PATH, [System.Text.Encoding]::UTF8); $m = '#===PS' + '==='; $i = $c.LastIndexOf($m); if ($i -ge 0) { Invoke-Expression $c.Substring($i) }"
exit /b
#===PS===
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
[Console]::Title = "seebooya's mixer for OBS - Uninstaller"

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
    Write-BoxCenter "Удаление плагина из OBS Studio" "Gray" "Cyan"
    Write-BoxCenter "" "White" "Cyan"
    Write-MidBorder "DarkCyan"
}

try {
    Show-Banner
    while (Get-Process -Name "obs64","obs32" -ErrorAction SilentlyContinue) {
        Write-BoxStatus "[WARN]" "Yellow" "OBS Studio запущен! Закройте OBS и нажмите [Enter] (или [Q] — выход)." "Yellow"
        Write-BotBorder
        $key = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown")
        if ($key.Character -eq 'q' -or $key.Character -eq 'Q' -or $key.VirtualKeyCode -eq 27) { return }
        Show-Banner
    }

    if (Test-Path -LiteralPath $dst) {
        Remove-Item -LiteralPath $dst -Recurse -Force
        Write-BoxStatus "[ OK ]" "Green" ("Удалена папка: " + $dst) "Gray"
        Write-MidBorder "Green"
        Write-BoxCenter "seebooya's mixer for OBS успешно удалён из OBS Studio." "Green" "Green"
        Write-BotBorder "Green"
    } else {
        Write-BoxStatus "[INFO]" "Cyan" "Плагин не установлен (папка не найдена)." "Gray"
        Write-BotBorder
    }
} catch {
    Write-BoxStatus "[FAIL]" "Red" $_.Exception.Message "Red"
    Write-BotBorder "Red"
}

Write-Host ""
Write-Host "  Нажмите любую клавишу для выхода..." -ForegroundColor DarkGray
try { $null = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown") } catch { Read-Host | Out-Null }
