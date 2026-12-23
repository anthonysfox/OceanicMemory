# Prototype 003 — Granular Pigment

Run `.\LivingCurrent.cmd pigment` (mode 7). [Compare the seeded captures](Compare.html) or see [controls and implementation](TECHNICAL.md). Modes 0–6 remain unchanged.

## Visual review

Built Win64 Development Editor with the project editor closed. Used the command-line review on the RTX 3080 with DX12 SM6 at 1920 × 1080, seed 71, 2,500,000 particles, `om.Biome -1` (auto metamorphosis cycle, 45 s per landscape), `om.Cohesion 1`.

- **Pass 1–3 (Oceanic prototype):** Moved from 1.5M noisy dots to 2M coherent RK2 fluid-advected micro-grains with crest-locked pearl highlights, confirming sharp strata through 300 s.
- **Pass 4 (6-landscape metamorphosis & 60 fps optimization):** Added six physics-coupled landscapes (**Ocean → Icelandic → Desert → Volcanic → Woodlands → Aurora**), 1-tap nearest-voxel deposition, and shallow macro depth of field.
- **Pass 5 (2.5M grains, macro clumping, memory fossils & projected light):** Scaled to 2,500,000 finer micro-grains with per-tick 128³ density-gradient cohesion + soft pressure + shear shatter, density-modulated memory-fossil lifespans, and projected landscape lighting (ocean caustics, canopy dapple, alpine shafts, under-lit volcanic bounce). Widening the cohesion gradient to `h = 3.6/128` restored broad, velvety sculptural clumps through 300 s.
- **Pass 6 (3D gallery box, hybrid micro-normals, rim light, HDR bloom & native 4K):** Added a ray-intersected recessed 3D architectural box (`om.Box`) with real cast particle shadows and colored wall bounce, blended 2–3 px screen-space depth normals with 3D macro normals + opposite-side studio rim light, added quarter-res pre-tonemap physical HDR bloom (`om.Bloom`), HDR10 display output mode (`om.HDR`), frame-rate-independent `VelUV` for 120 fps, and native 4K launch presets (`pigment4k`, `pigmenthdr`).
- **Pass 7 (1-point recessed vitrine framing, museum plaster redesign, nature-event base spawning & Pastel Galaxy):** Matched `BoxScale` 1-to-1 with an inset 1-point perspective gallery box featuring clean matte museum-stone plaster walls (`om.BoxTone`, default `0.65`), directional 45° chamfer bezel framing, smooth analytical corner AO, and a 16-step soft spotlight shadow pass (removing blotchy local wall reflections and sine-grid patterns). Rewrote emitters so particles rise from the box floor according to each natural event (breaking waves, barchan dunes + cross-wind, branching magma fissures, forest-floor moss clusters, aurora horizon arcs) and added biome `6` (**Pastel Galaxy**)—a Keplerian-rotating logarithmic spiral galaxy with continuous pastel hue-shifting and cosmic dust lanes (`.\LivingCurrent.cmd galaxy` / `galaxy4k`).

Inspected seed 71 PNGs at 1920 × 1080 across the full 7-biome cycle (`.\LivingCurrent.cmd long 7`) and dedicated Pastel Galaxy review (`.\LivingCurrent.cmd review 7 "om.Biome 6"`).

| Time / Mode | Observations |
| --- | --- |
| 3 s (Ocean) | Massive breaking turquoise-and-pearl wave surging inside the recessed box, casting crisp 3D shadows onto the right wall and floor with glowing HDR crest bloom. |
| 60 s (Icelandic) | Craggy basalt and frothy glacial ridges hovering inside the box, throwing shadowed silhouettes across the receding walls. |
| 120 s (Desert) | Wind-swept golden-ochre and burnt-sienna sand dunes curling across the vitrine with fine wind-blown spray and warm floor shadows. |
| 180 s (Woodlands) | Mossy emerald canopy billows and persisting amber-volcanic memory fossils rising from the floor with dappled sunlight. |
| 3–60 s (Pastel Galaxy) | Swirling pastel lavender, rose, peach-gold and mint-cyan spiral arms rotating smoothly around a dark galactic eye inside the clean matte box, casting soft violet-lavender bounce and shadows onto all four walls. |

- **Pass 8 (Option A Hyper-Realism — 3D Voxel Colored GI, PBR & Camera Optics):** Upgraded the density grid to an L2-resident 64³ `RGBA16F` Voxel Colored GI volume (1-in-4 subsampled RGB+mass deposit) for smooth multi-bounce color bleed onto the matte off-white walls, white-floor upward bounce into wave undersides, and inter-particle scattering. Replaced Blinn-Phong with Cook-Torrance GGX specular + Oren-Nayar rough diffuse (with micro-plaster wall bump), added blue-noise IGN jittered soft area shadows, subtle vitrine front glass reflection (`om.Glass`), 12-tap Vogel-disk circular bokeh DoF, and fine photographic sensor grain.

## GPU profile

UE 5.9.0 Development Editor, RTX 3080 12 GB, DX12 SM6, **native 4K (3840 × 2160)** windowed (`OM_4K=1`), 60 fps cap, default 0.58 speed and **5,000,000 particles** with Option A (64³ Voxel GI + PBR + 12-tap bokeh DoF). Unreal CSV with GPU stats enabled (`Profile(20261222_185710).csv`), rows 121–719 of 720. Times are milliseconds.

| Scope | Mean per presented frame | p95 | Mean when active | Active frames |
| --- | ---: | ---: | ---: | ---: |
| FrameTime | 21.088 | 29.833 | 21.088 | 599 |
| OMPigmentFlow | 0.032 | 0.088 | 0.087 | 220 |
| OMPigmentPressure | 0.111 | 0.295 | 0.302 | 220 |
| OMPigmentAdvect | 1.185 | 3.367 | 3.226 | 220 |
| OMPigmentDeposit | 0.045 | 0.121 | 0.121 | 220 |
| OMPigmentFilter | 0.007 | 0.018 | 0.019 | 220 |
| OMPigmentRaster | 4.008 | 4.499 | 4.008 | 599 |
| OMPigmentShade | 0.885 | 1.100 | 0.885 | 599 |
| OMPigmentBloom | 0.072 | 0.072 | 0.072 | 599 |
| OMPigmentResolve | 0.360 | 0.366 | 0.360 | 599 |

All nine GPU scopes totaled **6.71 ms** mean per presented frame at **native 4K 3840 × 2160** with 5,000,000 grains (lowering `om.PigmentCount` to `3500000` locks 60 fps even in windowed mode). Multi-hour stability remains untested.

# Prototype 002 — Liquid Memory

Run `.\LivingCurrent.cmd liquid`. [Compare the seeded captures](Compare.html) or see [controls and implementation](TECHNICAL.md). The launcher still starts Current by default. The project uses only local Unreal C++ and shaders for playback.

## Visual review

Built Win64 Development Editor with the project editor closed. Used the command-line review on the RTX 3080 with DX12 SM6. The initial 64³ flow and 128³ dye volumes blended into broad hazy lobes at 12, 30 and 60 s. A 96³ flow field, 192³ dye field and sharper extinction restored color and depth but left a nearly solid shape with conspicuous bands. Narrowing and varying the supply opened gaps. Stronger stirring with 0.77 correction broke the bridge into softer pieces at 12 s. Settled on 0.9 correction, a staggered backtrace and gentler confinement.

A hybrid surface and volume response gave the most convincing overlap. Interpolating the entry into dense dye, filtering with a cubic spline and taking three finer ray steps through pigment reduced regular ridges. The fixed sampling offsets trade some banding for a fine stipple. The remaining ribs are most visible on bright, tilted folds.

Inspected these seed 71 PNGs at 1920 × 1080 from one continuous offscreen run. Times are simulated seconds.

| Time | Liquid Memory |
| --- | --- |
| 3 | A narrow green bridge links a small left turn to a high, blue overhang. Pearl veins curve around dark navy channels. |
| 12 and 12.033 | An emerald sheet shelters a black opening on the left. The thin hook below it and the large right curl stay connected across the two frames. Small highlights move along the underside. |
| 30 | A long blue band crosses between two green folds. A bright oval catches light inside the left crest. The lower gap is still clear. |
| 60 | A thicker green lip curls forward across blue layers. The pale upper left still shows a pattern of closely spaced ridges. |
| 120 | A broad bright sheet fills the left side. A much smaller blue curl is silhouetted at the right. The left highlight loses some color. |
| 180 | Darker overlapping loops open into a central slot. A small detached blue patch sits below the left fold. |
| 300 | Two separate masses face across a black channel. The right crest still contains green, blue and pearl, with a faint strand above it. |

Compared directly with the existing Living Matter 12 and 30 s images. Liquid gives the crossings greater weight, better separation between colors and darker, more continuous interiors. The narrow veins wrap with the folds, but the broad faces can look polished or plastic. Living Matter retains finer individual threads and its 30 s arch has the stronger silhouette. The two simulations use different source geometry and dynamics, so the comparison evaluates compositions at equal time. It cannot isolate the renderer.

Across all eight captures 53.3–70.6% of pixels were pure black. The mean absolute difference across the adjacent pair was 2.14 per 8-bit RGB channel including black. A few fine edges still show a screen pattern and the highlights can broaden too much. Five simulated minutes and a few sampled instants cannot establish multi-hour stability, absence of repetition or flicker-free playback. Pressure residuals were not measured.

[LiquidMemory.mp4](LiquidMemory.mp4) contains 300 consecutive captures at 18 fps. Inspected source frames 240, 360, 361 and 539. The first and last show the raised clear opening shifting from right to left. The middle pair matched the long review byte for byte. FFmpeg decoded all 300 frames without error. I did not watch the entire movie in real time.

Regenerated the five Current and five Matter1 PNGs after the final build. All ten SHA-256 hashes matched the existing captures. Indigo and Nacre use the same unchanged particle renderer but were not recaptured in this review.

## GPU profile

UE 5.9.0 Development Editor, RTX 3080 12 GB, DX12 SM6, 1920 × 1080 windowed, 60 fps cap and default 0.58 speed. Unreal CSV with GPU stats enabled, rows 121–719 of 720 as in the earlier profiles. All times are milliseconds. CSV names end in 161039 and 161938 on 2026-12-21. The two builds differ in both the shaders and the grids.

| Run | Mean frame | p95 frame | Mean GPU | p95 GPU |
| --- | ---: | ---: | ---: | ---: |
| Initial 64³ flow, 128³ dye, volume | 16.67 | 16.86 | 5.49 | 6.16 |
| Final 96³ flow, 192³ dye, hybrid | 16.67 | 16.96 | 10.98 | 12.05 |

| Final GPU scope | Mean per presented frame | Mean when active |
| --- | ---: | ---: |
| OMFlow | 0.026 | 0.090 |
| OMPressure | 0.085 | 0.294 |
| OMDye | 0.193 | 0.668 |
| OMPearl | 0.195 | 0.195 |
| OMLiquidMarch | 8.285 | 8.285 |

The simulation ran on 173 of 599 sampled frames. It took 1.05 ms per active frame and 0.30 ms averaged over all frames. Shading and marching ran every frame and averaged 8.48 ms together. The remaining GPU time includes Unreal's other work. This was a short sample near startup. Reduce ray steps first if rendering is slow. The uncapped review and screenshot export are separate from these measurements.

# Prototype 001B — Living Matter

Run `.\LivingCurrent.cmd matter`. The default launcher still opens Prototype 001. See [controls and rendering](TECHNICAL.md) and the [local comparison viewer](Compare.html).

## Visual review

Built the Win64 Development Editor module with the editor closed. The original simulation feeds both renderers. The initial 128³ reconstruction blurred the edges and left detached highlights at 3 and 12 seconds. After profiling, a 192³ grid with projected density recovered the curls but still looked flat at crossings. Adding depth-weighted highlights produced spots at 12 and 60 seconds. Filtering depth at several scales and restricting the brightest accents to concentrated near folds softened those spots.

Compared the five supplied Current frames with the final 1920 × 1080 Living Matter captures, seed 71, 250,000 particles. All five regenerated Current PNGs matched their pre-change SHA-256 hashes. All five Living Matter PNGs matched a second review byte for byte on this machine.

| Simulated time | Observations |
| --- | --- |
| 3 s | The left curl has a dark hollow beneath a thin pearl rim. The green bridge has more visible overlap and less glare. |
| 12 and 12.033 s | The lower curl passes under a darker blue layer. The silhouette and crest remain continuous across the pair. Some fine streaks remain near the center. |
| 30 s | The strongest sense of depth comes from the shaded underside of the large arch and the black opening beneath it. The small left curl remains distinct. |
| 60 s | The broad central sheet retains more color through the turn. The lower fringe still looks mottled and some fine structure is softer than Current. |

Pure black occupied 41–56% of the Living Matter frames. Mean absolute change per 8-bit RGB channel across the adjacent pair was 1.99 in Living Matter and 3.05 in Current. This includes the black background. Inspected the 12 s alternate presets as well. Indigo has the darkest interiors and fewest visible threads, Nacre the palest crests and clearest strands.

## GPU profile

RTX 3080 12 GB, UE 5.9.0 DX12 SM6, 1920 × 1080 windowed, 60 fps cap, default live speed and particle count. Separate 720-frame Unreal CSV captures with GPU stats enabled. Used rows 121–719 (599 frames) after warm-up because the last row lacked pass timings. Times are milliseconds.

| Run | Mean frame | p95 frame | Mean GPU | p95 GPU |
| --- | ---: | ---: | ---: | ---: |
| Current | 16.67 | 16.85 | 4.21 | 8.46 |
| Initial Matter 128³, 104 steps | 16.67 | 16.91 | 5.55 | 5.83 |
| Final Matter 192³, 156 steps | 16.67 | 16.88 | 5.95 | 6.17 |

| Mean GPU scope | Current | Initial Matter | Final Matter |
| --- | ---: | ---: | ---: |
| OMScatter | 0.527 | unmeasured | 1.022 |
| OMDevelop | 0.183 | unmeasured | 0.066 |
| OMDeposit including clear | — | 0.145 | 0.227 |
| OMFilter, three axes | — | 0.114 | 0.266 |
| OMShade | — | 0.078 | 0.178 |
| OMMarch including composite | — | 1.271 | 1.615 |

The four new scopes totaled 2.29 ms in the final run. Whole-frame GPU time rose 1.74 ms over Current. Other work and clock variation affect those separate runs. The initial and final shaders differ as well as the resolution. Local CSV filenames end in `151825` (Current), `151006` (initial) and `151758` (final) on 2026-12-21.

## Remaining limits

Shadow sampling is approximate. The detail layer can merge depth-separated sheets. The low-density fringe can look grainy or soft. Test the 12–30 s transitions in a longer live session for flicker and compare shorter persistence before increasing resolution. These short profiles and stills do not establish sustained performance or temporal stability. Other GPUs remain untested.

# Prototype 001 — The Living Current

## Completed

- Inspected UE 5.9.0 build 61469031, plugins and the local Unreal MCP tool descriptions. Niagara stack editing and scene capture were available. No custom HLSL graph authoring operation was found.
- Built and launched the C++ and HLSL prototype with 250,000 GPU particles on the RTX 3080 12 GB.
- Inspected 1080p frames across three visual passes. Reduced paired vortices, varied circulation, deepened the blues and added short exposure history to connect individual marks.
- Inspected final captures at 3, 12, 12.033, 30 and 60 simulated seconds. All five files matched byte for byte on a repeat review with seed 71 on this machine.
- Windowed profile at 1920 × 1080 with a 60 fps cap, excluding the first 120 of 720 frames. Mean frame time was 16.67 ms, 95th percentile 16.94 ms. Unreal reported 4.31 ms mean GPU time. This was a short sample.

## Limits and next steps

- Density is measured in projection. Crossed sheets can brighten even when separated in depth. Sparse areas can show individual streaks.
- The artwork renders during play through the HUD. Scene geometry and lighting do not occlude or shade the particles.
- Review captures use fixed time increments. Live exposure varies with frame cadence. Other GPUs and multi-hour playback remain untested.
- Next, observe a longer session for recurring silhouettes and overbright folds. Compare slower motion and shorter persistence against the current seed before adding new systems.
