@ECHO OFF
@setlocal
::
:: Builds TreeFrog with the current and the previous version of Qt, and creates
:: the setup EXE with Inno Setup 7.
::
:: Edit these lines on release.
::
set VERSION=2.13.0
set QT_NEW=6.11.1
set QT_PREV=6.10.3
set VCVARSALL="C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat"
set QTBASE=C:\Qt
set TFDIR=C:\TreeFrog\%VERSION%
set BASEDIR=%~dp0

:: Major and minor versions of Qt, such as 6.11
for /f "tokens=1,2 delims=." %%a in ("%QT_NEW%") do set QT_NEW_SERIES=%%a.%%b
for /f "tokens=1,2 delims=." %%a in ("%QT_PREV%") do set QT_PREV_SERIES=%%a.%%b

:: Finds the compiler of Inno Setup before the long build
set ISCC=
for %%d in ("%LOCALAPPDATA%\Programs" "%ProgramFiles%" "%ProgramFiles(x86)%") do (
  if not defined ISCC if exist "%%~d\Inno Setup 7\ISCC.exe" set "ISCC=%%~d\Inno Setup 7\ISCC.exe"
)
if not defined ISCC (
  echo Inno Setup 7 not found
  goto :error
)

if exist "%BASEDIR%stage" rmdir /s /q "%BASEDIR%stage"

call :build "%QTBASE%\%QT_NEW%\msvc2022_64\bin\qtenv2.bat"  %QT_NEW_SERIES%
if ERRORLEVEL 1 goto :error
call :build "%QTBASE%\%QT_PREV%\msvc2022_64\bin\qtenv2.bat"  %QT_PREV_SERIES%
if ERRORLEVEL 1 goto :error

"%ISCC%" /Qp /DVERSION=%VERSION% /DQT_NEW=%QT_NEW_SERIES% /DQT_PREV=%QT_PREV_SERIES% "%BASEDIR%treefrog.iss"
if ERRORLEVEL 1 goto :error

echo.
echo Creating setup files ... Completed
pause
exit /b 0


:error
echo.
echo Bat Error!!!
echo.
pause
exit /b 1


:: Builds and installs TreeFrog to TFDIR, and copies it to the stage folder
:: %1: path of qtenv2.bat   %2: version of Qt
:build
@setlocal
if not exist %1 (
  echo File not found %1
  exit /b 1
)

:: Clear environment variables
set VCToolsVersion=
set VSINSTALLDIR=
set VisualStudioVersion=
set INCLUDE=
set LIB=
set PATH=C:\WINDOWS\system32;C:\WINDOWS

call %VCVARSALL% amd64
call %1
if exist "%TFDIR%" rmdir /s /q "%TFDIR%"
cd /D "%BASEDIR%"
call ..\compile_install.bat
if ERRORLEVEL 1 exit /b 1
del /q "%TFDIR%\bin\*.pdb" >nul 2>&1

:: The exit codes of robocopy less than 8 mean success
robocopy "%TFDIR%" "%BASEDIR%stage\Qt%2" /MIR /NFL /NDL /NJH /NP
if ERRORLEVEL 8 exit /b 1
exit /b 0
