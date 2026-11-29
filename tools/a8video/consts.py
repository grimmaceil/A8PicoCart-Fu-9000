"""The numbers of the A8PicoCart Fu 9000 video player (NTSC), shared by the
converter's modules. Standard library only: the firmware's host tests run
a8v.py (which imports this) from WSL's python3.

Design: docs/superpowers/specs/2026-11-29-video-player-design.md
"""

LINES = 262                         # scan lines a field
LINE_RATE = 1789772.5 / 114         # 15,699.76 Hz: one sound sample a line
FIELD_RATE = LINE_RATE / LINES      # 59.923 Hz

ROWS = 96                           # picture rows (two scan lines each)
SCREEN_W = 80                       # GTIA pixels a line
PIC_W = 75                          # the picture's width (4:3 at 96 rows)
PIC_X = 2                           # its first column; 0-1 and 77-79 stay 0
SCREEN_LINES = 192                  # line 2r: row r's luminance, 2r+1: its hue
LINE_BYTES = 40
SCREEN_BYTES = SCREEN_LINES * LINE_BYTES            # 7,680
PAYLOAD = SCREEN_BYTES + SCREEN_LINES                # + a COLBK a line: 7,872
PIC_MAX = 8192                      # the largest deflate stream of a picture

HEADER = 64
MAGIC = b"A8V1"
VERSION = 1
STANDARD_NTSC = 0
MODE_APAC = 1                       # APAC with a palette per line

SILENCE = 0                         # sound byte: all four voices off
MIDDLE = 128                        # sound byte: the middle (level 30 of 60)
