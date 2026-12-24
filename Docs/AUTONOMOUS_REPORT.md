# Oceanic Memory v2.1: autonomous report

24 December 2026. The piece runs, stays inside every technical limit and has a finished review pack. It has not had a clean pass from the art reviewer, and nobody has watched or listened to it at length.

## 1. Phases

| Phase | Commit | Result |
|---|---|---|
| 2 Form and motion | `9c79d66` | Built, all four rounds used. Not a clean pass: gaps went into Phase 3 |
| 3 Mineral color | `6f36795` | Built, all four rounds used. Review was mixed, with one fail for the halfway state. The last two rounds were not reviewed again |
| 4 Long time | `7925e47` | Soak passed. Reviewer called the stills borderline. Fixes made since |
| 5 Sound | `b27751e` | Every measured target met. Not yet heard by anyone |
| 6 Finish | the commit that adds this report, `v2-phase6-complete` | Every technical check passed. Art review not clean, see below |

The independent reviewer's last verdict was "strong material and palette; not yet finished as a continuous hour-long piece". It failed the halfway still, which looked like lips or an eye. The canyon now closes and loses its color before the stone comes apart. I no longer see the eye, but the reviewer has not seen the new version.

## 2. Picture and speed

GPU time on the RTX 3080 at 3840 × 2160, 60 fps cap, 599 frames each, in ms.

| State | Offscreen mean | Offscreen worst (limit 13.0) | Fullscreen mean | Fullscreen worst (limit 14.5) |
|---|---|---|---|---|
| Monolith | 6.4 | 8.8 | 6.1 | 8.1 |
| Relief | 7.5 | 9.7 | 7.6 | 9.6 |
| Halfway | 7.3 | 9.7 | 7.5 | 9.3 |

Mean time per pass, offscreen, in ms. These come from Unreal's GPU timings in a CSV capture, not a `ProfileGPU` table.

| Pass | Monolith | Relief | Halfway |
|---|---|---|---|
| Drawing grains | 1.74 | 1.88 | 1.86 |
| Shading | 0.86 | 1.90 | 1.79 |
| Light volume | 0.99 | 0.88 | 0.84 |
| Forms and seabed | 0.82 | 0.85 | 0.86 |
| Silt and finish | 0.38 | 0.35 | 0.35 |
| Density | 0.30 | 0.33 | 0.30 |
| Smoothing over time | 0.30 | 0.31 | 0.31 |
| Surface normals | 0.24 | 0.24 | 0.24 |
| Moving grains | 0.23 | 0.21 | 0.22 |
| Water | 0.23 | 0.21 | 0.21 |
| Readings for the sound | 0.14 | 0.14 | 0.14 |

- **Brightness over the soak:** the monolith averages 89% dark (up to 64/255), the relief 96%. The brief asked for about 70% dark and 25% middle, so both are darker than that. The two reference pictures are 89% and 86% dark.
- **Readings for the sound:** one frame late at 60 fps. Collecting them took at most 0.005 ms, and nothing waits for them.

## 3. Soak and sound

**Four simulated hours at native 4K, every frame drawn**

| | Result |
|---|---|
| Full readings, 10 s apart | 1,440 |
| Broken grains, silt, water, seabed or pixels | 0 |
| Pixels at 255 | 0 |
| Farthest body grain | 1.02 × half the box |
| Peak of the seabed's memory | 0.112, level from the first hour |
| Mean brightness, monolith | 24 to 31 of 255 |
| Mean brightness, relief | 32 to 38 of 255 |

The simulation ran in larger frames (8 per simulated second), with its usual 1/30 s step. This is the third full run. The first two also passed, before later visual changes.

**`audio_preview.wav`, current version**

| | Result | Target |
|---|---|---|
| Length | 300 s, stereo, 48 kHz | 5 minutes |
| Peak | -11.6 dBFS | below -1.0 |
| Floor | -28.1 dBFS | -30 to -26 |
| Silt against peak shear | correlation 0.91 | follows it |
| Piano rests | 47 to 79 s | 30 to 90 |
| Clicks or broken samples | none found | none |

Over 90 simulated minutes, rendered from the first soak's readings, 21 of 52 piano questions went unanswered (40%) and rests ran 37 to 86 s.

## 4. Repository

- **v1:** all sixteen checks passed. The protected v1 files have not changed during v2.1.
- **Git:** everything is local on `v2-monolith`. Nothing was pushed, and no generated media is committed.
- **Cleaned:** `Saved/TempAudit/` and everything in `Saved/OceanicCaptures/` are deleted. `Saved/OceanicReview/` holds only the review pack.
- **Left alone:** `Docs/WaterStudies.html` and `GEMINI_006.md` are your untracked files, so `git status` will still list them. `Saved/Screenshots/WindowsEditor` holds 258 older v2 stills (939 MB) beside the v1 ones. The brief did not name that folder.

## 5. What needs your eyes and ears

Run `.\LivingCurrent.cmd v2`. It opens fullscreen at 4K with sound. A test launch showed no text and no cursor, and sound was playing.

1. **Motion.** Judged only from stills and short bursts of frames. Look for shimmer on the relief's crests.
2. **The change between forms.** Press `2`, then `1`; each takes about 90 s. The edge looks tattered as the stone starts to dissolve.
3. **Dark tones on the OLED.** Look for banding or crushed blacks in the water.
4. **Faces.** Does any canyon or fold still read as an eye or a mouth?
5. **Dust ribbons.** They sometimes loop and can look decorative.
6. **The relief's material.** The reviewer saw suede or draped cloth in it.
7. **The sound.** Is the floor right on your speakers, does the silt sound like sand, and are the piano's rests too long? `om.Sound` sets the loudness.

**Review pack**, in `Saved/OceanicReview/`: `final_monolith.png`, `final_relief.png`, `final_morph_w050.png`, `soak_1h.png`, `soak_4h.png` and `audio_preview.wav`. All are from the final version.
