# /// script
# dependencies = ["numpy", "pillow", "mido", "pymidi"]
# ///
"""Capture and check Oceanic Memory offscreen. Close Unreal first.

    uv run Tests/check.py            every check, about four minutes
    uv run Tests/check.py steady     only the named checks
"""
import csv, os, re, subprocess, sys, wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SHOTS = ROOT / "Saved/Screenshots/WindowsEditor"
LOGS = ROOT / "Saved/Logs"
EDITOR = Path(os.environ.get("UE_ROOT", r"D:\UE_5.9")) / "Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
BASE = ("t.MaxFPS 60,om.Mode 7,om.Earth 3,om.Speed 0.35,om.BiomePeriod 90,om.GrainSize 0.85,"
        "r.VSync 0,r.AntiAliasingMethod 0,om.Geology 4,om.DoF 0.35")


def capture(tag, focus, args, cvars="", size=(1920, 1080)):
    """Run one capture and return its images in order, with its log."""
    for old in SHOTS.glob(f"*_{tag}_*.png"):
        old.unlink()
    log = LOGS / f"{tag}.log"
    # Fixed-step captures do not depend on the frame rate, so let them run as fast as they can.
    base = BASE if "-FocusCadence" in args else BASE.replace("t.MaxFPS 60", "t.MaxFPS 0")
    subprocess.run([str(EDITOR), str(ROOT / "OceanicMemory.uproject"), "-game", "-windowed", f"-ResX={size[0]}", f"-ResY={size[1]}",
        "-ForceRes", "-NoSplash", "-NoSound", "-NoScreenMessages", "-NoLiveCoding", "-RenderOffscreen", "-NoVSync", "-unattended",
        "-NoCrashDialog", "-NoAnalytics", f"-CaptureTag={tag}", *args.split(), f"-AbsLog={log}",
        f"-ExecCmds={base},om.Focus {focus}{',' + cvars if cvars else ''}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=400)
    text = log.read_text(errors="ignore")
    if "Critical error" in text:
        raise RuntimeError(f"Unreal failed, see {log}")
    return [np.asarray(Image.open(p).convert("RGB")).astype(np.int16) for p in sorted(SHOTS.glob(f"*_{tag}_*.png"))], text


def changed(a, b):
    return float((np.abs(a - b).max(2) > 2).mean())


def steadiness(tag, focus, args, cvars):
    """Lighting must not pulse on simulation ticks, and no more pixels may blink for one frame than the measured allowance.

    With a figure on screen, unsmoothed frames blink at 155,000-220,000 pixels and smoothed ones near 24,000.
    A calm 006 scene is about 17,000.
    """
    shots, _ = capture(tag, focus, f"-FocusCadence -CadenceFps=60 -CadenceCount=9 {args}", cvars, (3840, 2160))
    grey = [s.mean(2) for s in shots]
    block = [g.reshape(54, 40, 96, 40).mean((1, 3)) for g in grey]
    step = [float(np.sqrt(((b - a) ** 2).mean())) for a, b in zip(block, block[1:])]
    blink = max(int((((b - a > 30) & (b - c > 30)) | ((a - b > 30) & (c - b > 30))).sum()) for a, b, c in zip(grey, grey[1:], grey[2:]))
    ratio = max(step) / np.median(step)
    return len(shots) == 9 and ratio < 1.6 and blink < 32000, f"largest step {ratio:.2f}x the median, {blink} blinking pixels of 8.3M"


def steady():
    """017 with a figure on screen."""
    return steadiness("TSteady", 15, "-From=13 -CadenceWarmup=120", "om.Act 4,om.ActPeriod 32,om.Hour 12")


def steady018():
    """018 while a remembered shape holds."""
    return steadiness("TSteady018", 16, "-From=40.5 -CadenceWarmup=120", "om.Hour 12")


def repeatable():
    """The same seed and hour must give the same picture. For 018 that includes which shapes are kept."""
    with ThreadPoolExecutor(2) as pool:
        a, b = pool.map(lambda t: capture(t, 16, "-CurrentReview -Every=1260 -Until=1260", "om.Hour 12"), ("TRepeatA", "TRepeatB"))
    share = changed(a[0][0], b[0][0])
    kept = [re.findall(r"Kept memory .*", t) for _, t in (a, b)]
    return share < 1e-3 and kept[0] == kept[1] and len(kept[0]) == 2, f"{share:.4%} of pixels differ, {len(kept[0])} shapes kept"


def bookmark017():
    """017 must still look as it did at the tag evolve-017."""
    # The reference run also drew frames 300 and 600. The jitter counts drawn frames, so this must too.
    # With other captures sharing the GPU, a run occasionally differs by a few pixels and the fluid
    # enlarges that. Changed code would never match, so one exact match in three runs is proof.
    for _ in range(3):
        shots, _ = capture("TBookmark017", 15, "-CurrentReview -Every=300 -Until=900", "om.Hour 12")
        share = changed(shots[2], np.asarray(Image.open(ROOT / "Tests/reference/017_0900.png").convert("RGB")).astype(np.int16))
        if share < 1e-3:
            break
    return share < 1e-3, f"{share:.4%} of pixels differ from the tagged build"


def returning():
    """A kept shape must come back where it was laid, darkness must come before it, and the return must alter it."""
    with ThreadPoolExecutor(2) as pool:
        (on, text), (off, _) = pool.map(lambda x: capture(x[0], 16, "-CurrentReview -Every=300 -Until=1800", "om.Hour 12" + x[1]),
            (("TReturnOn", ""), ("TReturnOff", ",om.Recall 0")))
    light = [float(s.mean()) for s in on]
    share = changed(on[3], off[3])
    altered = [float(x) for x in re.findall(r"altered by its return .*likeness to before ([\d.]+)", text)]
    good = light[2] < .6 * light[0] and light[3] > 1.5 * light[2] and share > .1 and altered and .15 < altered[0] < .98
    return bool(good), f"light {light[0]:.1f}, quiet {light[2]:.1f}, return {light[3]:.1f}; recall changes {share:.0%}; likeness after one return {altered}"


def score(tag, seed, seconds, focus=17):
    """Write the music of 019 or 020 without playing it."""
    out = ROOT / f"Saved/{tag}.wav"
    subprocess.run([str(EDITOR), str(ROOT / "OceanicMemory.uproject"), "-game", "-windowed", "-ResX=640", "-ResY=360", "-NoSplash", "-NoSound",
        "-NoLiveCoding", "-RenderOffscreen", "-unattended", "-NoCrashDialog", "-NoAnalytics", f"-ScoreWav={out}", f"-ScoreSeconds={seconds}",
        f"-AbsLog={LOGS / (tag + '.log')}", f"-ExecCmds={BASE},om.Focus {focus},om.Hour 12,om.Seed {seed}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=200)
    with wave.open(str(out)) as w:
        sound = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 2) / 32768
    with open(out.with_suffix(".csv")) as f:
        notes = [(float(r[0]), r[1], int(r[2]), r[5]) for r in csv.reader(f)]
    return sound, notes


def music():
    """The same seed plays the same piece, nothing clips or clicks, the quiet is quiet, and a phrase returns changed."""
    with ThreadPoolExecutor(3) as pool:
        (a, notes), (b, _), (c, _) = pool.map(lambda x: score(*x), (("TScoreA", 71, 180), ("TScoreB", 71, 180), ("TScoreC", 5, 180)))
    level = lambda s, t0, t1: 20 * np.log10(s[int(t0 * 48000):int(t1 * 48000)].std() + 1e-9)
    # At the live speed the first quiet is deepest near 82 s and the first return peaks near 120 s.
    drop = level(a, 112, 134) - level(a, 78, 90)
    peak, jump = np.abs(a).max(), np.abs(np.diff(a, axis=0)).max()
    first = [n % 12 for t, v, n, why in notes if why == "first heard" and t < 24]
    back = [n % 12 for t, v, n, why in notes if why == "returning" and v == "piano" and t < 111]
    shared = len(set(first) & set(back)) / max(1, len(set(first)))
    good = np.array_equal(a, b) and not np.array_equal(a, c) and .05 < peak < .9 and jump < .15 and drop > 12 and shared >= .5 and first != back
    return bool(good), f"peak {20 * np.log10(peak):.1f} dB, largest step {jump:.3f}, quiet {drop:.0f} dB below the return, phrase {first} returns as {back}"


def quiets(focus, tag, fall_notes=7, contrast=7):
    """Before every quiet the music comes to rest, one note is held through it, and the return completes the question."""
    with ThreadPoolExecutor(3) as pool:
        runs = list(pool.map(lambda x: score(tag + x[0], x[1], 760, focus), (("A", 71), ("B", 5), ("C", 137))))
    faults, seen, drops, floors = [], 0, [], []
    for (sound, notes), seed in zip(runs, (71, 5, 137)):
        notes.sort()
        begins = [t for t, v, n, why in notes if why == "thread begins"]
        ends = [t for t, v, n, why in notes if why == "thread ends"]
        for t0, t1 in zip(begins, ends):
            seen += 1
            where = f"seed {seed} at {t0:.0f} s: "
            fall = [n for t, v, n, why in notes if why == "settling" and t0 - 32 < t < t0 + 1]
            ask = [n for t, v, n, why in notes if why == "question" and t0 < t < t1]
            answer = [(t, n) for t, v, n, why in notes if why == "returning" and v == "piano" and t0 < t < t1]
            if len(fall) != fall_notes or fall[0] <= fall[-1]: faults.append(where + f"close {fall}")
            shift = {n - a for (_, n), a in zip(answer, ask)}
            if not 3 <= len(ask) <= 5 or max(ask) > 77 or len(answer) <= len(ask) or shift not in ({0}, {12}): faults.append(where + f"question {ask}, answer {answer}")
            if not answer: continue
            # The return's bass comes half a beat before its melody.
            if any(t0 + 5 < t < answer[0][0] - .8 and why != "question" for t, v, n, why in notes): faults.append(where + "a stray note in the quiet")
            level = lambda a, b: 20 * np.log10(sound[int(a * 48000):int(b * 48000)].std() + 1e-9)
            quiet = [level(t, t + 1) for t in np.arange(t0 + 6, answer[0][0] - 1)]
            floors.append(min(quiet)); drops.append(level(t1, t1 + 20) - np.median(quiet))
    good = not faults and seen >= 10 and min(floors) > -62 and min(drops) > contrast and max(np.abs(s).max() for s, _ in runs) < .9
    return bool(good), f"{seen} quiets, {len(faults)} faults, held note never under {min(floors):.0f} dB, {min(drops):.0f}-{max(drops):.0f} dB below the return" + "".join("; " + f for f in faults[:4]), runs


def music020():
    """019 with quiets that are led into and answered."""
    return quiets(18, "TScore020")[:2]


def music021():
    """The quiets of 020, plus a left hand that keeps flowing and one theme heard throughout."""
    good, detail, runs = quiets(19, "TScore021")
    gaps, sighs, phrases, crossed = [], 0, 0, 0
    for sound, notes in runs:
        dark = [t for t, v, n, why in notes if why == "thread begins"]
        left = sorted(t for t, v, n, why in notes if why in ("bass", "flow", "rest"))
        gaps += [b - a for a, b in zip(left, left[1:]) if not any(a - 3 < d < b for d in dark)]
        tunes = sorted((t, why) for t, v, n, why in notes if why in ("first heard", "returning", "reply", "letting go", "far away"))
        crossed += sum(a[1] != b[1] and b[0] - a[0] < 1 for a, b in zip(tunes, tunes[1:]))
        for name in ("first heard", "returning", "reply", "letting go"):
            line = [(t, n) for t, v, n, why in notes if why == name]
            groups = np.split(np.array(line), np.where(np.diff([t for t, _ in line]) > 5)[0] + 1) if line else []
            for g in groups:
                phrases += 1
                sighs += -3 <= g[-1][1] - g[-2][1] < 0 if len(g) > 1 else 0
    steady = max(gaps) < 6 and np.median(gaps) < .8 and phrases >= 30 and sighs / phrases > .95 and not crossed
    return bool(good and steady), f"{detail}; left hand every {np.median(gaps):.2f} s, longest gap {max(gaps):.1f} s; {sighs} of {phrases} phrases end with the sigh, {crossed} notes of one tune cross another"


def music022():
    """The quiets again, plus few notes, real rests for the piano, a level voice, and a MIDI file that matches."""
    good, detail, runs = quiets(20, "TScore022", 4, 4)
    away, longest, busy, spread = [], 0, [], []
    for sound, notes in runs:
        piano = np.array(sorted(t for t, v, n, why in notes if v == "piano"))
        bars = np.histogram(piano, np.arange(0, 760, 40 / 9))[0]
        away.append((bars == 0).mean()); busy.append(len(piano) / 760 * 60)
        stretch = 0
        for b in bars:
            stretch = stretch + 1 if b else 0
            longest = max(longest, stretch * 40 / 9)
        dark = [t for t, v, n, why in notes if why == "thread begins"]
        loud = [20 * np.log10(sound[int(t * 48000):int((t + 9) * 48000)].std() + 1e-9) for t in np.arange(5, 750, 9) if not any(d - 12 < t < d + 30 for d in dark)]
        spread.append(max(loud) - np.median(loud))
    midi = (ROOT / "Saved/TScore022A.mid").read_bytes()
    level = min(away) > .3 and longest < 50 and max(busy) < 50 and max(spread) < 6 and midi[:4] == b"MThd" and midi.count(b"MTrk") == 5 and midi.count(b"\xb0\x40\x7f") > 40 and midi.count(b"\xb1\x01") > 40
    return bool(good and level), f"{detail}; piano rests {min(away):.0%} of bars, plays at most {longest:.0f} s, {max(busy):.0f} notes a minute; loudest passage {max(spread):.1f} dB over the middle"


def struck_twice(path):
    """Count keys pressed while already down, or released while up, in the first note track of a MIDI file."""
    data, at = path.read_bytes(), 0
    tracks = []
    at = 14
    while at < len(data):
        size = int.from_bytes(data[at + 4:at + 8], "big")
        tracks.append(data[at + 8:at + 8 + size])
        at += 8 + size
    track, i, held, bad = tracks[1], 0, set(), 0
    while i < len(track):
        while track[i] & 128: i += 1
        i += 1
        if track[i] == 255: i += 3 + track[i + 2]; continue
        kind, key = track[i] >> 4, track[i + 1]
        if kind == 9: bad += key in held; held.add(key)
        if kind == 8: bad += key not in held; held.discard(key)
        i += 3
    return bad + len(held)


def solo(focus, tag, stretch_max=45, busy_max=50, rests_min=12, seen_min=10):
    """One piano: every quiet is led into, asked and answered, there are real rests, and nothing plays for long without one."""
    with ThreadPoolExecutor(3) as pool:
        runs = list(pool.map(lambda x: score(tag + x[0], x[1], 760, focus), (("A", 71), ("B", 5), ("C", 137))))
    faults, seen, rests, stretch, busy, spread, drops = [], 0, [], [], [], [], []
    for (sound, notes), seed in zip(runs, (71, 5, 137)):
        notes.sort()
        level = lambda a, b: 20 * np.log10(sound[int(a * 48000):int(b * 48000)].std() + 1e-9)
        if {v for t, v, n, why in notes} != {"piano", "mark"}: faults.append(f"seed {seed}: something other than the piano")
        begins = [t for t, v, n, why in notes if why == "quiet begins"]
        ends = [t for t, v, n, why in notes if why == "quiet ends"]
        for t0, t1 in zip(begins, ends):
            seen += 1
            fall = [n for t, v, n, why in notes if why == "settling" and t0 - 19 < t < t0]
            ask = [n for t, v, n, why in notes if why == "question" and t0 < t < t1]
            answer = [n for t, v, n, why in notes if why == "returning" and t1 - 1 < t < t1 + 17.7]
            shift = {n - a for n, a in zip(answer, ask)}
            if len(fall) != 4 or fall[0] <= fall[-1] or not 3 <= len(ask) <= 5 or max(ask) > 77 or len(answer) <= len(ask) or shift not in ({0}, {12}):
                faults.append(f"seed {seed} at {t0:.0f} s: {fall} {ask} {answer}")
            tune = [t for t, v, n, why in notes if why in ("reply", "first heard", "theme", "second tune", "following", "letting go") and t0 - 18 < t < t0]
            if tune: faults.append(f"seed {seed} at {t0:.0f} s: a tune runs into the settling")
            if any(t0 < t < t1 and why != "question" for t, v, n, why in notes if v == "piano"): faults.append(f"seed {seed} at {t0:.0f} s: a stray note")
            drops.append(level(t1, t1 + 18) - level(t0 + 5, t1 - 1))
        struck = np.array([t for t, v, n, why in notes if v == "piano"])
        gaps = np.diff(struck)
        breaks = np.concatenate([[struck[0]], struck[1:][gaps > 5]])
        stretch.append(np.diff(breaks).max()); rests.append(((gaps > 5) & (gaps < 14)).sum()); busy.append(len(struck) / 760 * 60)
        loud = [level(t, t + 9) for t in np.arange(5, 750, 9) if not any(a - 9 < t < b for a, b in zip(begins, ends))]
        spread.append(max(loud) - np.median(loud))
    midi = (ROOT / f"Saved/{tag}A.mid").read_bytes()
    twice = max(struck_twice(ROOT / f"Saved/{tag}{x}.mid") for x in "ABC")
    if twice: faults.append(f"{twice} keys struck while down in the MIDI file")
    good = not faults and seen >= seen_min and min(drops) > 6 and max(stretch) < stretch_max and min(rests) >= rests_min and max(busy) < busy_max and max(spread) < 7 and midi.count(b"MTrk") == 2 and max(np.abs(s).max() for s, _ in runs) < .9
    return bool(good), f"{seen} quiets, {len(faults)} faults, {min(drops):.0f}-{max(drops):.0f} dB below the return; at least {min(rests)} rests, never over {max(stretch):.0f} s without one, {max(busy):.0f} notes a minute; loudest passage {max(spread):.1f} dB over the middle" + "".join("; " + f for f in faults[:4])


def music023():
    """The first solo piano version."""
    return solo(21, "TScore023")


def music024():
    """Longer and fuller, but it still has to breathe."""
    return solo(22, "TScore024", 75, 80, 10, 8)


def logic():
    """What 024 sends to a Mac is what its MIDI file says, heard by someone else's receiver, and it lets go of every key at the end."""
    import mido, pymidi.server, pymidi.packets, threading, time
    heard, joined = [], []

    class Mac(pymidi.server.Handler):
        def on_peer_connected(self, peer): joined.append(time.perf_counter())
        def on_midi_commands(self, peer, commands):
            for c in commands:
                if c.command == "control_mode_change": heard.append((time.perf_counter(), "pedal" if c.params.controller == 64 else "all off", int(c.params.value)))
                else: heard.append((time.perf_counter(), str(c.command), int(c.params.key)))

    server = pymidi.server.Server.from_bind_addrs(["127.0.0.1:5104"])
    server.add_handler(Mac())
    threading.Thread(target=server.serve_forever, daemon=True).start()
    score("TLogic", 5, 80, 22)
    game = subprocess.Popen([str(EDITOR), str(ROOT / "OceanicMemory.uproject"), "-game", "-windowed", "-ResX=640", "-ResY=360", "-NoSplash", "-NoSound",
        "-NoLiveCoding", "-RenderOffscreen", "-unattended", "-NoCrashDialog", "-NoAnalytics", "-Logic=127.0.0.1:5104", "-LogicSeconds=62", f"-AbsLog={LOGS / 'TLogic2.log'}",
        f"-ExecCmds={BASE},om.Focus 22,om.Hour 12,om.Seed 5"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        end = time.time() + 60
        while not joined and time.time() < end: time.sleep(.2)
        game.wait(120)
    finally:
        game.kill()
    time.sleep(.5)
    seconds, want = 0, []
    for m in mido.MidiFile(ROOT / "Saved/TLogic.mid"):
        seconds += m.time
        if m.type == "note_on": want.append((seconds, "note_on", m.note))
        if m.type == "note_off": want.append((seconds, "note_off", m.note))
        if m.type == "control_change": want.append((seconds, "pedal", m.value))
    begin = next(t for t, kind, _ in heard if kind == "note_on")
    # Before the first note and after the last, the pedal is lifted and every key let go.
    opening = [h for h in heard if h[0] < begin + .1 and h[1:] == ("pedal", 0)]
    heard = [h for h in heard if h not in opening]
    closed = [k for _, k, _ in heard[-4:]] == ["pedal", "all off"] * 2
    parts, worst = [], 0
    for kind in ("note_on", "note_off", "pedal"):
        got = [(t - begin, v) for t, k, v in heard if k == kind and t >= begin - .01]
        # Releases are sent twice in case one is lost.
        if kind != "note_on": got = [g for i, g in enumerate(got) if not any(g[1] == b[1] and g[0] - b[0] < .2 for b in got[:i])]
        first = next(t for t, k, _ in want if k == "note_on")
        due = [(t - first, v) for t, k, v in want if k == kind and t - first < 55]
        got.sort(key=lambda g: g[0])
        left, miss = list(got), 0
        for t, v in due:
            near = [g for g in left if g[1] == v and abs(g[0] - t) < .15]
            if not near: miss += 1; continue
            g = min(near, key=lambda g: abs(g[0] - t)); left.remove(g); worst = max(worst, abs(g[0] - t))
        parts.append((len(due), miss, sum(g[0] < 54 for g in left)))
    good = closed and all(n > 10 and miss == 0 and extra == 0 for n, miss, extra in parts) and worst < .06
    return bool(good), f"{parts[0][0]} notes, {parts[1][0]} releases and {parts[2][0]} pedal moves; {sum(p[1] for p in parts)} missing, {sum(p[2] for p in parts)} extra; at most {worst * 1000:.0f} ms from the file; {"closes silently" if closed else "DOES NOT let go at the end"}"


def bookmark():
    """006 must still look as it did at the tag last-seen-006."""
    shots, _ = capture("TBookmark", 4, "-CurrentReview -Until=460")
    share = changed(shots[3], np.asarray(Image.open(ROOT / "Tests/reference/006_0450.png").convert("RGB")).astype(np.int16))
    return share < 1e-3, f"{share:.4%} of pixels differ from the bookmarked build"


def memory():
    """Old pigment must visibly tint a later landscape."""
    args, quick = "-CurrentReview -Every=1500 -Until=1500", "om.BiomePeriod 20"
    with ThreadPoolExecutor(2) as pool:
        on, off = pool.map(lambda x: capture(x[0], 6, args, quick + x[1])[0], (("TStainOn", ""), ("TStainOff", ",om.Stain 0")))
    share = changed(on[0], off[0])
    return share > .02, f"stain changes {share:.1%} of pixels"


def order():
    """Forms alternate with water, all seven are seen before any repeats, and none follows itself."""
    _, text = capture("TOrder", 15, "-CurrentReview -Every=10 -Until=10", "om.PigmentCount 100000")
    acts = [int(n) for n in re.search(r"Programme:([\d ]+)", text)[1].split()]
    forms, water = acts[0::2], acts[1::2]
    good = len(acts) == 40 and all(set(forms[i:i + 7]) == set(range(3, 10)) for i in (0, 7)) and set(water) <= {0, 1, 2}
    return good and all(a != b for a, b in zip(forms, forms[1:])), "first acts " + " ".join(map(str, acts[:12]))


def exposure():
    """No blank or burnt-out frames, and true black stays in the picture."""
    with ThreadPoolExecutor(2) as pool:
        runs = pool.map(lambda x: capture(x[0], x[1], "-CurrentReview -Every=150 -Until=3000", "om.Hour 12,om.BiomePeriod 30" + x[2])[0],
            (("TExposure", 15, ",om.ActPeriod 32"), ("TExposure018", 16, "")))
        shots = [s for r in runs for s in r]
    mean = [float(s.mean()) for s in shots]
    white = max(float((s.min(2) > 245).mean()) for s in shots)
    black = min(float((s.max(2) < 3).mean()) for s in shots)
    return len(shots) == 40 and min(mean) > .3 and max(mean) < 110 and white < .05 and black > .01, \
        f"{len(shots)} frames, mean {min(mean):.1f}-{max(mean):.1f}, most white {white:.2%}, least black {black:.1%}"


CHECKS = {f.__name__: f for f in (bookmark, bookmark017, repeatable, memory, order, returning, exposure, music, music020, music021, music022, music023, music024, logic, steady, steady018)}


def run(name):
    try:
        good, detail = CHECKS[name]()
        if good:
            # The test audio is large and quick to remake. After a failure it stays, to be listened to.
            for old in (ROOT / "Saved").glob("TLogic.wav" if name == "logic" else f"TScore{name[5:]}[ABC].wav" if name.startswith("music") else "TNone.wav"):
                old.unlink()
        return name, good, detail
    except Exception as error:
        return name, False, repr(error)


if __name__ == "__main__":
    names = sys.argv[1:] or list(CHECKS)
    # The live-cadence checks run one at a time so other captures cannot disturb their timing.
    with ThreadPoolExecutor(3) as pool:
        results = list(pool.map(run, [n for n in names if not n.startswith("steady")]))
    results += [run(n) for n in names if n.startswith("steady")]
    for name, good, detail in results:
        print(f"{'pass' if good else 'FAIL'}  {name:11}{detail}")
    sys.exit(not all(r[1] for r in results))
