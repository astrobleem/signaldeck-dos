#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
DOSBOX=${DOSBOX:-dosbox-x}
DOSCC=${DOSCC:-wcl}
make dos
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cp SIGNAL.EXE "$tmp/"
"$DOSCC" -q -bt=dos -ms -0 -w4 -we -fe="$tmp/NC.EXE" -fo="$tmp/mock.o" tests/dos-modland-nc.c
python3 - "$tmp" <<'PY'
from pathlib import Path
import gzip
import sys
p = Path(sys.argv[1])
raw = Path("demos/BOOTRIFF.VGM").read_bytes()
(p / 'RAW.BIN').write_bytes(raw)
(p / 'TANDY.BIN').write_bytes(gzip.compress(raw, mtime=0))
bad = bytes([0]) + raw[1:]
(p / 'BADRAW.BIN').write_bytes(bad)
unsupported = raw[:40] + bytes([9]) + raw[41:]
(p / 'OTHER.BIN').write_bytes(gzip.compress(unsupported, mtime=0))
badgzip = bytearray(gzip.compress(raw, mtime=0))
badgzip[-8] ^= 1
(p / 'BADGZIP.BIN').write_bytes(badgzip)
(p / 'TRACK001.VGM').write_bytes(b'pre-existing VGM')
(p / 'TRACK001.VGZ').write_bytes(b'pre-existing VGZ')
(p / 'SD00000.TMP').write_bytes(b'pre-existing temp')
(p / 'INPUT.TXT').write_bytes(b'/plat\r\n1\r\n1\r\n2\r\ny\r\n3\r\n4\r\ny\r\n5\r\ny\r\n6\r\n7\r\n8\r\ny\r\nb\r\nq\r\n')
PY
cat > "$tmp/run.conf" <<CONF
[cpu]
cputype=8086_prefetch
core=normal
cycles=fixed 6500
[autoexec]
mount c $tmp
c:
set MTCPCFG=C:\\MTCP.CFG
signal /MODLAND < INPUT.TXT > OUTPUT.TXT
if errorlevel 1 goto fail
echo PASS > STATUS.TXT
goto end
:fail
echo FAIL > STATUS.TXT
:end
exit
CONF
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$DOSBOX" -conf "$tmp/run.conf" > "$tmp/emu.log" 2>&1
grep -q PASS "$tmp/STATUS.TXT" || { cat "$tmp/OUTPUT.TXT" "$tmp/emu.log"; exit 1; }
python3 - "$tmp" <<'PY'
from pathlib import Path
import sys
p = Path(sys.argv[1])
for fname in ('TRACK002.VGM', 'TRACK003.VGM', 'TRACK004.VGM'):
    assert (p / fname).read_bytes() == (p / 'RAW.BIN').read_bytes(), fname
assert (p / 'TRACK002.VGZ').read_bytes() == (p / 'OTHER.BIN').read_bytes()
assert (p / 'TRACK001.VGM').read_bytes() == b'pre-existing VGM'
assert (p / 'TRACK001.VGZ').read_bytes() == b'pre-existing VGZ'
assert (p / 'SD00000.TMP').read_bytes() == b'pre-existing temp'
assert sorted(f.name for f in p.glob('TRACK00*')) == [
    'TRACK001.VGM', 'TRACK001.VGZ', 'TRACK002.VGM', 'TRACK002.VGZ', 'TRACK003.VGM', 'TRACK004.VGM']
assert len(list(p.glob('*.TMP'))) == 1
o = (p / 'OUTPUT.TXT').read_text()
assert 'Filter: plat' in o and 'A Platform/' in o and 'Zed/' in o, o
assert 'bad.test' not in o and 'secret' not in o, o
assert 'Archived only.' in o and 'Play with SIGNAL /TANDY TRACK003.VGM' in o
assert o.count('nothing saved.') >= 3, o
print('PASS: 8086 Modland browser via NC fixture incl. long URL; safe relative links, filter, VGM/VGZ import, refusal, non-overwrite, DOS return')
PY
