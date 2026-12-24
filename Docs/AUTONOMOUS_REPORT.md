# Oceanic Memory v2.1: final art pass

24 December 2026. The rock, smoke, relief, change between forms and sound were all reworked. Every technical limit is met. All judgements of the picture come from stills and short bursts of frames, and of the sound from measurements. Nobody has watched or listened to this version live.

## 1. What changed

| Area | Before | Now |
|---|---|---|
| Monolith | Smooth draped folds, wide glowing canyon | Dark, bedded, craggy stone. Amber and teal bands only inside a jagged tear. Small grains fall from strained lips |
| Outline over hours | Nearly the same | Tilt, roll and folds follow the 1877 s and 3613 s cycles. 1 h and 4 h are clearly different bodies |
| Plumes | Thin looping ribbons | Dark billowing smoke lit by the light volume, with crisp amber and teal grit torn from the walls |
| Flat line on closing | A level bar of silt at about 208 to 224 s | Gone, see below |
| Relief | Wave stayed on the left, movement every 211 s | Its own 149 s clock (1.4 times faster), 20 to 35 s lulls, crossing the middle of the frame |
| Relief material | Satin throughout | Rough charcoal rock at rest. Satin, bronze and teal only while it moves, draining as it settles |
| Halfway | Dark cutout over a swirl | The rock's rim breaks into grains and smoke, and the bed gathers out of them |

**The flat line.** A force that pushed silt down above one height balanced the lift that raised it, so everything collected at that height. Both are gone. Silt is now drawn home equally in all directions, keeps curling, and fades as it ages or touches the closing stone. The longest level streak in the picture was 1,098 px of 1,920 in the old build, at 208 s. It is now at most 458 px between 160 and 260 s, and what remains is rock. The water is clear by 220 s.

## 2. Speed

GPU time on the RTX 3080 at 3840 × 2160, 60 fps cap, in ms. About 600 frames each, first 60 left out. "Active" starts when the canyon is open or the wave is moving.

| State | Offscreen mean | Offscreen worst (limit 13.0) | Fullscreen mean | Fullscreen worst (limit 14.5) |
|---|---|---|---|---|
| Monolith, start | 6.6 | 8.0 | 6.6 | 7.8 |
| Monolith, active | 7.2 | 9.8 | 7.3 | 9.9 |
| Relief, start | 8.0 | 9.8 | 8.1 | 11.9 |
| Relief, active | 7.9 | 9.9 | 8.0 | 9.8 |
| Halfway, start | 9.4 | 12.2 | 9.4 | 11.6 |
| Halfway, active | 9.2 | 11.8 | 9.2 | 11.1 |

Three of the six fullscreen runs contained at least one long frame (up to 209, 97 and 40 ms) while the GPU stayed under 12 ms. I did not trace the cause, but it was not GPU time. The other three runs and every offscreen run held 60 fps. Worth watching for.

## 3. Soak

A condensed soak, not four continuous hours. Four stretches at 1920 × 1080 with every frame drawn, about 13 simulated minutes and 586 full readings: a whole tear, close and reopening from 1 min, the relief from 1 min, the monolith from 1 h, and the monolith from 4 h changing into the relief. The 1 h and 4 h stretches start there; they were not run up to.

| | Result |
|---|---|
| Broken grains, silt, water, seabed or pixels | 0 |
| Pixels at 255, in the soak and in the 4K stills | 0 |
| Mean brightness | 19 to 32 of 255 (monolith), 29 to 35 (relief), up to 48 between them |
| Silt grains outside the box | Some smoke drifts out of the picture. It is already transparent there and is reused |
| Blinking pixels over nine frames at 60 fps, 1080p | under 900 of 2.07 million in every state |

## 4. Sound

`audio_preview.wav`: 300 s, stereo, 48 kHz, starting at 24 min. Measured in 0.4 s windows against the previous build.

| | Before | Now |
|---|---|---|
| Peak | -11.1 dBFS | -12.3 dBFS |
| Floor, average (target -30 to -26) | -28.2 | -29.6, swelling between about -33 and -27 |
| Floor energy under 50 Hz | 21% | 15% |
| Silt, loudest window | -39.1 dBFS | -51.9 dBFS (12.8 dB lower) |
| Silt, center of its spectrum | 2,350 Hz | 540 Hz |
| Quietest piano swell | -33.5 dBFS | -33.8 dBFS, so 18 dB above the loudest silt |
| Clipped or broken samples | 0 | 0 |

The piano keeps its phrasing, with rests of 46 to 76 s. The water readings that drive the preview were interpolated: fast offscreen runs drop some, with gaps of up to 1.3 s.

## 5. Repository

- **v1:** all sixteen checks passed. The protected v1 files are unchanged. The checks rewrote their own 006, 017 and 018 test images, as they do each time.
- **Git:** committed locally on `v2-monolith`. Nothing was pushed.
- **Cleaned:** `Saved/TempAudit/`, and the five old-build captures in `Saved/OceanicCaptures/`. The 258 old v2 stills in `Saved/Screenshots/WindowsEditor/` were already gone before this pass.
- **Left alone:** `Docs/WaterStudies.html` and `GEMINI_006.md`.

## 6. What needs your eyes and ears

Run `.\LivingCurrent.cmd v2`. `1` is the monolith, `2` the relief.

1. **Against the monolith reference.** Color and darkness are close. The reference still has sharper ledges, a longer canyon and finer smoke. At 1080p the smoke can look soft.
2. **Smoke in motion.** Does it billow, or do some columns still look like searchlights?
3. **The change between forms.** Press `2`, then `1`; each takes about 90 s.
4. **The relief's pace.** Is 149 s right, and are the lulls long enough?
5. **The start of the relief.** Its first wave sits left of the middle for about 40 s.
6. **The sound.** Can you still hear the silt at your usual volume? `om.Sound` sets the overall loudness.

**Review pack**, in `Saved/OceanicReview/`: `final_monolith.png` (125 s), `final_relief_active.png` (240 s), `final_relief_settled.png` (275 s, same wave), `final_morph_w050.png`, `soak_4h.png` (4 h 2 min) and `audio_preview.wav`. All are from the final version.
