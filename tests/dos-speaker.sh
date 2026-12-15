#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
make dos
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
mkdir "$tmp/dos" "$tmp/capture"
cp SIGNAL.EXE "$tmp/dos/"
"${NASM:-nasm}" -f bin tests/dos-clock.asm -o "$tmp/dos/STAMP.COM"
"${NASM:-nasm}" -f bin tests/dos-gate.asm -o "$tmp/dos/GATE.COM"
python3 - "$tmp/dos" <<'PY'
from pathlib import Path
from struct import pack_into
import sys

out = Path(sys.argv[1])
def vgm(name, stream, samples):
    header = bytearray(64)
    header[:4] = b'Vgm '
    for offset, value in ((4, len(stream)+60), (8, 0x150), (12, 3579545),
                          (24, samples), (52, 12)):
        pack_into('<I', header, offset, value)
    header[40:44] = bytes([6, 0, 15, 0])
    (out/name).write_bytes(header + stream)
def score(*data):
    return bytes(x for value in data for x in (0x50,value))
wait = bytes([0x62])*30
# 440 Hz alone, 440 tied with 880, 880 wins, only noise remains.
music = (score(0x8e, 15, 0x92) + wait + score(0xaf, 7, 0xb2) + wait +
         score(0x95) + wait + score(0x9f, 0xbf, 0xe4, 0xf0) + wait + b'\x66')
vgm('TUNE.VGM', music, 88200)
vgm('BAD.VGM', music[:-1]+b'\x00', 88200)
vgm('NOISE.VGM', score(0xe4,0xf0) + wait + b'\x66', 22050)
(out/'INPUT.TXT').write_bytes(b'M\r\nS\r\nTUNE.VGM\r\nP\r\nTUNE.VGM\r\nQ\r\n')
PY
cat > "$tmp/test.conf" <<CONF
[dosbox]
machine=svga_s3
captures=$tmp/capture
capture show details=false
[cpu]
cputype=8086_prefetch
core=normal
cycles=fixed 6500
[sblaster]
sbtype=none
[speaker]
pcspeaker=true
tandy=off
[dos]
xms=false
ems=false
[autoexec]
mount c $tmp/dos
c:
gate busy
signal /speaker tune.vgm
if errorlevel 2 goto fail
if not errorlevel 1 goto fail
gate > BUSY.BIN
gate idle
signal /speaker bad.vgm
if errorlevel 3 goto fail
if not errorlevel 2 goto fail
signal /speaker noise.vgm
if errorlevel 3 goto fail
if not errorlevel 2 goto fail
gate > BEFORE.BIN
stamp > TIME1.BIN
dx-capture /A /-V signal /speaker tune.vgm > PLAY.TXT
if errorlevel 1 goto fail
stamp > TIME2.BIN
gate > AFTER.BIN
stamp esc
signal /speaker tune.vgm /meters
if errorlevel 4 goto fail
if not errorlevel 3 goto fail
stamp > TIME3.BIN
gate > ABORT.BIN
signal < INPUT.TXT > MENU.TXT
gate > MENU.BIN
echo PASS > PASS.TXT
:fail
exit
CONF
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "${DOSBOX:-dosbox-x}" -conf "$tmp/test.conf" >"$tmp/emu.log" 2>&1
if ! grep -q PASS "$tmp/dos/PASS.TXT"; then cat "$tmp/emu.log" >&2; exit 1; fi
grep -q 'VGM meters: ON' "$tmp/dos/MENU.TXT"
for f in PLAY MENU; do grep -q 'Playback complete; speaker gate restored' "$tmp/dos/$f.TXT"; done
python3 - "$tmp" <<'PY'
from pathlib import Path
import array, struct, sys, wave

root = Path(sys.argv[1])
def read(stem):
    return (root/'dos'/(stem+'.BIN')).read_bytes()
assert read('BUSY') == b'\x03'
assert all(read(n) == b'\x01' for n in ['BEFORE','AFTER','ABORT','MENU'])
a,b,c = [struct.unpack('<II', read('TIME'+str(i))) for i in range(1,4)]
assert a[1] == b[1] == c[1] and 86 <= b[0]-a[0] <= 98 and 0 <= c[0]-b[0]<10,(a,b,c)
wav, = (root/'capture').glob('*.wav')
with wave.open(str(wav),'rb') as f:
    assert f.getsampwidth() == 2
    data = array.array('h',f.readframes(f.getnframes()))
    if sys.byteorder != 'little': data.byteswap()
    x = data[::f.getnchannels()]
    rate = f.getframerate()
for i,target in enumerate((440,440,880,0,0)):
    w = x[int(rate*(0.5*i+0.1)):int(rate*(0.5*i+0.4))]
    peak = max(abs(y) for y in w)
    if not target:
        assert peak < 100,(i,peak)
    else:
        assert peak > 200,(i,peak)
        up = sum(y<=0<z for y,z in zip(w,w[1:]))
        assert abs(up*rate/len(w)-target)<8,(i,up*rate/len(w))
print('PASS: VGA 8086 speaker pitch, tie, priority, rest, noise omission, menu, busy refusal, Esc and gate/IRQ restore')
PY
