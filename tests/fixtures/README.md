# Image test fixtures

These synthetic fixtures are part of the project and covered by its root license. They contain no external photographs or personal metadata. An encoder is only needed to regenerate them, not to build or test the project.

- `primary.heic`: a 65 × 64 white primary item with a generated Little CMS sRGB ICC profile and a 37-byte XMP payload (`<x:xmpmeta xmlns:x="adobe:ns:meta/"/>`), plus a 64 × 64 black secondary item.
- `plain.heic`: a 64 × 64 white image with an NCLX profile and no metadata blocks.
- `no-profile.heic`: the same image as `plain.heic`, with the single `colr` box's type changed to `free` without changing its length. It has neither a color profile nor metadata.
- `white.avif`: the same synthetic white input as `plain.heic`, encoded as AV1 with libheif 1.23.6 and the AOM encoder. Used to verify that a valid AVIF is not accepted as HEIC.

The primary input PNG was created with Pillow `Image.new('RGB', (65, 64), 'white')`, `ImageCms.createProfile('sRGB')`, and a PNG iTXt entry named `XML:com.adobe.xmp`. The secondary PNG was generated in Pillow as a 64 × 64 solid black RGB image. The plain input was generated with `magick -size 64x64 xc:white plain.png` (`convert` on older ImageMagick versions). Using libheif 1.23.6 with x265 and AOM, the PNG inputs were encoded with:

```sh
heif-enc -L -p x265:pools=none -p x265:frame-threads=1 -o primary.heic white.png black.png
heif-enc -L -p x265:pools=none -p x265:frame-threads=1 -o plain.heic plain.png
heif-enc -A -e aom -o white.avif plain.png
```
