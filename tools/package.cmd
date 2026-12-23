@echo off
rem Builds Release (with tests) and the Windows installer dist\Fruitcase-Setup-<version>.exe.
rem Needs Inno Setup 6 (winget install --id JRSoftware.InnoSetup -e --scope user).
rem The version comes from project(Fruitcase VERSION x.y.z) in CMakeLists.txt.
setlocal
set ROOT=%~dp0..

set VER=
for /f "tokens=4 delims=() " %%v in ('findstr /b /c:"project(Fruitcase VERSION" "%ROOT%\CMakeLists.txt"') do set VER=%%v
if "%VER%"=="" (echo Could not read the version from CMakeLists.txt. & exit /b 1)

set ISCC=
for %%I in (ISCC.exe) do if not "%%~$PATH:I"=="" set "ISCC=%%~$PATH:I"
if "%ISCC%"=="" if exist "%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe" set "ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if "%ISCC%"=="" if exist "%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if "%ISCC%"=="" if exist "%ProgramFiles%\Inno Setup 6\ISCC.exe" set "ISCC=%ProgramFiles%\Inno Setup 6\ISCC.exe"
if "%ISCC%"=="" (echo Inno Setup 6 not found. Install it: winget install --id JRSoftware.InnoSetup -e --scope user & exit /b 1)

rem JUCE generates each target's version resource only once, so a version bump wouldn't reach the DLLs: remove them first.
for /r "%ROOT%\build" %%f in (*_resources.rc) do if exist "%%f" del "%%f"

echo === Building Fruitcase %VER% (Release) ===
call "%~dp0build.cmd" Release || (echo Build or tests failed. & exit /b 1)

echo === Packaging ===
"%ISCC%" /Q /DAppVersion=%VER% "%ROOT%\installer\Fruitcase.iss" || (echo ISCC failed. & exit /b 1)
echo Created dist\Fruitcase-Setup-%VER%.exe
