#include "../src/heic-decoder.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <utility>

static void require(bool condition, std::string_view message) {
    if (!condition)
        throw std::runtime_error(std::string{message});
}

int main(int argc, char** argv) {
    try {
        require(argc == 3, "expected test mode and path");
        const std::string_view mode    = argv[1];
        auto                   decoded = Hyprheic::decodeHeic(argv[2]);
        if (mode == "invalid") {
            require(!decoded && decoded.error().starts_with("Read HEIC"), "expected a read diagnostic");
            return 0;
        }
        if (!decoded)
            throw std::runtime_error("Expected decoded pixels, got: " + decoded.error());

        // The context and handle have gone out of scope in decodeHeic. Exercise the
        // result after moving it as the caller would when handing it off for use.
        auto        image         = std::move(*decoded);
        const auto& info          = image.info();
        const auto  expectedWidth = mode == "primary" ? 65U : 64U;
        require(image.width() == expectedWidth && image.height() == 64, "unexpected decoded geometry");
        require(image.stride() >= expectedWidth * 4, "invalid stride");
        require(image.row(image.height()).empty() && decoded->row(0).empty(), "out-of-bounds or moved-from row");
        for (std::size_t y = 0; y < image.height(); ++y) {
            const auto row = image.row(y);
            require(row.size() == expectedWidth * 4, "short or padded row");
            require(std::ranges::all_of(row, [](auto value) { return value == 255; }), "expected opaque white RGBA8 pixels");
        }
        require(info.primaryId == 1 && info.sourceBitDepth == 8 && !info.sourceHasAlpha, "unexpected source info");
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
                require(info.nclxProfile.has_value(), "missing NCLX profile");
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
