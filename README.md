# SignalDeck for DOS

An 8088 text-mode VGM player for the built-in PSG on a Tandy 1000, with a Modland browser.

## Play a track

Copy `SIGNAL.EXE` and `BOOTRIFF.VGM` to a DOS directory and run:

```dos
SIGNAL /TANDY BOOTRIFF.VGM
```

![SignalDeck playing BOOTRIFF on an emulated Tandy 1000](screenshots/playing.png)

*DOSBox-X capture during Tandy PSG playback of the included BOOTRIFF demo.*

Esc stops playback. `SIGNAL /CHECK FILE.VGM` checks a local raw VGM without touching the sound chip. Use plain real-mode DOS with the standard BIOS timer and no software that changes its rate. The player needs enough free conventional RAM to cache the track. This preview plays single-chip Tandy PSG tracks once; it does not play AdLib, twin PSG, or PCM.

## Browse Modland

Load a DOS packet driver, set `MTCPCFG`, and put [mTCP](https://www.brutman.com/mTCP/mTCP.html)'s `NC.EXE` on `PATH`. It is not bundled. In a writable DOS directory, run:

```dos
SIGNAL /MODLAND
```

![SignalDeck displaying Modland platform folders in DOS](screenshots/modland.png)

*DOSBox-X capture using mTCP and a locally served copy of the public Modland directory.*

Select folders and tracks by number. Type `/word` to filter the current folder; use `N`/`P` for pages, `B` to go back, and `Q` to quit. This uses Modland's plain HTTP directory tree, not a site-wide search.

A compatible VGM or unpacked VGZ becomes a new `TRACKnnn.VGM`. A complete VGZ for another chip can be saved as an archive, but is not playable here. SignalDeck rejects bad downloads and does not overwrite existing files. The file limit is 512 KiB, including the decoded content of a VGZ.

## Build

Set up Open Watcom's `WATCOM`, `INCLUDE`, and `PATH` and run `make`. The output is `SIGNAL.EXE`. The host-side `make test` suite uses DOSBox-X, NASM, Python 3, and a C compiler. DOS users do not need those tools.

See [COPYING](COPYING). The player started from [SignalDeck for ELKS](https://github.com/astrobleem/signaldeck).
