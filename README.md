# seebooya's mixer for OBS (Desktop App Audio Mixer)

<p align="center">
  <a href="https://github.com/seebooya/obs-desktop-app-mixer/releases/latest">
    <img src="https://img.shields.io/github/v/release/seebooya/obs-desktop-app-mixer?style=for-the-badge&color=2ea44f&label=Download" alt="Latest Release" />
  </a>
  <a href="https://github.com/seebooya/obs-desktop-app-mixer/releases">
    <img src="https://img.shields.io/github/downloads/seebooya/obs-desktop-app-mixer/total?style=for-the-badge&color=0969da&label=Downloads" alt="Downloads" />
  </a>
  <a href="https://www.microsoft.com/windows">
    <img src="https://img.shields.io/badge/Windows-10%2021H2%2B%20%2F%2011%20x64-0078D6?style=for-the-badge&logo=windows" alt="Windows 10/11 x64" />
  </a>
  <a href="https://obsproject.com/">
    <img src="https://img.shields.io/badge/OBS%20Studio-30.0%2B-302E31?style=for-the-badge&logo=obsstudio" alt="OBS Studio 30+" />
  </a>
  <a href="LICENSE">
    <img src="https://img.shields.io/github/license/seebooya/obs-desktop-app-mixer?style=for-the-badge&color=6e7781" alt="License" />
  </a>
</p>

<p align="center">
  <a href="https://github.com/seebooya/obs-desktop-app-mixer/releases/latest"><b>⬇️ Download Latest Release / Скачать последний релиз</b></a>
</p>

<p align="center">
  <a href="#-english"><b>🇬🇧 English</b></a> &nbsp;|&nbsp; <a href="#-русский"><b>🇷🇺 Русский</b></a> &nbsp;|&nbsp; <a href="#-screenshots--скриншоты"><b>🖼️ Screenshots</b></a>
</p>

---

## 🖼️ Screenshots / Скриншоты

<p align="center">
  <img src="docs/screenshots/dock-horizontal.png" alt="Horizontal Mixer View — Shared Scene" width="46%" />
  &nbsp;&nbsp;
  <img src="docs/screenshots/dock-vertical.png" alt="Vertical Mixer View — Per-Scene Separate Override" width="47%" />
</p>
<p align="center">
  <sub><b>Left:</b> Horizontal view · Shared scene settings &nbsp;|&nbsp; <b>Right:</b> Vertical console view · Per-scene <i>Separate</i> settings</sub>
</p>

---

## 🇬🇧 English

An independent per-window **Desktop Audio mixer** plugin for **OBS Studio (Windows 10/11 x64)**. Control volume, **Mute**, and **Solo** for **each individual application/window** exclusively for your stream and recording — **without changing the volume in your headphones or speakers**.

### Features

- **Smart Desktop Audio via WASAPI Process Loopback**: automatically detects every app playing audio (`IAudioSessionManager2` + `IAudioSessionNotification`) and captures its process tree via `AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK`.
- **Independent OBS mix**: turn down Discord, mute Telegram, or lower game audio on stream while keeping your local listening levels untouched.
- **Per-scene audio overrides + smooth transitions**:
  - By default, all scenes share the same **combined** audio profile.
  - Click **Separate** on any specific scene to save independent volume, Mute, and pinned app settings just for that scene (keyed by OBS scene UUID, so renaming scenes never breaks saved profiles).
  - Switching scenes **smoothly crossfades** volume and Mute/Unmute along an S-curve synced to your OBS scene transition duration.
- **Clean OBS Dock UI** (`Docks → Desktop App Audio Mixer`):
  - Switch between **horizontal** and **vertical** slider layouts (preference is persisted across restarts).
  - Scroll-wheel safe: mouse wheel scrolling never accidentally changes volume; volume adjusts only when pressing and holding the left mouse button (double-click resets to `0.0 dB`).
  - Full **English & Russian** UI support (auto-detects OBS language + live language switcher under `⚙ → Language`).
  - Window icon, title + `.exe` name, smooth **30 FPS VU meter** with Peak Hold and pre-fader activity indicator even while muted.
  - **M (Mute)**, **S (Solo)**, **Pin** buttons, manual **+ Window** picker, search filter, "Show only audible windows" mode, and 1-click warning to mute standard OBS Desktop Audio (prevents doubled audio).
- **Click-free, echo-free DSP**: automatic process-tree deduplication (Chrome, Edge, Discord, Electron), automatic exclusion of OBS and its browser sources, per-sample gain de-zippering, and an optional transparent soft limiter.

### Requirements

- **Windows 10 21H2 / build 20348+** or **Windows 11** (64-bit).
- **OBS Studio 30.0+** (built against OBS Studio 31.1.1 SDK / Qt6).

### Installation (3 options)

#### Option 1 — 1-Click Auto-Installer (Recommended)

1. Download **`install-plugin.bat`** from [**Releases**](https://github.com/seebooya/obs-desktop-app-mixer/releases/latest) (only this single file is needed!).
2. Close OBS Studio and run **`install-plugin.bat`** (accept Administrator prompt).
3. It will automatically download the latest release from GitHub, extract it, and install the plugin + EN/RU locales into OBS Studio.

#### Option 2 — Offline / Existing File (`.zip` or `.dll`)

- Download **`seebooya-obs-mixer-v1.0.1-windows-x64.zip`**, extract it, and run **`install-plugin.bat`** (installs offline from the local files).
- Or **drag and drop** any existing `.dll` / `.zip` directly onto **`install-plugin.bat`**.

#### Option 3 — One-click local build from source (auto-downloads all dependencies)

1. Download or clone this repository.
2. Run **`build-and-install.bat`** — it automatically checks for and pulls everything required:
   - **Visual Studio 2022 C++ Build Tools** (via `winget`),
   - **CMake 3.28+** (via `winget`),
   - **OBS Studio 31.1.1 SDK**, **Qt6**, and **obs-deps** (automatically via `buildspec.json`),
   builds `obs-desktop-app-mixer.dll`, runs the core audio unit tests, generates the release bundle in `release\`, and installs the plugin into OBS Studio.

> To package a GitHub Release archive from an existing `build_x64` build, run **`build-release.bat`**.  
> To cleanly remove the plugin from OBS Studio, run **`uninstall-plugin.bat`**.

### Usage in OBS

1. Launch OBS Studio.
2. **Add the source to your scene (required):** in the **Sources** dock, click **+** and select **Desktop Audio (App Mixer)**. For your other scenes, add the same source via **Add Existing** so all scenes share one mixer instance.
   > Without this source in the scene, window audio will **not** reach your stream or recording. As a shortcut, you can also click **+ Add Source to Current Scene** on the blue banner inside the mixer dock.
3. Open the dock: **Docks → Desktop App Audio Mixer**.
4. If OBS's default Desktop Audio is active, click **Mute It** on the yellow banner at the top of the dock to avoid echo.
5. On any scene that needs its own custom mix, toggle **Separate** right below the search bar.

---

## 🇷🇺 Русский

Независимый пооконный микшер звука «Рабочего стола» для **OBS Studio (Windows 10/11 x64)**. Позволяет регулировать громкость, отключать (**Mute**) и выделять (**Solo**) **каждое отдельное окно/приложение** только для стрима и записи — **громкость в ваших наушниках/колонках при этом не меняется**.

### Возможности

- **Умный «Рабочий стол» через WASAPI Process Loopback**: автоматически обнаруживает все приложения, воспроизводящие звук (`IAudioSessionManager2` + `IAudioSessionNotification`), и захватывает их через `AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK`.
- **Независимый баланс для OBS**: убавьте Discord, замьютьте Telegram или приглушите игру на стриме, оставив комфортную громкость у себя в наушниках.
- **Отдельные настройки для выбранных сцен + плавный фейд**:
  - По умолчанию все сцены используют **общие настройки** звука.
  - Для любой конкретной сцены можно нажать кнопку **«Отдельно»** — её уровни громкости, Mute и закреплённые приложения сохраняются независимо (привязка по UUID сцены, не сбрасывается при переименовании).
  - При переключении сцен громкость и Mute **плавно перетекают по S-кривой** синхронно с длительностью перехода сцен в OBS.
- **Удобная док-панель в OBS** (`Док-панели → Микшер окон (Рабочий стол)`):
  - Переключение между **горизонтальным** и **вертикальным** видом ползунков (выбор сохраняется).
  - Защита от случайного прокручивания колёсиком мыши: громкость меняется только при нажатии и зажатии ЛКМ (двойной клик сбрасывает на `0.0 dB`).
  - Полная поддержка **English и Русского** (автоматически по языку OBS + мгновенное переключение в меню `⚙ → Язык`).
  - Иконка и заголовок каждого окна + имя `.exe`, плавный **VU-метр** (30 FPS) с Peak Hold и индикацией звука даже у замьюченных окон.
  - Кнопки **M (Mute)**, **S (Solo)**, **Закрепить** и ручное добавление окна (**«+ Окно»**).
  - Поиск/фильтр окон, режим «Показывать только звучащие окна» и автопроверка стандартного «Аудио рабочего стола» с отключением в 1 клик.
- **Чистый звук без щелчков и эха**: дедупликация деревьев процессов (Chrome, Edge, Discord, Electron), исключение самого OBS и его браузерных источников, по-сэмпловое сглаживание (de-zippering) и мягкий выходной лимитер.

### Требования

- **Windows 10 версии 21H2 / build 20348+** или **Windows 11** (64-bit).
- **OBS Studio 30.0+** (собрано под SDK OBS Studio 31.1.1 / Qt6).

### Установка (3 способа)

#### Способ 1 — Автоустановщик в 1 клик (рекомендуется)

1. Скачайте всего один файл **`install-plugin.bat`** из раздела [**Releases**](https://github.com/seebooya/obs-desktop-app-mixer/releases/latest).
2. Закройте OBS Studio и запустите **`install-plugin.bat`** (подтвердите права Администратора).
3. Скрипт сам скачает последний релиз с GitHub, распакует его и установит плагин вместе с локализациями (EN/RU) в OBS Studio.

#### Способ 2 — Офлайн-установка из архива или `.dll`

- Скачайте **`seebooya-obs-mixer-v1.0.1-windows-x64.zip`**, распакуйте и запустите **`install-plugin.bat`** (установит локально без скачивания).
- Либо **перетащите** любой готовый `.dll` или `.zip` прямо на **`install-plugin.bat`**.

#### Способ 3 — Локальная сборка из исходников в 1 клик (с автозагрузкой компонентов)

1. Скачайте или клонируйте репозиторий.
2. Запустите **`build-and-install.bat`** — скрипт сам проверит и при необходимости установит/подтянет:
   - **Visual Studio 2022 C++ Build Tools** (через `winget`),
   - **CMake 3.28+** (через `winget`),
   - **OBS Studio 31.1.1 SDK**, **Qt6** и **obs-deps** (автоматически через `buildspec.json`),
   соберёт `obs-desktop-app-mixer.dll`, прогонит юнит-тесты аудио-ядра, обновит релизный пакет в папке `release\` и установит плагин в OBS Studio.

> Для упаковки релизного архива для GitHub Releases из уже собранного `build_x64` запустите **`build-release.bat`**.  
> Для полного удаления плагина из OBS Studio используйте **`uninstall-plugin.bat`**.

### Как пользоваться в OBS

1. Запустите OBS Studio.
2. **Обязательно добавьте источник в сцену:** в док-панели **«Источники»** нажмите **«+»** и выберите **«Рабочий стол (Микшер окон)»**. В остальные сцены добавляйте этот же источник через **«Добавить существующий»**, чтобы настройки синхронизировались между сценами.
   > Без этого источника в сцене звук окон **не попадёт** в стрим и запись. Для быстрого добавления можно также нажать **«+ Добавить источник в текущую сцену»** на синей плашке в доке микшера.
3. Откройте док-панель: **Док-панели → Микшер окон (Рабочий стол)**.
4. Если включён стандартный «Аудио рабочего стола», нажмите **«Замьютить»** на жёлтой плашке вверху дока.
5. Для сцены, которой нужны отдельные уровни звука, нажмите **«Отдельно»** под строкой поиска.

---

## Manual Build & Unit Tests / Ручная сборка и тесты

```powershell
cmake --preset windows-x64 -DBUILD_CORE_TESTS=ON
cmake --build --preset windows-x64 --config RelWithDebInfo
.\build_x64\RelWithDebInfo\mixer_core_tests.exe
```
