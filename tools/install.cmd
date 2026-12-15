@echo off
rem Copies the built VST3 and CLAP plugins into the system plugin folders. Run as administrator.
setlocal
set A=%~dp0..\build\src\plugin
net session >nul 2>&1 || (echo Please run this as administrator. & pause & exit /b 1)
for %%P in (Instrument Effect) do (
  xcopy /E /I /Y /Q "%A%\Fruitcase%%P_artefacts\Release\VST3\Fruitcase %%P.vst3" "%CommonProgramFiles%\VST3\Fruitcase %%P.vst3" >nul || exit /b 1
  if not exist "%CommonProgramFiles%\CLAP" mkdir "%CommonProgramFiles%\CLAP"
  copy /Y "%A%\Fruitcase%%P_artefacts\Release\CLAP\Fruitcase %%P.clap" "%CommonProgramFiles%\CLAP\" >nul || exit /b 1
)
echo Installed Fruitcase Instrument and Fruitcase Effect (VST3 + CLAP).
pause
