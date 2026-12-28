; The firmware's version: the one place it is set. The cart draws it into
; the menu's banner (lines 0-4 from pixel 15: banner.c), and build.sh names the UF2 after it (a8_pico_cart-v0.2.uf2).
; Seven characters at most. A test build is one up in the last number; a release's is the user's choosing, pushed
; only on their word after a test (docs/DEVELOPMENT.md).
	.byte "v0.4.2.1"
