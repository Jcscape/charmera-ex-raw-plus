# Changelog

## RAW+ 1.0.0-rawj.12 (2026-12-17)
- A shutter press while a long exposure is still saving is now ignored instead of starting a
  single RAW with the long exposure's memory still in use.
- RAWPAIR.TXT breadcrumbs at the start and end of each long exposure (memory addresses and the
  allocator gap), to locate a crash seen on the second aligned exposure of a boot.
- rawj.11 on hardware: 10 aligned frames in 5.3 s (rawj.10: 7).

## RAW+ 1.0.0-rawj.11 (2026-12-17)
- Faster ALIGN: one green sample per Bayer cell, a three-level search (40x22, 160x90, 640x360),
  and a sparser fine comparison. Exact on simulated shake up to 118 px, also 8x darker with heavy noise.
- LOTTERY palettes are allocated only when used (3.6 KB of headroom back).
- First hardware test of ALIGN (rawj.10): TRAIL 5S handheld, 36 px drift corrected.

## RAW+ 1.0.0-rawj.10 (2026-12-17)
- **ALIGN** (PLAY menu, `align = on`): long exposures and trails line up each frame with the
  first before stacking (up to 120 px of drift, whole Bayer cells, no rotation), so they can be
  shot handheld. `tools/raw/test_align.c` checks it on a real RAW with simulated shake.
- Smaller edge and RAW debug logs to make room.

## RAW+ 1.0.0-rawj.9 (2026-12-17)
- The camera now writes **DNG directly** (`RAW/PICTnnnn.DNG`, 16-bit, full 1280 x 720, gray-world
  As Shot white balance) for single RAWs and long exposures, so editors open them straight off
  the card. `tools/raw/convert.py` is only needed for older R10/S16 files.
- Smaller key and timing debug logs to make room.

## RAW+ 1.0.0-rawj.8 (2026-12-16)
- **TRAIL** 2S/5S/10S in the LONG row (`long = -2/-5/-10`): lighten stacking, so the brightest
  value per pixel wins, for light trails. About 5 frames a second, so fast lights leave dotted trails.
- The 5 s average mode ran on the camera: 20 frames in 5.0 s.

## RAW+ 1.0.0-rawj.7 (2026-12-16)
- **LONG** exposure in the PLAY menu (OFF/2S/5S/10S, `long`): sums RAW frames for that time (up
  to 64) into `RAW/PICTnnnn.S16`, then takes the normal JPEG. `tools/raw/convert.py` makes a
  DNG from it. Needs a steady camera. Untested on hardware at release.
- Settings buffer 6 KB (HACK.INI is about 5.3 KB) to make room.

## RAW+ 1.0.0-rawj.6 (2026-12-16)
- RAW ON/OFF in the PLAY menu (saved as `raw = on/off`). `raw_pair` still has to be on for the
  row to appear.

## RAW+ 1.0.0-rawj.5 (2026-12-16)
- BLOOM in the PLAY menu (after GRAIN), steps of 8.

## RAW+ 1.0.0-rawj.4 (2026-12-16)
- **Highlight bloom** (`bloom = 0..64` in HACK.INI): a soft, neutral glow around bright areas,
  applied to the saved JPEG. Also in the PLAY menu.

## RAW+ 1.0.0-rawj.3 (2026-12-16)
Fork of Charmera EX 1.0.0 (commit de314a1).

- **RAW + JPEG pairs** on v008 cameras (`raw_pair`), saved as `RAW/PICTnnnn.R10` with a desktop
  DNG converter in `tools/raw/`. See docs/RAW.md.
- **Last film memory** (`remember_film`), **self timer** (PLAY menu), **capture blink**
  (`capture_blink`).
- Smaller key, timing and edge debug buffers to fit the loader's 64 KB.
- Factory restore through `HACK.BIN` (docs/RESTORE.md) works as in upstream.

## 1.0.0 (2026-12-07)
The first Charmera EX release, based on
[charmera-film-mods](https://github.com/Hyperlite-Media/charmera-film-mods) by Hyperlite Media.
New compared with charmera-film-mods:

**Cameras**
- **Firmware build v012** (OmniVision OV9732 cameras, including the Millennium Edition):
  supported and tested on a camera. The older v008 build (SP140A-class) is still built, but is
  experimental: it hasn't been run on a camera with these changes.
- **No need to open the camera:** install and restore files can be built from the public
  firmware images for either build. `tools/which_build.py` tells from a photo which build a
  camera needs.

**Looks and effects**
- **Four more looks:** Coral, Honey, Teal and Violet, for 16 in all.
- **The camera's four built-in frames** (film strip, retro desktop, pixel stickers, 1987) as
  borders, next to the film border, with their own live-view overlays.
- **One border for all films** (`border = …`), or a separate one per film (`border = per-film`).
- **PIXEL modes:** two-tone black/white, red, blue and amber, an ordered dither, and four greens
  in chunky blocks, on photos and the live view.
- **Color lottery:** a new random color interpretation for every photo, previewed live.
- **Film grain**, **burst** (up to 5 shots per press) and the camera's own **date stamp**.
- All of them in the PLAY menu in photo mode.

**Interface**
- **13 themes** for the camera's yellow interface: azure, mint, sakura, grape, cherry, silver,
  GB green, and the patterns rainbow, sunset, candy, polka and gingham.
- **THEME on the camera's Settings page,** in place of FORMAT (`settings_theme = off` keeps
  FORMAT).
- Menu and film-name text in the theme's color.

**Reliability**
- **HACK.BIN checks its own size and checksum** and does nothing if it was damaged or cut short,
  so the camera runs stock instead of half-modded.
- **HACK.BIN is always 64 KB,** so updating it never changes its size on the card.
- **HACK.INI is read up to 8 KB** (it was 4 KB), and a file that doesn't fit is never written
  back.
- **The docs say to update the card with a card reader:** in the camera's own USB disk mode,
  updated files can come back truncated and the card's file system damaged.

**Other**
- `HACKLOG.TXT` starts with the Charmera EX version and the firmware build.
- American spelling throughout. Setting names are unchanged.
- License: 0BSD for everything written for Charmera EX; the charmera-film-mods code stays MIT.
