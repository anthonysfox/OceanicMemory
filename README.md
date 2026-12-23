# Oceanic Memory

A generative artwork that runs in real time in Unreal Engine 5.9. About 1.4 million grains of pigment drift through a simulated current against black. The water remembers some of the shapes it makes and later gathers itself back into them. A solo piano piece is composed as it plays, from the same clock and the same memories.

![A current of teal and violet grains parting around a dark hollow](Docs/readme-parting.jpg)

There are no video files, samples or trained models. Everything you see and hear is computed on your own machine from a seed, and each date has its own sequence. The starting point was the pull of sitting with Refik Anadol's *Unsupervised* at MoMA.

## What happens

The water moves slowly through six landscapes: ocean, ice, desert, volcano, woodland and aurora. Each one brings its own colors and its own way of moving, and stains of the old color stay behind in the new one.

![Blue ocean folds beside a gold whirlpool in the desert](Docs/readme-ocean-desert.jpg)

While this goes on, the program looks for clear shapes in the current and keeps a few of them. About a minute in, the water thins and goes nearly dark. Then the grains gather into one of the kept shapes, in whatever colors are there now. It drifts into a second shape and lets go. What came back replaces part of the memory, so a shape is a little different every time it returns.

![A desert current on the left, and the same shape returning later on the right](Docs/evolution/018-return.jpg)

The piano follows along. Each kept shape has its own phrase. The music settles before the dark, asks a short question near the end of it, and answers when the shape returns with its phrase slightly changed.

The first return is at about two minutes. After that they come roughly every four and a quarter minutes, so give it at least ten.

## Running it

You need:

- Windows 11 and a DirectX 12 graphics card. I've only run it on an RTX 3080 with 12 GB, where it holds 60 fps at 4K.
- Unreal Engine 5.9.
- Visual Studio with the C++ tools for Unreal. The Visual Studio Installer can import the list from [.vsconfig](.vsconfig).

In PowerShell, from the project folder:

```powershell
# Only if Unreal isn't in D:\UE_5.9
$env:UE_ROOT = "C:\Program Files\Epic Games\UE_5.9"

.\LivingCurrent.cmd build
.\LivingCurrent.cmd 024
```

Close the Unreal editor before you build. The build cache takes about 3 GB.

| Command | What it does |
| --- | --- |
| `.\LivingCurrent.cmd 024` | The newest version, fullscreen 4K at 60 fps, with sound |
| `.\LivingCurrent.cmd 024-120` | The same at up to 120 fps |
| `.\LivingCurrent.cmd remember1080` | An earlier version with strings and glass, in a 1080p window |
| `.\LivingCurrent.cmd score024 600` | Writes ten minutes of the piano to `Saved\Score024.wav` and `.mid` |

Alt+F4 closes it.

### Settings

Press the backtick key while it runs and type one of these.

| Setting | Effect |
| --- | --- |
| `om.Speed 0.35` | How fast the water moves |
| `om.Sound 0.8` | Volume, from 0 to 1 |
| `om.Seed 5` | A different sequence |
| `om.ReturnPeriod 110` | A longer wait between returns. The default is 66 |
| `om.Recall 0.6` | How firmly a shape comes back |
| `om.Rest 0.5` | How dark the quiet gets |

### Playing it through Logic on a Mac

The artwork can send its piano over your network to a Mac as live MIDI, so Logic can play it with a better instrument. Nothing extra needs installing on either computer. I've tested this against another program on the same PC and not yet with a real Mac. The steps are in [EVOLUTION.md](EVOLUTION.md#played-live-by-logic).

## Versions

Every step of the project can still be launched.

| Versions | What changed |
| --- | --- |
| 001 to 006 | The current, the pigment grains, the six landscapes and the focus |
| 007 to 017 | Velvet edges, color memory, near darkness, and figures that almost form, such as a shell or a ribcage |
| 018 | The figures are gone. The water only returns to shapes it made itself |
| 019 to 022 | Music, first for a small group of instruments |
| 023 and 024 | Solo piano |

Versions 007 onward launch as `007`, `008` and so on. The earlier ones have names, listed in [TECHNICAL.md](TECHNICAL.md).

![About four minutes of simulated time, from ocean through ice to desert](Docs/evolution/018-sequence.jpg)

## How it works

The simulation and rendering are compute shaders in [Shaders](Shaders), driven by a small C++ module in [Source/OceanicMemory](Source/OceanicMemory). There are no levels or assets to open, and the project runs in an empty map.

- [Remembrance.h](Source/OceanicMemory/Remembrance.h) decides when a shape leaves or returns. The picture and the music both read it, which keeps them together.
- [DeepMemory.usf](Shaders/DeepMemory.usf) moves and draws the grains, and handles keeping a shape and coming back to it.
- [Nocturne.cpp](Source/OceanicMemory/Nocturne.cpp) writes the music one bar at a time and synthesizes the piano.
- [LiveKeys.cpp](Source/OceanicMemory/LiveKeys.cpp) sends the notes to a Mac.

With [uv](https://docs.astral.sh/uv/) installed, `uv run Tests/check.py` runs sixteen checks on the picture, the music and the frame timing. Close Unreal first. A few compare against images rendered on my RTX 3080, so they may fail on other hardware.

## More to read

- [EVOLUTION.md](EVOLUTION.md) covers each version from 007 on, with what to watch and listen for.
- [ART_DIRECTION.md](ART_DIRECTION.md) says what the piece should feel like.
- [TECHNICAL.md](TECHNICAL.md) has the rendering, the settings and every command.
- [PROGRESS.md](PROGRESS.md) is the working log, with measurements and what hasn't been tested.
