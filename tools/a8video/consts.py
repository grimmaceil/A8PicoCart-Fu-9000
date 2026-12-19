"""The numbers of the A8PicoCart Fu 9000 video player, shared by the
converter's modules. Standard library only: the firmware's host tests run
a8v.py (which imports this) from WSL's python3.

Design: docs/superpowers/specs/2026-11-29-video-player-design.md
"""

STANDARD_NTSC = 0                   # header byte 5
STANDARD_PAL = 1
CPU_CLOCK = {0: 1789772.5, 1: 1773447.5}    # Hz; 114 cycles a line in both
FIELD_LINES = {0: 262, 1: 312}      # scan lines a field (version 1: sound bytes a chunk)
# a file's sound rate: a sample a scan line of its standard, in mHz as the
# header has it (15,699.759 and 15,556.557 Hz: 0.03 ppm from the clocks')
RATE_MHZ = {s: round(c / 114 * 1000) for s, c in CPU_CLOCK.items()}


def lines(std):
    return FIELD_LINES[std]


def line_rate(std):                 # one sound sample a line: 15,699.76 / 15,556.5 Hz
    return CPU_CLOCK[std] / 114


def field_rate(std):                # 59.923 / 49.86 Hz
    return line_rate(std) / FIELD_LINES[std]


LINES = lines(0)                    # NTSC's, for the modules that predate PAL
LINE_RATE = line_rate(0)
FIELD_RATE = field_rate(0)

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
VERSION = 2                         # what the converter writes; 1 (release v0.3) is only read
MODE_APAC = 1                       # header byte 6: APAC with a palette per line, 96 rows of two lines
MODE_GREY = 2                       # GTIA mode 9 on all 192 lines: 16 greys at 80 x 192 (version 2 only)
FLAG_PACKED = 1                     # header byte 7, bit 0 (version 2 only): the sound is levels, 4 in 3 bytes

SILENCE = 0                         # sound byte: all four voices off
MIDDLE = 128                        # sound byte: the middle (level 30 of 60): where a file's sound starts and ends
LEVELS = 60                         # what the cart plays: level 0-60 (the four voices' volumes added), round(byte x 60 / 255)
