"""Generate the original Tandy PSG tune used by the DOS preview."""
from pathlib import Path
import struct

RIFFS = (
    ((60, 67, 63, 70, 67, 63, 58, 63), 48),
    ((60, 67, 68, 67, 63, 67, 58, 60), 48),
    ((62, 65, 72, 69, 65, 62, 65, 69), 46),
    ((67, 70, 72, 75, 72, 70, 67, 60), 48),
)
stream = bytearray()
samples = 0


def psg(value):
    stream.extend((0x50, value))


def note(channel, midi, attenuation):
    period = round(3579545 / (32 * 440 * 2 ** ((midi - 69) / 12)))
    assert 1 <= period <= 1023
    psg(0x80 | (channel << 5) | (period & 15))
    psg(period >> 4)
    psg(0x90 | (channel << 5) | attenuation)


def wait(count):
    global samples
    stream.extend((0x61, count & 255, count >> 8))
    samples += count


def mute():
    for channel in range(4):
        psg(0x9f | channel << 5)


mute()
for riff, bass in RIFFS:
    for i, midi in enumerate(riff):
        if i % 2 == 0:
            note(1, bass if i % 4 == 0 else bass + 7, 6)
        note(0, midi, 3)
        wait(7800)
        psg(0x99)
        wait(2200)
note(0, 72, 3)
note(1, 48, 6)
wait(17000)
psg(0x97)
wait(6500)
mute()
wait(2205)
stream.append(0x66)
header = bytearray(64)
header[:4] = b'Vgm '
for off, val in ((4, len(header) + len(stream) - 4), (8, 0x150),
                 (12, 3579545), (24, samples), (52, 12)):
    struct.pack_into('<I', header, off, val)
header[40:44] = bytes([6, 0, 15, 0])
Path(__file__).with_name('BOOTRIFF.VGM').write_bytes(header + stream)
