#!/usr/bin/env python3
"""Writes the demo song's MIDI files: "Во поле берёза стояла", one note per
syllable, with a keyswitch note before each line (MIDI 0 = line 1, 1 = line 2...).

    python3 make_demo_midi.py            # writes next to this script

Standard library only. The lyrics are in текст.txt; the plugin splits them into
the same syllables (ruvoice-check lyrics shows them):

    во  по́-ле  бе-рё-за  сто-я́-ла            9 notes
    во  по́-ле  ку-дря́-ва-я  сто-я́-ла        10 notes
    лю́-ли  лю́-ли  сто-я́-ла                    7 notes
    лю́-ли  лю́-ли  сто-я́-ла                    7 notes
"""

import os
import struct

PPQ = 480
EIGHTH = PPQ // 2
BPM = 100
A4, G4, F4, E4, D4, C5, BB4 = 69, 67, 65, 64, 62, 72, 70

# (pitch, length in eighths, stressed, legato into the next note)
LINES = [
    [(A4, 1, 0, 0), (A4, 1, 1, 0), (A4, 1, 0, 0), (A4, 1, 0, 0), (G4, 1, 1, 0),
     (F4, 1, 0, 0), (F4, 1, 0, 0), (E4, 1, 1, 0), (D4, 6, 0, 0)],
    [(A4, 1, 0, 0), (A4, 1, 1, 0), (A4, 1, 0, 0), (A4, 1, 0, 0), (G4, 1, 1, 0),
     (F4, 1, 0, 0), (F4, 1, 0, 0), (E4, 1, 0, 0), (E4, 1, 1, 0), (D4, 5, 0, 0)],
    [(C5, 2, 1, 1), (BB4, 2, 0, 0), (A4, 2, 1, 1), (G4, 2, 0, 0),
     (F4, 1, 0, 0), (E4, 1, 1, 1), (D4, 4, 0, 0)],
    [(C5, 2, 1, 1), (BB4, 2, 0, 0), (A4, 2, 1, 1), (G4, 2, 0, 0),
     (A4, 1, 0, 0), (E4, 1, 1, 1), (D4, 6, 0, 0)],
]
LINE_LENGTH = 16 * EIGHTH  # two bars of 4/4
LEAD_IN = 2 * EIGHTH       # a quarter's rest before the first line


def var_len(n):
    out = [n & 0x7F]
    n >>= 7
    while n:
        out.append((n & 0x7F) | 0x80)
        n >>= 7
    return bytes(reversed(out))


def song(transpose):
    events = []  # (tick, order, bytes): note-offs before note-ons at the same tick
    for line, notes in enumerate(LINES):
        start = LEAD_IN + line * LINE_LENGTH
        # The keyswitch: a short note just before the line, below the sung range.
        key_at = start - EIGHTH // 2
        events.append((key_at, 1, bytes([0x90, line, 100])))
        events.append((key_at + EIGHTH // 4, 0, bytes([0x80, line, 0])))
        at = start
        for pitch, length, stressed, legato in notes:
            ticks = length * EIGHTH
            # Detached notes leave a little air; a legato one overlaps the next.
            off = at + ticks + EIGHTH // 8 if legato else at + ticks - EIGHTH // 6
            velocity = 112 if stressed else 84
            events.append((at, 1, bytes([0x90, pitch + transpose, velocity])))
            events.append((off, 0, bytes([0x80, pitch + transpose, 0])))
            at += ticks
    events.sort(key=lambda e: (e[0], e[1]))

    track = bytearray()
    track += b"\x00\xff\x03" + var_len(len("TalkIt Singer")) + b"TalkIt Singer"
    tempo = 60_000_000 // BPM
    track += b"\x00\xff\x51\x03" + tempo.to_bytes(3, "big")
    track += b"\x00\xff\x58\x04\x04\x02\x18\x08"  # 4/4
    last = 0
    for tick, _, data in events:
        track += var_len(tick - last) + data
        last = tick
    track += b"\x00\xff\x2f\x00"
    return (b"MThd" + struct.pack(">IHHH", 6, 0, 1, PPQ)
            + b"MTrk" + struct.pack(">I", len(track)) + bytes(track))


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    for name, transpose in (("Во поле берёза — женский голос.mid", 0),
                            ("Во поле берёза — мужской голос.mid", -12)):
        with open(os.path.join(here, name), "wb") as f:
            f.write(song(transpose))
        print("wrote", name)


if __name__ == "__main__":
    main()
