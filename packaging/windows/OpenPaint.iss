; SPDX-License-Identifier: GPL-3.0-or-later
; Compile only the audited staging tree; no network actions, forced restarts or host-wide changes.
#ifndef SourceDir
  #error SourceDir is required
#endif
#ifndef OutputDir
  #error OutputDir is required
#endif
#ifndef AppVersion
  #error AppVersion is required
#endif
#ifndef VersionCore
  #error VersionCore is required
#endif

[Setup]
AppId=io.github.AfshinKI.OpenPaint
AppName=OpenPaint
AppVersion={#AppVersion}
VersionInfoVersion={#VersionCore}
AppPublisher=OpenPaint contributors
AppPublisherURL=https://github.com/AfshinKI/openpaint
AppSupportURL=https://github.com/AfshinKI/openpaint/issues
DefaultDirName={localappdata}\Programs\OpenPaint
DefaultGroupName=OpenPaint
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#OutputDir}
OutputBaseFilename=OpenPaint-{#AppVersion}-windows-x64-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
LicenseFile={#SourceDir}\LICENSE
UninstallDisplayIcon={app}\openpaint.exe
CloseApplications=no
RestartApplications=no
SetupLogging=yes

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\OpenPaint"; Filename: "{app}\openpaint.exe"

[Run]
Filename: "{app}\openpaint.exe"; Description: "Open OpenPaint"; Flags: nowait postinstall skipifsilent unchecked
