; The menu's banner in Atari RAM (banner.asm, made into the cart's banner.h
; by tools/mkbanner.py; the menu loads it: A8PicoCart.asm, banner_load).
; Below the OS's screen and display list on every machine (a 16K 400/800's
; are at $3C20-$3FFF), not in bank 3's RAM ($8000-$9FFF), not in the cassette
; buffer, page 6 or the PMG memory ($0800-$0BFF)
BN_BITMAP = $1000		; ANTIC mode E, 160x40 (1600 bytes: inside one 4K block)
BN_DLIST = BN_BITMAP + 1600	; its display list (69 bytes: inside one 1K block)
BN_ON = BN_DLIST + 69		; jmp: the banner on (our display list and its DLI)
BN_OFF = BN_ON + 3		; jmp: the OS's display list and DLI vector again, NMIEN $40
BN_TEXT = $0E			; the text's luminance (COLOR1), on black (COLOR2 0)
