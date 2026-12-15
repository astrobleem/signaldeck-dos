"""Exercise the actual 8086 DOS front door; optional emulator-side port probe.

Run after make dos with DOSBOX pointing to DOSBox-X. For port/row assertions
use SD_OBSERVER pointing to a private DOSBox-X built with dos-meter-observer.inc
at the start of IO_WriteB (also include pic.h, mem.h, cstdio). No guest
instrumentation or injected writes. Optional SD_CYCLES defaults to 315. Set SD_DEMO=1 for the BOOTRIFF check.
"""
import os
from pathlib import Path
import struct
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
probe = os.environ.get("SD_OBSERVER")
cycles = int(os.environ.get("SD_CYCLES", "315"))
demo = bool(os.environ.get("SD_DEMO"))
track = (root / "demos" / "BOOTRIFF.VGM").read_bytes() if demo else None
duration = struct.unpack_from("<I", track, 24)[0] / 44.1 if demo else 1600


def score(*values):
    return bytes(x for v in values for x in (0x50, v))


voices = (0x8e, 15, 0x92, 0xaf, 7, 0xbb, 0xc8, 31, 0xdc, 0xe4, 0xf7)
quiet = (0x9f, 0xbf, 0xdf, 0xff)


def vgm():
    wait = bytes([0x62]) * 4
    music = (score(*voices) + wait + score(0x97) + wait + score(0xb1) +
             wait + score(*quiet) + wait) * 6 + b'\x66'
    h = bytearray(64)
    h[:4] = b'Vgm '
    for off, n in ((4, len(music)+60), (8, 0x150), (12, 3579545),
                   (24, 96*735), (52, 12)):
        struct.pack_into('<I', h, off, n)
    h[40:44] = bytes([6, 0, 15, 0])
    return h + music


def parse(log, route, col, enabled):
    events = [s.split() for s in log.splitlines() if s.startswith("SDS ")]
    index = max(i for i, v in enumerate(events) if v[2:4] == ["43", "34"])
    events = events[index:]
    observed = {v[-1] for v in events if v[2] == "20"}
    if col == "P" or not enabled:
        assert observed == {"1e58" * (40 if col == "4" else 80)}
    else:
        levels = set()
        for row in observed:
            cells = [row[i:i+4] for i in range(0, len(row), 4)]
            levels.add(tuple(cells.count(ink) for ink in
                             ("0bdb", "0adb", "0edb", "0ddb")))
        expected = {(0, 0, 0, 0), (13, 4, 3, 8), (8, 4, 3, 8), (8, 14, 3, 8)}
        if route == "speaker":
            expected = {(v, 0, 0, 0) for v in (0, 8, 13, 14)}
        if col == "4":
            expected = {tuple((n+1)//2 for n in row) for row in expected}
        if demo:
            assert len(levels) > 2, levels
        else:
            assert levels == expected, (levels, expected)
    # VGA 61h bits 4 and 5 report timer state; compare the controls.
    audio = [(int(v[2], 16), int(v[3], 16) & (0xcf if v[2] == "61" else 0xff),
              float(v[1]) - float(events[0][1])) for v in events if v[2] != "20"]
    psg = [v for port, v, _ in audio if port == 0xc0]
    pit = [v for port, v, _ in audio if port == 0x42]
    if demo:
        assert (psg and not pit) if route == "tandy" else (pit and not psg)
    elif route == "tandy":
        assert psg == list((voices + (0x97, 0xb1) + quiet) * 6 + quiet) and not pit
    else:
        assert not psg and pit == [0x95, 0x0a, 0x4b, 0x05] * 6, pit
    assert abs(audio[-1][2] - duration) < 10, audio[-1]
    return audio


def run(path, route, col, enabled):
    path.mkdir()
    (path / "SIGNAL.EXE").write_bytes((root / "SIGNAL.EXE").read_bytes())
    (path / "TASK.VGM").write_bytes(track or vgm())
    for src, name in (("dos-clock", "STAMP"), ("dos-meter-row", "ROW")):
        subprocess.run([os.environ.get("NASM", "nasm"), "-f", "bin",
                        root / "tests" / (src + ".asm"), "-o", path / (name + ".COM")],
                       check=True)
    conf = f"""[dosbox]
machine={'tandy' if route == 'tandy' else 'svga_s3'}
[cpu]
core=normal
cputype=8086_prefetch
cycles=fixed {cycles}
[midi]
mpu401=none
mididevice=none
[sblaster]
sbtype=none
[speaker]
pcspeaker=true
tandy={'on' if route == 'tandy' else 'off'}
[dos]
ems=false
xms=false
umb=false
[ne2000]
ne2000=false
[autoexec]
mount c "{path}"
c:
row {col}
row > BEFORE.BIN
stamp > TIME1.BIN
signal /{route} TASK.VGM {'/METERS' if enabled else ''} > DONE.TXT
if errorlevel 1 goto fail
stamp > TIME2.BIN
row > AFTER.BIN
:fail
exit
"""
    (path / "run.conf").write_text(conf)
    log = subprocess.run([probe or os.environ.get("DOSBOX", "dosbox-x"),
                          "-conf", path / "run.conf", "-fastlaunch", "-nogui"],
                         env={**os.environ, "HOME": str(path),
                              "SDL_AUDIODRIVER": "dummy", "SDL_VIDEODRIVER": "dummy"},
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                         timeout=25, check=True).stdout.decode(errors="replace")
    assert (path / "BEFORE.BIN").read_bytes() == (path / "AFTER.BIN").read_bytes()
    assert (path / "BEFORE.BIN").read_bytes() == b"X\x1e" * (40 if col == "4" else 80)
    done = (path / "DONE.TXT").read_bytes()
    assert b"Playback complete" in done and (b"Meters skipped" in done) == (enabled and col == "P"), done
    a, b = [struct.unpack("<II", (path / ("TIME"+str(i)+".BIN")).read_bytes()) for i in (1, 2)]
    assert a[1] == b[1] and abs((b[0]-a[0]) - duration / 54.925) < 6, (a, b)
    if probe:
        return parse(log, route, col, enabled)


with tempfile.TemporaryDirectory() as tmp:
    for route in ("tandy", "speaker"):
        for col in (("8", "4") if route == "tandy" else ("8", "4", "P")):
            if demo and col != "8":
                continue
            a, b = [run(Path(tmp) / f"{route}-{col}-{on}", route, col, on)
                    for on in (False, True)]
            if probe:
                assert [x[:2] for x in a] == [x[:2] for x in b]
                skew = max(abs(x[2]-y[2]) for x, y in zip(a, b))
                assert skew < 5, (route, col, skew)
                print(f"{route} {col}: {len(a)} same writes; max skew {skew:.3f} ms", flush=True)
print("PASS: meters on/off playback, active-page guard, row and BIOS timer restore")
