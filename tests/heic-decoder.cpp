#include "../src/heic-decoder.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <utility>

static void require(bool condition, std::string_view message) {
    if (!condition)
        throw std::runtime_error(std::string{message});
}

static Hyprheic::CDecodedImage decodeFrame(const std::filesystem::path& path, std::size_t frame) {
    auto image = Hyprheic::decodeHeicFrame(path, frame);
    if (!image)
        throw std::runtime_error("Expected pixels for frame " + std::to_string(frame) + ", got: " + image.error());
    return std::move(*image);
}

static void requirePixel(const Hyprheic::CDecodedImage& image, std::size_t x, std::size_t y, const std::array<std::uint8_t, 4>& expected) {
    const auto row = image.row(y);
    require(x < row.size() / 4, "pixel is outside decoded row");
    require(std::ranges::equal(row.subspan(4 * x, 4), expected), "unexpected RGBA8 pixel");
}

static constexpr std::array<std::uint8_t, 4> BLACK{0, 0, 0, 255};
static constexpr std::array<std::uint8_t, 4> WHITE{255, 255, 255, 255};

static void                                  testWallpaperAlpha(const std::filesystem::path& path, bool premultiplied) {
    constexpr std::array<std::uint8_t, 4> OPAQUE_LEFT{255, 125, 3, 255}, OPAQUE_RIGHT{7, 189, 222, 255};
    constexpr std::array<std::uint8_t, 4> BLENDED_LEFT{128, 63, 2, 255}, BLENDED_RIGHT{4, 95, 111, 255};

    const auto                            wallpaper = Hyprheic::decodeHeicWallpaper(path, 0);
    if (!wallpaper)
        throw std::runtime_error("Expected packed wallpaper pixels, got: " + wallpaper.error());
    require(wallpaper->width == 65 && wallpaper->height == 64 && wallpaper->stride == 65 * 4, "expected packed wallpaper geometry");
    require(wallpaper->rgba.size() == static_cast<std::size_t>(wallpaper->stride) * wallpaper->height, "wallpaper data includes row padding or is incomplete");
    for (std::size_t y = 0; y < wallpaper->height; ++y) {
        for (std::size_t x = 0; x < wallpaper->width; ++x) {
            const auto& expected = y < 16 ? BLACK : y < 48 ? (x < 32 ? BLENDED_LEFT : BLENDED_RIGHT) : (x < 32 ? OPAQUE_LEFT : OPAQUE_RIGHT);
            const auto  offset   = (y * wallpaper->stride) + (x * 4);
            require(std::ranges::equal(std::span{wallpaper->rgba}.subspan(offset, 4), expected), "wallpaper must composite alpha over black exactly once");
        }
    }

    const auto image = decodeFrame(path, 0);
    require(image.info().sourceHasAlpha && image.isPremultipliedAlpha() == premultiplied, "expected decoded alpha representation");
    const auto& rgb = premultiplied ? BLENDED_LEFT : OPAQUE_LEFT;
    requirePixel(image, 0, 32, {rgb[0], rgb[1], rgb[2], 128});
}

int main(int argc, char** argv) {
    try {
        require(argc == 3, "expected test mode and path");
        const std::string_view mode = argv[1];
        if (mode == "wallpaper-pixel-budget") {
            constexpr std::uint64_t GRID_PIXELS = std::uint64_t{128} * 64;
            const auto              oversized   = Hyprheic::decodeHeicWallpaper(argv[2], 2, GRID_PIXELS - 1);
            require(!oversized, "selected grid exceeding the wallpaper pixel budget must be rejected");
            require(oversized.error().contains("frame 2: selected dimensions exceed wallpaper pixel budget"), "the selected grid must fail the pre-decode check");

            const auto boundary = Hyprheic::decodeHeicWallpaper(argv[2], 2, GRID_PIXELS);
            if (!boundary)
                throw std::runtime_error("Expected grid at the wallpaper pixel budget, got: " + boundary.error());
            require(boundary->width == 128 && boundary->height == 64 && boundary->rgba.size() == GRID_PIXELS * 4, "expected the entire grid at the budget");
            require(decodeFrame(argv[2], 2).width() == 128, "a wallpaper decode limit must not affect regular decoding");
            return 0;
        }
        if (mode == "wallpaper-context-pixel-budget") {
            // The cropped 65x64 result fits, but libheif needs a larger coded image to produce it.
            const auto oversized = Hyprheic::decodeHeicWallpaper(argv[2], 0, std::uint64_t{65} * 64);
            require(!oversized, "libheif must reject a coded image exceeding the context budget");
            require(oversized.error().starts_with("Decode primary HEIC image: ") && oversized.error().contains("Security limit exceeded"),
                    "expected libheif, not our selected or decoded dimension checks, to reject the coded image");
            require(Hyprheic::decodeHeicWallpaper(argv[2], 0).has_value(), "cropped image must decode when its coded image fits the context budget");
            return 0;
        }
        if (mode == "wallpaper-straight-alpha" || mode == "wallpaper-premultiplied-alpha") {
            testWallpaperAlpha(argv[2], mode == "wallpaper-premultiplied-alpha");
            return 0;
        }
        if (mode == "frame-secondary") {
            const auto image = decodeFrame(argv[2], 1);
            require(image.width() == 64 && image.height() == 64, "expected secondary image geometry");
            requirePixel(image, 0, 0, BLACK);
            require(image.info().primaryId == 1 && image.info().selectedId == 3, "expected distinct primary and selected IDs");
            require(image.info().imageCount == 2 && image.info().iccProfile.empty() && image.info().metadata.empty(), "expected secondary image source info");
            return 0;
        }
        if (mode == "appearance" || mode == "appearance-ambiguous" || mode == "appearance-h24-ap") {
            const auto light = Hyprheic::decodeHeicWallpaperForAppearance(argv[2], false);
            const auto dark  = Hyprheic::decodeHeicWallpaperForAppearance(argv[2], true);
            if (!light || !dark || light->rgba.empty() || dark->rgba.empty())
                throw std::runtime_error("appearance did not decode a still");
            if (mode == "appearance-ambiguous")
                require(light->publicFrame == 0 && light->rgba.front() == 0, "ambiguous appearance should fall back to public frame zero");
            else
                require(light->publicFrame == 1 && light->rgba.front() == 255, "authored light index zero did not resolve to public frame one");
            require(dark->publicFrame == 0 && dark->rgba.front() == 0, "dark should select the black primary");
            if (mode == "appearance-h24-ap") {
                require(light->selectedId == 1 && dark->selectedId == 2, "appearance did not preserve the selected HEIC item IDs");
                const auto timed = Hyprheic::decodeHeicWallpaperAtTime(argv[2], std::chrono::seconds::zero());
                require(!timed && timed.error() == "Read h24 schedule: invalid timetable size", "appearance metadata must not become a timetable");
            }
            return 0;
        }
        if (mode == "h24-frame-order") {
            const auto primary = decodeFrame(argv[2], 0);
            require(primary.info().primaryId == 2 && primary.info().selectedId == 2, "frame zero must still select the primary regardless of its schedule");
            requirePixel(primary, 0, 0, BLACK);
            const auto first = decodeFrame(argv[2], 1);
            require(first.info().selectedId == 1, "frame one must still select the remaining item regardless of its schedule");
            requirePixel(first, 0, 0, WHITE);
            return 0;
        }
        if (mode == "frame-order") {
            const auto primary = decodeFrame(argv[2], 0);
            require(primary.info().primaryId == 5 && primary.info().selectedId == 5, "frame zero must select the primary, not the lowest ID");
            requirePixel(primary, 0, 0, BLACK);
            const auto first = decodeFrame(argv[2], 1);
            require(first.info().primaryId == 5 && first.info().selectedId == 1, "frame one must select the lowest remaining ID");
            requirePixel(first, 0, 0, WHITE);
            return 0;
        }
        if (mode == "frame-tiled") {
            const auto grid = decodeFrame(argv[2], 2);
            require(grid.info().primaryId == 5 && grid.info().selectedId == 2 && grid.info().imageCount == 4, "expected the second non-primary top-level image");
            require(grid.width() == 128 && grid.height() == 64, "expected full grid geometry");
            for (std::size_t y = 0; y < grid.height(); ++y) {
                for (std::size_t x = 0; x < grid.width(); ++x)
                    requirePixel(grid, x, y, x < 64 ? BLACK : WHITE);
            }
            const auto outOfRange = Hyprheic::decodeHeicFrame(argv[2], 4);
            require(!outOfRange && outOfRange.error().contains("out of range"), "tiles and thumbnail must not be independently indexed");
            return 0;
        }
        if (mode == "frame-unsupported") {
            const auto result = Hyprheic::decodeHeicFrame(argv[2], 3);
            require(!result && result.error().contains("frame 3") && result.error().contains("not HEVC-coded"), "selected AV1 item must fail instead of falling back");
            return 0;
        }
        if (mode == "frame-invalid") {
            for (const auto frame : {std::size_t{2}, std::numeric_limits<std::size_t>::max()}) {
                const auto result = Hyprheic::decodeHeicFrame(argv[2], frame);
                require(!result && result.error().contains("frame " + std::to_string(frame)) && result.error().contains("out of range"),
                        "expected an out-of-range diagnostic for the requested frame");
            }
            return 0;
        }
        auto decoded = Hyprheic::decodeHeic(argv[2]);
        if (mode == "invalid") {
            require(!decoded && decoded.error().starts_with("Read HEIC"), "expected a read diagnostic");
            return 0;
        }
        if (!decoded)
            throw std::runtime_error("Expected decoded pixels, got: " + decoded.error());

        // The context and handle have gone out of scope in decodeHeic. Exercise the
        // result after moving it as the caller would when handing it off for use.
        auto              image         = std::move(*decoded);
        const auto&       info          = image.info();
        const std::size_t expectedWidth = mode == "primary" ? 65U : 64U;
        require(image.width() == expectedWidth && image.height() == 64, "unexpected decoded geometry");
        require(image.stride() >= expectedWidth * 4, "invalid stride");
        require(image.row(image.height()).empty() && decoded->row(0).empty(), "out-of-bounds or moved-from row");
        for (std::size_t y = 0; y < image.height(); ++y) {
            const auto row = image.row(y);
            require(row.size() == expectedWidth * 4, "short or padded row");
            require(std::ranges::all_of(row, [](auto value) { return value == 255; }), "expected opaque white RGBA8 pixels");
        }
        require(info.primaryId == 1 && info.selectedId == info.primaryId && info.sourceBitDepth == 8 && !info.sourceHasAlpha, "unexpected primary source info");
        if (mode == "primary") {
            require(info.imageCount == 2, "expected two top-level images");
            constexpr std::array<std::uint8_t, 4> SIGNATURE{'a', 'c', 's', 'p'};
            require(info.iccProfile.size() == 588 && std::ranges::equal(SIGNATURE, std::span{info.iccProfile}.subspan(36, 4)), "missing ICC data");
            require(info.metadata.size() == 1, "expected one primary metadata block");
            const auto& block = info.metadata.front();
            require(block.id == 2 && block.type == "mime" && block.contentType == "application/rdf+xml", "unexpected XMP identifiers");
            require(std::ranges::equal(block.payload, std::string_view{R"(<x:xmpmeta xmlns:x="adobe:ns:meta/"/>)"}), "incorrect XMP bytes");
        } else {
            require(info.imageCount == 1 && info.metadata.empty() && info.iccProfile.empty(), "unexpected optional metadata");
            if (mode == "nclx") {
                if (!info.nclxProfile)
                    throw std::runtime_error("missing NCLX profile");
                const auto& profile = *info.nclxProfile;
                require(profile.primaries == 1 && profile.transfer == 13 && profile.matrix == 6 && profile.fullRange, "unexpected NCLX values");
            } else {
                require(mode == "no-profile" && !info.nclxProfile, "expected no color profile");
            }
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
