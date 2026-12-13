@echo off
setlocal
for %%I in ("%~dp0..\..\unreal\CarSim") do set "PROJECT=%%~fI"
if not defined UE_ENGINE_ROOT set "UE_ENGINE_ROOT=%ProgramFiles%\Epic Games\UE_5.8"
set "BUILD=%UE_ENGINE_ROOT%\Engine\Build\BatchFiles\Build.bat"
set "EDITOR=%UE_ENGINE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe"
set "UAT=%UE_ENGINE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat"

if /i "%~1"=="build" goto build
set "MODE="
if /i "%~1"=="hill" set "MODE=-CarHillClimb"
if /i "%~1"=="garage" goto launch
if /i "%~1"=="package" goto launch
if defined MODE goto launch
echo Usage: VehicleLab.cmd build ^| garage ^| hill ^| package
exit /b 2

:build
if not exist "%BUILD%" goto engine_missing
call "%BUILD%" CarSimEditor Win64 Development -Project="%PROJECT%\CarSim.uproject" -WaitMutex -NoHotReloadFromIDE
exit /b %errorlevel%

:launch
set "CONTENT=%PROJECT%\Content\VehicleLab"
if not exist "%CONTENT%\Maps\TestPad.umap" goto content_missing
if not exist "%CONTENT%\SK_Midnight.uasset" goto content_missing
if not exist "%CONTENT%\HillClimb\MountWashington.umap" goto content_missing
if not exist "%EDITOR%" goto engine_missing
if not exist "%PROJECT%\Binaries\Win64\UnrealEditor-CarSim.dll" (
  call :build
  if errorlevel 1 exit /b 1
)
if /i "%~1"=="package" goto package
"%EDITOR%" "%PROJECT%\CarSim.uproject" -game -windowed -ResX=1440 -ResY=900 -nosplash %MODE%
exit /b %errorlevel%

:package
if not exist "%UAT%" goto engine_missing
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
if not exist "%ROOT%\Mapping\road-and-buildings.json" (
  echo Copy Mapping\road-and-buildings.json from the full project ZIP before packaging. 1>&2
  exit /b 1
)
set "OUT=%ROOT%\builds\windows"
call "%UAT%" BuildCookRun -project="%PROJECT%\CarSim.uproject" -platform=Win64 -clientconfig=Shipping -target=CarSim -build -cook -stage -pak -iostore -compressed -package -prereqs -archive -archivedirectory="%OUT%" -nodebuginfo -nop4 -unattended
if errorlevel 1 exit /b %errorlevel%
if not exist "%OUT%\CarSim.exe" exit /b 1
if not exist "%OUT%\Mapping" mkdir "%OUT%\Mapping" || exit /b 1
copy /y "%ROOT%\Mapping\road-and-buildings.json" "%OUT%\Mapping\" >nul || exit /b 1
copy /y "%ROOT%\CREDITS.md" "%OUT%\" >nul || exit /b 1
copy /y "%ROOT%\Runtime-terms.txt" "%OUT%\" >nul || exit /b 1
exit /b 0

:engine_missing
echo Unreal Engine 5.8 was not found. Set UE_ENGINE_ROOT to the folder containing Engine. 1>&2
exit /b 1

:content_missing
echo Missing Vehicle Lab content. See platforms\windows\README.md before launching. 1>&2
exit /b 1
