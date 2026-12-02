#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
DOSBOX=${DOSBOX:-dosbox-x}
WATCOM=${WATCOM:-$HOME/opt/openwatcom}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
repo=$PWD
export WATCOM INCLUDE="$WATCOM/h" PATH="$WATCOM/binl64:$PATH"
cat > "$work/check.c" <<'C'
#include "vgz.h"
#include <stdlib.h>
int main(int argc, char **argv)
{
    FILE *in,*out;
    int result;
    if (argc!=4) return 2;
    in=fopen(argv[1],"rb");
    if (!in) return 2;
    out=fopen(argv[2],"wb");
    if (!out) { fclose(in); return 2; }
    result=vgz_unpack(in,out,strtoul(argv[3],0,10));
    fclose(in);
    if (fclose(out) || result) return 1;
    return 0;
}
C
(cd "$work"; "$CC" -std=c89 -pedantic -Wall -Wextra -Werror -I"$repo" check.c "$repo/vgz.c" -o check
 wcl -q -bt=dos -ms -0 -k8192 -w4 -wx -i="$repo" -fe=UNVGZ.EXE check.c "$repo/vgz.c")
python3 - "$work" <<'PY'
import pathlib, random, struct, sys, zlib
p=pathlib.Path(sys.argv[1])
rng=random.Random(8749)
ring=bytes(rng.randrange(256) for _ in range(32687))
for i,data in enumerate((b'',b'abcde'*16000,ring*3,bytes(range(256))*300)):
    for mode in range(3):
        enc=zlib.compressobj(0 if mode==0 else 6,zlib.DEFLATED,-15,8,
                              zlib.Z_FIXED if mode==1 else zlib.Z_DEFAULT_STRATEGY)
        deflate=enc.compress(data)+enc.flush()
        header=b'\x1f\x8b\x08\x1e\x00\x00\x00\x00\x00\x03'+b'\x03\x00abcfoo.vgm\x00a comment\x00'
        header+=struct.pack('<H',zlib.crc32(header)&0xffff)
        payload=header+deflate+struct.pack('<II',zlib.crc32(data),len(data))
        name=f'{i}{mode}'
        (p/f'G{name}.VGZ').write_bytes(payload)
        (p/f'E{name}.VGM').write_bytes(data)
(p/'CRC.VGZ').write_bytes(payload[:-8]+bytes([payload[-8]^1])+payload[-7:])
(p/'SHORT.VGZ').write_bytes(payload[:-1])
(p/'TAIL.VGZ').write_bytes(payload+b'x')
(p/'TWO.VGZ').write_bytes(payload+payload)
PY
for z in "$work"/G*.VGZ; do
    tag=$(basename "$z" .VGZ); tag=${tag#G}
    "$work/check" "$z" "$work/HOST.VGM" 524288
    cmp "$work/HOST.VGM" "$work/E$tag.VGM"
done
for z in CRC SHORT TAIL TWO; do ! "$work/check" "$work/$z.VGZ" "$work/HOST.VGM" 524288; done
cat > "$work/dos.conf" <<CONFIG
[dosbox]
machine=tandy
memsize=0
memsizekb=640
[cpu]
cputype=8086_prefetch
cycles=fixed 9000
[autoexec]
mount c "$work"
c:
UNVGZ G00.VGZ A00.VGM 524288
IF ERRORLEVEL 1 GOTO FAIL
UNVGZ G12.VGZ A12.VGM 524288
IF ERRORLEVEL 1 GOTO FAIL
UNVGZ G21.VGZ A21.VGM 524288
IF ERRORLEVEL 1 GOTO FAIL
UNVGZ G30.VGZ A30.VGM 524288
IF ERRORLEVEL 1 GOTO FAIL
UNVGZ CRC.VGZ BAD.VGM 524288
IF NOT ERRORLEVEL 1 GOTO FAIL
UNVGZ G12.VGZ LIMIT.VGM 32768
IF NOT ERRORLEVEL 1 GOTO FAIL
ECHO PASS > DONE.TXT
EXIT
:FAIL
ECHO FAIL > DONE.TXT
EXIT
CONFIG
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy "$DOSBOX" -silent -nogui -nomenu -conf "$work/dos.conf" > "$work/dos.log" 2>&1
grep -q PASS "$work/DONE.TXT"
for t in 00 12 21 30; do cmp "$work/A$t.VGM" "$work/E$t.VGM"; done
test "$(wc -c < "$work/LIMIT.VGM")" -le 32768
echo 'VGZ stored/fixed/dynamic, exact output, CRC and bounds: PASS (host and DOS 8086)'
