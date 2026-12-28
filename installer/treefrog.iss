; Inno Setup script of the TreeFrog Framework installer (Inno Setup 7)
;
; Contains the files built with the current and the previous version of Qt, and
; installs the ones for the Qt which the user specifies.
;
; Build:  create_installer.bat   builds TreeFrog into the stage folder, then this
;         ISCC.exe treefrog.iss  only this, from the existing stage folder
; Silent: <setup>.exe /VERYSILENT /SUPPRESSMSGBOXES /QTDIR=C:\Qt\6.11.1\msvc2022_64
;
; create_installer.bat passes the versions. The ones here are the defaults for
; compiling only this script.

#ifndef VERSION
  #define VERSION "2.13.0"
#endif
#ifndef QT_NEW
  #define QT_NEW "6.11"
#endif
#ifndef QT_PREV
  #define QT_PREV "6.10"
#endif

[Setup]
; Each version has its own AppId, so that several versions can be installed
AppId=TreeFrog Framework {#VERSION}
AppName=TreeFrog Framework
AppVersion={#VERSION}
AppVerName=TreeFrog Framework {#VERSION}
AppPublisher=TreeFrog Framework Project
AppPublisherURL=https://www.treefrogframework.org/
VersionInfoVersion={#VERSION}
LicenseFile=license.rtf
SetupIconFile=app.ico
UninstallDisplayIcon={app}\bin\treefrog.exe
OutputDir=Release
OutputBaseFilename=treefrog-{#VERSION}-msvc_64-setup
Compression=lzma2/max
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
; Users can create a folder in the root of the system drive by default, so no
; elevation is needed. /ALLUSERS installs for all users as administrator.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=commandline
; The folder can't be selected, because its path is embedded in tspawn.exe
DefaultDirName={sd}\TreeFrog\{#VERSION}
DisableDirPage=yes
DisableProgramGroupPage=yes
UsePreviousAppDir=no

[Files]
Source: "stage\Qt{#QT_NEW}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; Check: IsQtSeries('{#QT_NEW}')
Source: "stage\Qt{#QT_PREV}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; Check: IsQtSeries('{#QT_PREV}')

[Icons]
Name: "{autodesktop}\TreeFrog Prompt {#VERSION}"; Filename: "{sys}\cmd.exe"; Parameters: "/K {app}\bin\tfenv.bat"; WorkingDir: "{userdocs}"; Comment: "TreeFrog Framework Prompt"
Name: "{autoprograms}\TreeFrog Framework {#VERSION}\TreeFrog Prompt {#VERSION}"; Filename: "{sys}\cmd.exe"; Parameters: "/K {app}\bin\tfenv.bat"; WorkingDir: "{userdocs}"; Comment: "TreeFrog Framework Prompt"

[Code]
var
  QtDirPage: TInputDirWizardPage;
  QtBinDir: String;    // Folder containing qmake.exe and qtenv2.bat
  QtVersion: String;   // Such as 6.11.1
  QtSeries: String;    // QT_NEW or QT_PREV, empty if Qt is not found


function IsQtSeries(const Series: String): Boolean;
begin
  Result := (QtSeries = Series);
end;


// Asks qmake for the version of Qt. Returns False unless it is Qt for MSVC x64
function QueryQt(const BinDir: String; var Version: String): Boolean;
var
  Output: TExecOutput;
  I, ResultCode: Integer;
  Msvc: Boolean;
begin
  Result := False;
  Version := '';
  Msvc := False;

  if not FileExists(BinDir + '\qmake.exe') or not FileExists(BinDir + '\qtenv2.bat') then
    Exit;

  try
    if not ExecAndCaptureOutput(BinDir + '\qmake.exe', '-query', BinDir, SW_HIDE,
      ewWaitUntilTerminated, ResultCode, Output) or (ResultCode <> 0) then
      Exit;
  except
    Log('Failed to run qmake: ' + GetExceptionMessage);
    Exit;
  end;

  for I := 0 to GetArrayLength(Output.StdOut) - 1 do begin
    if Pos('QT_VERSION:', Output.StdOut[I]) = 1 then
      Version := Trim(Copy(Output.StdOut[I], Length('QT_VERSION:') + 1, MaxInt))
    else if Trim(Output.StdOut[I]) = 'QMAKE_XSPEC:win32-msvc' then
      Msvc := True;
  end;
  Log('Found Qt ' + Version + ' in ' + BinDir);
  Result := Msvc and (Version <> '');
end;


function SeriesOf(const Version: String): String;
begin
  if Pos('{#QT_NEW}.', Version) = 1 then
    Result := '{#QT_NEW}'
  else if Pos('{#QT_PREV}.', Version) = 1 then
    Result := '{#QT_PREV}'
  else
    Result := '';
end;


// Searches the folder and its subfolders for the newest supported Qt and sets
// it to the QtXxx variables. The Depth is 2 for C:\Qt\6.11.1\msvc2022_64
procedure SearchQt(const Dir: String; Depth: Integer);
var
  FindRec: TFindRec;
  Version: String;
  Packed, Best: Int64;
begin
  if QueryQt(Dir + '\bin', Version) then begin
    if (SeriesOf(Version) <> '') and StrToVersion(Version, Packed) then begin
      if (QtSeries = '') or (StrToVersion(QtVersion, Best) and (ComparePackedVersion(Packed, Best) > 0)) then begin
        QtBinDir := Dir + '\bin';
        QtVersion := Version;
        QtSeries := SeriesOf(Version);
      end;
    end;
    Exit;
  end;

  if (Depth > 0) and FindFirst(Dir + '\*', FindRec) then begin
    try
      repeat
        if (FindRec.Attributes and FILE_ATTRIBUTE_DIRECTORY <> 0) and (FindRec.Name <> '.') and (FindRec.Name <> '..') then
          SearchQt(Dir + '\' + FindRec.Name, Depth - 1);
      until not FindNext(FindRec);
    finally
      FindClose(FindRec);
    end;
  end;
end;


function FindQt(const Folder: String): Boolean;
var
  Dir: String;
begin
  QtBinDir := '';
  QtVersion := '';
  QtSeries := '';
  Dir := RemoveBackslashUnlessRoot(Trim(Folder));
  if CompareText(ExtractFileName(Dir), 'bin') = 0 then
    Dir := ExtractFileDir(Dir);
  if DirExists(Dir) then
    SearchQt(RemoveBackslash(Dir), 2);
  Result := (QtSeries <> '');
end;


procedure InitializeWizard;
var
  Dir: String;
begin
  QtDirPage := CreateInputDirPage(wpLicense, 'Select Qt Folder',
    'TreeFrog Framework requires Qt {#QT_NEW} or {#QT_PREV} for MSVC 64-bit.',
    'Specify the base folder of Qt, then click Next.' + #13#10 +
    'Example:  C:\Qt\{#QT_NEW}.0\msvc2022_64', False, '');
  QtDirPage.Add('');

  // Shows the Qt found in the default folder
  Dir := ExpandConstant('{param:QTDIR}');
  if Dir = '' then begin
    Dir := 'C:\Qt';
    if FindQt(Dir) then
      Dir := ExtractFileDir(QtBinDir);
  end;
  QtDirPage.Values[0] := Dir;
end;


// Also called in silent mode, where returning False aborts the setup
function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if CurPageID = QtDirPage.ID then begin
    Result := FindQt(QtDirPage.Values[0]);
    if not Result then
      SuppressibleMsgBox('Qt {#QT_NEW} or {#QT_PREV} for MSVC 64-bit was not found in the folder:' + #13#10#13#10 +
        QtDirPage.Values[0], mbError, MB_OK, IDOK);
  end;
end;


function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo,
  MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
begin
  Result := 'Destination location:' + NewLine + Space + ExpandConstant('{app}') + NewLine + NewLine +
    'Qt ' + QtVersion + ':' + NewLine + Space + ExtractFileDir(QtBinDir);
end;


// Sets the path of qtenv2.bat in tfenv.bat
function EditTfenv(const FileName: String): Boolean;
var
  Lines: TArrayOfString;
  I: Integer;
begin
  Result := False;
  if not LoadStringsFromFile(FileName, Lines) then
    Exit;

  for I := 0 to GetArrayLength(Lines) - 1 do begin
    // Not the last line, which clears the variable
    if Pos('set QTENV="', Lines[I]) = 1 then begin
      Lines[I] := 'set QTENV="' + QtBinDir + '\qtenv2.bat"';
      Result := True;
    end;
  end;
  // In the ANSI code page, which cmd.exe can read
  Result := Result and SaveStringsToFile(FileName, Lines, False);
end;


procedure CurStepChanged(CurStep: TSetupStep);
var
  Tfenv: String;
begin
  if CurStep = ssPostInstall then begin
    Tfenv := ExpandConstant('{app}\bin\tfenv.bat');
    if not EditTfenv(Tfenv) then
      SuppressibleMsgBox('The path of Qt could not be set. Edit QTENV in the file:' + #13#10 + Tfenv, mbError, MB_OK, IDOK);
  end;
end;
