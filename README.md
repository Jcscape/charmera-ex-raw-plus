# Charmera EX RAW+

**A fork of [Charmera EX](https://github.com/99z/charmera-ex) that adds RAW + JPEG capture to
the first-generation (v008 / SP140A-class) Kodak Charmera**, plus a few everyday features: the
camera remembers the last film, a self timer, and a capture blink. Everything else is Charmera EX,
described below the line.

> [!WARNING]
> Experimental. Built with AI help and tested on **one** v008 camera:
> 23 RAW+JPEG pairs over several power-ons, including self timer, flash and burst, plus video
> and gallery use after RAW shots. Use at your own risk. No firmware is changed beyond the normal Charmera EX install. The RAW feature
> is in `HACK.BIN` and turns off with `raw_pair = off`.

## What it adds

- **RAW + JPEG pairs** (`raw_pair = on`, v008 only; switch RAW on and off from the PLAY menu). Each shutter press saves the normal
  filtered JPEG in `DCIM` and the camera's full **1280 × 720 ten-bit Bayer frame** as
  `RAW/PICTnnnn.DNG`, with the same number, ready for Lightroom. The RAW is untouched by the film look, sharpening
  and JPEG compression, and covers the **whole sensor**. The stock JPEG only uses the middle
  960 × 720, shrinks it to 800 × 600 and enlarges it to 1440 × 1080.
  `tools/raw/convert.py` turns an R10 into a DNG (`--full` keeps the whole frame). See
  [docs/RAW.md](docs/RAW.md).
- **Last film memory** (`remember_film = on`): photo mode reopens on the last film.
- **Self timer**: off, 3 s or 10 s, from the PLAY menu.
- **Highlight bloom** (PLAY menu, or `bloom = 0..64`): a soft glow around lights and bright areas in the
  saved JPEG. The RAW is unaffected.
- **Capture blink** (`capture_blink = on`): the preview goes black for the capture. With RAW on,
  it stays black from the press until the JPEG frame is taken, so you know when to hold still.

## How RAW + JPEG works

The camera's firmware contains a native RAW request path. On each press the mod:

1. checks that the image processor is on the normal photo route,
2. requests one 10-bit frame into a guarded buffer,
3. restores the photo route and checks it register by register,
4. clears the finished request (as [charmera-raw](https://github.com/filmicgaze/charmera-raw)
   does on v012), and
5. lets the stock shutter take the JPEG.

After the JPEG is saved, the RAW buffer is checked: no late writes, guards intact, no
untouched areas. Only then is it written with a checksum, and the memory is freed.

The JPEG is the **next exposure, about 0.5 s after the RAW** (that delay is the stock shutter),
not the same frame. RAW adds about 0.15 s of shutter lag and about 0.5 s of card writing after
each shot. If anything looks wrong before the sensor mode switch, that press is a normal JPEG.
After the switch, any doubt turns RAW off until the next power-on, and the buffer is never
freed. `RAWPAIR.TXT` on the card logs every shot.

## Credits

[Charmera EX](https://github.com/99z/charmera-ex) by 99z (0BSD) and
[charmera-film-mods](https://github.com/Hyperlite-Media/charmera-film-mods) by Hyperlite Media
(MIT), on which this is built. The RAW request and restore sequence come from AI-assisted
reverse engineering of the public v008 image from
[the-dumping-grounds](https://github.com/the-dumping-grounds). The record-clearing approach follows
[charmera-raw](https://github.com/filmicgaze/charmera-raw), whose RF16 converter also guided the DNG
tool. Additions in this fork are under 0BSD, like Charmera EX's own code. See [LICENSE](LICENSE).

---

# Charmera EX

![Charmera EX](assets/banner.png)

**Unofficial custom firmware for the Kodak Charmera keychain camera.** Film looks, borders and
frames, photo effects and interface themes, loaded from the SD card at every boot.

> [!WARNING]
> I used an LLM (Claude) to reverse-engineer the firmware, write the code,
> and tested the results on my own cameras. The README is edited by hand.

## New features
**Taking photos**
- **16 film filters** replacing the stock filters. Each has custom color, contrast, sharpness and
  exposure: Gold 200, Portra 160/400/800, Ektar 100, UltraMax 400, ColorPlus 200,
  Ektachrome E100, Kodachrome 64, Vision3 500T, Tri-X 400, BW400CN, plus Coral, Honey, Teal and
  Violet
- **Pixel filters:** two-tone black/white, red, blue and amber, an ordered dither, and a four-green
  handheld-console look, all previewed live
- **Color lottery filter:** every photo gets a new random color interpretation, previewed live
- **Fine-tune settings** in photo mode (press PLAY): exposure, contrast, fade, saturation, warmth,
  white balance, sharpness, border, flash, burst, lottery, grain and PIXEL
- **Borders:** a film edge with sprocket holes, the film's name and the frame number, or one of
  the camera's four built-in frames (film strip, retro desktop, pixel stickers, 1987 camera)
- **Film grain**, **burst** (up to 5 shots per press) and **JPEG quality 92** (stock is 85)

**Interface**
- **13 themes** for the interface: stock yellow, azure, mint, sakura, grape, cherry, silver,
  GB green, and the patterns rainbow, sunset, candy stripes, polka dots and gingham. Change them
  with THEME on the camera's Settings page.
- Boot straight to photo mode, button clicks off

## Camera support
Charmera cameras shipped with one of two firmware builds, depending on their image sensor. Every
build reports the same version, `202505201029`.

| Build | Sensor | Status |
|---|---|---|
| **v012** | OmniVision OV9732 (later cameras, including the Millennium Edition) | **supported**, tested on a camera |
| **v008** | SuperPix SP140A-class (first cameras) | **experimental** upstream. This fork runs on one v008 camera, and RAW + JPEG is v008 only |

To tell which one your camera needs, run `python3 tools/which_build.py PICT0001.jpg` on a photo
it took on its **original** firmware. Flashing the wrong build leaves photo and video mode frozen
until you flash the right one.

## Installation
> [!WARNING]
> Always update the card with a card reader, not through the camera's USB connection. In USB disk
> mode, modified files can be left truncated and the card's file system damaged.

See [docs/INSTALL.md](docs/INSTALL.md).

## Usage
- **Photo mode:** up/down switch films. PLAY opens the settings menu: up/down change a value,
  PLAY moves to the next row, SHUTTER closes and saves. The last row opens the gallery.
- **Settings page:** THEME (page 2, where FORMAT was) switches to the next theme on each press.
- **HACK.INI** on the card holds every setting, with explanations. Edit it on a computer; no
  rebuild needed. **HACKLOG.TXT** says what was applied at the last boot, starting with the
  version.

## Development
To build from source or modify the firmware, see [CONTRIBUTING.md](CONTRIBUTING.md).

## Credits
Charmera EX is based on [charmera-film-mods](https://github.com/Hyperlite-Media/charmera-film-mods)
by Hyperlite Media (MIT), which added the SD card loader, film looks, film borders and settings
menu.

- **[the-dumping-grounds](https://github.com/the-dumping-grounds)**: the public v006, v008_test and
  v012 firmware images.
- **kpark9662**, in charmera-film-mods issue #1: identified the OV9732 sensor in later cameras.
- The banner is set in **Sazanami Gothic** (`assets/make_banner.py` draws it).

## License
Everything written for Charmera EX is under the **Zero-Clause BSD license (0BSD)** (no
conditions). Code from charmera-film-mods stays under its original **MIT license**—keep
Hyperlite Media's notice when reusing it. Details are in [LICENSE](LICENSE).

Not affiliated with or endorsed by Kodak, GeneralPlus or the camera's maker. Neither license
covers their firmware, names or trademarks; film stock names identify the look each mode
imitates, and no firmware images are included or distributed here. Changing firmware can leave a
camera unbootable and may void its warranty—use at your own risk.
