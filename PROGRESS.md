# v3 — Pressed Sand

Run `.\LivingCurrent.cmd v3assets` once, then `.\LivingCurrent.cmd v3`. Full account in [Docs/AUTONOMOUS_REPORT.md](Docs/AUTONOMOUS_REPORT.md).

- **Built:** one solid body of pressed sand that a front carves open and that heals, a bed that every current reshapes, and one key light over both. Changing form, the body runs out as sand while the camera glides down.
- **Measured** on the RTX 3080, 3840 × 2160, 60 fps cap, 500 frames each: worst GPU frame 7.6 ms (monolith), 9.4 (relief) and 12.4 (held halfway). Limits are 13.0 offscreen and 14.5 fullscreen.
- **Soak:** 26 simulated minutes in nine runs between the start and 4 h. Nothing broken, no pixel at 255.
- **Checks:** all sixteen v1 checks pass.
- **Inspected** in 4K stills beside both references, and in bursts through one erosion, three waves and the change both ways. Not watched or heard live.
- **Open:** thinner smoke and more angular rock than the reference, crisper threads in the current, and one unexplained 46 ms frame in an early fullscreen run.

# v2.1 — Final Art Pass

Run `.\LivingCurrent.cmd v2`. Full account in [Docs/AUTONOMOUS_REPORT.md](Docs/AUTONOMOUS_REPORT.md).

- **Changed:** bedded, craggy stone whose outline drifts over hours. Dark smoke with colored grit in place of ribbons. The relief on its own 149 s clock, rock at rest and satin in motion. Grains and smoke carry the change between the forms. A quieter, darker silt and a softer piano.
- **Fixed:** the level bar of silt as the canyon closed. A force that depended only on height held it there.
- **Measured** on the RTX 3080, 3840 × 2160, 60 fps cap, about 600 frames each: worst GPU frame 9.9 ms (monolith), 11.9 (relief) and 12.2 (held halfway), offscreen and fullscreen together. Limits are 13.0 and 14.5.
- **Condensed soak:** about 13 simulated minutes from the start, 1 h and 4 h. Nothing broken, no pixel at 255.
- **Checks:** all sixteen v1 checks pass.
- **Inspected** in stills at 1080p and 4K, both references side by side, and nine consecutive frames per state. Not watched or heard live.
- **Open:** the monolith reference has sharper ledges and finer smoke.

# v2.1, Phase 6 — Finished Piece

Run `.\LivingCurrent.cmd v2` for native 4K60 with sound. Full account in [Docs/AUTONOMOUS_REPORT.md](Docs/AUTONOMOUS_REPORT.md).

- **Measured in real fullscreen** on the RTX 3080, 3840 × 2160, 60 fps cap, 599 frames each: GPU mean 6.1 ms and worst 8.1 (monolith), 7.6 and 9.6 (relief), 7.5 and 9.3 (held halfway). Offscreen the worst frame was 9.7 ms, against a limit of 13.0.
- **Changed:** the canyon now closes and loses its color before the stone comes apart, and grains turn charcoal as soon as they lift. Halfway between the forms it used to look like lips or an eye. An independent reviewer had failed that still and has not seen the new one.
- **Soak repeated** on this version: four simulated hours, 1,440 readings, nothing broken, no pixel at 255. Brightness between the forms is now 27 to 41/255.
- **Launch:** no text and no cursor on screen, and sound reached the speakers' mixer. Watched only as one screenshot after about 40 s.
- **Readings:** they arrive one frame late at 60 fps. Collecting them took at most 0.005 ms.
- **Checks:** all sixteen v1 checks pass on this build.
- **Left for a person:** everything that needs eyes or ears over time. See the report.

# v2.1, Phase 5 — Sound

- **Built:** a low floor on D and A under the stone, moving to G and D under the water. Silt that hisses when the water shears. A felt piano that plays two to six notes and then rests. Nothing is sampled. `v2` now has sound, and `om.Sound 0` silences it.
- **Five-minute preview**, driven by recorded readings through the monolith dissolving: peak -11.2 dBFS, floor -28.1 dBFS, no clicks or broken samples. Silt follows peak shear with a correlation of 0.91. Piano rests of 47 to 79 s.
- **Ninety simulated minutes:** 83 phrases, 21 of 52 questions unanswered, rests of 37 to 86 s. They average 66 s over stone and 55 s over water.
- **Open:** judged by measurement and spectrogram only. Nobody has listened yet.

# v2.1, Phase 4 — Long Time

- **Built:** one double-precision clock for five slow cycles (211, 1151, 1877, 2837 and 3613 s). The new one changes the water, from thick with small eddies to thin with large ones. The graphics card now measures shear, energy and crest cover, and hands them over without waiting.
- **Soak:** four simulated hours at native 4K, every frame drawn, about 32 minutes of real time. In 1,440 readings, 10 s apart, no grain, water cell, seabed cell or pixel was broken and no pixel reached 255. Body grains stay within 1.03 box widths. The seabed's memory levels off near 0.11.
- **Brightness over the hours:** 24 to 31/255 on average in the monolith, 32 to 38 in the relief, 27 to 47 between them, the same in every hour.
- **Fixed on the way:** silt that had left the picture is retired, where up to 135,000 spent grains used to sit far outside. Canyons open from one place and close back to it, because shrinking evenly left two hollows like eyes. The body's edge gathers evenly instead of in torn sheets.
- **Review:** an independent reviewer called the first soak's stills borderline for those last two faults. Both were changed and the whole soak was run again. The reviewer has not seen the new stills.
- **Open:** a slightly tattered edge near the end of the gathering (visible at 4 h) and as the monolith starts to dissolve. Ribbons can loop.

# v2.1, Phase 3 — Mineral Color

- **Built:** four mineral palettes of stone, warm, cool and water, blended in Oklab. The monolith stays charcoal and shows amber and teal strata only where it is torn open. The relief lays bronze and teal along its sheets over a slate floor. `G` switches to grayscale.
- **Closed from Phase 2:** grains now cover the canyon floor. The canyon has pinches and side chambers, so it no longer reads as an eye or mouth in the views that did. The body's rim gathers evenly.
- **Brightness at 4K, seed 71** (dark is up to 64/255, highlight above 140): monolith 89% dark, 11% middle, under 0.1% highlight. Relief 96, 4 and under 0.1. The two target pictures measure 89, 10, 0.5 and 86, 14, 0.5. Nothing reaches 255.
- **Backdrop:** a sampled dark area stays within 0.15 display steps of a smooth gradient.
- **Measured offscreen** at 3840 × 2160, 599 frames each, one color pass before the last: GPU mean 6.3 ms and worst 9.1 (monolith), 7.3 and 9.5 (relief), 7.2 and 9.3 (halfway).
- **Steadiness:** about 10,800 pixels of 8.3 million blink in the monolith and 60,000 in the relief.
- **Open:** the relief is darker than its target and its crests can look satiny. Steep faces can show a short saw-toothed edge at 1080p (seed 20 at 160 s). Halfway through the change nothing dominates the frame.

# v2.1, Phase 2 — Matter That Moves

Branch `v2-monolith`. Run `.\LivingCurrent.cmd v2`. Ran without Anthony present, after the review stop was lifted. Four rounds of changes, the agreed limit. Not a clean pass: the gaps below went into Phase 3.

- **Rebuilt in the audit:** the first version failed its own review (pale stone in two lumps, a blurred relief, a ragged sheet halfway). The monolith is now one long charcoal body with beds draped at four scales. The relief is overlapping terraced sheets curled by two travelling eddies. Sharp shadows and hollows are read from the forms themselves. The seabed now opens from the middle, so the frame never shows its edge.
- **Measured offscreen** on the RTX 3080, 3840 × 2160, 60 fps cap, 599 frames each: GPU mean 6.3 ms and worst 9.4 (monolith), 7.2 and 9.2 (relief), 6.6 and 9.0 (held halfway).
- **Steadiness:** across eight consecutive 4K frames at a 60 fps step, about 5,600 pixels of 8.3 million blink by more than 20 levels in the monolith, 51,000 in the relief and under 70 halfway.
- **The change between forms:** sampled every 5 s for 110 s in both directions. The largest one-frame difference rises and falls smoothly, with no spike.
- **Quiet ground:** 75% of the relief was at or below 40/255 in the seed 71 still at 213 s, one round before the last.
- **Inspected in stills:** both modes and the halfway state at 4K, seeds 20 and 42 at 1080p, both directions of the change at 720p. Not watched live.
- **Open:** no grains cover the canyon floor, so the water behind shows through it. Seed 20 at 160 s then looks like a mouth. Late arrivals form sprouts around the body that can look like legs.

# v2.1, Phase 1 — Real Grains in Space

Passed Anthony's review. Saved in `36d4cdb`.

- **Built:** 1.4M opaque lit beads and 200,000 silt grains in a real volume, replacing the height surface. A 128³ density volume is rebuilt every displayed frame for shadow and occlusion. Grayscale is locked. The old renderer is saved in `f785caa`.
- **Measured offscreen** on the RTX 3080, 3840 × 2160, 60 fps cap, 599 frames each: GPU mean 6.2 ms and worst 7.6 (monolith), 6.2 and 7.5 (relief), 6.0 and 8.0 (held halfway between). Drawing the grains is the largest part, 2.6 to 3.1 ms. Native fullscreen has not been timed.
- **Framing:** measured by eye, the monolith's body fills about 72% of the frame width. All four edges are clear, silt included, in the seed 71 still at 2 s.
- **Steadiness:** across eight consecutive 4K frames, 58 to 111 pixels of 8.3 million blink by more than 20 levels in the monolith and 139 to 167 in the relief. No pulse on simulation ticks showed in those frames.
- **Inspected in stills:** both modes at 4K. At 1080p, the monolith at 80 s, both modes with seed 20 (before the last silt change) and the halfway state.
- **Checks:** all sixteen pass on this build, and 006 and 017 still match their bookmarks.
- **Still weak:** a small clump at the monolith's left tip, spurs on the canyon lip and tiny dark gaps on its front. Its silt reads as dust more than ribbons. With seed 20 it looks a little like a shell. The relief's terraces are fairly regular. Motion is only a gentle swell. Not watched live.
- **For Phase 2:** fine lighting uses surface normals stored when the grains are placed. Once grains flow freely, those must be worked out again as they move.

# v2, Phase 1 — Matter Before Color (replaced)

The height surface version. Its 4K reviews failed and v2.1 above replaced it.

**Fourth pass** (`Shaders/TidalMonolith.usf` and two defaults in `TidalMonolith.cpp`)

- **Changed:** coarse grain over the whole monolith, a lighter relief, thin stepped ledges in bundles along the folds, and one wide rift with faint cracks. `SplatScale` is now 0.667 and `BedLuminance` 0.012.
- **Loop and scar:** both were small cracks from the same noise term, not a grid fault. Cracks may now only run one way, so neither can form there.
- **Measured** on the RTX 3080, native 3840 × 2160 fullscreen, 60 fps cap, 599 frames each, `SplatScale 0.667`: GPU mean 10.6 ms and worst 11.9 (monolith), 9.1 and 10.3 (relief), 11.0 and 12.5 (halfway between). Halfway peaked at 14.8 ms until the splat stopped writing zeros.
- **Values at 4K:** at 213 s, 52% of the relief is at or below 40/255 (was 90%). Monolith fine contrast at 63 s is 0.128 (was 0.036, by our own measure).
- **Inspected:** both 4K stills, three later moments of each mode and three moments of the change to monolith at 1080p. The bed shows no banding.
- **Checks:** `bookmark`, `bookmark017` and `repeatable` pass. The other thirteen were last run on the first pass.
- **Still weak:** late in the change to monolith, grains leave a bare patch near the middle. The forms look overlaid halfway. The rift can split into several pieces or curve back on itself. At some later moments the monolith touches the bottom of the frame, and faint rings show in the relief's quiet ground. Not watched live.

**Third pass** (`Shaders/TidalMonolith.usf` only)

- **Changed:** the relief gathers into one main S-fold with quiet ground around it. Grain and sheen follow height, so low ground is calmer. The monolith sits lower and smaller, and its far flank fades into haze. Bright dots at the shadow edges are gone from the two reported spots.
- **Measured**, same conditions as below: GPU mean 10.8 ms and worst 12.6 (monolith), 11.0 and 12.1 (relief), 11.3 and 12.9 (halfway between).
- **Values at 4K:** relief at 146 s has 70% of pixels at or below 25/255, 69% in one connected area. On four sampled rows the monolith's right flank at 45 s averages 13 to 38/255 until it fades into the 9 to 10/255 bed. Fracture cores are about 3/255.
- **Inspected:** both 4K stills at full frame, three later moments of each mode and three moments of the change to monolith at 1080p. The bed shows no banding.
- **Checks:** `bookmark`, `bookmark017` and `repeatable` pass. The other thirteen were last run on the first pass.
- **Still weak:** at some later moments the monolith touches or crosses the bottom of the frame. During the change to monolith the old relief leaves a ragged faint outline, and halfway through the forms look overlaid. Faint rings still appear in the relief's quiet ground. Not watched live.

**Second pass**

- **Changed:** charcoal monolith with one rounded volume, a grainy soft outline and faint haze behind it. Fewer, larger relief folds with dark hollows. Sheen default 0.25. Grain now holds through bright crests, shadows continue past the frame, and the contour lines and pits are gone.
- **Measured**, same conditions as below: GPU mean 10.9 ms and worst 12.1 in both modes, 11.3 and 12.6 halfway between.
- **Values at 4K:** relief at 122 s has 38% of pixels at or below 25/255. The monolith's 99th percentile fell from 151 to 99 and its peak from 195 to 169.
- **Bed:** no flat steps. A 384 × 960 strip stays within 0.2 display steps of a smooth gradient.
- **Checks:** `bookmark`, `bookmark017` and `repeatable` pass. The other thirteen were last run before this pass.
- **Still weak:** a small ring in the relief at 6 minutes, a small flat patch late in the change to monolith, and overlaid forms halfway through a change. Not watched live.

**First pass**

- **Built:** 1.4M grains splatted into a height surface, filtered, lit from the side with shadows and occlusion, and steadied over time at native 4K. Grayscale is locked. The forms and their motion are provisional.
- **Measured** on the RTX 3080, native 3840 × 2160 fullscreen, 60 fps cap, 599 frames each: GPU mean 10.6 ms and worst 11.7 (monolith), 10.6 and 11.8 (relief), 11.0 and 12.5 (halfway between). With `SplatScale 0.667`, 12.8 and 13.9 on the monolith. The splat pass alone takes about 7.7 ms.
- **Inspected in stills:** both epochs at 4K after 40 s, the monolith and relief at several later times at 1080p, the pulse, and both directions of the change between them. After aligning for movement, neighboring 4K frames differ by about 1 to 2 display steps.
- **Live:** every key but `1` in a 1080p window, then `1` and `S` at native 4K. These were scripted key presses. Nobody has sat and watched it.
- **Corrected along the way:** slits at the monolith's edge, pits while matter thins, relief folds that closed into eye shapes, and straight shear lines near the frame's sides.
- **Still weak:** halfway through a change the two forms look overlaid. A fracture can still close into a small loop.
- **Renderer settings:** virtual shadows, ray tracing, distance fields, Lumen, Substrate and skin cache shaders are off for the whole project. All sixteen checks pass on this build, and 006 and 017 still match their bookmarks.

# Prototype 025 — One Life, First Pass

Run `.\LivingCurrent.cmd 025`. Anthony asked for something more cohesive than six landscapes, that tells a story, with a new palette for each life. References: Refik Anadol and Maxim Zhestkov.

- **Built:** six chapters (before, it forms, it lives, forgotten, remembered, it lets go) replace the landscapes, and each borrows one of their movements. Six palettes of five colors. A life lasts 315 simulated seconds, about 15 minutes.
- **Reviewed in 1080p stills:** all six palettes with seed 71, and the change from one life to the next. Not watched live.
- **Corrected along the way:** pale crests turned the second chapter grey.
- **Unchanged:** 019 and 024 match a separate build of the previous commit in twelve stills each. `bookmark`, `bookmark017` and `repeatable` pass. The other checks were not run on this build.
- **Not built yet:** shapes still return on 024's schedule, not once per chapter five. The color pulse, the stain left for the next life and the music for each chapter are still to come.

# Prototype 024 — Longer and Fuller

Run `.\LivingCurrent.cmd 024`. Solo piano at Anthony's request: pieces a little more complicated and a little longer.

- **Built:** passages of 8 bars with a developed second half, a second tune, a two-voice duet, moving inner notes, and a third more time between returns. `logic` now plays 024, and `logic023` plays 023.
- **Checked:** three seeds of 760 s, 9 quiets in all, no faults, 10–18 dB below the return. At least 18 rests in each, never more than 58 s without one, up to 59 notes a minute. The loudest passage is 3.7 dB over the middle.
- **Corrected along the way:** the duet's faint echoes reached a high A and are now left out above F.
- **Unchanged:** 019 to 023 wrote identical test samples, and 022 and 023 identical MIDI files. With the return period matched, two 1080p stills are identical to 020's.
- **Suite:** all sixteen checks pass on this build.
- **Unjudged:** nobody has heard 024. The longer wait between returns has not been watched live.

# Live Link to Logic

`.\LivingCurrent.cmd logictest <Mac address>`, then `.\LivingCurrent.cmd logic`. [EVOLUTION.md](EVOLUTION.md) has the Mac setup.

- **Built:** 023 can be played by Logic on a Mac over the network, with no software to install on either side.
- **Checked on this PC:** an independent receiver (the pymidi library) heard 44 notes, 40 releases and 19 pedal moves, none missing or extra, within 3 ms of the MIDI file. The piece lets go of every key when it closes. After a stand-in Mac ended the session it rejoined and went on.
- **Suite:** all fifteen checks pass on this build.
- **Untested:** a real Mac, Logic, Wi-Fi and long sittings.

# Prototype 023 — One Piano

Run `.\LivingCurrent.cmd 023`. Same picture, solo felt piano, at Anthony's request.

- **Built:** four ways of playing one piano, taking turns with rests between. One-track MIDI file for Una Corda in Logic.
- **Checked:** three seeds of 760 s, 12 quiets, no faults, 10–17 dB below the return. At least 25 rests in each, never more than 44 s without one, up to 47 notes a minute. The loudest passage is 5.7 dB over the middle.
- **Corrected along the way:** echoes were too many and too high, the return ran 71 s without a breath, and one tune ran into the settling chords.
- **Unchanged:** 019 to 022 wrote identical test samples, and 022 an identical MIDI file. Two 1080p stills match 020.
- **Suite:** all fourteen checks passed. The MIDI export was then changed to merge keys struck twice at once, and the five music checks passed again.
- **Unjudged:** nobody has heard 023, and the MIDI file has not been opened in Logic.

# Prototype 022 — Taking Turns

Run `.\LivingCurrent.cmd 022`. Same picture. Level, sparse music with a MIDI file for Logic.

- **Built:** piano, cello and pad take turns over a four-chord loop at a fixed 54 bpm. Muffled piano, pedal sounds, faint hiss. `score022` also writes `Saved\Score022.mid`.
- **Checked:** three seeds of 760 s, 12 quiets, no faults, 7–11 dB below the return. The piano rests in at least 41% of bars, plays 31 s at most, and has at most 27 notes a minute. The loudest passage is 4.6 dB over the middle. The MIDI file parses, and every note on has its note off.
- **Corrected along the way:** the first version was too soft overall, its quiets barely dropped, and one stretch had 58 s of piano.
- **Unchanged:** 019, 020 and 021 wrote identical test samples. Two 1080p stills match 020.
- **Suite:** all thirteen checks pass on this build. The MIDI file later gained the sustain pedal and mod wheel. Notes and audio stayed identical, and the four music checks passed again.
- **Unjudged:** nobody has heard 022, and the MIDI file has not been opened in Logic.
- **Next, if wanted:** Spitfire through Logic from the MIDI file, then a live network link to the Mac, then the public domain Knight upright from VCSL so the piece can play without the Mac.

# Prototype 021 — One Theme

Run `.\LivingCurrent.cmd 021`. Same picture, music in a modern neoclassical manner, at Anthony's suggestion.

- **Built:** one theme with a variation for each shape, a flowing left hand, a descending bass, a build from piano to strings, and a closer piano. The quiet from 020 is kept.
- **Checked:** three seeds of 760 s, 12 quiets, no faults, 9–14 dB below the return. The left hand plays every 0.37 s with no gap over 4.4 s outside the quiet. 48 of 49 phrases end with the sigh.
- **Corrected along the way:** two tunes overlapped in the first minute, and some chords bent the sigh out of shape.
- **Unchanged:** 019 and 020 wrote identical samples in the 180 s and 760 s tests. Two 1080p stills match 020.
- **Suite:** all twelve checks pass on this build.
- **Heard:** Anthony found the constant piano tiring.

# Prototype 020 — The Music Finishes Its Sentence

Run `.\LivingCurrent.cmd 020`. Same picture as 019, different handling of the quiet.

- **Why:** Anthony listened to 019 and found it kind of nice, but it stopped on a high note as the picture darkened and resumed as something else. The note log showed the same: phrases met the dark wherever they were, then one lone glass note.
- **Now:** the tune steps down to the home chord before the dark, one low note holds through it, the opening of the returning phrase is asked, and the return completes it.
- **Checked:** 12 quiets over seeds 71, 5 and 137, no faults, 8–15 dB below the return. This quiet is fuller than 019's. 019 still writes identical samples, and two 1080p stills of 019 and 020 are identical.
- **Corrected along the way:** the first close lasted 36 s because a bar is 4.4 s, not 2.2. One question had only two notes and hung on a high one. Questions now sit low.
- **Suite:** all eleven checks pass. The nine picture checks ran before the final change to the question, which touches only 020's music.
- **Unjudged:** no listening notes on 020 yet.

# Prototypes 018 and 019 — The Water's Own Memory

On `prototype-007-onward`. Run `.\LivingCurrent.cmd 019`, or `018` for silence. [EVOLUTION.md](EVOLUTION.md) says what to watch and listen for.

- **Built:** all figures are gone from 018. The water keeps shapes its own current made, returns to them and changes them. 019 adds music composed and synthesized as it plays. 017 is untouched.
- **Reviewed in stills at 1080p:** seed 71 through 252 s, seeds 20261223 and 137 through 165 s, seed 5 through 56 s in desert, and each new water event. After the last change to how a return alters a memory, seed 71 was viewed again every 8 s through 248 s, seed 5 every 5 s through 40 s, and only the first two returns of seed 20261223. These were contact sheets, not playback.
- **Corrected along the way:** returning shapes were clouds until they kept real grain positions and pigment. The whirlpool and the parting current looked like perfect eyes. A shape turned to haze on its second return, so a return now rewrites 42% of its grains.
- **Weakest point:** a loose, ragged shape is harder to recognize than a hollow, a spiral or a contour. How well a cycle lands depends on what the water happened to make.
- **Music:** checked by measurement and by reading the notes. In a 180 s render for seed 71 the peak is -9.1 dB, the quiet falls 21 dB below the return, and the phrase F E D A comes back as F E F A.
- **Checks:** `Tests/check.py` now has ten, and all ten pass on this build. Blinking pixels are 29,717 for 017 and 10,166 for 018, of 8.3M. `bookmark017` compares 017 with its tag. It matched exactly in six runs out of six, but twice differed when other captures shared the GPU, starting from about 60 pixels that the fluid then enlarged. It now allows three tries, since changed code could not match at all. The 017 steadiness check starts at a fixed simulated time, because a wall-clock warm-up measured a different moment on a busy machine.

| CSV | Test of 019 at 4K, offscreen | Mean GPU | p95 GPU |
| --- | --- | ---: | ---: |
| 101403 | A shape returning, 60 cap: 59.98 fps, p99 frame 16.75 ms, none over 20 ms | 6.098 | 7.441 |
| 101457 | A shape returning, uncapped | 6.018 | 7.304 |
| 101521 | Whirlpool, uncapped | 6.480 | 8.239 |

These were taken just before the 42% and thinning changes. 60 fps is comfortable. At 120 the whirlpool's p95 is right at the 8.3 ms limit, so expect an occasional missed frame. Native fullscreen at 120 was not measured for 018 or 019, and neither were hours of continuous running.

# Prototypes 007–017 — What the Water Keeps

On `prototype-007-onward`, branched from `last-seen-006`. Run `.\LivingCurrent.cmd evolve` or a single step such as `012`. [EVOLUTION.md](EVOLUTION.md) has the steps, stills, settings and next ideas.

- **Reviewed in stills:** seed 20261223 at 1080p through 560 s and seed 137 through 270 s. Seed 71 was captured through 560 s for 017, but not all of those stills were viewed. Each form was viewed at its peak. The strongest moments are the changes between forms and the first color after the quiet.
- **Corrected along the way:** the underlayer caught highlights and sparkled. The premonition was first too solid, then invisible. New branches in the shared shader shifted 006, so 007 onward has its own file.
- **Steadiness:** at 4K60 with a medusa on screen, the largest frame step is 1.03 times the median. About 29,000 of 8.3M pixels blink for one frame, against 155,000–220,000 without the resolve. A calm 006 scene has about 17,000.

| CSV | Test at 4K | Mean fps | p99 frame | Worst | >20 ms | Mean GPU | p95 GPU |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 034633 | 017 from launch, 60 cap | 60.00 | 17.111 | 17.212 | 0 | 6.049 | 7.824 |
| 034702 | 017 from launch, 120 cap | 119.96 | 9.070 | 9.872 | 0 | 5.623 | 7.352 |
| 042301 | 017 shoal forming, speed 1.4, 120 cap | 119.99 | 8.927 | 12.923 | 0 | 6.506 | 7.969 |
| 035458 | 15 min offscreen, 60 cap, before the cleanup change | 60.00 | 17.049 | 40.477 | 15 | 6.499 | 8.386 |
| 042001 | 2.3 min offscreen, 60 cap, final | 60.00 | 17.057 | 20.868 | 1 | 6.517 | 8.225 |

The first two rows predate the last change to the premonition grains. Hours of continuous playback remain untested.

# Prototype 006 — Oceanic Memory in Focus

On `prototype-006-in-focus` (branched from `prototype-005-living-geology` at `7d76d75`), run `.\LivingCurrent.cmd focus` for native fullscreen 4K60 or `.\LivingCurrent.cmd focus120` for native fullscreen 4K120. Native 005 reference playback uses `.\LivingCurrent.cmd geologynative` / `geologynative120`, while the original 004 and 005 presets remain intact. [Compare 005D Native and 006A–D](Compare.html) (with the native 1:1 crop toggle and resolution readout) or see [controls and profiling](TECHNICAL.md).

## Visual review

Built UE 5.9 Win64 Development Editor with Unreal closed and no Live Coding. Verified DPI-enabled fullscreen startup (`-ini:Engine:[/Script/Engine.UserInterfaceSettings]:bAllowHighDPIInGameMode=True` without `-unattended`): startup and resize logs confirmed `canvas=3840x2160`, `artworkRT=3840x2160`, `viewport=3840x2160`, `backbuffer=3840x2160` (`dpiScale=1.750`) with zero 4K fallback warnings. All six `GeoDRef_3840x2160_*.png` and `FocusA_3840x2160_*.png` PNGs verified at 3840 × 2160; frames 90, 360, 361, 450, and 900 matched byte for byte (frame 1800 showed a localized fold-order variance between runs).

- **006B (isolated native 4K sweeps at 12 s):** Comparing `om.DoF` (`1.25 / 0 / 0.35`), `om.FocusResolve` (`0 / 0.15 / 0.67`), `om.FocusFilm` (`0 / 0.50 / 1.0`), `om.FocusDustSize` (`0.24 / 0.30 / 0.42`), and fixed single-`scale` velocity stretch eliminated the 4-pointed star/cross marks on isolated dust, removed foreground DoF haloing, tightened surface film reconstruction (spacing 2 px at 4K / 1 px at 1080p, bilateral color + depth + enclosed pinhole protection), and matched proportional brush length between 1080p (2× zoom) and native 4K (1:1). Settled defaults: `om.DoF 0.35`, `om.FocusResolve 0.15`, `om.FocusFilm 0.55`, `om.FocusDustSize 0.28`, `om.FocusStretch 1.0`.
- **006C (live display-cadence consecutive 4K captures at 60 and 120 fps):** Adaptive temporal history using a persisted `PF_R16F` previous-depth buffer and variance-clipped 3×3 neighborhood reduced sheet flicker (`meanDiffSheet` 2.900 at 60 fps and 2.644 at 120 fps vs 3.527 history-off and 4.343 fixed-52%) while restoring pure-black gaps (`39.54%` pure black at 60 fps / `39.58%` at 120 fps vs `31.95%` with `2.54%` dim ghost halos under fixed-52%).
- **006D (exact-state C vs D comparison and full matrix):** Replacing the broad 005B sine pool with a curvature/density/grazing-driven focal ridge on a ~18 s seeded viewing-time cycle (~6.4 sim s at speed 0.35), chroma-preserving soft highlight roll-off, distant-layer recession, and quieter dust tamed broad white washout and made the leading pearl seam legible at 12 s and 60 s. Inspected seed 71 at 1080p across 3, 12, 12.033, 15, 30, 60, 120, 210, 300, 390, 480, and 560 s (rich cobalt/cyan, glacial slate, ochre with turquoise relic, volcanic amber without flat white, woodland moss with amber relic, lavender aurora, and gold entering cycle 2), 1:1 4K crops (crest, gap, spray, distant fold, 60 s overhang), and seed 137 at native 4K (12 s and 60 s).
- **Spawn/despawn stability polish (006 path only):** Live-playback review flagged flashing along particle generation and dissolution zones. Traced to four compounding causes: (1) `outOfBounds` particles keeping mid-life `frac(pa.w)` when recycled onto the spawn ribbon, (2) sub-pixel rasterization strobing when fading grains/dust shrank below `0.707 px` radius, (3) a hard binary empty-pixel pinhole fill (`weight > 5.4 && cardinalHits >= 3`) in Stage 11 bypassing Stage 12 temporal smoothing, and (4) 30 Hz stepping of particle positions (`v1` vs extrapolated `va.xyz`), age, and lighting `Time`. Fixed all four by resetting recycled particles to age `0` with smooth boundary fade (`wallFade`), flooring raster radius above Nyquist (`>= 0.76 px`) with area-conserving brightness fade, Z-recession for dimming grains, and additive highlight gating (`grainFadeGate`), replacing the pinhole cliff with a continuous `cardinalHits == 4` ramp (`smoothstep(6.2, 7.6, weight)`), and interpolating position, age, and lighting time continuously across display frames. On 10 consecutive 60 fps 4K frames, 1-frame blinking pixels dropped 28–30% (`blinks>30`: 27,299 → 19,718; `blinks>60`: 16,113 → 11,221) and the 30 Hz sim-tick spike shrank from +4,400 to +1,400.
- **Lighting pulse fix (006 path only):** The remaining flicker was mostly lighting, not spawning. The 128^3 density volume was rebuilt only on simulation ticks (about 10.5 per second at speed 0.35) while grains were drawn at extrapolated positions every frame, so shadows and highlights snapped into place on each tick. An unlit diagnostic had no pulse; a constant-albedo one kept it. Density for shading is now rebuilt every displayed frame at the drawn positions, and the simulation keeps its own tick density. In consecutive 60 fps 4K offscreen frames (seed 71, Ocean), RMS change of 40 px patches on tick frames fell from about 1.35 to 0.48, level with other frames, at both 0.5 s and 4 s after launch. Native fullscreen 4K profiles (`024823` at 60, `024850` at 120): mean GPU 5.778 / 4.847 ms, p95 GPU 7.304 / 4.934 ms, worst frame 17.449 / 8.874 ms, none over 20 ms. 004 matched 6/6 byte for byte; 005D matched 4/6, with 1-2 single-LSB pixels on `0360` and `0361` as before. Not checked: the first 0.5 s, 120 fps consecutive captures, other landscapes, seed 137 and the 4,200-frame stress run. A finer single-frame sparkle remains (about 0.2% of pixels before this fix), mostly black gaps opening and closing between moving grains.
- **Regression checks:** `EarthCheck` (004) matched all 6/6 original `Earth` PNGs byte for byte. `GeoCheck` (005D) matched 4/6 byte for byte (`0090, 0450, 0900, 1800`), with 1 single-LSB pixel on `0360` and 2 single-LSB pixels on `0361` (`maxChannelDiff=1`, `meanAbs=0.000000`). All 61 new `Compare.html` PNG targets resolved on disk.

## Native fullscreen 4K performance

RTX 3080 12 GB, DX12 SM6, verified native fullscreen 3840 × 2160 (`bAllowHighDPIInGameMode=True`, VSync off, AA off, 1.4M primary grains + 175k dust, identical quality at 60 and 120 fps). Excluded 120 startup frames and the incomplete last frame. CSV filenames begin with `Profile(20261223_`. Times in milliseconds.

| CSV suffix | Series & Test | Cap | Mean fps | Mean frame | p95 frame | p99 frame | Worst frame | >20 ms | Mean GPU | p95 GPU |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 020726 | 005D Native · Ocean | 60 | 60.00 | 16.666 | 16.897 | 17.109 | 17.864 | 0 | 5.520 | 7.093 |
| 020753 | 005D Native · Ocean | 120 | 119.98 | 8.334 | 8.623 | 8.974 | 9.202 | 0 | 4.791 | 4.904 |
| 023323 | 006D Focus · Ocean (post-fix) | 60 | 60.00 | 16.667 | 16.900 | 17.072 | 17.188 | 0 | 5.657 | 7.128 |
| 023349 | 006D Focus · Ocean (post-fix) | 120 | 120.01 | 8.333 | 8.596 | 8.863 | 9.160 | 0 | 4.705 | 4.739 |
| 020901 | 005D Native · 4200 stress | 60 | 60.00 | 16.667 | 16.866 | 17.028 | 29.521 | 1 | 6.007 | 6.903 |
| 021024 | 006D Focus · 4200 stress | 60 | 60.00 | 16.667 | 16.879 | 17.053 | 30.311 | 1 | 6.020 | 6.973 |

Both caps stay well under budget (`p95 GPU` 7.057 ms vs 16.67 ms at 4K60; 4.888 ms vs 8.33 ms at 4K120). Mean GPU pass timings for `006D` at 4K60 / 4K120: `OMPigmentRaster` 1.668 / 1.552 ms (down from 1.734 / 1.620 ms in 005D thanks to removing double-scaled stretch and smaller dust), `OMPigmentShade` 1.346 / 1.175 ms (down from 1.471 / 1.327 ms), and `OMPigmentResolve` 0.510 / 0.456 ms (up from 0.326 / 0.311 ms for depth-gated AA/DoF + adaptive temporal history).

**Hitch investigation:** The single >20 ms frame in both 4,200-frame runs (`frame 3660` at 29.521 ms in 005D Native and `frame 3659` at 30.311 ms in 006D Focus, at ~61 s elapsed) coincides with `LogCsvProfiler: Display: CSVEvent "GC"` (`GameThreadTime` spiked 1.43 → 14.73 ms via `WorldTickMisc` +9.77 ms and `GarbageCollection` +3.47 ms, while `GPUTime` remained 5.34 ms). This periodic UE ~61 s Garbage Collection pause also explains the previously unclassified 005 stress hitch. Multi-hour unattended soak stability and physical display refresh behavior remain unverified.

# Prototype 005 — Living Geology

On `prototype-005-living-geology`, run `.\LivingCurrent.cmd geology` for 4K60 or `.\LivingCurrent.cmd geology120` for 4K120. [Compare the captures](Compare.html) or [select individual passes](TECHNICAL.md). The 004 branch remains at 1ce46a4, and `earth` still launches it from this build.

## Visual review

Rebuilt UE 5.9 Win64 Development Editor with Unreal closed. The six separate EarthCheck PNGs matched the original Earth files byte for byte. Tested 178 viewer selections against the local files.

Inspected seed 71 at 1920 × 1080. In the final 12 and 12.033 s pair, a turquoise tip curves across the black channel and the pale ridge on the lower right stays connected. Reduced the diagonal spread of the resolve filter after the first test left tiny crosses in the spray. Some speckling still breaks up the brightest crests.

Compared reduced views of A–D at 12 and 30 s. B lifts the upper left fold. C opens a channel and D shifts the lower right crest. Inspected D in reduced views at 3, 15, 30, 60, 120, 180, 210, 300, 390, 480 and 560 s. Turquoise persists inside ochre at 210 s. An amber curl stands out against green at 390 s. Gold enters the lavender at 560 s while 004 returns to blue. These fixed-step captures skip rendering between samples.

## Native 4K performance

RTX 3080 12 GB, DX12 SM6, 3840 × 2160 windowed, VSync off, 1.4M primary grains and 175,000 dust grains. Both caps use the same quality. CSV filenames begin with Profile(20261223_. Timings are in milliseconds. Excluded 120 startup frames and the incomplete last frame.

| CSV suffix | Test | Cap | Mean fps | Mean frame | p95 frame | Mean GPU | p95 GPU |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 011946 | Ocean opening | 60 | 59.98 | 16.673 | 16.968 | 5.640 | 7.209 |
| 012012 | Ocean opening | 120 | 120.01 | 8.333 | 8.596 | 4.803 | 4.858 |
| 011925 | Aurora locked | 120 | 119.96 | 8.336 | 8.665 | 4.223 | 4.344 |
| 012044 | Accelerated cycle | 60 | 59.95 | 16.680 | 16.876 | 6.091 | 7.027 |

The first three runs each sample 599 frames at speed 0.35. The accelerated run samples 4,079 frames at speed 1 and a 10 s biome period. Its p99 frame was 17.046 ms. Three frames exceeded 20 ms with a maximum of 82.809 ms. The cause of this hitch is unknown. The profiles measure engine timing. Sustained fullscreen playback and actual display refresh remain unverified.

# Prototype 004 — The Breathing Earth

Branch `prototype-004-breathing-earth` starts from `main` at 33ede32. Run `.\LivingCurrent.cmd earth` for 4K60 or `.\LivingCurrent.cmd earth120` for 4K120. [Compare 003 and 004](Compare.html) or see [controls and profiling](TECHNICAL.md). The earlier branch notes below describe 003.

Rebuilt Win64 Development Editor with Unreal closed. Reviewed seed 71 at 1920 × 1080. Pass 1 gathered the dispersed middle into broad folds. Pass 2 lowered the ridge at 30 s. Pass 3 opens a deeper central channel. Early tuning left a large empty center, so the final shader widens the supply and eases the separating force.

Inspected the final 12 and 12.033 s pair at full size. The narrow curl above the gap and the lower pearl lip hold together. Compared passes at 12 and 30 s in reduced views. Also inspected reduced views at 3, 15, 30, 60, 120, 180, 210, 300, 390, 480 and 560 s. A pale stepped crest gives way to ochre dunes and amber convection. Small bright remnants stand out in the woodland shadows. Lavender folds return to turquoise by 560 s. Some scattered grains still compete with the crests.

The original Pigment files remain untouched. Separate Baseline PNGs matched five of six byte for byte. At 3 s two pixels differed by one 8-bit channel level each. A scripted viewer check resolved 155 selections against the local PNGs.

## 4K profiles

UE 5.9 Development Editor, RTX 3080 12 GB, DX12 SM6, 3840 × 2160 windowed artwork target confirmed in both logs, VSync off, 1.4M grains, auto cycle starting in Ocean, speed 0.35. Measured rows 121–719 of 720 with GPU stats enabled. CSV names start with Profile(20261223_. Times in ms.

| CSV suffix | Cap | Mean fps | Mean frame | p95 frame | Mean GPU | p95 GPU |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 005748 | 60 | 60.00 | 16.667 | 16.919 | 5.819 | 7.822 |
| 005815 | 120 | 119.99 | 8.334 | 8.551 | 4.116 | 4.200 |

These short startup samples include occasional frames above budget. The full-cycle review used fixed steps and skipped drawing between captures. Sustained fullscreen performance, panel refresh and continuous motion over a complete live cycle remain unverified.

# Prototype 003 — Granular Pigment

Run `.\LivingCurrent.cmd pigment` (1080p) or `.\LivingCurrent.cmd pigment4k` (4K fullscreen) for mode 7. [Compare the seeded captures](Compare.html) or see [controls and implementation](TECHNICAL.md). Modes 0–6 remain unchanged.

## Active branch & Git milestones

- **`main` / `pass4-6-landscapes` (active):** 6-landscape physics-coupled metamorphosis (**Ocean → Icelandic → Desert → Volcanic → Woodlands → Aurora**), 1.4M grains, 128³ 1-tap density grid, Macro DoF, locked 60 fps on RTX 3080 at 1080p.
- **`pass3-ocean-2m`:** Pure single-biome 2M oceanic micro-grain baseline.
- **`pre-box-2.5m-clumping` / `pass5-2.5m-clumping`:** 6 landscapes + 2.5M grains, macro clumping (`om.Cohesion`), memory-fossil lifespans, and projected landscape light.
- **`gallery-box-10-palettes`:** Experimental 10-palette / recessed 3D gallery box / 64³ Voxel GI / OLED HDR branch.

## Visual review (`pass4-6-landscapes`)

Built Win64 Development Editor with the project editor closed. Inspected seed 71 PNGs at 1920 × 1080 on the RTX 3080 with DX12 SM6 (`.\LivingCurrent.cmd review 7`), 1,400,000 particles, `om.Biome -1` (45 s per landscape), `om.DoF 1`.

| Time | Observations |
| --- | --- |
| 3 s (`Pigment_0090.png`) | Sweeping deep-indigo ocean overhang with a crisp luminous pearl crest against true black and fine turquoise spray peeling along the upper rim. |
| 12 s & 12.033 s (`Pigment_0360.png`, `Pigment_0361.png`) | Broad cerulean and turquoise currents crossing a dark upper hollow; adjacent frames advance smoothly with coherent strata. |
| 15 s (`Pigment_0450.png`) | Mid-wave swells folding across the full 16:9 canvas with dark shadowed valleys. |
| 30 s (`Pigment_0900.png`) | Deep oceanic currents maintaining clear dark/bright sculptural relief across the frame without flat mixing. |
| 60 s (`Pigment_1800.png`) | Glacial basalt, wet slate, and snow-crest Icelandic strata visibly overtaking the oceanic folds as the metamorphosis clock advances. |

Earlier iterations (Passes 1–3) progressed from 1.5M noisy dots to 2M coherent RK2 fluid-advected grains with crest-locked pearl highlights, then switched to 1-tap nearest-voxel deposition + 1.4M grains + 6-landscape physics metamorphosis + Macro DoF in Pass 4 to hold a locked 60 fps at 1080p. Multi-hour stability remains untested.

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
