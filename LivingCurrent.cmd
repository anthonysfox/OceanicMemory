@echo off
setlocal
if not defined UE_ROOT set "UE_ROOT=D:\UE_5.9"
set "UE_BIN=%UE_ROOT%\Engine\Binaries\Win64"
set "PROJECT=%~dp0OceanicMemory.uproject"
set "RES=-windowed -ResX=1920 -ResY=1080"
if /i "%~1"=="pigment4k" set "RES=-fullscreen -ResX=3840 -ResY=2160"
if /i "%~1"=="pigmenthdr" set "RES=-fullscreen -ResX=3840 -ResY=2160"
if /i "%~1"=="pigmentoled" set "RES=-fullscreen -ResX=3840 -ResY=2160"
if /i "%~1"=="galaxy4k" set "RES=-fullscreen -ResX=3840 -ResY=2160"
if /i "%~1"=="galaxyoled" set "RES=-fullscreen -ResX=3840 -ResY=2160"
if /i "%~1"=="void4k" set "RES=-fullscreen -ResX=3840 -ResY=2160"
if /i "%~1"=="voidoled" set "RES=-fullscreen -ResX=3840 -ResY=2160"
if /i "%~1"=="galaxyvoid" set "RES=-fullscreen -ResX=3840 -ResY=2160"
if /i "%OM_4K%"=="1" set "RES=-windowed -ResX=3840 -ResY=2160"
set "VIEW=-game %RES% -ForceRes -NoSplash -NoSound -NoScreenMessages -NoLiveCoding"
if /i "%~1"=="build" (
    call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" OceanicMemoryEditor Win64 Development "-Project=%PROJECT%" -WaitMutex -NoHotReloadFromIDE -NoUBA
    exit /b
)
set "MODE=0"
if /i "%~1"=="matter" set "MODE=1"
if /i "%~1"=="liquid" set "MODE=4"
if /i "%~1"=="ocean" set "MODE=5"
if /i "%~1"=="cinematic" set "MODE=6"
if /i "%~1"=="pigment" set "MODE=7"
if /i "%~1"=="pigment4k" set "MODE=7"
if /i "%~1"=="pigmenthdr" set "MODE=7"
if /i "%~1"=="pigmentoled" set "MODE=7"
if /i "%~1"=="galaxy" set "MODE=7"
if /i "%~1"=="galaxy4k" set "MODE=7"
if /i "%~1"=="galaxyoled" set "MODE=7"
if /i "%~1"=="void" set "MODE=7"
if /i "%~1"=="void4k" set "MODE=7"
if /i "%~1"=="voidoled" set "MODE=7"
if /i "%~1"=="galaxyvoid" set "MODE=7"
if /i "%~1"=="clip" set "MODE=4"
if /i "%~1"=="long" set "MODE=4"
if /i "%~1"=="probe" set "MODE=4"
for %%M in (0 1 2 3 4 5 6 7) do if "%~2"=="%%M" set "MODE=%%M"
set "FPS=60"
if "%MODE%"=="6" set "FPS=30"
if /i "%~1"=="pigmentoled" set "FPS=120"
if /i "%~1"=="galaxyoled" set "FPS=120"
if /i "%~1"=="voidoled" set "FPS=120"
if /i "%~1"=="galaxyvoid" set "FPS=120"
set "HDR_CVARS=om.HDR 1,r.AllowHDR 1,r.HDR.EnableHDROutput 1,r.HDR.Display.OutputDevice 3,r.HDR.Display.ColorGamut 2,r.HDR.UI.CompositeMode 1,r.HDR.UI.Level 1.0,r.FullScreenMode 0"
set "CONTROLS=om.Mode %MODE%"
if /i "%~1"=="pigmenthdr" set "CONTROLS=%CONTROLS%,%HDR_CVARS%"
if /i "%~1"=="pigmentoled" set "CONTROLS=%CONTROLS%,%HDR_CVARS%,om.BoxTone 0.1,om.Glass 0.25,om.PigmentCount 3500000"
if /i "%~1"=="galaxy" set "CONTROLS=%CONTROLS%,om.Biome 6"
if /i "%~1"=="galaxy4k" set "CONTROLS=%CONTROLS%,om.Biome 6"
if /i "%~1"=="galaxyoled" set "CONTROLS=%CONTROLS%,om.Biome 6,%HDR_CVARS%,om.BoxTone 0.08,om.Glass 0.2,om.PigmentCount 3500000"
if /i "%~1"=="void" set "CONTROLS=%CONTROLS%,om.Box 0,om.Glass 0"
if /i "%~1"=="void4k" set "CONTROLS=%CONTROLS%,om.Box 0,om.Glass 0"
if /i "%~1"=="voidoled" set "CONTROLS=%CONTROLS%,%HDR_CVARS%,om.Box 0,om.Glass 0,om.PigmentCount 3500000"
if /i "%~1"=="galaxyvoid" set "CONTROLS=%CONTROLS%,om.Biome 6,%HDR_CVARS%,om.Box 0,om.Glass 0,om.PigmentCount 3500000"
if not "%~3"=="" set "CONTROLS=%CONTROLS%,%~3"
set "CAPTURE="
if /i "%~1"=="probe" set "CAPTURE=LiquidProbe"
if /i "%~1"=="clip" set "CAPTURE=LiquidClip"
if /i "%~1"=="long" set "CAPTURE=LiquidLong"
if defined CAPTURE (
    "%UE_BIN%\UnrealEditor-Cmd.exe" "%PROJECT%" %VIEW% -CurrentReview -%CAPTURE% -RenderOffscreen -NoVSync -unattended -NoCrashDialog -NoAnalytics -ExecCmds="%CONTROLS%" -AbsLog="%~dp0Saved\Logs\%CAPTURE%.log"
    exit /b
)
if /i "%~1"=="review" (
    "%UE_BIN%\UnrealEditor-Cmd.exe" "%PROJECT%" %VIEW% -CurrentReview -RenderOffscreen -NoVSync -unattended -NoCrashDialog -NoAnalytics -ExecCmds="%CONTROLS%" -AbsLog="%~dp0Saved\Logs\CurrentReview.log"
    exit /b
)
set "PROFILE="
if /i "%~1"=="profile" (
    set "PROFILE=-CurrentProfile -csvCaptureFrames=720 -csvCompression=0 -unattended -NoAnalytics"
    set "CONTROLS=r.GPUCsvStatsEnabled 1,%CONTROLS%"
)
"%UE_BIN%\UnrealEditor.exe" "%PROJECT%" %VIEW% -ExecCmds="t.MaxFPS %FPS%,%CONTROLS%" %PROFILE%
