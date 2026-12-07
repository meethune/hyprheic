#include "../src/heic-decoder.hpp"
#include "../src/heic-schedule.hpp"

#include <glib.h>
#include <plist/plist.h>

#include <array>
#include <cstdio>
#include <exception>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <type_traits>

namespace {
    void require(bool condition, std::string_view message) {
        if (!condition)
            throw std::runtime_error(std::string{message});
    }

    using TPlist = std::unique_ptr<std::remove_pointer_t<plist_t>, decltype(&plist_free)>;

    Hyprheic::TH24Result read(std::string_view attributes, std::string_view content = {}) {
        const std::string xml = R"(<rdf:Description xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#" xmlns:alt="http://ns.apple.com/namespace/1.0/" )" +
            std::string{attributes} + '>' + std::string{content} + "</rdf:Description>";
        const Hyprheic::SMetadataBlock         block{.type = "mime", .contentType = "application/rdf+xml", .payload = {xml.begin(), xml.end()}};
        constexpr std::array<std::uint32_t, 2> IDS{17, 42};
        return Hyprheic::readH24Schedule(std::span{&block, 1}, IDS);
    }

    std::string encodedPlist(plist_t root) {
        char*                                                  raw    = nullptr;
        std::uint32_t                                          size   = 0;
        const auto                                             status = plist_to_bin(root, &raw, &size);
        const std::unique_ptr<char, decltype(&plist_mem_free)> binary{raw, plist_mem_free};
        require(status == PLIST_ERR_SUCCESS && binary, "could not encode test schedule");
        const std::unique_ptr<gchar, decltype(&g_free)> base64{g_base64_encode(reinterpret_cast<const guchar*>(binary.get()), size), g_free};
        return base64.get();
    }

    std::string encodedSchedule(plist_t time, plist_t index, plist_t annotation = nullptr) {
        const TPlist root{plist_new_dict(), plist_free};
        const auto   table = plist_new_array();
        const auto   entry = plist_new_dict();
        plist_dict_set_item(entry, "i", index);
        plist_dict_set_item(entry, "t", time);
        plist_array_append_item(table, entry);
        plist_dict_set_item(root.get(), "ti", table);
        if (annotation)
            plist_dict_set_item(root.get(), "annotation", annotation);
        return encodedPlist(root.get());
    }

    std::string encodedSchedule(double time, std::int64_t index, plist_t annotation = nullptr) {
        return encodedSchedule(plist_new_real(time), plist_new_int(index), annotation);
    }
}

int main() try {
    using namespace std::chrono_literals;
    const auto ignored = read(R"(alt:solar="ignored" alt:apr="ignored" h24="not the Apple namespace")");
    require(ignored && !*ignored, "unsupported tag was not ignored");
    require(!read(R"(alt:h24="YnBsaXN0MDA=")"), "truncated plist was accepted");
    const auto good = read({}, "<alt:h24>" + encodedSchedule(6.5 / 24, 1) + "</alt:h24>");
    require(good && *good && (**good).size() == 1 && (**good)[0].time == 6h + 30min && (**good)[0].itemId == 42, "valid h24 element did not resolve correctly");
    const auto wideInteger = read({}, "<alt:h24>" + encodedSchedule(plist_new_uint(std::numeric_limits<std::uint64_t>::max()), plist_new_int(0)) + "</alt:h24>");
    require(!wideInteger && wideInteger.error().contains("integer width"), "h24 accepted a 16-byte plist integer encoding");
    for (const auto time : {-0.25, 1.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        const auto result = read("alt:h24=\"" + encodedSchedule(time, 0) + '"');
        require(!result && result.error().contains("invalid time"), "invalid time was not rejected");
    }
    for (const auto index : {-1, 2}) {
        const auto result = read("alt:h24=\"" + encodedSchedule(0.0, index) + '"');
        require(!result && result.error().contains("index out of range"), "invalid still index was not rejected");
    }
    auto nested = plist_new_int(0);
    for (int i = 0; i < 33; ++i) {
        const auto parent = plist_new_array();
        plist_array_append_item(parent, nested);
        nested = parent;
    }
    const auto deep = read("alt:h24=\"" + encodedSchedule(0.0, 0, nested) + '"');
    require(!deep && deep.error().contains("nesting limit"), "expected the h24 preflight to reject excessive nesting");

    const auto wide = plist_new_array();
    for (int i = 0; i < 33'000; ++i)
        plist_array_append_item(wide, plist_new_int(0));
    const auto many = read("alt:h24=\"" + encodedSchedule(0.0, 0, wide) + '"');
    require(!many && many.error().contains("expanded object limit"), "expected the h24 preflight to count repeated references");

    const auto repeated = plist_new_array();
    const std::string label(1024, 'A');
    for (int i = 0; i < 2100; ++i)
        plist_array_append_item(repeated, plist_new_string(label.c_str()));
    const auto large = read("alt:h24=\"" + encodedSchedule(0.0, 0, repeated) + '"');
    require(!large && large.error().contains("expanded byte limit"), "expected the h24 preflight to count repeated payload bytes");
    return 0;
} catch (const std::exception& error) {
    std::puts(error.what());
    return 1;
}
