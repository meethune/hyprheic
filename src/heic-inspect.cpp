#include "heic-decoder.hpp"

#include <csignal>
#include <cstdio>
#include <exception>
#include <format>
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

int main(int argc, char** argv) try {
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
    if (!info.schedule)
        std::cout << "h24 schedule: unusable (" << info.schedule.error() << ")\n";
    else if (*info.schedule) {
        std::cout << "h24 schedule (local time):\n";
        for (const auto& entry : **info.schedule) {
            const std::chrono::hh_mm_ss time{entry.time};
            std::cout << std::format("  {:02}:{:02}", time.hours().count(), time.minutes().count());
            if (time.seconds().count() != 0)
                std::cout << std::format(":{:02}", time.seconds().count());
            std::cout << " -> item " << entry.itemId << '\n';
        }
    }
    if (!std::cout.flush()) {
        std::cerr << "Write HEIC summary: stdout write failed\n";
        return 1;
    }
} catch (const std::exception& error) {
    std::fputs("Inspect HEIC: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputc('\n', stderr);
    return 1;
}
