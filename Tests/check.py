# /// script
# dependencies = ["numpy", "pillow"]
# ///
"""Capture and check Oceanic Memory offscreen. Close Unreal first.

    uv run Tests/check.py            every check, about two minutes
    uv run Tests/check.py steady     only the named checks
"""
import os, re, subprocess, sys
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
    subprocess.run([str(EDITOR), str(ROOT / "OceanicMemory.uproject"), "-game", "-windowed", f"-ResX={size[0]}", f"-ResY={size[1]}",
        "-ForceRes", "-NoSplash", "-NoSound", "-NoScreenMessages", "-NoLiveCoding", "-RenderOffscreen", "-NoVSync", "-unattended",
        "-NoCrashDialog", "-NoAnalytics", f"-CaptureTag={tag}", *args.split(), f"-AbsLog={log}",
        f"-ExecCmds={BASE},om.Focus {focus}{',' + cvars if cvars else ''}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=400)
    text = log.read_text(errors="ignore")
    if "Critical error" in text:
        raise RuntimeError(f"Unreal failed, see {log}")
    return [np.asarray(Image.open(p).convert("RGB")).astype(np.int16) for p in sorted(SHOTS.glob(f"*_{tag}_*.png"))], text


def changed(a, b):
    return float((np.abs(a - b).max(2) > 2).mean())


def steady():
    """Lighting must not pulse on simulation ticks, and no more pixels may blink for one frame than the measured allowance.

    With a figure on screen, unsmoothed frames blink at 155,000-220,000 pixels and smoothed ones near 24,000.
    A calm 006 scene is about 17,000.
    """
    # Forty seconds of warm-up puts a figure on screen, the hardest case.
    shots, _ = capture("TSteady", 15, "-FocusCadence -CadenceFps=60 -CadenceWarmup=2400 -CadenceCount=9", "om.Act 4,om.ActPeriod 32,om.Hour 12", (3840, 2160))
    grey = [s.mean(2) for s in shots]
    block = [g.reshape(54, 40, 96, 40).mean((1, 3)) for g in grey]
    step = [float(np.sqrt(((b - a) ** 2).mean())) for a, b in zip(block, block[1:])]
    blink = max(int((((b - a > 30) & (b - c > 30)) | ((a - b > 30) & (c - b > 30))).sum()) for a, b, c in zip(grey, grey[1:], grey[2:]))
    ratio = max(step) / np.median(step)
    return len(shots) == 9 and ratio < 1.6 and blink < 32000, f"largest step {ratio:.2f}x the median, {blink} blinking pixels of 8.3M"


def repeatable():
    """The same seed and hour must give the same picture."""
    with ThreadPoolExecutor(2) as pool:
        a, b = pool.map(lambda t: capture(t, 15, "-CurrentReview -Every=750 -Until=750", "om.Hour 12")[0], ("TRepeatA", "TRepeatB"))
    share = changed(a[0], b[0])
    return share < 1e-3, f"{share:.4%} of pixels differ"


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
    shots, _ = capture("TExposure", 15, "-CurrentReview -Every=150 -Until=3000", "om.Hour 12,om.ActPeriod 32,om.BiomePeriod 30")
    mean = [float(s.mean()) for s in shots]
    white = max(float((s.min(2) > 245).mean()) for s in shots)
    black = min(float((s.max(2) < 3).mean()) for s in shots)
    return len(shots) == 20 and min(mean) > .3 and max(mean) < 110 and white < .05 and black > .01, \
        f"{len(shots)} frames, mean {min(mean):.1f}-{max(mean):.1f}, most white {white:.2%}, least black {black:.1%}"


CHECKS = {f.__name__: f for f in (bookmark, repeatable, memory, order, exposure, steady)}


def run(name):
    try:
        return (name, *CHECKS[name]())
    except Exception as error:
        return name, False, repr(error)


if __name__ == "__main__":
    names = sys.argv[1:] or list(CHECKS)
    # The live-cadence check runs by itself so other captures cannot disturb its timing.
    with ThreadPoolExecutor(3) as pool:
        results = list(pool.map(run, [n for n in names if n != "steady"]))
    results += [run(n) for n in names if n == "steady"]
    for name, good, detail in results:
        print(f"{'pass' if good else 'FAIL'}  {name:11}{detail}")
    sys.exit(not all(r[1] for r in results))
