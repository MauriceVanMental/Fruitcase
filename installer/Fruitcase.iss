; Fruitcase installer (Inno Setup 6). Build it with tools\package.cmd, which passes the version
; from CMakeLists.txt:  ISCC /DAppVersion=0.1.0 installer\Fruitcase.iss
; SPDX-License-Identifier: AGPL-3.0-or-later

#ifndef AppVersion
  #error AppVersion is not defined. Build with tools\package.cmd (it reads the version from CMakeLists.txt).
#endif
#ifndef AppStage
  #define AppStage "beta"
#endif
#if AppStage == ""
  #define AppVersionLabel AppVersion
#else
  #define AppVersionLabel AppVersion + " " + AppStage
#endif

#define Artefacts "..\build\src\plugin"

[Setup]
; AppId identifies the installation for upgrades and uninstall. Never change it.
AppId={{B9958812-6097-4B04-AC1B-B7D75F38B71A}
AppName=Fruitcase
AppVersion={#AppVersionLabel}
AppVerName=Fruitcase {#AppVersionLabel}
VersionInfoVersion={#AppVersion}
VersionInfoProductVersion={#AppVersion}
VersionInfoDescription=Fruitcase Setup
AppPublisher=Fruitcase
AppPublisherURL=https://github.com/MauriceVanMental/Fruitcase
AppSupportURL=https://github.com/MauriceVanMental/Fruitcase/issues
AppUpdatesURL=https://github.com/MauriceVanMental/Fruitcase/releases
; The plugins go to the system VST3/CLAP folders; {app} only holds the uninstaller and docs.
DefaultDirName={commonpf64}\Fruitcase
DisableDirPage=yes
DisableProgramGroupPage=yes
UninstallDisplayName=Fruitcase {#AppVersionLabel}
UninstallDisplayIcon={uninstallexe}
SetupIconFile=Fruitcase.ico
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
LicenseFile=..\LICENSE
InfoBeforeFile=BETA.txt
OutputDir=..\dist
OutputBaseFilename=Fruitcase-Setup-{#AppVersion}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
; Plugin DLLs are locked while a DAW has them loaded: offer to close such apps, never restart them.
; Inno Setup only checks .exe, .dll and .chm files by default, so the plugin extensions must be listed.
CloseApplications=yes
CloseApplicationsFilter=*.exe,*.dll,*.vst3,*.clap
RestartApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "VST3 and CLAP"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugins (C:\Program Files\Common Files\VST3)"; Types: full
Name: "clap"; Description: "CLAP plugins (C:\Program Files\Common Files\CLAP)"; Types: full

[Files]
; VST3 bundles (whole folder). Map files stay out of the installer.
Source: "{#Artefacts}\FruitcaseInstrument_artefacts\Release\VST3\Fruitcase Instrument.vst3\*"; DestDir: "{commoncf64}\VST3\Fruitcase Instrument.vst3"; Components: vst3; Excludes: "*.map,*.pdb"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Artefacts}\FruitcaseEffect_artefacts\Release\VST3\Fruitcase Effect.vst3\*"; DestDir: "{commoncf64}\VST3\Fruitcase Effect.vst3"; Components: vst3; Excludes: "*.map,*.pdb"; Flags: ignoreversion recursesubdirs createallsubdirs
; CLAP plugins
Source: "{#Artefacts}\FruitcaseInstrument_artefacts\Release\CLAP\Fruitcase Instrument.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap; Flags: ignoreversion
Source: "{#Artefacts}\FruitcaseEffect_artefacts\Release\CLAP\Fruitcase Effect.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap; Flags: ignoreversion
; Docs next to the uninstaller
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "BETA.txt"; DestDir: "{app}"; DestName: "README.txt"; Flags: ignoreversion

[Code]
// Mirrors src/flhost/FlInstall.cpp: registry "Install path" first, then Program Files\Image-Line\FL Studio*.
function IsFlFolder(const Path: String): Boolean;
begin
  Result := (Path <> '') and DirExists(AddBackslash(Path) + 'Plugins\Fruity');
end;

function RegistryHasFl(const Root: Integer): Boolean;
var
  Path: String;
begin
  Result := RegQueryStringValue(Root, 'SOFTWARE\Image-Line\Shared\Paths', 'Install path', Path)
            and IsFlFolder(Path);
end;

function FolderHasFl(const Base: String): Boolean;
var
  F: TFindRec;
begin
  Result := False;
  if FindFirst(AddBackslash(Base) + 'FL Studio*', F) then
  try
    repeat
      if ((F.Attributes and FILE_ATTRIBUTE_DIRECTORY) <> 0)
         and IsFlFolder(AddBackslash(Base) + F.Name) then
      begin
        Result := True;
        Exit;
      end;
    until not FindNext(F);
  finally
    FindClose(F);
  end;
end;

function FlStudioInstalled: Boolean;
begin
  Result := RegistryHasFl(HKLM64) or RegistryHasFl(HKCU)
            or FolderHasFl(ExpandConstant('{commonpf64}\Image-Line'))
            or FolderHasFl(ExpandConstant('{commonpf32}\Image-Line'));
end;

function InitializeSetup: Boolean;
begin
  Result := True;
  if not FlStudioInstalled then
    Result := SuppressibleMsgBox(
      'FL Studio was not found on this computer.' + #13#10 + #13#10 +
      'Fruitcase needs FL Studio installed (tested with FL Studio 2026); it ships no FL Studio plugins of its own. ' +
      'Continue anyway?', mbConfirmation, MB_YESNO, IDYES) = IDYES;
end;
