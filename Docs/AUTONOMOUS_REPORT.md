# Oceanic Memory v3: pressed sand

Built unattended on the branch `v3-sandstone`. The picture was judged from 4K stills placed next to the two references.

## Visual audit, phase by phase

**Phase 1, body and resting bed.** Pass. The intact body is one solid mass of dark granular rock with sharp planes and deep raking shadow, and the settled bed is near-black velvet with stacked folds and pale crests. The first bed looked like mid-gray clay and was redone. The body is a little warmer in tone than the reference, and the bed takes 8.3 ms where this phase asked for 7 (the body takes 6.9).

**Phase 2, erosion, minerals and what is shed.** Pass. The front carves one continuous cavity with chipped teal, gold and copper walls, the crust keeps no color, and a 48-second burst shows the water clear about six seconds after shedding stops and the body closing back to plain rock. The reference has more ribbons at once, with finer curls and wispier smoke. Its colors also break into smaller patches than mine. 6.4 ms mean and 7.5 ms worst while eroding.

**Phase 3, the sand ocean.** Pass. A current of gold, copper and teal sheets sweeps from edge to edge, presses new folds beside it, drains completely to charcoal and comes back on another path, and an hour in the colors have moved to rose copper and slate indigo. My threads are crisper than the reference's and in places fold sharply enough to recall agate. The dust over the crests is so faint that it is easy to miss. 8.8 ms mean and 9.9 ms worst while a current runs.

**Phase 4, the change of form, and long time.** Pass, after three faults were fixed. The bed no longer shows its rectangular edge from far away: it comes out of the dark like something under a pool of light. The pose at four hours used to repeat the opening almost exactly, because four hours hold almost four turns of the 3,613 s cycle, so a third period of 4,451 s now turns the body away. And where both fronts overlap, small stones could hang loose in the water. The generator now tests the rock as it is drawn on a 4 cm grid, for front positions 20 cm apart, and finds no loose cell. Halfway between the forms the body is a torn remnant pouring sand over a dim current. Its largest lobe breaks off as it crumbles, and for up to three seconds it does float apart from the rest. The rock is more angular and lighter than the reference, and its smoke is thinner.

## Timings

RTX 3080, 3840 × 2160 at 100% screen percentage, 60 fps cap, 500 frames each after a warm-up. GPU milliseconds, mean and worst. The fullscreen runs logged their real size, 3840 × 2160.

| State | Offscreen | Fullscreen |
| --- | --- | --- |
| Monolith, start | 6.3 / 7.4 | 6.2 / 6.7 |
| Monolith, eroding | 6.8 / 7.6 | 6.8 / 7.1 |
| Relief, start | 8.3 / 9.3 | 8.3 / 8.8 |
| Relief, current running | 8.5 / 9.4 | 8.5 / 9.0 |
| Held halfway | 11.2 / 12.4 | 11.1 / 11.7 |
| Limit for the worst frame | 13.0 | 14.5 |

- Held halfway, the mean is above the target of 10.5 offscreen and 11.0 fullscreen. The worst frame is inside the limit.
- The heaviest blend is 0.7, not 0.5: 11.8 mean and 12.8 worst offscreen.
- The longest frame in the fullscreen runs above was 20.1 ms, and the longest on the game thread 4.7 ms. The old 40–209 ms stalls did not come back.
- One earlier fullscreen run had a single 46 ms frame, 32 ms of it on the game thread and not in the Windows message pump. That run was started with `-unattended`, which also makes fullscreen render below 4K, so its figures were thrown away. The cause was not found. It did not recur in nine later fullscreen runs or in two minutes of live playback.
- The monolith was timed before two last savings in the bed's shader, which it does not use.

## Soak

Nine runs at 4K with every frame drawn, about 26 simulated minutes in all: one whole erosion and healing from 30 s to 5 min, the monolith at 1 h and 4 h, three relief waves in a row, the relief at 2, 3 and 4 h, and the change of form both ways. The clock was set forward between them, so this is not four hours of continuous playing. In 3,140 readings no cell and no pixel was broken and none reached 255.

## Sound

`Nocturne.cpp` is unchanged. A five-minute preview made from recorded readings, through the monolith dissolving into the relief: peak −11.4 dBFS, no clipped samples. The floor sits at −29.4 dB, the silt at −53.7 and the piano at −42.6. The preview from the last build had −29.5, −54.3 and −41.0. Nobody has listened to it.

## Checks

All 16 v1 checks pass, and the protected v1 files are identical to the tag `v2-monolith`.

## Judge for yourself

- Everything was judged from stills and bursts of stills. Nobody has watched it move at full speed.
- `Saved/OceanicReview` holds the final stills and the sound.
- `Saved/OceanicReview/audio_preview_v3*` are from the basalt version. They were left there.

## What was put aside

- The basalt version's unfinished edits are in `stash@{0}`, and its imported assets and raw files are in `Intermediate/OceanicV3-basalt`. The code is in the history at `c20d86b`. Delete these when you no longer want them.
- `GEMINI_006.md` and `Docs/WaterStudies.html` were already there, untracked, and were not touched or committed.
- Nothing was pushed.
