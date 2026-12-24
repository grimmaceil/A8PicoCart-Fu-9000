# NES → Atari 8-bit display conversion: what worked

Handoff spec for a Claude Code project. It records the results of testing every ANTIC/GTIA mode against NES frames, the settings that looked good, and the hardware plan for streaming frames to an Atari from an external device (RP2350 on the cartridge port) so ANTIC does the work and the 6502 only runs a color kernel.

Reference implementation: `index.html` (the "NES to Atari mode mapper" page). The `<script id="engine">` block is pure JS with no DOM. It holds the resampler, palette fitter, quantizer, HIP solver and exporters. Port from it.

---

## Decision

| Use | Mode | Why |
|---|---|---|
| **Color** | **ANTIC E (GR.15)**, 160 color clocks × 240 lines, 4 color registers re-fit on every scanline | Lowest error. Text stays readable; logo, bricks and hills hold up |
| **Grayscale** | **HIP** (GTIA 9/10 alternated each frame) | Sharpest grayscale: about 160 columns from two 80-pixel frames offset by one color clock |

Rejected: GR.8, GTIA 9, GTIA 10, GTIA 11, APAC and the GR.8/GR.15 split. Reasons are below.

## Test result: Super Mario Bros. title screen, no dither

Settings: wide playfield, 240 lines, TV-accurate fit, bicubic in linear light, 3 register writes per line. Error = mean OKLab ΔE ×100 after a small blur (5-tap horizontal, 3-tap vertical), measured only inside the NES picture area.

| Mode | Error | Verdict |
|---|---|---|
| ANTIC E · GR.15 | 4.6 | **Keep.** Best overall |
| GTIA 10 | 4.9 | Colors fine, but 80 px across turns small text into blocks |
| GR.8 top 40 / GR.15 below | 5.1 | GR.8 can't hold blue sky and an orange coin on the same line |
| GTIA 11 | 7.9 | One luminance kills the logo |
| GTIA 9 (per-line tint) | 8.7 | Line tinting looks banded |
| ANTIC F · GR.8 | 9.1 | Needs dithering; one hue per line bands the logo |
| APAC | 14.0 | Washed out |
| HIP | 15.1 | Loses on color by definition, but **best of the gray modes visually** |

Known GR.15 failure: **Mario loses his red.** Those scanlines already spend all 4 registers on sky, two hill greens and the outline. Planned fix: draw sprites with players/missiles (P/M overlay) instead of the playfield.

---

## Pipeline settings that looked good

1. **Normalize input to 256×240.** Raw captures pass through. Scaled or 4:3-stretched captures (e.g. 640×480) are box-filtered back to 256×240.
2. **No overscan crop.** The SMB HUD lives in the top 8 lines.
3. **Geometry: wide playfield, 240 lines, TV-accurate 1:1.**
   - NES pixel = 8:7 PAR; Atari hi-res pixel (½ color clock) = 6:7 PAR. One NES pixel = 4/3 hi-res pixels, so 256 NES px = 341.3 hi-res = 170.7 color clocks.
   - Wide playfield = 384 hi-res (192 cc). That leaves about 21 hi-res pixels of border each side.
   - Mapping: `nesX = (hiresX − P/2)·0.75 + 128`, `nesY = line − L/2 + Hn/2`.
4. **Resampling: separable Catmull-Rom bicubic (B=0, C=0.5), done in linear light.** When downsampling, widen the kernel by the scale factor (support = 2·max(1, scale)) and normalize the weights. Samples outside the source count as black with full weight.
5. **Color space: OKLab** for all distance, fitting and scoring.
6. **No dithering.** Ordered (Knoll) dither is implemented and stays still between frames if it's ever wanted, but undithered looked better.
7. **Ignore letterbox pixels** when fitting palettes (mask out columns and rows whose sample falls outside the source). Output them as pixel value 0, shown black.

## GR.15 per-scanline palette fitter

- Registers: `COLBK, COLPF0, COLPF1, COLPF2` = pixel values 0–3. Only even luminances count (128 colors).
- For each scanline:
  - Dedupe pixels into weighted OKLab entries (quantized key, about 1/100 step).
  - Candidates: the 32 Atari colors that are nearest to the most pixels, plus the previous line's palette.
  - First line: greedy build of 4 colors, then 2 refinement passes (try every candidate in every slot).
  - Later lines: start from the previous palette and greedily replace **at most 3 registers**. Accept a replacement only if it cuts error by more than 3%, which prevents churn and banding.
  - Point-error fast path: per-slot "best distance excluding this slot" arrays make each candidate evaluation O(n).
- Quantize: nearest of the line's 4 colors.
- Measured cost in JS: about 0.3 s per frame.

## HIP solver

- Frame A = GTIA 9: 80 px, 16 luminances. Frame B = GTIA 10: 80 px drawn one color clock to the right. Its 8 registers are set to grays `$00,$02…$0E` (COLPM0–3, COLPF0–3) and COLBK = `$00`.
- The perceived value at color-clock column x is the linear-light average of `A[x>>1]` and `B[(x−1)>>1]`.
- Solve each line separately:
  - Initialize A and B from pairwise target averages.
  - Run 4 sweeps of coordinate descent, trying all 16 values for each A pixel and all 8 for each B pixel.
  - Minimize the squared error in OKLab L, i.e. cbrt of the averaged linear Y.
- Swap frames at VBLANK: screen data and PRIOR (`$40` ↔ `$80`) plus the mode 10 registers.

## Atari palette used (approximate NTSC)

The palette is generated from YIQ and should be replaced with a measured or Altirra palette later:
- `y = 0.04 + lum/15·0.9` (black for `$00`).
- Hue h≥1: angle = −15° + (h−1)·25°, saturation 0.2.
- RGB from the standard YIQ matrix, clamped, treated as sRGB.

---

## Hardware / streaming plan

- **DMACTL `$23`**: wide playfield plus display list DMA, P/M off for now.
- **Each scanline: 114 cycles − 9 refresh − 1 display list − 48 bitmap = about 56 left for the CPU.** Add 5 more for P/M DMA when sprites are added.
- **Memory map (cartridge window):**
  - Screen data starts at `$8000`, 48 bytes per line (wide).
  - No line may straddle a 4K boundary. When one would, skip to the next 4K block and set LMS on that line.
  - 240 × 48 = 11,520 bytes plus padding ends near `$AD40`.
  - Display list at `$B000`; it must not cross a 1K boundary.
- **Display list:**
  - Blank lines `120 − L/2` (0 for 240 lines).
  - Then 240 × mode `$0E` (GR.15) or `$0F` (GTIA modes), with LMS (`|$40`, addr lo, hi) on the first line and at each 4K skip.
  - Ends with `$41,$00,$B0` (JVB).
- **Color kernel:** only the 6502 can write GTIA registers. With the device serving screen memory, the CPU is free to run a WSYNC kernel the whole frame.
  - Best form: the device serves an **unrolled kernel in cart space with immediate operands rewritten every frame**: `lda #/ldx #/ldy #`, `sta WSYNC`, `sta/stx/sty` = about 22 cycles, landing in HBLANK.
  - A 4th write per line lands late and can tear at the left edge, especially on a wide playfield. That's why the fitter caps writes at 3.
  - Line 0's registers are written in the VBI.
- **HIP:** the device swaps the screen bytes behind the same addresses at VBLANK. The VBI toggles PRIOR and the mode 10 registers.
- Register addresses: `COLPM0–3 $D012–$D015`, `COLPF0–3 $D016–$D019`, `COLBK $D01A`, `PRIOR $D01B`, `WSYNC $D40A`.

## Export format (from the page's "Copy data" button)

```json
{
  "mode": "E", "dmactl": "$23", "playfieldHiresPixels": 384, "lines": 240, "bytesPerLine": 48,
  "displayList": { "address": "$B000", "bytes": "<hex>" },
  "frames": [ { "frame": 0, "lines": [ { "y": 0, "addr": "$8000", "data": "<hex>", "regs": { "COLBK": "$84" } } ] } ],
  "note": "Two frames for HIP: swap bytes + line-0 regs each VBLANK"
}
```
Pixel packing: MSB = leftmost. GR.15 is 2 bits per pixel; GTIA modes are 4 bits per pixel.

---

## Open items for the project

- [ ] Port the engine (resample → fit → quantize → pack) to the host or the RP2350. Decide where conversion runs, and whether it's live or pre-converted.
- [ ] P/M overlay for sprites so GR.15 lines don't lose sprite colors (Mario case).
- [ ] Verify the generated kernel's cycle timing in Altirra, including the HBLANK write window with a wide playfield.
- [ ] Replace the approximate palette with a measured NTSC palette.
- [ ] Test more titles in the page's batch mode (GR.15 vs HIP) before locking the settings.
