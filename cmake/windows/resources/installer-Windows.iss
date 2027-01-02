; Standard Inno Setup 6 installer script for seebooya's mixer for OBS (obs-desktop-app-mixer)
; Installs into the official OBS Studio global plugin directory:
;   C:\ProgramData\obs-studio\plugins\obs-desktop-app-mixer
; Pure declarative setup (no embedded scripts or external downloads) for antivirus & OBS Forum trust.

#ifndef MyAppName
  #define MyAppName "obs-desktop-app-mixer"
#endif
#ifndef MyAppDisplayName
  #define MyAppDisplayName "seebooya's mixer for OBS"
#endif
#ifndef MyAppVersion
  #define MyAppVersion "1.1.0"
#endif
#ifndef MyAppNumericVersion
  #define MyAppNumericVersion "1.1.0.0"
#endif
#ifndef MyAppPublisher
  #define MyAppPublisher "seebooya"
#endif
#ifndef MyAppURL
  #define MyAppURL "https://github.com/seebooya/obs-desktop-app-mixer"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\..\release\stage-portable\obs-desktop-app-mixer"
#endif
#ifndef LicensePath
  #define LicensePath "..\..\..\LICENSE"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\..\release"
#endif
#ifndef OutputBaseFilename
  #define OutputBaseFilename "obs-desktop-app-mixer-1.1.0-windows-x64-installer"
#endif

[Setup]
AppId={{B8F4C7A2-6E31-4D9A-9C15-7A2E8F1D4B63}
AppName={#MyAppDisplayName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppDisplayName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}/issues
AppUpdatesURL={#MyAppURL}/releases
DefaultDirName={commonappdata}\obs-studio\plugins\{#MyAppName}
UsePreviousAppDir=yes
DirExistsWarning=no
DisableWelcomePage=no
DisableProgramGroupPage=yes
LicenseFile={#LicensePath}
OutputDir={#OutputDir}
OutputBaseFilename={#OutputBaseFilename}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.20348
PrivilegesRequired=admin
CloseApplications=yes
CloseApplicationsFilter=*.dll,*.exe
RestartApplications=no
UninstallDisplayName={#MyAppDisplayName}
UninstallFilesDir={app}\uninstall
VersionInfoVersion={#MyAppNumericVersion}
VersionInfoCompany={#MyAppPublisher}
VersionInfoDescription={#MyAppDisplayName} Installer
VersionInfoProductName={#MyAppDisplayName}
VersionInfoProductVersion={#MyAppVersion}

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[Files]
Source: "{#SourceDir}\bin\64bit\{#MyAppName}.dll"; DestDir: "{app}\bin\64bit"; Flags: ignoreversion
Source: "{#SourceDir}\data\*"; DestDir: "{app}\data"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#LicensePath}"; DestDir: "{app}"; Flags: ignoreversion
