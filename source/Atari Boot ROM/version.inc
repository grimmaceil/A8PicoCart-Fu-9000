; The firmware's version: the one place it is set. The cart draws it into
; the menu's banner (lines 0-4 from pixel 15: banner.c), it is in each line
; of /TIMING.TXT, and build.sh names the UF2 after it (a8_pico_cart-v0.2.uf2).
; Seven characters at most: room for sub versions (v0.2.1: the user,
; 2026-12-03; v0.2.10). The user's rule (2026-12-01): +0.1 with each push to GitHub,
; and a push only on the user's explicit OK after a test (or docs only).
	.byte "v0.3.24"
