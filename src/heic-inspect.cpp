#include "heic-decoder.hpp"

#include <csignal>
#include <iostream>
#include <string_view>

namespace {
    void printEscaped(std::ostream& stream, std::string_view text) {
        constexpr std::string_view HEX = "0123456789abcdef";
        for (auto character : text) {
            const auto byte = static_cast<unsigned int>(static_cast<unsigned char>(character));
            if (byte == '\\')
                stream << "\\\\";
            else if (byte < 0x20U || byte >= 0x7fU)
                stream << "\\x" << HEX[byte >> 4U] << HEX[byte & 0xfU];
            else
                stream << character;
        }
    }
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: heic-inspect <file.heic>\n";
        return 2;
    }
    const auto image = Hyprheic::decodeHeic(argv[1]);
    if (!image) {
        printEscaped(std::cerr, image.error());
        std::cerr << '\n';
        return 1;
    }

    // Let a closed pipe reach the stdout write diagnostic instead of terminating the CLI.
    std::signal(SIGPIPE, SIG_IGN);

    const auto& info = image->info();
    std::cout << "Primary item: " << info.primaryId << "\nTop-level images: " << info.imageCount << "\nDimensions: " << image->width() << " x " << image->height()
              << "\nPixel format: RGBA8\nRow stride: " << image->stride() << " bytes\nSource bit depth: ";
    if (info.sourceBitDepth)
        std::cout << *info.sourceBitDepth;
    else
        std::cout << "unknown";
    std::cout << "\nSource alpha: " << (info.sourceHasAlpha ? "yes" : "no") << '\n';
    if (!info.iccProfile.empty())
        std::cout << "ICC profile: " << info.iccProfile.size() << " bytes\n";
    if (const auto& nclx = info.nclxProfile)
        std::cout << "NCLX profile: primaries " << nclx->primaries << ", transfer " << nclx->transfer << ", matrix " << nclx->matrix << ", "
                  << (nclx->fullRange ? "full" : "limited") << " range\n";
    if (info.iccProfile.empty() && !info.nclxProfile)
        std::cout << "Color profile: none\n";
    std::cout << "Metadata blocks: " << info.metadata.size() << '\n';
    for (const auto& block : info.metadata) {
        std::cout << "  " << block.id << ": ";
        printEscaped(std::cout, block.type);
        if (!block.contentType.empty()) {
            std::cout << " (";
            printEscaped(std::cout, block.contentType);
            std::cout << ')';
        }
        std::cout << " - " << block.payload.size() << " bytes\n";
    }
    if (!std::cout.flush()) {
        std::cerr << "Write HEIC summary: stdout write failed\n";
        return 1;
    }
}
