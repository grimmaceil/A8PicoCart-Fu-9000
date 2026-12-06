; The firmware's version: the one place it is set. Shown right-aligned in
; the menu's top line (columns 28-34, the logo's gap before its last
; stroke), in each line of /TIMING.TXT, and build.sh names the UF2 after it
; (a8_pico_cart-v0.2.uf2). Seven characters, padded on the left: room for
; sub versions (v0.2.1: the user, 2026-12-03; v0.2.10: seven). The user's rule (2026-12-01): +0.1
; with each push to GitHub, and a push only on the user's explicit OK after
; a test (or docs only).
	.byte "v0.2.10"
