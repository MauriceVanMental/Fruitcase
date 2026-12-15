@echo off
rem Configure, build and test Fruitcase on Windows (MSVC + Ninja). Usage: tools\build.cmd [Release|Debug] [-v] [trace]
rem Quiet by default: full output goes to build\logs\{configure,build,test}.log; -v (or "verbose") prints everything.
rem "trace" builds in the developer-only trace log (src\plugin\Trace.h); every other build switches it off.
setlocal
set "ROOT=%~dp0.."
set CFG=
set VERBOSE=0
set TRACE=OFF
:args
if "%~1"=="" goto argsdone
if /i "%~1"=="-v" (set VERBOSE=1) else if /i "%~1"=="verbose" (set VERBOSE=1) else if /i "%~1"=="trace" (set TRACE=ON) else set CFG=%~1
shift
goto args
:argsdone
if "%CFG%"=="" set CFG=Release
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set VS=%%i
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "PATH=%ProgramFiles%\CMake\bin;%LOCALAPPDATA%\Microsoft\WinGet\Links;%PATH%"
if "%VERBOSE%"=="1" goto verbose

set "LOGDIR=%ROOT%\build\logs"
if not exist "%LOGDIR%" mkdir "%LOGDIR%"
cmake -S "%ROOT%" -B "%ROOT%\build" -G Ninja -DCMAKE_BUILD_TYPE=%CFG% -DFRUITCASE_TRACE=%TRACE% > "%LOGDIR%\configure.log" 2>&1
if errorlevel 1 (
  echo configure FAILED, full log: %LOGDIR%\configure.log
  findstr /i /c:"error" "%LOGDIR%\configure.log"
  exit /b 1
)
if "%TRACE%"=="ON" (echo configure OK - TRACE BUILD, not for release) else echo configure OK
cmake --build "%ROOT%\build" > "%LOGDIR%\build.log" 2>&1
if errorlevel 1 (
  echo build FAILED, full log: %LOGDIR%\build.log
  findstr /i /c:"FAILED:" /c:"error" "%LOGDIR%\build.log"
  exit /b 1
)
echo build OK
ctest --test-dir "%ROOT%\build" --output-on-failure > "%LOGDIR%\test.log" 2>&1
if errorlevel 1 (
  echo tests FAILED, full log: %LOGDIR%\test.log
  type "%LOGDIR%\test.log"
  exit /b 1
)
findstr /c:"tests passed" "%LOGDIR%\test.log"
exit /b 0

:verbose
cmake -S "%ROOT%" -B "%ROOT%\build" -G Ninja -DCMAKE_BUILD_TYPE=%CFG% -DFRUITCASE_TRACE=%TRACE% || exit /b 1
cmake --build "%ROOT%\build" || exit /b 1
ctest --test-dir "%ROOT%\build" --output-on-failure
