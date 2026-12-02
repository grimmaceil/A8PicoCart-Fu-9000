; The firmware's version: the one place it is set. Shown right-aligned in
; the menu's top line (columns 30-34, the logo's gap before its last
; stroke), and build.sh names the UF2 after it (a8_pico_cart-v0.2.uf2).
; Five characters, padded on the left. The user's rule (2026-12-01): +0.1
; with each push to GitHub, and a push only on the user's explicit OK after
; a test (or docs only).
	.byte " v0.2"
