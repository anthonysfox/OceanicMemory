# Oceanic Memory

A personal generative artwork, made in Unreal Engine 5.9. About 1.4 million grains of pigment drift through a simulated current against black. The water remembers some of the shapes it makes and later gathers itself back into them. A solo piano piece is composed as it plays, from the same clock and the same memories.

![A current of teal and violet grains parting around a dark hollow](Docs/readme-parting.jpg)

It runs live at 4K. There are no video files, samples or trained models behind it, and each date has its own sequence. The starting point was the pull of sitting with Refik Anadol's *Unsupervised* at MoMA.

## What happens

The water moves slowly through six landscapes: ocean, ice, desert, volcano, woodland and aurora. Each one brings its own colors and its own way of moving, and stains of the old color stay behind in the new one.

![Blue ocean folds beside a gold whirlpool in the desert](Docs/readme-ocean-desert.jpg)

About a minute in, the water thins and goes nearly dark. Then the grains gather into a shape the current made earlier, in whatever colors are there now. It drifts into a second shape and lets go. The first return comes at about two minutes, and the later ones are a little over four minutes apart.

![A desert current on the left, and the same shape returning later on the right](Docs/evolution/018-return.jpg)

The piano follows along. Each remembered shape has its own phrase. The music settles before the dark, asks a short question near the end of it, and answers when the shape returns with its phrase slightly changed.

![About four minutes of simulated time, from ocean through ice to desert](Docs/evolution/018-sequence.jpg)

## How it works

**The water.** A fluid simulation on the graphics card carries every grain. The grains are lit and shaded by how densely they gather, which is what makes loose powder read as folds of cloth or stone. Each landscape changes the forces as well as the palette, so ice steps apart and dunes lean into the wind.

**The memory.** Once a second during certain stretches, the program looks at a small silhouette of the current and scores what it sees. It favors clear outlines, hooks and hollows, and anything unlike the shapes it already has. It holds five shapes at a time, stored as real grains with their positions and pigment.

**The return.** As the water thins, grains fall asleep. They wake up inside the remembered shape, with part of it always missing and the current still pulling at it. When the shape is at its fullest, the program records it again, and that replaces 42% of the memory. A shape is a little different every time it comes back.

**The music.** The piano is written one bar at a time and synthesized as it plays, with felt, key and pedal sounds. The landscape sets the key. The same schedule that brings a shape back tells the music when to settle, go quiet and answer, so the picture and the piano stay together. It can also send its notes over the network to Logic on a Mac, to be played by a sampled piano. I haven't tried that with the real Mac yet.

**The sequence.** Everything comes from one number, the seed, which is normally today's date. The light also follows the time of day.

The simulation and rendering are in [Shaders](Shaders). The memory's schedule is in [Remembrance.h](Source/OceanicMemory/Remembrance.h) and the music is in [Nocturne.cpp](Source/OceanicMemory/Nocturne.cpp).

## How it got here

The project has moved in small numbered versions, and I've kept all of them.

| Versions | What changed |
| --- | --- |
| 001 to 006 | The current, the pigment grains, the six landscapes and the focus |
| 007 to 017 | Velvet edges, color memory, near darkness, and figures that almost form, such as a shell or a ribcage |
| 018 | The figures are gone. The water only returns to shapes it made itself |
| 019 to 022 | Music, first for a small group of instruments |
| 023 and 024 | Solo piano, then longer passages with more than one voice |

![A medusa becoming ribs, then coming apart, from version 014](Docs/evolution/014.jpg)

[EVOLUTION.md](EVOLUTION.md) goes through the later versions one by one, [ART_DIRECTION.md](ART_DIRECTION.md) says what the piece should feel like, and [PROGRESS.md](PROGRESS.md) is the working log.
