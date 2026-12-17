# RAW + JPEG (v008)

> Since rawj.9 the camera writes `RAW/PICTnnnn.DNG` directly (16-bit, full frame, provisional
> color, gray-world white balance). The R10/S16 sections below describe older builds and
> `tools/raw/convert.py`.

## Using it

1. Install Charmera EX as usual (docs/INSTALL.md), using the **v008** build. Check with
   `tools/which_build.py` that your camera needs v008. The RAW mod does nothing on v012.
2. Put this fork's `HACK.BIN` and `HACK.INI` on the card, set `raw_pair = on`, and create a
   `RAW` folder in the card root. The mod creates the folder itself if it can, and falls back to
   the card root if it can't.
3. Shoot normally. Each photo `DCIM/PICTnnnn.jpg` gets a `RAW/PICTnnnn.R10`.
4. Give the camera about a second after each shot before powering off. It writes the RAW after
   the JPEG.
5. On a computer: `python3 tools/raw/convert.py RAW/PICT0030.R10 --packing le10 --cfa BGGR --full --output PICT0030.dng`

`tools/raw/verify_pair.py` checks an R10's structure and checksum.
`tools/raw/coverage_r10.py` looks for any part of the buffer the sensor never wrote.

## RAWPAIR.TXT

Each power-on starts a new log: shot counts, then one line per shot.

```
PICT0040: raw 140ms, jpeg +500ms, saved +460ms
```

That line reads: the RAW frame was ready 140 ms after the press, the JPEG frame was taken
500 ms after that, and writing the RAW took 460 ms. Lines starting `before` / `after` / `gallery`
record the photo driver and memory allocator state for the first two shots. An unchanged `gap`
value means no memory was lost. A `RAW not started (code n)` line means that press was a normal
JPEG. `RAW failed` means RAW is off until the next power-on.

| Code | Meaning |
|---|---|
| 1, 2, 4 | the image processor or photo task was not in the expected state |
| 3 | the cache could not be prepared |
| 14 | the sensor clamp or threshold registers were not the expected values |
| 5–8 | after the mode switch: the request, completion or restore did not check out |
| 9, 11, 12 | after the JPEG: cache sync failed, the buffer changed after completion, or a guard was overwritten |
| 13 | part of the image was never written; the RAW is not saved |

## R10 format (CR10 v1, little-endian)

| Offset | Size | Content |
|---|---|---|
| 0 | 32 | `CR10`, 1, 1280, 720, 8 (extra rows), 1600 (bytes per row), photo number, 1164800 |
| 32 | 1,164,800 | 728 rows × 1600 bytes as written by the image processor. The first 720 rows are the image, the last 8 are unused |
| 1,164,832 | 16 | `END!`, FNV-1a 32 checksum of the pixel bytes, photo number, 1164800 |

The pixels are 10-bit samples packed four per five bytes (`le10` in the converter), in a BGGR
mosaic. Those two settings give correct images on the tested camera.

**White balance:** if the matching camera JPEG is next to the RAW (`../DCIM/PICTnnnn.jpg`, or pass
`--jpeg`), the converter writes the camera's white balance into the DNG as As Shot. It
compares the two frames over the area the JPEG covers, ignoring clipped and very dark areas, so
the DNG opens with the same color balance as the JPEG. The film look's tint is included. This
needs `pip install numpy pillow`. Without them, or without the JPEG, white balance is left at
1, 1, 1. The color matrix, black level and white level are still provisional.

## Geometry

The stock JPEG is the centered 960 × 720 crop of this frame (x = 160 to 1120). It is scaled to
800 × 600 by the image processor and encoded at 1440 × 1080. Without `--full` the DNG carries
that crop as its default crop. With `--full`, editors show the whole 16:9 frame.

## Known limits

- The RAW and the JPEG are separate exposures about half a second apart.
- Tested on one camera, including RAW shots with the self timer, flash and burst. Burst takes
  each frame as a full capture about 2 s apart, so every burst frame gets its own RAW.
- v012 (OV9732) cameras are not supported by this mod. See
  [charmera-raw](https://github.com/filmicgaze/charmera-raw) for v012.
