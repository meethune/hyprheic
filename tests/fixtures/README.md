# Image test fixtures

These synthetic fixtures are part of the project and covered by its root license. They contain no external photographs or personal metadata. An encoder is only needed to regenerate them, not to build or test the project.

- `primary.heic`: a 65 × 64 white primary item with a generated Little CMS sRGB ICC profile and a 37-byte XMP payload (`<x:xmpmeta xmlns:x="adobe:ns:meta/"/>`), plus a 64 × 64 black secondary item.
- `plain.heic`: a 64 × 64 white image with an NCLX profile and no metadata blocks.
- `no-profile.heic`: the same image as `plain.heic`, with the single `colr` box's type changed to `free` without changing its length. It has neither a color profile nor metadata.
- `white.avif`: the same synthetic white input as `plain.heic`, encoded as AV1 with libheif 1.23.6 and the AOM encoder. Used to verify that a valid AVIF is not accepted as HEIC.
- `indexed.heic`: four top-level stills with frame order 5, 1, 2, 7. The 64 × 64 black HEVC primary (5) has a 32 × 32 thumbnail (6). The two other HEVC stills are a 64 × 64 white item (1) and a 128 × 64 grid (2) with a black left tile (3) and a white right tile (4). The final white item (7) uses AV1 to test unsupported frame selection without preventing the other frames from decoding.
- `h24-nonfirst.heic`: white item 1 was authored first and black item 2 second. Item 2 is primary and carries the XMP. The binary plist lists 22:00 → authored index 1, then 06:30 → authored index 0. In time order the intended items are 1 (white), then 2 (black); direct public frame order is 2, then 1. `h24-invalid.heic` replaces the first base64 character with `!` without changing box lengths.
- `h24-reordered.heic`: swap only the complete item 1 and item 2 `infe` boxes in `meta/iinf` in `h24-nonfirst.heic`. `heif-info -d` reports item-info order `2, 1, 3`; the primary, pixels, item IDs, and timetable are unchanged. The timetable is ambiguous, but direct public frames still select items 2 and 1.
- `h24-later.heic`: replace the base64 plist in `h24-nonfirst.heic` with a same-length plist that moves the `06:30` boundary to `08:00` (`8/24`); the item IDs, pixels, and `22:00` entry are unchanged.
- `alpha-straight.heic` and `alpha-premultiplied.heic`: the same 65 × 64 image encoded with straight and premultiplied alpha, respectively. The images have transparent, partially transparent, and opaque bands and a coded width larger than the visible width. They cover black compositing, packed row geometry, and libheif's coded-image size limit.

The primary input PNG was created with Pillow `Image.new('RGB', (65, 64), 'white')`, `ImageCms.createProfile('sRGB')`, and a PNG iTXt entry named `XML:com.adobe.xmp`. The secondary PNG was generated in Pillow as a 64 × 64 solid black RGB image. The plain input was generated with `magick -size 64x64 xc:white plain.png` (`convert` on older ImageMagick versions). Using libheif 1.23.6 with x265 and AOM, the PNG inputs were encoded with:

```sh
heif-enc -L -p x265:pools=none -p x265:frame-threads=1 -o primary.heic white.png black.png
heif-enc -L -p x265:pools=none -p x265:frame-threads=1 -o plain.heic plain.png
heif-enc -A -e aom -o white.avif plain.png
```

`indexed.heic` was generated with the libheif 1.23.6 C API and its x265 and AOM encoders. Create solid black and white 64 × 64 RGB8 inputs, then make the following calls in a fresh context:

1. `heif_context_encode_image` with the white input and lossless x265 (`pools=none`, `frame-threads=1`).
2. `heif_context_add_grid_image` with size 128 × 64 and two columns by one row. Add the black and white inputs at `(0, 0)` and `(1, 0)` with `heif_context_add_image_tile` and the same x265 encoder.
3. `heif_context_encode_image` with the black input and the same x265 encoder. Attach a 32-pixel thumbnail of the black input using `heif_context_encode_thumbnail`.
4. `heif_context_encode_image` with the white input and the default AOM encoder. Set the black still as primary using `heif_context_set_primary_image`, then write the file with `heif_context_write_to_file`.

For the `h24` fixtures, create 64 × 64 solid white and black RGB PNGs. On the black PNG put `XML:com.adobe.xmp` containing an RDF description with the attribute `h24` in namespace `http://ns.apple.com/namespace/1.0/`. Its value is base64 of Python `plistlib.dumps({'ti': [{'i': 1, 't': 22/24}, {'i': 0, 't': 6.5/24}]}, fmt=plistlib.FMT_BINARY)`. Encode losslessly with the same x265 options, white then black, and set `pitm` to item 2 without reordering items. Verify `cdsc` points from the XMP item to item 2 with `heif-info -d`; `heif-dec` extracts white then black independently of the plugin.

Generate the alpha PNG inputs with Pillow:

```python
from PIL import Image

for name, premultiplied in (("straight", False), ("premultiplied", True)):
    image = Image.new("RGBA", (65, 64))
    for y in range(64):
        for x in range(65):
            a = 0 if y < 16 else 128 if y < 48 else 255
            rgb = (255, 125, 3) if x < 32 else (7, 189, 222)
            if premultiplied:
                rgb = tuple((c * a + 127) // 255 for c in rgb)
            image.putpixel((x, y), (*rgb, a))
    image.save(f"alpha-{name}.png")
```

```sh
heif-enc -L -p x265:pools=none -p x265:frame-threads=1 -o alpha-straight.heic alpha-straight.png
heif-enc -L -p x265:pools=none -p x265:frame-threads=1 --premultiplied-alpha -o alpha-premultiplied.heic alpha-premultiplied.png
```

`appearance-apr.heic` and `appearance-reordered.heic` derive from `h24-nonfirst.heic` and `h24-reordered.heic`, respectively. Replace the Apple XMP `h24` attribute with the same-length `apr` name and a base64 binary plist with `l: 0` and `d: 1`; pad the new base64 with ASCII spaces to retain the original XMP and box lengths. Public frame `0` remains the black primary. Light should select white public frame `1` only where authored order is unambiguous.

`appearance-h24-ap.heic` keeps the `h24` attribute in `h24-nonfirst.heic` but replaces its value with base64 of `plistlib.dumps({'ap': {'d': 1, 'l': 0}}, fmt=plistlib.FMT_BINARY)`, right-padded with ASCII spaces to the original length. The light and dark mappings are usable, but time mode rejects the missing `ti` timetable.
