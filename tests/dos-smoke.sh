#!/bin/sh
set -eu

# DOSBOX must be a DOSBox-X executable (or a wrapper that supplies dummy SDL).
cd "$(dirname "$0")/.."
DOSBOX=${DOSBOX:-dosbox-x}
NASM=${NASM:-nasm}
make dos
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
mkdir "$tmp/tandy" "$tmp/vga" "$tmp/capture"
"$NASM" -f bin tests/dos-clock.asm -o "$tmp/tandy/STAMP.COM"
for target in tandy vga; do
    cp SIGNAL.EXE "$tmp/$target"
done
python3 - "$tmp" <<'PY'
import struct
import sys
from pathlib import Path

d = bytes([0x50, 0x8e, 0x50, 0x0f, 0x50, 0x92]) + bytes([0x62]) * 120 + b'\x66'
b = bytearray(64)
b[:4] = b'Vgm '
for i, n in ((4, len(b) + len(d) - 4), (8, 0x150), (12, 3579545),
             (24, 88200), (52, 12)):
    struct.pack_into('<I', b, i, n)
b[40:44] = bytes([6, 0, 15, 0])
for m in ('tandy', 'vga'):
    p = Path(sys.argv[1]) / m
    (p / 'TUNE.VGM').write_bytes(b + d)
    (p / 'BAD.VGM').write_bytes(b + d[:-1] + b'\x00')
PY

for target in tandy vga; do
    if [ "$target" = tandy ]; then machine=tandy; else machine=svga_s3; fi
    conf="$tmp/$target.conf"
    cat > "$conf" <<CONF
[dosbox]
machine=$machine
captures=$tmp/capture
capture show details=false
[cpu]
cputype=8086_prefetch
core=normal
cycles=fixed 6500
[sblaster]
sbtype=none
tandy=on
[dos]
xms=false
ems=false
[autoexec]
mount c $tmp/$target
c:
signal /CHECK tune.vgm > CHECK.TXT
if errorlevel 1 goto failed
CONF
    if [ "$target" = tandy ]; then
        cat >> "$conf" <<'DOS'
signal /TANDY bad.vgm
if errorlevel 3 goto failed
if not errorlevel 2 goto failed
stamp > BEFORE.BIN
DX-CAPTURE /A /-V signal /TANDY tune.vgm > PLAY.TXT
if errorlevel 1 goto failed
stamp > AFTER.BIN
stamp esc
signal /TANDY tune.vgm
if errorlevel 4 goto failed
if not errorlevel 3 goto failed
stamp > ABORT.BIN
DOS
    else
        cat >> "$conf" <<'DOS'
signal /TANDY tune.vgm
if errorlevel 2 goto failed
if not errorlevel 1 goto failed
DOS
    fi
    cat >> "$conf" <<'DOS'
echo PASS > PASS.TXT
goto done
:failed
echo FAIL > FAIL.TXT
:done
exit
DOS
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$DOSBOX" -conf "$conf" > "$tmp/$target.log" 2>&1
    if ! grep -q PASS "$tmp/$target/PASS.TXT"; then
        cat "$tmp/$target.log" >&2
        exit 1
    fi
    grep -q "Valid Tandy PSG VGM" "$tmp/$target/CHECK.TXT"
done

grep -q 'Playback complete; PSG muted' "$tmp/tandy/PLAY.TXT"
python3 - "$tmp" <<'PY'
import array
import struct
import sys
import wave
from pathlib import Path

p = Path(sys.argv[1])
stamps = [struct.unpack('<II', (p / 'tandy' / f'{n}.BIN').read_bytes())
          for n in ('BEFORE', 'AFTER', 'ABORT')]
before, after, abort = (x[0] for x in stamps)
assert len({x[1] for x in stamps}) == 1, f'IRQ0 vector changed: {stamps}'
# DOSBox-X keeps capturing for three seconds after the two-second program.
assert 86 <= after - before <= 98, f'BIOS clock ran at wrong speed: {stamps}'
assert 0 <= abort - after < 10, f'Escape did not abort promptly: {stamps}'

wav, = sorted((p / 'capture').glob('*.wav'))
with wave.open(str(wav), 'rb') as f:
    assert f.getsampwidth() == 2
    a = array.array('h', f.readframes(f.getnframes()))
    if sys.byteorder != 'little':
        a.byteswap()
    step = f.getframerate() * f.getnchannels() // 10
    active = [i for i in range(len(a) // step)
              if max(abs(x) for x in a[i * step:(i + 1) * step]) > 100]
    assert active == list(range(20)) or active == list(range(21)), active
print('PASS: 8086 Tandy PSG timing, capture and mute; BIOS timer and IRQ0 restored; Escape; malformed and VGA refusals')
PY
