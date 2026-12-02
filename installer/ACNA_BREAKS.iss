; ---------------------------------------------------------------------------
; ACNA BREAKS - ACNA Audio
; Installs the standalone application under Program Files\ACNA Audio\ACNA BREAKS
; and lets the user choose the VST3 folder (default Common Files\VST3).
;
; Build with scripts\package.ps1 (or: ISCC.exe installer\ACNA_BREAKS.iss)
; ---------------------------------------------------------------------------

#define AppName "ACNA BREAKS"
#ifndef AppVersion
  #define AppVersion "0.7.1"
#endif
#define AppPublisher "ACNA Audio"
#define AppId "{{7A1C4B2E-5D9F-43A8-B6C1-2F8E4D7A9B30}"
#define BuildDir "..\build\ACNABreaks_artefacts\Release"

[Setup]
WizardImageFile=..\Assets\acna-wizard.bmp
WizardSmallImageFile=..\Assets\acna-wizard-small.bmp
SetupIconFile=..\Assets\acna-audio.ico
AppId={#AppId}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={autopf}\ACNA Audio\{#AppName}
DefaultGroupName=ACNA Audio\{#AppName}
DisableProgramGroupPage=yes
DisableDirPage=no
OutputDir=..\dist
OutputBaseFilename=ACNA-BREAKS-Setup-{#AppVersion}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\ACNA BREAKS.exe
VersionInfoVersion={#AppVersion}.0
VersionInfoCompany={#AppPublisher}
VersionInfoDescription=ACNA BREAKS - jungle break sampler, tracker, tape machine, mutation lab and performance station
ShowLanguageDialog=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; Standalone application and documentation
Source: "{#BuildDir}\Standalone\ACNA BREAKS.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\docs\*"; DestDir: "{app}\docs"; Flags: ignoreversion recursesubdirs createallsubdirs

; VST3 bundle - the destination is chosen on the VST3 folder page
Source: "{#BuildDir}\VST3\ACNA BREAKS.vst3\*"; DestDir: "{code:GetVst3Folder}\ACNA BREAKS.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\ACNA BREAKS (Standalone)"; Filename: "{app}\ACNA BREAKS.exe"
Name: "{group}\Uninstall ACNA BREAKS"; Filename: "{uninstallexe}"
Name: "{autodesktop}\ACNA BREAKS"; Filename: "{app}\ACNA BREAKS.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\ACNA BREAKS.exe"; Description: "{cm:LaunchProgram,ACNA BREAKS}"; Flags: nowait postinstall skipifsilent

[Registry]
Root: HKLM; Subkey: "Software\ACNA Audio\ACNA BREAKS"; ValueType: string; ValueName: "InstallLocation"; ValueData: "{app}"; Flags: uninsdeletekey
Root: HKLM; Subkey: "Software\ACNA Audio\ACNA BREAKS"; ValueType: string; ValueName: "VST3Folder"; ValueData: "{code:GetVst3Folder}"

[Code]
var
  Vst3Page: TInputDirWizardPage;

procedure InitializeWizard;
begin
  Vst3Page := CreateInputDirPage(wpSelectDir,
    'Select VST3 Folder',
    'Where should ACNA BREAKS.vst3 be installed?',
    'Setup will create ACNA BREAKS.vst3 inside the folder you choose. The default is the shared VST3 folder scanned by most DAWs.',
    False, '');
  Vst3Page.Add('VST3 folder:');
  Vst3Page.Values[0] := ExpandConstant('{commonpf64}\Common Files\VST3');
end;

function GetVst3Folder(Param: String): String;
begin
  Result := Vst3Page.Values[0];
  if Result = '' then
    Result := ExpandConstant('{commonpf64}\Common Files\VST3');
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;

  if CurPageID = Vst3Page.ID then
  begin
    if CompareText(ExtractFileExt(Trim(Vst3Page.Values[0])), '.vst3') = 0 then
    begin
      MsgBox('Select the folder that contains your VST3 plugins, not the ACNA BREAKS.vst3 bundle itself.' + #13#10 + #13#10 +
             'ACNA BREAKS.vst3 will be created inside the selected folder.', mbError, MB_OK);
      Result := False;
    end;
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Folder: String;
begin
  if CurUninstallStep = usUninstall then
  begin
    if RegQueryStringValue(HKLM, 'Software\ACNA Audio\ACNA BREAKS', 'VST3Folder', Folder) then
      DelTree(AddBackslash(Folder) + 'ACNA BREAKS.vst3', True, True, True);
  end;
end;

