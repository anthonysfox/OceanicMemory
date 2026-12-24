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
for %%P in (earth earth120 earth60 geology geology60 geology120) do if /i "%~1"=="%%P" set "RES=-fullscreen -ResX=3840 -ResY=2160"
for %%P in (geologynative geologynative60 geologynative120 geologynativereview geologynativeprofile geologynativestress) do if /i "%~1"=="%%P" set "RES=-fullscreen -ResX=3840 -ResY=2160"
for %%P in (focus focus60 focus120 focusa focusb focusc focusd focus4k focus4kspot focusprofile focusstress focuscadence) do if /i "%~1"=="%%P" set "RES=-fullscreen -ResX=3840 -ResY=2160"
for %%P in (007 008 009 010 011 012 013 014 015 016 017 018 019 020 021 022 023 024 025 007-120 008-120 009-120 010-120 011-120 012-120 013-120 014-120 015-120 016-120 017-120 018-120 019-120 020-120 021-120 022-120 023-120 024-120 025-120 evolve evolve120 evolveprofile remember remember120 rememberprofile logic logic120 logic023) do if /i "%~1"=="%%P" set "RES=-fullscreen -ResX=3840 -ResY=2160"
for %%P in (earthprofile geologyprofile geostress) do if /i "%~1"=="%%P" set "RES=-windowed -ResX=3840 -ResY=2160"
if /i "%OM_4K%"=="1" set "RES=-windowed -ResX=3840 -ResY=2160"
set "HIDPI="
for %%P in (geologynative geologynative60 geologynative120 geologynativereview geologynativeprofile geologynativestress focus focus60 focus120 focusa focusb focusc focusd focus4k focus4kspot focusprofile focusstress focuscadence 007 008 009 010 011 012 013 014 015 016 017 018 019 020 021 022 023 024 025 007-120 008-120 009-120 010-120 011-120 012-120 013-120 014-120 015-120 016-120 017-120 018-120 019-120 020-120 021-120 022-120 023-120 024-120 025-120 evolve evolve120 evolveprofile remember remember120 rememberprofile logic logic120 logic023) do if /i "%~1"=="%%P" set "HIDPI=-ini:Engine:[/Script/Engine.UserInterfaceSettings]:bAllowHighDPIInGameMode=True"
rem In v1 only 019 to 025 have sound. They keep playing when another window has focus.
set "SOUND=-NoSound"
for %%P in (019 019-120 020 020-120 021 021-120 022 022-120 023 023-120 024 024-120 025 025-120 remember remember120 remember1080) do if /i "%~1"=="%%P" set "SOUND=-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0"
set "VIEW=-game %RES% -ForceRes -NoSplash %SOUND% -NoScreenMessages -NoLiveCoding %HIDPI%"
if /i "%~1"=="build" (
    call "%UE_ROOT%\Engine\Build\BatchFiles\Build.bat" OceanicMemoryEditor Win64 Development "-Project=%PROJECT%" -WaitMutex -NoHotReloadFromIDE -NoUBA
    exit /b
)
rem v3. The rock is carved and imported once, which takes about five minutes. The last step fills the shader cache.
if /i "%~1"=="v3assets" (
    uv run "%~dp0Tools\basalt_assets.py" || exit /b 1
    "%UE_BIN%\UnrealEditor-Cmd.exe" "%PROJECT%" -run=BasaltImport -unattended -NoCrashDialog -NoAnalytics -NoSplash -NoLiveCoding -AbsLog="%~dp0Saved\Logs\V3Import.log" || exit /b 1
    call "%~f0" v3warm 1
    call "%~f0" v3warm 2
    exit /b
)
rem Usage: v2 [1 monolith, 2 relief, 3 cycle] [extra cvars as "name=value,name=value"]
rem v2 and v3 are the same piece: the fractured rock of v3. v21 is the older one made of grains.
set "V2="
set "KIND="
for %%P in (v2 v3 v21) do (
    if /i "%~1"=="%%P" set "V2=%%P" & set "KIND=play"
    for %%K in (-1080 review profile warm) do if /i "%~1"=="%%P%%K" set "V2=%%P" & set "KIND=%%K"
)
if not defined V2 goto :notv2
set "EPOCH=3"
for %%E in (1 2 3) do if "%~2"=="%%E" set "EPOCH=%%E"
set "V2CVARS=om.Mode=9,r.Oceanic.Epoch=%EPOCH%,r.VSync=0,r.ScreenPercentage=100,r.Shadow.Virtual.Enable=1,gc.TimeBetweenPurgingPendingKillObjects=1800"
rem The plainest form of the temporal filter: as sharp here as the full one, for less than half its cost.
set "V2CVARS=%V2CVARS%,r.AntiAliasingMethod=4,r.TSR.History.ScreenPercentage=100,r.TSR.ShadingRejection.Flickering=0,r.TSR.RejectionAntiAliasingQuality=1,r.TSR.Resurrection=0,r.TSR.ReprojectionField=0,r.TSR.ThinGeometryDetection=0"
if /i "%V2%"=="v21" set "V2CVARS=om.Mode=8,r.Oceanic.Epoch=%EPOCH%,r.VSync=0,r.AntiAliasingMethod=0,gc.TimeBetweenPurgingPendingKillObjects=1800"
rem cmd splits plain arguments at "=" and ",", so the settings are read from the whole line.
set "V2LINE=%*"
set "V2LINE=%V2LINE:"=%"
set "V2EXTRA="
for /f "tokens=1,2*" %%A in ("%V2LINE%") do set "V2EXTRA=%%C"
if defined V2EXTRA set "V2CVARS=%V2CVARS%,%V2EXTRA%"
set "RES=-fullscreen -ResX=3840 -ResY=2160"
if "%KIND%"=="-1080" set "RES=-windowed -ResX=1920 -ResY=1080"
if "%KIND%"=="review" set "RES=-windowed -ResX=3840 -ResY=2160"
rem v2 has sound, and keeps playing when another window has focus. Reviews and timings are silent.
set "SOUND=-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0"
if "%KIND%"=="warm" set "RES=-windowed -ResX=3840 -ResY=2160"
for %%K in (review profile warm) do if "%KIND%"=="%%K" set "SOUND=-NoSound"
set "VIEW=-game %RES% -ForceRes -NoSplash %SOUND% -NoScreenMessages -NoLiveCoding -ini:Engine:[/Script/Engine.UserInterfaceSettings]:bAllowHighDPIInGameMode=True"
if "%KIND%"=="warm" (
    "%UE_BIN%\UnrealEditor-Cmd.exe" "%PROJECT%" %VIEW% -CurrentReview -DrawAll -Every=9999 -Until=60 -StartAt=60 -RenderOffscreen -unattended -NoCrashDialog -NoAnalytics "-dpcvars=%V2CVARS%" -AbsLog="%~dp0Saved\Logs\V3Warm%EPOCH%.log"
    exit /b
)
if "%KIND%"=="review" (
    "%UE_BIN%\UnrealEditor-Cmd.exe" "%PROJECT%" %VIEW% -CurrentReview -Every=900 -Until=900 -CaptureTag=%V2%-%EPOCH% -RenderOffscreen -unattended -NoCrashDialog -NoAnalytics "-dpcvars=%V2CVARS%" -AbsLog="%~dp0Saved\Logs\V2Review%EPOCH%.log"
    exit /b
)
if "%KIND%"=="profile" (
    "%UE_BIN%\UnrealEditor.exe" "%PROJECT%" %VIEW% -CurrentProfile -csvCaptureFrames=720 -csvCompression=0 -NoAnalytics "-dpcvars=%V2CVARS%" -ExecCmds="t.MaxFPS 60,r.GPUCsvStatsEnabled 1" -AbsLog="%~dp0Saved\Logs\V2Profile%EPOCH%.log"
    exit /b
)
"%UE_BIN%\UnrealEditor.exe" "%PROJECT%" %VIEW% "-dpcvars=%V2CVARS%" -ExecCmds="t.MaxFPS 60" -AbsLog="%~dp0Saved\Logs\V2.log"
exit /b
:notv2
set "MODE=0"
set "EARTH="
for %%P in (earth earth60 earth120 earth1080 earthprofile earthreview earthlong) do if /i "%~1"=="%%P" set "EARTH=1"
set "GEOLOGY="
for %%P in (geology geology60 geology120 geology1080 geologyprofile geologyreview geolong geostress geologynative geologynative60 geologynative120 geologynativereview geologynativeprofile geologynativestress geocheck) do if /i "%~1"=="%%P" set "GEOLOGY=1"
set "FOCUS="
for %%P in (focus focus60 focus120 focus1080 focusa focusb focusc focusd focusreview focuslong focus4k focus4kspot focusprofile focusstress focuscadence) do if /i "%~1"=="%%P" set "FOCUS=1"
set "EVOLVE="
set "STEP=0"
for %%P in (007 008 009 010 011 012 013 014 015 016 017 018 019 020 021 022 023 024 025) do (
    set /a STEP+=1
    if /i "%~1"=="%%P" call set "EVOLVE=%%STEP%%"
    if /i "%~1"=="%%P-120" call set "EVOLVE=%%STEP%%"
)
for %%P in (evolve evolve120 evolve1080 evolveprofile) do if /i "%~1"=="%%P" set "EVOLVE=11"
for %%P in (logic logic120 logic1080) do if /i "%~1"=="%%P" set "EVOLVE=18"
if /i "%~1"=="logic023" set "EVOLVE=17"
for %%P in (remember remember120 remember1080 rememberprofile score) do if /i "%~1"=="%%P" set "EVOLVE=13"
if /i "%~1"=="score020" set "EVOLVE=14"
if /i "%~1"=="score021" set "EVOLVE=15"
if /i "%~1"=="score022" set "EVOLVE=16"
if /i "%~1"=="score023" set "EVOLVE=17"
if /i "%~1"=="score024" set "EVOLVE=18"
if defined EVOLVE set /a EVOLVE+=4
if defined EVOLVE set "FOCUS=1"
if defined FOCUS set "GEOLOGY=1"
if defined GEOLOGY set "EARTH=1"
if /i "%~1"=="earthcheck" set "EARTH=1"
if defined EARTH set "MODE=7"
if /i "%~1"=="baseline" set "MODE=7"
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
if /i "%~1"=="evolveprofile" if "%~2"=="120" set "FPS=120"
if /i "%~1"=="rememberprofile" if "%~2"=="120" set "FPS=120"
for %%P in (earth120 geology120 geologynative120 focus120 evolve120 remember120 007-120 008-120 009-120 010-120 011-120 012-120 013-120 014-120 015-120 016-120 017-120 018-120 019-120 020-120 021-120 022-120 023-120 024-120 025-120 logic120) do if /i "%~1"=="%%P" set "FPS=120"
if /i "%~1"=="geologyprofile" if "%~2"=="120" set "FPS=120"
if /i "%~1"=="geologynativeprofile" if "%~2"=="120" set "FPS=120"
if /i "%~1"=="focusprofile" if "%~2"=="120" set "FPS=120"
if /i "%~1"=="focuscadence" if "%~2"=="120" set "FPS=120"
if /i "%~1"=="earthprofile" if "%~2"=="120" set "FPS=120"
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
if defined EARTH set "CONTROLS=om.Mode 7,om.Earth 3,om.Speed 0.35,om.BiomePeriod 90,om.GrainSize 0.85,om.DoF 1.25,r.VSync 0,r.AntiAliasingMethod 0"
if defined GEOLOGY set "CONTROLS=%CONTROLS%,om.Geology 4"
if defined FOCUS set "CONTROLS=%CONTROLS%,om.DoF 0.35,om.Focus 4"
rem The piece allocates almost nothing. Clean up every half hour instead of hitching each minute.
if defined EVOLVE set "CONTROLS=%CONTROLS%,om.Focus %EVOLVE%,gc.TimeBetweenPurgingPendingKillObjects 1800"
if /i "%~1"=="focusa" set "CONTROLS=%CONTROLS%,om.DoF 1.25,om.Focus 1"
if /i "%~1"=="focusb" set "CONTROLS=%CONTROLS%,om.Focus 2"
if /i "%~1"=="focusc" set "CONTROLS=%CONTROLS%,om.Focus 3"
if /i "%~1"=="focusd" set "CONTROLS=%CONTROLS%,om.Focus 4"
if /i "%~1"=="geostress" set "CONTROLS=%CONTROLS%,om.Speed 1,om.BiomePeriod 10,om.PigmentCount 1400000"
if /i "%~1"=="geologynativestress" set "CONTROLS=%CONTROLS%,om.Speed 1,om.BiomePeriod 10,om.PigmentCount 1400000"
if /i "%~1"=="focusstress" set "CONTROLS=%CONTROLS%,om.Speed 1,om.BiomePeriod 10,om.PigmentCount 1400000"
if not "%~3"=="" set "CONTROLS=%CONTROLS%,%~3"
set "SCORE_SECONDS=600"
if /i "%~1"=="score" if not "%~2"=="" set "SCORE_SECONDS=%~2"
if /i "%~1"=="score020" if not "%~2"=="" set "SCORE_SECONDS=%~2"
if /i "%~1"=="score021" if not "%~2"=="" set "SCORE_SECONDS=%~2"
if /i "%~1"=="score022" if not "%~2"=="" set "SCORE_SECONDS=%~2"
if /i "%~1"=="score023" if not "%~2"=="" set "SCORE_SECONDS=%~2"
if /i "%~1"=="score024" if not "%~2"=="" set "SCORE_SECONDS=%~2"
set "TAG_ARG="
if not "%~4"=="" set "TAG_ARG=-CaptureTag=%~4"
set "CAPTURE="
if /i "%~1"=="probe" set "CAPTURE=LiquidProbe"
if /i "%~1"=="clip" set "CAPTURE=LiquidClip"
if /i "%~1"=="long" set "CAPTURE=LiquidLong"
if /i "%~1"=="earthlong" set "CAPTURE=LiquidLong"
if /i "%~1"=="earthreview" set "CAPTURE=EarthReview"
if /i "%~1"=="baseline" set "CAPTURE=CheckBaseline"
if /i "%~1"=="geologyreview" set "CAPTURE=GeologyReview"
if /i "%~1"=="geolong" set "CAPTURE=LiquidLong"
if /i "%~1"=="earthcheck" set "CAPTURE=CheckEarth"
if /i "%~1"=="geocheck" set "CAPTURE=CheckGeo"
if /i "%~1"=="focusreview" set "CAPTURE=FocusReview"
if /i "%~1"=="focuslong" set "CAPTURE=LiquidLong"
if defined CAPTURE (
    "%UE_BIN%\UnrealEditor-Cmd.exe" "%PROJECT%" %VIEW% -CurrentReview -%CAPTURE% %TAG_ARG% -RenderOffscreen -NoVSync -unattended -NoCrashDialog -NoAnalytics -ExecCmds="%CONTROLS%" -AbsLog="%~dp0Saved\Logs\%CAPTURE%.log"
    exit /b
)
set "NATIVE_CAPTURE="
if /i "%~1"=="geologynativereview" set "NATIVE_CAPTURE=NativeRef"
if /i "%~1"=="focus4k" set "NATIVE_CAPTURE=Focus4K"
if /i "%~1"=="focus4kspot" set "NATIVE_CAPTURE=FocusSpot"
if defined NATIVE_CAPTURE (
    "%UE_BIN%\UnrealEditor.exe" "%PROJECT%" %VIEW% -CurrentReview -%NATIVE_CAPTURE% %TAG_ARG% -NoVSync -NoCrashDialog -NoAnalytics -ExecCmds="%CONTROLS%" -AbsLog="%~dp0Saved\Logs\%NATIVE_CAPTURE%.log"
    exit /b
)
set "CADENCE_WARMUP=240"
if "%FPS%"=="120" set "CADENCE_WARMUP=480"
if /i "%~1"=="focuscadence" (
    "%UE_BIN%\UnrealEditor.exe" "%PROJECT%" %VIEW% -FocusCadence -CadenceFps=%FPS% -CadenceWarmup=%CADENCE_WARMUP% -CadenceCount=10 %TAG_ARG% -NoVSync -NoCrashDialog -NoAnalytics -ExecCmds="t.MaxFPS %FPS%,%CONTROLS%" -AbsLog="%~dp0Saved\Logs\FocusCadence%FPS%.log"
    exit /b
)
if /i "%~1"=="review" (
    "%UE_BIN%\UnrealEditor-Cmd.exe" "%PROJECT%" %VIEW% -CurrentReview -RenderOffscreen -NoVSync -unattended -NoCrashDialog -NoAnalytics -ExecCmds="%CONTROLS%" -AbsLog="%~dp0Saved\Logs\CurrentReview.log"
    exit /b
)
if /i "%~1"=="geostress" (
    "%UE_BIN%\UnrealEditor-Cmd.exe" "%PROJECT%" %VIEW% -NoVSync -csvCaptureFrames=4200 -csvCompression=0 -ExitAfterCsvProfiling -unattended -NoAnalytics -ExecCmds="t.MaxFPS 60,r.GPUCsvStatsEnabled 1,%CONTROLS%" -AbsLog="%~dp0Saved\Logs\GeologyStress.log"
    exit /b
)
if /i "%~1"=="geologynativestress" (
    "%UE_BIN%\UnrealEditor.exe" "%PROJECT%" %VIEW% -NoVSync -csvCaptureFrames=4200 -csvCompression=0 -ExitAfterCsvProfiling -NoAnalytics -ExecCmds="t.MaxFPS 60,r.GPUCsvStatsEnabled 1,%CONTROLS%" -AbsLog="%~dp0Saved\Logs\GeologyNativeStress.log"
    exit /b
)
if /i "%~1"=="focusstress" (
    "%UE_BIN%\UnrealEditor.exe" "%PROJECT%" %VIEW% -NoVSync -csvCaptureFrames=4200 -csvCompression=0 -ExitAfterCsvProfiling -NoAnalytics -ExecCmds="t.MaxFPS 60,r.GPUCsvStatsEnabled 1,%CONTROLS%" -AbsLog="%~dp0Saved\Logs\FocusStress.log"
    exit /b
)
set "PROFILE_NAME="
if /i "%~1"=="earthprofile" set "PROFILE_NAME=Earth"
if /i "%~1"=="geologyprofile" set "PROFILE_NAME=Geology"
if defined PROFILE_NAME (
    "%UE_BIN%\UnrealEditor-Cmd.exe" "%PROJECT%" %VIEW% -NoVSync -CurrentProfile -csvCaptureFrames=720 -csvCompression=0 -unattended -NoAnalytics -ExecCmds="t.MaxFPS %FPS%,r.GPUCsvStatsEnabled 1,%CONTROLS%" -AbsLog="%~dp0Saved\Logs\%PROFILE_NAME%%FPS%.log"
    exit /b
)
set "NATIVE_PROFILE="
if /i "%~1"=="geologynativeprofile" set "NATIVE_PROFILE=GeologyNative"
if /i "%~1"=="focusprofile" set "NATIVE_PROFILE=Focus"
if /i "%~1"=="evolveprofile" set "NATIVE_PROFILE=Evolve"
if /i "%~1"=="rememberprofile" set "NATIVE_PROFILE=Remember"
if defined NATIVE_PROFILE (
    "%UE_BIN%\UnrealEditor.exe" "%PROJECT%" %VIEW% -NoVSync -CurrentProfile -csvCaptureFrames=720 -csvCompression=0 -NoAnalytics -ExecCmds="t.MaxFPS %FPS%,r.GPUCsvStatsEnabled 1,%CONTROLS%" -AbsLog="%~dp0Saved\Logs\%NATIVE_PROFILE%%FPS%.log"
    exit /b
)
rem 024 played by Logic on a Mac, or 023 with logic023. The name or address is remembered.
set "LOGIC="
for %%P in (logic logic120 logic1080 logic023 logictest) do if /i "%~1"=="%%P" set "LOGIC=1"
if defined LOGIC if not "%~2"=="" (>"%~dp0Saved\LogicMac.txt" echo %~2)
set "MAC="
if defined LOGIC if exist "%~dp0Saved\LogicMac.txt" set /p MAC=<"%~dp0Saved\LogicMac.txt"
if defined LOGIC if not defined MAC (
    echo Add the name or IP address of the Mac once, for example:  LivingCurrent.cmd logictest 192.168.1.20
    exit /b 1
)
if /i "%~1"=="logictest" (
    uv run "%~dp0Tests\logic_link.py" "%MAC%"
    exit /b
)
if defined LOGIC set "VIEW=%VIEW% -Logic=%MAC%"
set "SCORE="
if /i "%~1"=="score" set "SCORE=Score"
if /i "%~1"=="score020" set "SCORE=Score020"
if /i "%~1"=="score021" set "SCORE=Score021"
if /i "%~1"=="score022" set "SCORE=Score022"
if /i "%~1"=="score023" set "SCORE=Score023"
if /i "%~1"=="score024" set "SCORE=Score024"
if defined SCORE (
    "%UE_BIN%\UnrealEditor-Cmd.exe" "%PROJECT%" %VIEW% -RenderOffscreen -unattended -NoCrashDialog -NoAnalytics "-ScoreWav=%~dp0Saved\%SCORE%.wav" -ScoreSeconds=%SCORE_SECONDS% -ExecCmds="%CONTROLS%" -AbsLog="%~dp0Saved\Logs\%SCORE%.log"
    echo.
    echo Music saved to %~dp0Saved\%SCORE%.wav
    exit /b
)
set "PROFILE="
if /i "%~1"=="profile" (
    set "PROFILE=-CurrentProfile -csvCaptureFrames=720 -csvCompression=0 -unattended -NoAnalytics"
    set "CONTROLS=r.GPUCsvStatsEnabled 1,%CONTROLS%"
)
"%UE_BIN%\UnrealEditor.exe" "%PROJECT%" %VIEW% -ExecCmds="t.MaxFPS %FPS%,%CONTROLS%" %PROFILE%
