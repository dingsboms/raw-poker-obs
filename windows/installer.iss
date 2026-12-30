; The Windows installer, made with Inno Setup.
[Setup]
; Never change this: it's how Windows knows a new version replaces the old one.
AppId={{8D0B7E52-5C0E-4B53-9E0B-3E6C1B7F2A41}
AppName=Raw Poker for OBS
AppVersion={#Version}
AppPublisher=Max Dig
; Where OBS looks for plugins that are for everyone on the computer.
DefaultDirName={commonappdata}\obs-studio\plugins\raw-poker
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; OBS holds on to the old version while it's open.
CloseApplications=yes
RestartApplications=no
WizardStyle=modern
SourceDir=..
OutputDir=build
OutputBaseFilename=raw-poker-obs-{#Version}-windows

[InstallDelete]
Type: filesandordirs; Name: "{app}\data"

[Files]
Source: "build\windows\raw-poker\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Messages]
FinishedHeadingLabel=Raw Poker is ready
FinishedLabelNoIcons=Open OBS. If it was open already, restart it.%n%nUnder Sources, click +. Choose Raw Poker, then Add a new Raw Poker. Paste your stream key.
FinishedLabel=Open OBS. If it was open already, restart it.%n%nUnder Sources, click +. Choose Raw Poker, then Add a new Raw Poker. Paste your stream key.
