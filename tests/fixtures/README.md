# Image test fixtures

These synthetic fixtures are part of the project and covered by its root license. They contain no external photographs or personal metadata. An encoder is only needed to regenerate them, not to build or test the project.

- `primary.heic`: a 65 × 64 white primary item with a generated Little CMS sRGB ICC profile and a 37-byte XMP payload (`<x:xmpmeta xmlns:x="adobe:ns:meta/"/>`), plus a 64 × 64 black secondary item.
- `plain.heic`: a 64 × 64 white image with an NCLX profile and no metadata blocks.
- `no-profile.heic`: the same image as `plain.heic`, with the single `colr` box's type changed to `free` without changing its length. It has neither a color profile nor metadata.
- `white.avif`: the same synthetic white input as `plain.heic`, encoded as AV1 with libheif 1.23.6 and the AOM encoder. Used to verify that a valid AVIF is not accepted as HEIC.
- `indexed.heic`: four top-level stills with frame order 5, 1, 2, 7. The 64 × 64 black HEVC primary (5) has a 32 × 32 thumbnail (6). The two other HEVC stills are a 64 × 64 white item (1) and a 128 × 64 grid (2) with a black left tile (3) and a white right tile (4). The final white item (7) uses AV1 to test unsupported frame selection without preventing the other frames from decoding.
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
