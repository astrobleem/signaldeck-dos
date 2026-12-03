#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
DOSBOX=${DOSBOX:-dosbox-x}
DOSCC=${DOSCC:-wcl}
make dos
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cp SIGNAL.EXE SDMOD.EXE "$tmp/"
"$DOSCC" -q -bt=dos -ms -0 -w4 -we -fe="$tmp/NC.EXE" -fo="$tmp/mock.o" tests/dos-modland-nc.c
cp "$tmp/NC.EXE" "$tmp/HTGET.EXE"
python3 - "$tmp" <<'PY'
from pathlib import Path
from struct import pack_into
from math import sin,pi
import sys
out=Path(sys.argv[1])
h=bytearray(1084);h[950]=1;h[1080:1084]=b'M.K.'
p=bytearray(1024);waves=[]
for i,per in enumerate([428,339,285,214]):
    pack_into(">HBBHH",h,20+i*30+22,10048,0,40,0,10048)
    wave=bytes(int(100*sin(2*pi*k/128))&255 for k in range(128))
    waves.append(wave*157)
    p[4*i:4*i+4]=bytes([per>>8,per&255,(i+1)<<4,0])
p[32*16+2:32*16+4]=b'\x0b\x01'
(out/'EARLY.MOD').write_bytes(h+p+b''.join(waves))
(out/'INPUT.TXT').write_bytes(b'B\r\n1\r\n1\r\ny\r\ns\r\nq\r\np\r\ntrack001.mod\r\ns\r\nq\r\n')
PY
cat >"$tmp/fast.conf" <<CONF
[dosbox]
captures=$tmp
capture show details=false
[cpu]
cputype=386
core=normal
cycles=fixed 4000
[sblaster]
sbtype=sb2
sbbase=220
irq=7
dma=1
[autoexec]
mount c $tmp
c:
set BLASTER=A220 I7 D1 T3
set MTCPCFG=C:\\MTCP.CFG
dx-capture /A /-V signal < INPUT.TXT > OUTPUT.TXT
exit
CONF
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$DOSBOX" -conf "$tmp/fast.conf" >"$tmp/emu.log" 2>&1
cmp "$tmp/EARLY.MOD" "$tmp/TRACK001.MOD"
test "$(grep -c 'Playing four-channel MOD' "$tmp/OUTPUT.TXT")" -eq 2
python3 - "$tmp" <<'PY'
import array,sys,wave
from pathlib import Path
with wave.open(str(next(Path(sys.argv[1]).glob('*.wav'))),'rb') as w:
    samples=array.array('h',w.readframes(w.getnframes()))
    assert sum(abs(s)>300 for s in samples)>70000
PY
sed -e 's/cputype=386/cputype=8086_prefetch/' -e 's/cycles=fixed 4000/cycles=fixed 315/' \
    -e 's/dx-capture.*OUTPUT.TXT/signal \/PLAY EARLY.MOD > SLOW.TXT/' "$tmp/fast.conf" >"$tmp/slow.conf"
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$DOSBOX" -conf "$tmp/slow.conf" >"$tmp/slow.log" 2>&1
grep -q 'trying all four voices at 4000 Hz' "$tmp/SLOW.TXT"
grep -q 'Playing four-channel MOD through Sound Blaster (4000 Hz' "$tmp/SLOW.TXT"
echo "PASS: DOS browse, exact MOD download, audible playback and replay, slow 8088 fallback"
