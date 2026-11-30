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
AppMutex=Local\OpenPaint.Editor
SetupMutex=Local\OpenPaint.Setup
CloseApplications=no
RestartApplications=no
SetupLogging=yes

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\OpenPaint"; Filename: "{app}\openpaint.exe"

[UninstallDelete]
Type: filesandordirs; Name: "{app}\.openpaint-updates"

[Code]
var
  MaintenanceMutex: THandle;

// Inno Setup 6 exposes pointer-width integers as DWORD_PTR, not NativeUInt.
function CreateMaintenanceMutex(SecurityAttributes: DWORD_PTR; InitialOwner: LongInt; Name: String): THandle;
  external 'CreateMutexW@kernel32.dll stdcall';
function CloseMaintenanceHandle(Handle: THandle): LongInt;
  external 'CloseHandle@kernel32.dll stdcall';
function PathAttributes(Name: String): LongWord;
  external 'GetFileAttributesW@kernel32.dll stdcall';

procedure GuardRejected(const Reason: String; ErrorCode: LongInt);
begin
  Log('OpenPaint maintenance guard: ' + Reason + '; system error ' + IntToStr(ErrorCode));
end;

function BeginMaintenance: Boolean;
var
  LastError: LongInt;
begin
  Result := False;
  MaintenanceMutex := CreateMaintenanceMutex(0, 0, 'Local\OpenPaint.Installing');
  LastError := DLLGetLastError;
  if (MaintenanceMutex = 0) or (LastError = 183) then begin
    GuardRejected('maintenance mutex unavailable', LastError);
    if MaintenanceMutex <> 0 then CloseMaintenanceHandle(MaintenanceMutex);
    MaintenanceMutex := 0;
    SuppressibleMsgBox('Another OpenPaint installation is in progress. Please try again after it finishes.', mbError, MB_OK, IDOK);
    exit;
  end;
  if CheckForMutexes('Local\OpenPaint.Editor') then begin
    GuardRejected('editor is running', 0);
    SuppressibleMsgBox('Save your work and close all OpenPaint windows before installing or uninstalling.', mbError, MB_OK, IDOK);
    exit;
  end;
  Result := True;
end;

function SafeTree(const Path: String; Depth: Integer): Boolean;
var
  Attributes: LongWord;
  Entry: TFindRec;
  LastError: LongInt;
begin
  Result := False;
  if Depth > 64 then begin
    GuardRejected('runtime tree depth limit', 0);
    exit;
  end;
  Attributes := PathAttributes(Path);
  LastError := DLLGetLastError;
  if Attributes = $FFFFFFFF then begin
    Result := (LastError = 2) or (LastError = 3);
    if not Result then GuardRejected('runtime path attributes unavailable', LastError);
    exit;
  end;
  if Attributes and FILE_ATTRIBUTE_REPARSE_POINT <> 0 then begin
    GuardRejected('runtime path is a reparse point', 0);
    exit;
  end;
  if Attributes and FILE_ATTRIBUTE_DIRECTORY <> 0 then begin
    if FindFirst(Path + '\*', Entry) then begin
      try
        repeat
          if (Entry.Name <> '.') and (Entry.Name <> '..') then begin
            if not SafeTree(Path + '\' + Entry.Name, Depth + 1) then exit;
          end;
        until not FindNext(Entry);
      finally
        FindClose(Entry);
      end;
    end else begin
      GuardRejected('runtime directory cannot be enumerated', 0);
      exit;
    end;
  end;
  Result := True;
end;

function SafeDirectory(const Path: String): Boolean;
var
  Attributes: LongWord;
begin
  Attributes := PathAttributes(Path);
  if Attributes = $FFFFFFFF then
    Result := SafeTree(Path, 0)
  else if Attributes and FILE_ATTRIBUTE_DIRECTORY = 0 then begin
    GuardRejected('runtime path is not a directory', 0);
    Result := False;
  end else
    Result := SafeTree(Path, 0);
end;

function InstallationAncestorsSafe(const Path: String): Boolean;
var
  Directory, Parent: String;
  Attributes: LongWord;
  LastError, Depth: Integer;
begin
  Result := False;
  Directory := RemoveBackslashUnlessRoot(Path);
  for Depth := 0 to 64 do begin
    if Directory = '' then begin
      GuardRejected('installation ancestry has no root', 0);
      exit;
    end;
    Attributes := PathAttributes(Directory);
    LastError := DLLGetLastError;
    if Attributes = $FFFFFFFF then begin
      if (LastError <> 2) and (LastError <> 3) then begin
        GuardRejected('installation ancestor attributes unavailable at depth ' + IntToStr(Depth), LastError);
        exit;
      end;
    end else begin
      if Attributes and FILE_ATTRIBUTE_REPARSE_POINT <> 0 then begin
        GuardRejected('installation ancestor is a reparse point at depth ' + IntToStr(Depth), 0);
        exit;
      end;
      if Attributes and FILE_ATTRIBUTE_DIRECTORY = 0 then begin
        GuardRejected('installation ancestor is not a directory at depth ' + IntToStr(Depth), 0);
        exit;
      end;
    end;
    Parent := ExtractFileDir(Directory);
    if Parent = Directory then begin
      Result := Attributes <> $FFFFFFFF;
      if not Result then GuardRejected('installation volume root unavailable', LastError);
      exit;
    end;
    Directory := Parent;
  end;
  GuardRejected('installation ancestry depth limit', 0);
end;

function MaintenancePathsSafe: Boolean;
begin
  Result := False;
  if not InstallationAncestorsSafe(ExpandConstant('{app}')) then exit;
  Result := SafeDirectory(ExpandConstant('{app}\.openpaint-updates')) and
            SafeDirectory(ExpandConstant('{app}\app'));
  if Result then Log('OpenPaint maintenance path checks passed.');
end;

function InitializeSetup: Boolean;
begin
  Result := BeginMaintenance;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  Log('OpenPaint checking paths before installation.');
  if not MaintenancePathsSafe then
    Result := 'The installation path, application runtime or update folder contains a link or cannot be inspected. Installation has stopped without following it.';
end;

function InitializeUninstall: Boolean;
begin
  Result := BeginMaintenance;
  if Result and not MaintenancePathsSafe then begin
    SuppressibleMsgBox('The installation path, application runtime or update folder contains a link or cannot be inspected. Uninstall has stopped without following it.', mbError, MB_OK, IDOK);
    Result := False;
  end;
end;

procedure DeinitializeSetup;
begin
  if MaintenanceMutex <> 0 then CloseMaintenanceHandle(MaintenanceMutex);
end;

procedure DeinitializeUninstall;
begin
  if MaintenanceMutex <> 0 then CloseMaintenanceHandle(MaintenanceMutex);
end;

procedure ClearUpdatePointer(const Name: String);
var
  Path: String;
begin
  Path := ExpandConstant('{app}\.openpaint-updates\') + Name;
  if not SafeTree(Path, 0) then RaiseException('Unsafe update pointer; installation stopped.');
  if FileExists(Path) and not DeleteFile(Path) then
    RaiseException('The application was installed, but its old update selection could not be reset. Close OpenPaint and run the installer again.');
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then begin
    Log('OpenPaint checking paths after installation.');
    if not MaintenancePathsSafe then RaiseException('Unsafe update directory; installation stopped.');
    ClearUpdatePointer('current');
    ClearUpdatePointer('previous');
    ClearUpdatePointer('failed-version');
  end;
end;
