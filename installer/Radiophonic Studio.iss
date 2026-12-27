; Makes the installer. Run "Make installer.bat", which builds everything first.
; For the current user only, so it needs no administrator rights.
#define Name "Radiophonic Studio"
#define Built "..\build\full"
#define Version GetVersionNumbersString(Built + "\RadiophonicStudioApp_artefacts\Release\Radiophonic Studio.exe")
#define Short Copy(Version, 1, RPos(".", Version) - 1)

[Setup]
AppId={{6B1C2C0E-6D0B-4E0B-9B59-2E1D1C7F0A63}
AppName={#Name}
AppVersion={#Short}
AppPublisher=Radiophonic Studio Project
VersionInfoVersion={#Version}
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
DefaultDirName={autopf}\{#Name}
DisableProgramGroupPage=yes
DisableDirPage=no
UninstallDisplayIcon={app}\{#Name}.exe
SetupIconFile={#Built}\RadiophonicStudioApp_artefacts\JuceLibraryCode\icon.ico
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
; Never close Cubase or the app for anyone: say what to close instead (see PrepareToInstall).
CloseApplications=no
OutputDir={#Built}\installer
OutputBaseFilename={#Name} {#Short} setup

[Types]
Name: full; Description: "The app and the plugins for Cubase"
Name: app; Description: "The app only"
Name: plugins; Description: "The plugins only"
Name: custom; Description: "Choose"; Flags: iscustom

[Components]
Name: app; Description: "Radiophonic Studio, the app"; Types: full app
Name: effect; Description: "Radiophonic Studio, VST3 effect"; Types: full plugins
Name: instrument; Description: "Radiophonic Studio Instrument, VST3 instrument"; Types: full plugins

[Tasks]
Name: desktop; Description: "Put a shortcut on the desktop"; Components: app; Flags: unchecked

[Files]
Source: "{#Built}\RadiophonicStudioApp_artefacts\Release\{#Name}.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion
Source: "..\manual\{#Name} Manual.pdf"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "..\NOTICE"; DestDir: "{app}"; DestName: "NOTICE.txt"; Flags: ignoreversion
Source: "{#Built}\RadiophonicStudio_artefacts\Release\VST3\{#Name}.vst3\*"; DestDir: "{code:Vst3}\{#Name}.vst3"; Components: effect; Flags: ignoreversion recursesubdirs
Source: "{#Built}\RadiophonicStudioInstrument_artefacts\Release\VST3\{#Name} Instrument.vst3\*"; DestDir: "{code:Vst3}\{#Name} Instrument.vst3"; Components: instrument; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{autoprograms}\{#Name}"; Filename: "{app}\{#Name}.exe"; Components: app
Name: "{autoprograms}\{#Name} Manual"; Filename: "{app}\{#Name} Manual.pdf"
Name: "{autodesktop}\{#Name}"; Filename: "{app}\{#Name}.exe"; Tasks: desktop

[Run]
Filename: "{app}\{#Name}.exe"; Description: "Open Radiophonic Studio"; Components: app; Flags: nowait postinstall skipifsilent
Filename: "{app}\{#Name} Manual.pdf"; Description: "Read the manual"; Flags: shellexec nowait postinstall skipifsilent unchecked

[Code]
{ The user's own VST3 folder, where Cubase looks. /VST3DIR=folder changes it, for tests. }
function Vst3(Param: String): String;
begin
  Result := ExpandConstant('{param:VST3DIR|{usercf}\VST3}');
end;

{ Opens a file for writing without changing it: this fails while a program is using it. }
function IsBusy(const Path: String): Boolean;
var F: TFileStream;
begin
  Result := False;
  if not FileExists(Path) then Exit;
  try
    F := TFileStream.Create(Path, fmOpenReadWrite); F.Free;
  except
    Result := True;
  end;
end;

function WhatIsBusy: String;
var Inside: String;
begin
  Result := ''; Inside := '\Contents\x86_64-win\';
  if IsBusy(ExpandConstant('{app}\{#Name}.exe')) then Result := 'Radiophonic Studio is open. Save your work and close it'
  else if IsBusy(Vst3('') + '\{#Name}.vst3' + Inside + '{#Name}.vst3') or IsBusy(Vst3('') + '\{#Name} Instrument.vst3' + Inside + '{#Name} Instrument.vst3') then
    Result := 'Cubase, or another program, is using the plugins. Save your work and close it';
end;

{ Before anything is copied, so that it is all replaced or nothing is. }
function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := WhatIsBusy;
  if Result <> '' then Result := Result + ', then run this installer again. Nothing has been changed.';
end;

function InitializeUninstall: Boolean;
var Busy: String;
begin
  Busy := WhatIsBusy; Result := Busy = '';
  if not Result then SuppressibleMsgBox(Busy + ', then uninstall again. Nothing has been removed.', mbInformation, MB_OK, IDOK);
end;
