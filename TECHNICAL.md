# Oceanic Memory

UE 5.9.0, Win64 Development Editor, DX12 SM6. The launcher defaults to `D:\UE_5.9`. Set `UE_ROOT` to use another 5.9 installation.

## v3

`om.Mode 9` runs `ASandstoneStage` (`Sandstone.cpp`) as a native scene: two meshes, one movable directional light, and a view extension (`SandstoneRender.cpp`) that simulates before the scene and lays water, grains and smoke over it.

- **Assets:** `v3assets` runs `Tools/sandstone_assets.py`, which writes to `Intermediate/OceanicV3`, then the `SandstoneImport` commandlet, which fills `Content/OceanicV3`. Both are ignored by git. `-Only=volume|meshes|materials` imports a part, and `-Mesh=Monolith|Sea` one mesh. After changing `SandRock.ush` or `SandSea.ush`, import the materials again.
- **Body:** one Nanite mesh and the volume `T_Body`: distance to the crust, then how far each of two fronts must travel to reach that place. The material marches through what has gone and moves the pixel's depth to the wall it finds. In Nanite's shading pass the position it is given is already that wall. `moored_together` in the generator repeats the sum in `SandGone`, so change them together or stones may hang loose.
- **Bed:** a 1536 × 912 simulation. `State` is the thread, tint, fluidity and speed. `Topo` is the height, openness, shadow and crest, and is what remembers. It casts no shadow map, because `SandSim.usf` traces its own. While both forms show, each tile of the bed updates every other frame.
- **Grains:** 120,000 sand, 40,000 grit and 6,000 smoke, each living a few seconds.
- **Slow cycles:** erosion 211 s, tide 149 s, pose 1877, 3613 and 4451 s.
- **Speed:** `r.Nanite.ComputeRasterization 0`, set in `BeginPlay`, takes the open body from 14.3 to 6.5 ms.
- **Launch:** `v3 [1|2|3]` as for v2 below, with the same suffixes and keys. `v21` is the older piece. For true 4K, fullscreen must be started without `-unattended`. Timing runs log their real size.
- **Tests:** `r.Oceanic.MonolithWeightOverride` holds a blend, and `r.Sandstone.Travel` holds the front.

## v2.1

`om.Mode 8` runs `TidalMonolith.usf` through `FTidalState::Render`. Old modes are untouched, and world rendering is off only in this mode.

- **Each 1/30 s:** the 96³ fluid (Water, Divergence, 14 Pressure steps, Project), Carry (how far the fluid has displaced matter), Bathymetry (2048 × 1152 `RG32F` memory of old waves), Seabed (the relief's height and overhang), Form (288 × 192 × 160 signed distance of the monolith and its rift, refreshed in four slabs, one per tick, on a displayed frame without a tick when there is one), then Step for body grains and Silt. Place sets the grains on the surface at the start.
- **Each frame:** Deposit into 128³, three blurs, two halvings, Light (shadow and openness), opaque beads into a G-buffer, Skin and Smooth (large-scale normals from the filtered half-size depth), Shade, Resolve, smoke at a third of the size, Veil (lays it over the picture and gives it a lit side), grit at full size, then Finish with dithering. Silt never enters the history.
- **Clock:** `FOceanicChronometer` holds seconds in double precision and reads every slow cycle from them: the stone's movements (211 s, varied by 25%, ending in 60 to 90 s of rest), the water's (149 s, ending in 20 to 35 s), the light's circle (1151 s), the water's thickness and eddy size (1877 s), the palette (2837 s) and the two forms (3613 s). Each is a pure function of the time, so nothing accumulates.
- **Movements:** a canyon stays where it opened until it has closed. It opens from one place and closes back to it, and it is shut before the body comes apart. At most four ticks run per frame, so time lost in a stall is dropped.
- **Readings:** after each tick, ReadWater and ReadBed total the shear, energy and crest cover into 32 numbers. `FTidalTelemetry` copies them back through a ring of six and only opens a copy the card has finished, so nothing waits. `-Soak` also checks every grain, cell and pixel.
- **Sound:** `FScoreInput::bTide` selects `ComposeTide` and `Bed` in `Nocturne.cpp`. The floor is noise in narrow bands on D and A (stone) or G and D (water). The silt rises over 1.5 s and falls over 4 s with the peak shear. The piano is voice 5, a softer felt than the one 021 to 024 use, with a wooden knock. `om.Sound` sets the loudness, 0 is silent.
- **Recording the sound:** `-TidalLog=file -LogEvery=n` writes the readings during a review. `-TidalScore=file.wav -TidalFrom=file` plays a log back as a WAV without drawing, and `-Stems` adds each layer alone. All paths are inside `Saved`.
- **Silt:** 300,000 grains, 32% of them smoke. `Mass` is where a grain came from: 0 canyon, 1 seabed, 2 matter between the forms. The way home pulls equally on x, y and z. No force may depend on height alone, or silt gathers in a level line.
- **Seabed channels:** height, motion, sheet number, lip. Motion turns rock to satin and reveals the mineral.
- **Bathymetry decay:** `exp(-ln(2) * dt / HalfLife)`.
- **G-buffer:** each pixel's own bead normal, radius and grain seed, then motion with the surface normal. `MacroNormalBlend` mixes the two normals.
- **Color:** `Mineral` in `TidalMonolith.cpp` blends the palettes and hands four tints to the shaders. Shade picks strata from the depth inside the canyon, and from the sheet number `crests` writes to the seabed.
- **Canyon floor:** a grain more than 0.02 from its spot slides to the first surface in front of that spot. Without this they stay on the walls.
- **Launch:** `v2 [1|2|3] ["name=value,name=value"]` is native 4K60. `v2-1080` is a window, `v2review` saves one 4K still offscreen at 30 s, `v2profile` records 720 frames to CSV in `%LOCALAPPDATA%\UnrealEngine\5.9\Saved\Profiling\CSV` and exits.
- **Keys:** `1` monolith, `2` relief, `3` breathing cycle, `Space` pause, `R` pulse, `S` PNG to Saved/OceanicCaptures, `H` overlay with the time, moving or resting, and how far the rift is open, `P` toggles `stat unit` and writes one `ProfileGPU` table to Saved/Logs/V2.log. `G` switches grayscale.
- **Settings:** `r.Oceanic.` Epoch, MonolithWeightOverride, MorphSeconds (90), HalfLifeSeconds (1200), TimeScale (0 to 8), Grains, Silt, GrainSize, MacroNormalBlend, ShadowDensity, ContactShadow, BedLuminance, Exposure, Sheen, NewFrame, Grayscale, Palette (0 to 4, or -1 to drift). Changing Grains or Silt starts the piece again.
- **Review arguments:** `-CurrentReview -StartAt= -Every= -Until= -Burst= -PulseFrame= -ReviewFps= -CaptureTag= -MorphAt=frame -MorphTo=1|2 -DrawAll`. Set the mode with `-dpcvars=om.Mode=8,...`, since `-ExecCmds` arrives after the first frame.

## Live keys

`-Logic=host[:port]` with 023 or 024 replaces the built-in sound with `FLiveKeys`, a thread that speaks Apple's network MIDI session protocol over two UDP sockets. It invites the Mac on the control port and the data port above it, keeps the clocks in step, and sends RTP MIDI without a recovery journal, so each release and pedal lift is sent twice, 100 ms apart. It looks the name up again and rejoins after a goodbye or 35 s without an answer. `FNocturne::Advance` runs the solo composer without synthesis and follows the same note and pedal rules as `WriteMidi`. The piece starts at the first connection. `Tests/logic_link.py` is a separate small client for trying the link. `Tests/check.py logic` compares what an independent receiver hears with the MIDI file. A key struck again is released 20 ms early in the file and at the new strike live.

## Prototype 025

`om.Focus 23` (Pass 30) compiles `DeepMemory.usf` with `WATER_MEMORY` set to 2, so 018 to 024 keep their own code. A grain's landscape number now means its chapter. `habitOf` says which old landscape each chapter moves like, and `lifeStops` mixes its color ramp and light from the five colors in `LifeColors`. `GeologyScore` sets `Life`: this palette, the last, the chapter and the next. `om.Life` pins a palette from 1 to 6. The preset's `om.BiomePeriod 90` becomes 52.5 seconds a chapter.

## Prototype 024

`om.Focus 22` (Pass 29) adds `FScoreInput::bLonger`, which uses `FNocturne::ComposeLonger`. `TurnLong` is 8 bars, or 4 when less than 11 bars remain before the dark. `Second()` is the second tune. `om.ReturnPeriod` is multiplied by 4/3 for this version only, so its default is 88 simulated seconds. The first return stays at 40. At `om.ReturnPeriod 49.5` the picture is 020's pixel for pixel. `Tests/check.py music024` shares its checks with `music023` and allows more notes and longer stretches.

## Prototype 023

`om.Focus 21` (Pass 28) sets `FScoreInput::bSolo` and uses `FNocturne::ComposeSolo`. `Way` is how the piano is played in this bar and `TurnRest` how many bars it rests afterwards. `WriteMidi` writes one track when only the piano plays, and holds the pedal into each rest. `Tests/check.py music023` checks each quiet, the number of rests, the longest stretch without one, and that a tune never runs into the settling.

## Prototype 022

`om.Focus 20` (Pass 27) sets `FScoreInput::bSpare` and uses `FNocturne::ComposeSpare`. `Orders` sets who plays in each four-bar turn. Every bar is exactly four beats at 54, so `WriteMidi` lines up with a music program's bars. It writes one track per instrument from `FNocturne::Notes`, which is only filled while a score is being written. `Tests/check.py music022` also checks how long the piano rests, how level the music is, and that a MIDI file was written.

## Prototype 021

`om.Focus 19` (Pass 26) sets `FScoreInput::bTheme`, which sends each bar to `FNocturne::ComposeTheme` instead of `Compose`. 019 and 020 still write identical samples. Tunes are stored in steps of the key and handed out a bar at a time, so they follow the bar's real length and chord. `Walks` holds the chords and bass, `Theme` and `Variation` the tune, `Masks` the density of the left hand. Voice 3 is the closer piano. Ten minutes take about 20 s to render, roughly 3.5% of real time. `Tests/check.py music021` applies the checks of 020 and also looks for gaps in the left hand, tunes that overlap, and phrases without the sigh.

## Prototype 020

`om.Focus 18` (Pass 25) draws the same picture as 019 and sets `FScoreInput::bCadence`. All of its music sits behind that flag, so 019 writes the same samples as before. In `FNocturne::Compose`, section 5 is the close: four bars, one chord each, started when the coming quiet is four bars away. `CommonTone` picks the held note from the resting chords of the present key and of the key at the next return, which `Score` looks up ahead of time as `Returning`. `Tests/check.py music020` renders three seeds and checks every quiet.

## Prototypes 018 and 019

`018` and `019` launch at native 4K60, `-120` raises the cap, and `remember`, `remember120` and `remember1080` are 019. In the console they are `om.Focus 16` and `17` (Pass 23 and 24). Both draw the same picture.

- **Schedule:** `Remembrance.h` holds `FRemembrance`, a pure function of simulated time and seed. It says which memory leaves, which arrives, and how strong the quiet, sparks and water event are. The picture and the music both read it.
- **Choosing a shape:** once per simulated second in the choosing window, stage 15 writes a 64 × 36 view of the density. `FSilhouette::Judge` reads it on the CPU and scores separate bodies by clarity, size, hooks and hollows, distance from the frame edge, and difference from what is already kept. The answer is always applied 20 ticks later, so a seed keeps the same shapes at any frame rate.
- **Keeping it:** stage 20 records up to four real grains per 128³ cell. Stages 16–19 count the body left to right, upward and inward, then give every grain a place in that order. The same grain holds a comparable place in each shape, which is what lets one flow into another. Five shapes are held in one buffer.
- **Returning:** grains sleep as they die while the water thins, and wake inside the shape. The current still moves the target and part of the shape is always missing. The result is surveyed at its peak and replaces 42% of the memory's grains.
- **Separate compilation:** all of it sits behind the `WATER_MEMORY` permutation in `DeepMemory.usf`. The preprocessed source for 007–017 is unchanged.
- **Music:** `Nocturne.cpp` composes one bar at a time and synthesizes it on the audio thread. The landscape sets the key and tone, `FRemembrance` sets the form, and stillness, breath, warmth and the hour shape density and brightness. `Remembered()` applies one lasting change to a phrase for each return. It uses about 3% of real time on one core.
- **Sound switches:** every other preset, and every capture and profile, still passes `-NoSound`. 019 keeps playing when its window loses focus.
- **Measuring at a moment:** `-From=40` runs quickly to that simulated second before a cadence capture or CSV profile starts.

## Prototypes 007–017

`.\LivingCurrent.cmd evolve` launches 017 at native fullscreen 4K60, `evolve120` at 120 and `evolve1080` in a window. `007` to `017` launch single steps, and `-120` after the number raises the cap. In the console `om.Focus 5` to `15` selects the same steps. Changing step resets the simulation. [EVOLUTION.md](EVOLUTION.md) lists the settings.

- **Shaders:** `Shaders/DeepMemory.usf` holds 007 onward. `PigmentMemory.usf` is byte for byte what it was at `last-seen-006`. Adding branches to the shared file changed how the compiler ordered 006's arithmetic, and the fluid amplified that into a different picture. Keep new work out of the old file.
- **Resolve (007):** a 16-sample subpixel jitter with history reprojected along the nearest grain. Samples that jump away from their surroundings count for less. Gaps inside loose cloth take a dim average of nearby pigment.
- **Trace (008):** a 64³ volume of pigment color and amount. A quarter of the grains deposit each tick, and it fades over about 110 simulated seconds.
- **Recollection and rest (009, 010):** `FRecollection` keeps one density volume per period and returns to it. New grains are laid along the remembered ribbon.
- **Acts (011–017):** `FAct` is a pure function of simulated time and seed, so any moment can be recomputed. `form()` maps two random numbers per grain to a point on a surface. To add a form, add a branch there and raise the count in `Choose`, the range in `Turn.X`, `om.Act` and the name list.
- **Surge (011):** a displacement applied when projecting grains, undone in shading and included in motion vectors.
- **The hour (016):** reads this computer's clock. Reviews, profiles and tests keep seed 71. Use `om.Hour 12` for repeatable captures.

### Checks

`uv run Tests/check.py` captures offscreen and checks that 006 matches the bookmark, runs repeat, old pigment tints new water, the acts are well ordered, exposure stays in range and nothing pulses. Name checks to run only those. It takes about three minutes. `uv` fetches numpy and Pillow the first time. Test audio is deleted when its check passes and kept when it fails.

`-CurrentReview -Every=450 -Until=8100` captures an even sequence at 30 frames per simulated second. `.\LivingCurrent.cmd evolveprofile 120` followed by `.\EarthProfile.ps1 -Series Evolve` reports timings.

## Prototype 006 — Oceanic Memory in Focus

Use `.\LivingCurrent.cmd focus` for native fullscreen 3840 × 2160 at 60 fps, `.\LivingCurrent.cmd focus120` for native fullscreen 4K120, or `.\LivingCurrent.cmd focus1080` for a 1080p window. Native fullscreen 005 reference playback uses `.\LivingCurrent.cmd geologynative` and `.\LivingCurrent.cmd geologynative120` (applying `-ini:Engine:[/Script/Engine.UserInterfaceSettings]:bAllowHighDPIInGameMode=True` so Windows DPI scaling does not clamp fullscreen to 2194 × 1234). Original 004 (`earth*`) and 005 (`geology*`) presets remain unchanged.

| Cumulative pass | Console / Shortcut | What changes |
| --- | --- | --- |
| 006A · Verify Pixels | `om.Focus 1` / `focusa` | Runs the exact 005D shader path (`EARTH_ENABLED == 2`, `EarthPass == 7`) with High-DPI native 4K fullscreen verification, startup/resize canvas + artwork RT + viewport + backbuffer logging, and 4K fallback warnings. |
| 006B · Fine Detail | `om.Focus 2` / `focusb` | Separate `EARTH_ENABLED == 3` path. Fixes double-scaled velocity stretch in `PigmentVS`, encodes dust flag in `GBufferA.a` (`+2.0`), keeps foreground DoF tack-sharp with 8-tap depth-gated background blur (`om.DoF 0.35`), replaces the 67% resolve blur with depth-gated isotropic interior AA (`om.FocusResolve 0.15`), tightens 8-tap film reconstruction with ridge/gap/dust protection (`om.FocusFilm 0.55`), and refines dust sizing (`om.FocusDustSize 0.28`). |
| 006C · Stable Movement | `om.Focus 3` / `focusc` | Persists a `PF_R16F` previous-frame depth buffer (`PrevDepth`) and replaces fixed 52% history with variance-clipped 3×3 adaptive temporal resolve (`om.FocusHistory 1.0`) that drops history on newly uncovered black, depth disocclusions, fast motion, and dust while stabilizing slow sheets. |
| 006D · In Focus | `om.Focus 4` / `focusd` | Replaces the broad sinusoidal light pool with a single narrow focal ridge driven by 3D multi-scale curvature, density, grazing light, and a seeded ~18 s viewing-time cycle (~6.4 sim s at speed 0.35); adds chroma-preserving soft highlight roll-off, distant-layer recession, and quieter dust. |

| 006 Controls | Default | Range and effect |
| --- | ---: | --- |
| `om.Focus` | 0 | 0 off (restores `om.Geology` / `om.Earth`), 1–4 selects cumulative passes 006A–006D (changing pass resets the simulation). |
| `om.DoF` | 0.35 (in 006 presets) | 0–2, distant-only depth-gated macro depth of field. |
| `om.FocusResolve` | 0.15 | 0–1, depth-gated isotropic interior resolve smoothing (never blurs dust or isolated grains). |
| `om.FocusFilm` | 0.55 | 0–1, bilateral/depth-protected surface film reconstruction strength. |
| `om.FocusStretch` | 1.0 | 0–2, resolution-proportional velocity stretch multiplier. |
| `om.FocusDustSize` | 0.28 | 0.1–1.5, dust grain radius scale relative to primary grains. |
| `om.FocusHistory` | 1.0 | 0–1, temporal history scale (0 = history-off diagnostic). |

### Capturing, comparing and profiling 006

Open [Compare.html](Compare.html) to wipe between `005D Native 4K` (`GeoDRef_3840x2160`) and `006A–D` (both 4K and 1080p) with live natural-resolution badges and the **1:1 Crop** toggle (plus Crest, Gap, Spray, and Distant Fold jump presets and Shift+drag panning). All earlier 001–005 comparisons remain selectable.

```powershell
.\LivingCurrent.cmd geologynativereview                  # 005D native 4K fullscreen reference (6 frames, 3-60 s)
.\LivingCurrent.cmd focus4k 7 "om.Focus 1"               # 006A native 4K fullscreen (use 2, 3, 4 for B-D)
.\LivingCurrent.cmd focus4kspot 7 "om.Focus 2,om.DoF 0" DoF0  # Fast 12 s + 12.033 s 4K A/B capture with custom tag
.\LivingCurrent.cmd focuslong                            # 006D 1080p full 13-frame cycle through 560 s
.\LivingCurrent.cmd focuscadence 60 "om.Focus 3" Adapt   # Consecutive live-cadence 4K capture at 60 or 120 fps
.\LivingCurrent.cmd geocheck                             # 005D 1080p regression check into GeoCheck_* PNGs
.\LivingCurrent.cmd geologynativeprofile 60              # Native fullscreen 4K60 profile (or 120)
.\LivingCurrent.cmd focusprofile 60                      # Native fullscreen 4K60 profile (or 120)
.\LivingCurrent.cmd geologynativestress                  # Native fullscreen 4K60 4,200-frame accelerated cycle
.\LivingCurrent.cmd focusstress                          # Native fullscreen 4K60 4,200-frame accelerated cycle
.\EarthProfile.ps1 -Series Focus -InspectHitches         # Summarize native 4K logs & report >20 ms hitches
.\EarthProfile.ps1 -Series Focus -Stress -InspectHitches # Summarize 4,200-frame stress log & hitches
```

## Prototype 005 — Living Geology

Use `.\LivingCurrent.cmd geology` for fullscreen 3840 × 2160 at the 60 fps cap or `.\LivingCurrent.cmd geology120` for 120. Use `.\LivingCurrent.cmd geology1080` for a 1080p window. The presets keep the 004 speed, biome period, grain size, depth of field and separate temporal resolve. Both 4K presets use the same shading quality with VSync off.

| Cumulative pass | Console | What changes |
| --- | --- | --- |
| 005A · Material | `om.Geology 1` | Eight depth comparisons estimate surface coverage, retaining loose grains at thin edges. Dense folds acquire velvet, silk and mineral highlights. One dust grain per eight primary grains drifts independently, lifts and settles. Dust contributes no mass to the density grid. |
| 005B · Light | `om.Geology 2` | A traveling pool of light, wider shadow samples, grazing iridescence, backlighting and a nearby screen-space pigment sample for reflected color. |
| 005C · Choreography | `om.Geology 3` | Seeded motion blends between drift, stillness, bloom, convergence and release. Each landscape changes the ribbon cross-section. Flow scale varies slowly. |
| 005D · Living Geology | `om.Geology 4` | The first six landscapes follow 004's order. Later cycles choose a seeded starting point and direction. Current, light, color temperature, scale, timing and rare events vary with the seed. |

In mode 7, `om.Geology 0` restores the selected `om.Earth` setting. The 005 presets set `om.Earth 3` underneath, so 0 restores 004. Changing pass resets the simulation. For a particular pass at startup, use `.\LivingCurrent.cmd geology 7 "om.Geology 2"`. The default is D. The 1,400,000 primary grains and 175,000 dust grains share the particle buffer.

### Comparing versions

Open [Compare.html](Compare.html) to slide between 004 and 005D at 13 simulated times through 560 seconds. Passes A–C have six times through 60 seconds. At equal times the two versions may be in different landscapes. Captures live in the ignored Saved/Screenshots/WindowsEditor directory. To reproduce the comparison on a fresh checkout use these commands in order.

```powershell
.\LivingCurrent.cmd earthlong
.\LivingCurrent.cmd geolong
.\LivingCurrent.cmd geologyreview 7 "om.Geology 1"
.\LivingCurrent.cmd geologyreview 7 "om.Geology 2"
.\LivingCurrent.cmd geologyreview 7 "om.Geology 3"
```

Use `earthcheck` for a six-frame recheck of 004 under EarthCheck filenames. Use `geologyreview` to regenerate just the six short GeoD frames. Keep OM_4K unset for the viewer.

### Measuring performance

Run `.\LivingCurrent.cmd geologyprofile 60` and `.\LivingCurrent.cmd geologyprofile 120` separately, then `.\EarthProfile.ps1 -Series Geology`. The script reads Saved/Logs/Geology60.log and Geology120.log and requires the 4K target and final D pass. Its default Earth series still reads the 004 logs. For a single biome use e.g. `.\LivingCurrent.cmd geologyprofile 120 "om.Biome 5"`. This replaces the most recent 120 log.

For a heavier 4K60 test, run `.\LivingCurrent.cmd geostress`, then `.\EarthProfile.ps1 -Stress`. This captures 4,200 frames with speed 1 and a 10-second biome period so all landscapes enter the frame during the run. It uses a separate GeologyStress log. The test accelerates the simulation and shortens the transitions. Use the normal presets to judge pacing.

## Prototype 004 — The Breathing Earth

Run from the project root. The default launcher and `pigment` presets retain the earlier modes.

| Command | Playback or test |
| --- | --- |
| `.\LivingCurrent.cmd earth` | Fullscreen 3840 × 2160, 60 fps cap |
| `.\LivingCurrent.cmd earth120` | Fullscreen 3840 × 2160, 120 fps cap |
| `.\LivingCurrent.cmd earth1080` | Windowed 1920 × 1080, 60 fps cap |
| `.\LivingCurrent.cmd earthprofile 60` or `earthprofile 120` | 4K windowed, 720 CSV frames. Check Saved/Logs/Earth60.log or Earth120.log for the target size and CSV path |
| `.\LivingCurrent.cmd baseline` | Recheck 003 into Baseline PNGs without touching the original Pigment captures |
| `.\LivingCurrent.cmd earthreview` | Six Earth frames through 60 simulated seconds |
| `.\LivingCurrent.cmd earthreview 7 "om.Earth 1"` | Earth1 PNGs. Use 2 for Earth2 |
| `.\LivingCurrent.cmd earthlong` | Pass 3 through 560 simulated seconds including the return to Ocean |

After both profile runs, `.\EarthProfile.ps1` summarizes the two most recent logs. Use `.\EarthProfile.ps1 -Cap 60` to read only the last 60 fps run. The script reads the CSV path from each log and excludes the first 120 and last frame.

Use [Compare.html](Compare.html) for the wipe. Run `.\LivingCurrent.cmd review 7` to generate Pigment on a fresh checkout. Late Earth frames can be compared with 005D. Live presets use mode 7, speed 0.35, 90 simulated seconds per biome before timing variation, grain size 0.85, DoF 1.25 and 1.4 million grains. VSync and the underlying scene's AA are disabled for Earth. The pigment has its own temporal filter. Playback above 60 Hz requires a suitable display and Windows refresh rate.

`om.Earth` defaults to 0 for 003. Switching pass resets the simulation. The Earth presets set 3. To isolate pass differences use the same Earth launch command with a final override, for example `.\LivingCurrent.cmd earth 7 "om.Earth 2"`.

1. Pass 1 rebuilds density once per 30 Hz simulation step and samples the previous filtered grid for attraction and pressure. A moving channel parts the sheets. The resolve uses frame delta for reprojection.
2. Pass 2 varies flow with overlapping 17, 43 and 97 simulated second oscillations, moves the light and shapes newly born ribbons by landscape.
3. Pass 3 encodes a long-lived band in the existing particle stratum. These grains retain their birth palette for up to 128 simulated seconds unless they exit the volume. The biome clock varies continuously. Each 58 simulated second window contains one seed-timed wake, cascade, widening gap, pearl bloom or suspension.

## Run from the project root

| Command | Result |
| --- | --- |
| `.\LivingCurrent.cmd build` | Rebuild the editor module with the project closed |
| `.\LivingCurrent.cmd` | Original Current, 1920 × 1080 at a 60 fps cap. Alt+F4 closes it |
| `.\LivingCurrent.cmd matter` | Living Matter in the same window. Append `2` for Indigo or `3` for Nacre |
| `.\LivingCurrent.cmd ocean` | Oceanic Turbulence, mode 5, 60 fps cap |
| `.\LivingCurrent.cmd cinematic` | Oceanic Turbulence, mode 6, 30 fps cap |
| `.\LivingCurrent.cmd pigment` | Granular Pigment, mode 7, 1080p windowed, 60 fps cap |
| `.\LivingCurrent.cmd pigment4k` | Granular Pigment, mode 7, native 4K (3840 × 2160) fullscreen |
| `.\LivingCurrent.cmd review 7` | Six seeded 1080p Pigment PNGs (3–60 s) |
| `.\LivingCurrent.cmd long 5`, `.\LivingCurrent.cmd long 6`, `.\LivingCurrent.cmd long 7` | Nine seeded PNGs per mode through 300 s |
| `.\LivingCurrent.cmd clip 6` | 300 CinematicClip PNGs starting at 8 s |
| `.\LivingCurrent.cmd profile 5`, `.\LivingCurrent.cmd profile 6` | Windowed GPU CSV at the corresponding cap |
| `.\LivingCurrent.cmd probe 4` | Six diagnostic PNGs at one fixed 12 s state |
| `.\LivingCurrent.cmd liquid` | Liquid Memory, a separate fluid simulation |
| `.\LivingCurrent.cmd review 4` | Six offscreen Liquid PNGs, one 1/30 s fluid step per frame |
| `.\LivingCurrent.cmd long` | Same run extended to include 120, 180 and 300 seconds |
| `.\LivingCurrent.cmd clip` | Save 300 LiquidClip PNGs starting at frame 240 (8 s) |
| `.\LivingCurrent.cmd profile 4` | Windowed Liquid Memory with GPU CSV capture |
| `.\LivingCurrent.cmd profile 1` | Windowed, records 720 frames including GPU pass timings, exits at HUD frame 800 |
| `.\LivingCurrent.cmd review 1` | Offscreen, two simulation steps per frame, overwrites the five Matter1 PNGs and exits |
| `.\LivingCurrent.cmd review 1 "om.VolumeResolution 128,om.RaySteps 104"` | Lower-cost grid and march for comparison |

The second argument selects a mode from 0 to 7 for play, profile and review. Use 4–7 for long, probe and clip, which default to Liquid. Omitting it on `profile` or `review` selects the original Current. The optional quoted third argument accepts comma-separated Unreal console commands. Reviews at 3, 12, 12.033…, 30 and 60 simulated seconds share seed 71. Output prefixes are `Current`, `Matter1`, `Matter2`, `Matter3`, `Liquid`, `Turbulence`, `Cinematic` and `Pigment`. Fluid reviews also capture 15 s. Additional overrides reuse those filenames. This machine writes windowed profiles to `%LOCALAPPDATA%\UnrealEngine\5.9\Saved\Profiling\CSV`.

Open [Compare.html](Compare.html) locally to drag a divider between Liquid Memory and Oceanic Turbulence. The selectors also allow comparisons with Current and the Matter presets. Use the buttons for full frames. The viewer reads the latest PNGs from disk and assumes the default seed. To recreate the stills, run `0..3 | ForEach-Object { .\LivingCurrent.cmd review $_ }` and `4..6 | ForEach-Object { .\LivingCurrent.cmd long $_ }` in PowerShell. See [PROGRESS.md](PROGRESS.md) for measurements.

The default map is the empty `/Engine/Maps/Entry`. Press Play to see the work in the editor. The paused editor viewport has no scene assets. The command-line review saves to `Saved/Screenshots/WindowsEditor` and logs to `Saved/Logs/CurrentReview.log`.

## Live controls

Open the Unreal console with the tilde key and enter one command at a time, e.g. `om.Speed 0.35`. Values are session-local.

| Controls | Defaults | Effect |
| --- | --- | --- |
| `om.Count`, `om.Seed` | 250000, 71 | Reinitialize the particles. Count is clamped to 1–2000000 |
| `om.Speed` | 0.58 | Time multiplier from 0 to 3. Zero holds the image. Review ignores this control |
| `om.Curl`, `om.Detail` | 1, 1 | Large folds and fine turbulence |
| `om.Pull`, `om.Push` | 1, 1 | Inward and outward force multipliers |
| `om.Radius`, `om.Shutter` | 1, 1 | Width and velocity stretch |
| `om.Light`, `om.Glow` | 1, 1 | Exposure in all modes and local halo in Current only |
| `om.Persistence` | 0.088 | Exposure decay in simulated seconds. Zero disables history |

### Living Matter controls

Switch `om.Mode` live without reseeding. Mode 0 keeps Prototype 001. Mode 1 balances turquoise folds and navy shadows. Mode 2 (Indigo) increases density, absorption and pigment while reducing scattering, emission and filaments. Mode 3 (Nacre) uses lighter pigment, lower density and absorption, and stronger scattering, emission and threads. Presets multiply the gains below. Switching between Current and Matter discards incompatible exposure history.

| Controls | Defaults | Effect |
| --- | --- | --- |
| `om.VolumeResolution`, `om.RaySteps` | 192, 156 | Cubic grid side 64–192, full-depth samples 32–256 |
| `om.Density` | 1 | Mass multiplier. Increasing particle count also adds mass |
| `om.SplatRadius`, `om.Smoothing` | 0.78, 0.35 | Gaussian sigma in cells (0.25–1.6), then blend with six neighbors (0–1) |
| `om.Absorption`, `om.Scattering` | 1, 1 | Loss and redistribution of light, both contribute to extinction |
| `om.LightX`, `om.LightY`, `om.LightZ` | −0.55, 0.8, −0.24 | Direction toward the source in simulation coordinates. Positive axes point right, up and away. Zero vector falls back to up |
| `om.Shadow`, `om.Pigment` | 1, 1 | Optical depth toward the key and dye concentration |
| `om.Filaments`, `om.Bioluminescence` | 1, 1 | Narrow tracer cores and local cyan emission. Set either to zero to isolate its contribution |

Medium, shadow, filament and emission gains accept 0–8 before preset scaling. Start near 1. For a lighting check, freeze with `om.Speed 0`, turn emission off and try `om.Shadow 0`, then restore it to 1.

## Prototype 003 — Granular Pigment

Launch `.\LivingCurrent.cmd pigment` (1080p) or `.\LivingCurrent.cmd pigment4k` (4K fullscreen), or set `om.Mode 7`. `Source/OceanicMemory/PigmentMemory.cpp` and `Shaders/PigmentMemory.usf` combine a 96³ biome-coupled incompressible fluid velocity solver with 1,400,000 opaque hardware-rasterized Lagrangian micro-grains filling the full 16:9 frame against black.

| Controls | Default | Range and effect |
| --- | --- | --- |
| `om.PigmentCount` | 1400000 | 100000–2500000 micro-grains (changing it reseeds mode 7) |
| `om.Biome` | -1 | -1 auto cycle (0 Ocean → 1 Icelandic → 2 Desert → 3 Volcanic → 4 Woodlands → 5 Aurora), or lock 0–5 |
| `om.BiomePeriod` | 45 | 10–600 simulated seconds per landscape in auto cycle |
| `om.GrainSize` | 1 | 0.4–2.5 micro-grain radius multiplier |
| `om.Relief` | 1 | 0.2–2.5 self-shadowing and crevice AO contrast |
| `om.DoF` | 1 | 0–2 shallow macro depth-of-field strength |

Shared controls include `om.Seed`, `om.Speed`, `om.Light`, `om.FlowGrid`, `om.PressureSteps`, `om.Stir`, `om.Confinement`, `om.Shadow`, `om.LightX/Y/Z`, and `om.Pigment`.

1. **Flow & Projection.** Runs the 96³ staggered velocity transport, biome-modulated vorticity confinement, divergence, weighted Jacobi pressure solve and projection at 30 Hz. Each landscape morphs horizontal wind-shear, buoyancy/gravity, Z-upwelling, shear strength, and vertical curtain bias.
2. **Advect, Deposit & Filter.** Moves 1.4M particles via coherent RK2 midpoint integration with per-particle birth biome/stratum so incoming ribbons physically fold into the previous landscape. Deposits mass into a 128³ grid via 1-tap atomic add + 3-axis 5-tap Gaussian filter on each 30 Hz tick.
3. **Raster, Shade & Resolve.** Hardware-rasterizes depth-tested circular micro-grains (with vertical filament stretching for Aurora) into a two-target G-Buffer, shades with biome-aware key light, directional self-shadowing, crevice AO, specular sheen and crest/magma/aurora emission, and applies shallow macro depth of field plus clamped 3×3 velocity-reprojected temporal stabilization.

## Prototype 002B — Oceanic Turbulence

Modes 5 and 6 share the 96³ flow, 192³ dye, seed and tick sequence. Mode 5 uses 156 base steps by default. Mode 6 scales `om.RaySteps` by 1.5 to 234, capped at 256. Both take three substeps in dye. Changing between them preserves the simulation. Changing between Liquid and Oceanic restarts it. The launcher sets the frame cap once. Set `t.MaxFPS 30` or `t.MaxFPS 60` separately when switching live.

- **Transport.** The Ocean shader permutation adds two wavelengths of forcing concentrated in a shifting shear layer and increases confinement in moderately rotating cells. `Shaders/Ocean.ush` tilts the source and periodically reduces supply across a moving gap. Narrow pearl and cyan seams ride the same donor-limited correction as the other dyes. The correction gain is multiplied by 1.11 and clamped at 1. There is no additional dye volume.
- **Threads.** A persistent 2 MiB buffer holds 4,096 chains of 32 points. The seeded hash and staggered lifetime pattern come from Current. Pairs start close together near a pigment boundary, aligned to the local flow projected onto the tangent plane. Each point takes a midpoint step in the projected velocity. A compute pass projects soft, tapered segments, fading stretched links. The strongest coverage at each pixel shares one 32-bit word with its depth. The marcher uses `om.Filaments` and depth proximity to tint pigment under local lighting and accumulated transmission. At zero the tint disappears, while the points keep moving.
- **Optics.** The spare material component stores a finite difference of dye fractions along the depth axis. It suppresses marbling too fine for a ray interval. The five dyes control absorption through the surface and body. Density gradients, dye purity and pearl content vary roughness, with faint angle-dependent color in reflected light. A wider entry interval and higher key-light extinction reveal sheltered layers. Sampling phase is fixed per pixel.
- **Diagnostics.** Use `om.Diagnostic 1` for unlit pigment with extinction, 2 for trilinear reconstruction, 3 to remove the reflective interface opacity, 5 for encoded normals or 0 for normal rendering. `probe` freezes after step 360. Suffixes 0360 through 0365 show standard, unlit, trilinear, volume, 256 base steps and normals in that order. The suffix is a capture index here. For a dye-only comparison run `.\LivingCurrent.cmd probe 4 "om.DyeGrid 224"`. Preserve probe PNGs before repeating. During offscreen fluid reviews only requested frames run the optical passes. All simulation ticks still execute. Use profile for timings.
- **Movie.** Run `.\LivingCurrent.cmd clip 6`, then the FFmpeg command below with `CinematicClip_%04d.png` and `OceanicTurbulence.mp4` as input pattern and output. [Watch the result](OceanicTurbulence.mp4).

## Prototype 002 — Liquid Memory

Launch `.\LivingCurrent.cmd liquid` or set `om.Mode 4`. The original launcher and modes 0–3 still run the particle code. Crossing between the particle and fluid families releases the previous GPU state. Returning to Liquid starts its clock and seed over. Changing the seed or either grid also restarts the fluid. Resizing the window leaves the fields intact.

| Controls | Default | Range and effect |
| --- | --- | --- |
| `om.FlowGrid` | 96 | 48–128 cells per side for velocity and pressure |
| `om.DyeGrid` | 192 | 64–224 cells per side for all five pigments and the optical field |
| `om.PressureSteps` | 14 | 4–48 weighted Jacobi iterations per tick. Lower values leave more divergence |
| `om.Stir`, `om.Confinement` | 1.22, 0.9 | 0–2, external forcing and reinforcement of local rotation |
| `om.Correction` | 0.9 | 0–1, from semi-Lagrangian transport to full limited MacCormack. Lower settings diffuse color faster |
| `om.Decay` | 1 | 0.3–3, concentration loss. Increase for shorter trails |
| `om.RaySteps` | 156 | 32–256 base steps. The marcher takes three substeps through pigment. Lower settings can skip thin sheets |

Shared controls include seed, speed, exposure, light direction, shadow, density, absorption, scattering and pigment contrast. Particle settings, emission, the Matter deposition grid and exposure history have no effect in mode 4. Try `.\LivingCurrent.cmd liquid 4 "om.FlowGrid 64,om.DyeGrid 128,om.RaySteps 104"` for lower cost.

### Review movie

The [review movie](LiquidMemory.mp4) plays the 300 frames from 8 to just under 18 simulated seconds at 18 fps, near the default live speed. It shows fixed simulation steps. Live display also applies a fractional velocity offset. To reproduce it, run `.\LivingCurrent.cmd clip`, then use a local FFmpeg build with NVENC from PowerShell. The command preserves an existing movie of the same name.

```powershell
ffmpeg -hide_banner -loglevel warning -n -framerate 18 -start_number 240 -i "Saved/Screenshots/WindowsEditor/LiquidClip_%04d.png" -frames:v 300 -an -c:v h264_nvenc -preset p6 -cq 16 -b:v 12M -pix_fmt yuv420p -movflags +faststart LiquidMemory.mp4
```

### Fluid passes

`Source/OceanicMemory/LiquidMemory.cpp` dispatches ten permutations of `Shaders/LiquidMemory.usf`. RDG extracts pressure, velocity and two pigment textures between frames. Only control values and timing come from the CPU. Review screenshots use Unreal's normal capture path.

1. **Flow.** The solver works on a unit cube with closed walls. Backtrace each positive cell face with the staggered velocity field. Drive the advected velocity toward time-varying shear, strain and transverse waves. Add a curl confinement force and limit the pre-projection speeds. Stretching in one direction and thinning in another give the appearance of expansion and compression.
2. **Projection.** Subtract incoming from outgoing face fluxes. Warm-start pressure from the last tick, use clamped neighbors for zero normal pressure derivative and subtract forward pressure differences. Grid spacing is absorbed in the pressure variable. This matched divergence and gradient pair gives the six-neighbor Laplacian. A finite solve approximates incompressibility.
3. **Dye.** Transport navy, turquoise, emerald and pearl in RGBA16F and cyan in the first component of RG16F. The other component caches the total mass. Reverse the predictor and limit each corrected result to its eight donors. Add the moving folded source, attenuate near the boundary and apply time-varying exponential loss. Limit total concentration to 2.6 while preserving ratios. There is no scheduled reset.
4. **Optics.** A display-only fractional backtrace smooths the interval between 30 Hz simulation ticks. At most three ticks run per display frame. Accumulate approximate key-light extinction along fourteen samples. Dye purity and mass shape an implicit surface. The camera ray integrates extinction through the body and extra opacity where it enters a concentrated fold. Cubic B-spline reconstruction softens voxel transitions. Density gradients steer highlights and the dye ratios shape narrow veins. The veins follow the ratios of the transported dyes without a second particle simulation. No bloom is applied.

## Prototype 001 rendering

`Source/OceanicMemory/LivingCurrent.cpp` registers global shaders at PostConfigInit. The game mode creates no player pawn. Its HUD sets a fixed 46° camera and presents a full-frame texture. The three Render Dependency Graph passes in `Shaders/LivingCurrent.usf` keep the simulation and rendering on the GPU.

1. **Advect** stores position, normalized age, velocity and birth generation in 32 bytes per particle. Three scales of analytic curl noise combine with two moving attractors, two repellers and soft confinement. Individual tracers fade through zero before returning to folded source sheets. Steps run at 1/60 simulated second, capped at six per frame.
2. **Scatter** projects the 3D tracers using the fixed camera distance and field of view. Soft instanced quads stretch along projected velocity. Depth, position and speed influence focus and pigment. Additive alpha measures projected density.
3. **Develop** accumulates a short linear exposure, adds local scatter and lifts dense folds toward pearl. Resizing clears exposure history while keeping the particles.

This approach keeps the field, exposure and seeding editable as source. Niagara and Niagara Fluids remain available. No fluid solver, per-particle CPU readback or MCP connection is needed at runtime.

## Prototype 001B rendering

`LivingMatter.cpp` adds RDG compute passes after the same Advect. All grid resources are transient. The simulation, camera and projection use the same positions, including the fractional live step. No field or particle data returns to the CPU.

1. **Projected detail.** Matter variants of Scatter and Develop store front-weighted mass, its depth moment, total mass and selected narrow velocity cores. Exponential depth weights favor nearer tracers. A short exposure and four smaller mip levels support smooth lighting across folds. This replaces the original additive color development in Matter modes.
2. **Deposit.** `LivingMatter.usf` distributes each tracer to eight neighbors inside a fixed 3.84 × 2.16 × 2.16 simulation-space box. Two integer atomic sums hold mass and mass-weighted pigment. At 1,024 units per tracer even two million coincident particles fit in each uint. The wider kernel runs separately to bound atomic contention.
3. **Filter.** Three normalized five-tap Gaussian passes reconstruct both moments in RG16F. Divide after filtering to recover the turquoise fraction. The density scale compensates for cell volume. Sigma uses cell units, so the physical footprint changes with resolution.
4. **Shade.** Estimate normals from density differences and mix in neighboring mass. Sample the field twelve times toward the key with increasing spacing for approximate self-shadowing. Store density-weighted in-scattering plus local emission and extinction in RGBA16F. The directional response, blue fill and pearl accents are artistic approximations.
5. **March.** Integrate Beer–Lambert transmission and the source term front to back at full frame resolution. Stop below 0.5% transmission. Projected depth and thickness gradients shape the highlights, thin the silhouette and restore a few fine strands. These screen-space details can still merge across layers. The HUD remains independent of scene geometry and scene lights.

At 192³, the uint2 buffer and lit grid each occupy 54 MiB and each RG16F field 27 MiB before RDG reuse. The three filter outputs have separate logical lifetimes. Reducing the grid to 128³ cuts each grid allocation to about 30% of its size. Reduce ray steps separately to lower the full-screen sampling cost.
