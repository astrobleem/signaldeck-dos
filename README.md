# SignalDeck for DOS

A text-mode music player for DOS with a Modland browser, native Tandy PSG, and real-time four-channel MOD playback on Sound Blaster.

## Play a track

Keep `SIGNAL.EXE` and its private playback helper `SDMOD.EXE` together.
Run `SIGNAL` for the text menu: **B** browses Modland and **P** reopens a
saved track. For a four-channel MOD, choose **S** to play over Sound Blaster.
The player mixes all four voices live at about 11 kHz mono. On slower
machines it chooses 8, 6, or 4 kHz. At 4 kHz it still tries even when the
CPU may be too slow, but there can be gaps in the audio. Esc stops.
A 386 is a better starting point than an 8088 for MODs.

Use plain real-mode DOS. Set `BLASTER` to match the actual card, for example
`SET BLASTER=A220 I7 D1 T3` for a Sound Blaster 2.0-compatible setup at
220h, IRQ 7, DMA 1. This build supports IRQ 5 or 7 and DMA 1. MOD support
matches the ELKS preview: four channels and 31 instruments, up to 512 KiB,
each sample under 64 KiB. Esc stops playback. It does not play XM or S3M.

Tandy PSG playback is unchanged and still works on an 8088. Select a VGM
from **P**, or run `SIGNAL /TANDY BOOTRIFF.VGM`.

On a PC without a Tandy chip, press **S** at the top-level menu, or run
`SIGNAL /SPEAKER BOOTRIFF.VGM`. This plays one loudest active tone at
a time through the IBM PC speaker, holding the current voice on ties.
Noise, volume dynamics and chords are not reproduced. Use the same
single-chip Tandy VGMs as above, not MODs. It won't take over an already
sounding speaker. Esc stops and restores the speaker gate. The regular
**P** and `/TANDY` paths never switch outputs automatically.

Press **M** at the main menu to toggle level bars for VGM playback, or
append `/METERS` to `SIGNAL /TANDY BOOTRIFF.VGM` or
`SIGNAL /SPEAKER BOOTRIFF.VGM`. Off by default. On page zero in 40- or
80-column colour text, the bars show the score's three tone levels and
noise level, or the single selected speaker voice. Updates only run in
spare wait time, so very dense tracks can refresh more slowly. The
speaker bar shows the selected PSG level, not a change in speaker volume.

![SignalDeck playing BOOTRIFF on an emulated Tandy 1000](screenshots/playing.png)

*DOSBox-X capture during Tandy PSG playback of the included BOOTRIFF demo.*

Esc stops playback. `SIGNAL /CHECK FILE.VGM` checks a local raw VGM without touching the sound chip. Use plain real-mode DOS with the standard BIOS timer and no software that changes its rate. The player needs enough free conventional RAM to cache the track. The VGM path plays single-chip Tandy PSG tracks once; it does not play AdLib or twin PSG.

## Browse Modland

Load a DOS packet driver, set `MTCPCFG`, and put [mTCP](https://www.brutman.com/mTCP/mTCP.html)'s `HTGET.EXE` (MOD) and `NC.EXE` (VGM) on `PATH`. They are not bundled. In a writable DOS directory, run `SIGNAL` and press **B**. **M** opens the
ProTracker catalog; **V** opens VGM. `SIGNAL /MODLAND` still opens VGM first
for compatibility with existing commands.

![SignalDeck displaying Modland platform folders in DOS](screenshots/modland.png)

*DOSBox-X capture using mTCP and a locally served copy of the public Modland directory.*

Select folders and tracks by number. Type `/word` to filter the current folder; use `N`/`P` for pages, `B` to go back, and `Q` to quit. This uses Modland's plain HTTP directory tree, not a site-wide search. Very long MOD URLs can exceed DOS's command line limit.

A MOD download becomes a new `TRACKnnn.MOD` and offers Sound Blaster playback if configured. A compatible VGM or unpacked VGZ becomes a new `TRACKnnn.VGM`. A complete VGZ for another chip can be saved as an archive, but is not playable here. SignalDeck rejects bad downloads and does not overwrite existing files. The file limit is 512 KiB, including the decoded content of a VGZ.

## Build

Set up Open Watcom's `WATCOM`, `INCLUDE`, and `PATH` and run `make`. The outputs are `SIGNAL.EXE` and `SDMOD.EXE`. The host-side `make test` suite uses DOSBox-X, NASM, Python 3, and a C compiler. DOS users do not need those tools.

See [COPYING](COPYING). The player started from [SignalDeck for ELKS](https://github.com/astrobleem/signaldeck).
