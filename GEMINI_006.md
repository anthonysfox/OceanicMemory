# Prototype 006 — Oceanic Memory in Focus

Act as the Unreal graphics engineer and art director for my local generative artwork. Implement the following four cumulative passes, build them, inspect the captures, and measure performance. If you lack access to the checkout or GPU, state what you can verify and provide the changes and test commands without inventing results.

## Start here

The project is OceanicMemory on Windows, UE 5.9, DX12 SM6, RTX 3080 12 GB. Read AGENTS.md, ART_DIRECTION.md, PROGRESS.md and TECHNICAL.md. Check available Unreal MCP tools before relying on them. Preserve local work. Start a new branch named prototype-006-in-focus from prototype-005-living-geology at 98ede43. Keep 004 and 005 launchable and their original captures untouched. Save and close the project editor before a full rebuild. Keep changes in the project and avoid Live Coding for module or shader registration changes.

The goal is a crisp, quiet foreground with a slow sense of depth. I want to follow a single pearl seam through a large dark fold and still see fine powder lift from its edge. Keep the camera still, the six landscapes, the slow timing, and true black in the gaps. Maintain native 3840 × 2160 at 60 fps with an optional 120 fps cap. Preserve the same quality at both caps if measured GPU cost permits. Avoid adding more landscapes or a global sharpening filter during this iteration.

## Verified starting point

The original 005 windowed profiles logged a 3840 × 2160 artwork target. On this machine the regular fullscreen settings requested 3840 × 2160 but produced six 2194 × 1234 PNGs. Adding the following single Unreal launch argument produced six 3840 × 2160 PNGs in the same fullscreen test.

```text
-ini:Engine:[/Script/Engine.UserInterfaceSettings]:bAllowHighDPIInGameMode=True
```

For a manual 005D preview with that override, run this from the project root in PowerShell. Change 60 to 120 for the higher cap. Use the local UE_ROOT if the engine is installed elsewhere.

```powershell
& 'D:\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe' "$PWD\OceanicMemory.uproject" -game -fullscreen -ResX=3840 -ResY=2160 -ForceRes -NoSplash -NoSound -NoScreenMessages -NoLiveCoding '-ini:Engine:[/Script/Engine.UserInterfaceSettings]:bAllowHighDPIInGameMode=True' '-ExecCmds=t.MaxFPS 60,om.Mode 7,om.Earth 3,om.Speed 0.35,om.BiomePeriod 90,om.GrainSize 0.85,om.DoF 1.25,r.VSync 0,r.AntiAliasingMethod 0,om.Geology 4'
```

If available, inspect Saved/Screenshots/WindowsEditor/GeoBeforeDPI_0360.png and GeoDProbe_0360.png, plus Saved/Logs/GeoFullscreen.log and GeoHighDPI.log. These probes hold one simulated state at 12 seconds. They establish dimensions and still detail only. The original Compare.html images are 1080p. The 005 defaults include 1.4M primary grains and 175k dust grains. Keep seed 71 and this population for the first comparisons.

## 006A — Verify the pixels

- Add a native fullscreen 005 reference and 006 launch presets to LivingCurrent.cmd. Apply the tested override at startup for those runs. Keep Windows scaling and engine files unchanged. Preserve the old presets as references.
- In Source/OceanicMemory/LivingCurrent.cpp log the actual canvas, artwork render target and viewport dimensions after startup and after size changes. Warn if a 4K run falls back. Verify the final backbuffer or a normal fullscreen screenshot as well. Never use a high-resolution tiled screenshot as evidence of live resolution.
- Reproduce the fullscreen check with the same DPI behavior as normal playback. Unreal can skip DPI initialization in unattended mode. Log and verify the real dimensions in every test. Store outputs under separate 006 and reference names with resolution included.
- A must use the original 005D simulation and shading. Compare 006B–D to this corrected native reference, so a resolution change cannot masquerade as a material improvement.

## 006B — Restore fine detail

Inspect Shaders/PigmentMemory.usf stages 11 and 12, PigmentVS, and the bindings in Source/OceanicMemory/PigmentMemory.cpp. Keep the 005 shader path separate. Make the following controls independently adjustable for 006 and test one variable at a time.

- Compare om.DoF 1.25, 0 and 0.35. Start with the nearby fold fully in focus. Limit blur to distant folds and reject foreground contamination across depth discontinuities.
- The current resolve mixes 67% of a four-sample neighborhood into every pixel. Compare 0%, 15% and the existing blend. Apply smoothing where it reduces aliasing. Preserve isolated grains and avoid cross-shaped marks.
- Reconsider the eight-sample reconstruction, currently spaced three pixels apart at 4K with up to 73% color mixing. Keep broad velvet surfaces coherent while protecting lit ridges, black gaps and individual dust.
- Check the extra resolution factor in velocity stretch. The focal length already scales with output resolution. Compare identical projected motion at 1080p and 4K. Keep brush length consistent in screen proportion, preventing double scaling. Test finer dust separately from primary coverage.

## 006C — Stabilize movement

- The existing temporal resolve uses 52% of clamped history. Compare a history-off diagnostic against adaptive history. Reduce old color at newly exposed edges and when depth or motion disagrees. Retain enough history to suppress glitter on slowly moving sheets.
- Verify velocity reprojection at both caps and check that dust, ridges and newly uncovered black remain free of trails. Keep the simulation independent of render cadence.
- Capture consecutive frames after warm-up at the real display cadence. The current sparse review skips rendering between captures and advances by fixed simulation steps. It cannot establish live temporal stability. Keep a separate short, consecutive capture mode for this test.

## 006D — Make one detail worth following

- Let a single narrow ridge become the brightest feature for 10–25 seconds of viewing time, then sink into shadow as another fold becomes visible. Drive the highlight from curvature, density, grazing light and the existing seeded motion. Avoid a moving screen-space spotlight or pulsing exposure.
- Preserve dark blue, moss, amber and lavender in the highlights. Control broad white patches with a soft highlight roll-off. Let nearby pigment stay tactile while distant layers recede through contrast and color. Keep luminous dust sparse and quiet.
- Compare the new lighting with C at the exact same simulation state. Retain it only if the eye follows the fold more easily without losing the surrounding black.

## Deliver and verify

1. Supply simple launcher commands for native 005, 006 at 60 and 120, each cumulative pass, and review/profile runs. Extend Compare.html with matching times, a native 1:1 crop toggle, and clearly labeled resolution. Retain the previous comparisons.
2. Inspect seed 71 at 3, 12, 12.033, 15, 30, 60, 120, 210, 300, 390, 480 and 560 simulated seconds at 1080p. Also inspect native 4K crops of a lit crest, a dark gap, sparse spray and a distant fold. Include the difficult 12-second crossing and the 60-second overhang. Check a second seed before finalizing.
3. Profile native fullscreen 60 and 120 separately on the same machine, with the actual 4K output verified. Also repeat the 4,200-frame accelerated 4K60 test across all six landscapes. Compare with 005 under identical conditions. Report average fps, p95 and p99 frame time, worst frame, GPU timings and hitch counts. Investigate frames over 20 ms. Aim for p95 GPU time below 16.67 ms and 8.33 ms respectively. Report any misses. Keep resolution fixed.
4. Check 004 and 005 for regressions using distinct capture names. Update the short project notes with actual observations and settings. Commit locally on 006 only. Return the branch, commit, launch commands, before/after crops, timings and remaining limitations.
