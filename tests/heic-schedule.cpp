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

    Hyprheic::SMetadataBlock packet(std::string_view attributes, std::string_view content = {}) {
        const std::string xml = R"(<rdf:Description xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#" xmlns:alt="http://ns.apple.com/namespace/1.0/" )" +
            std::string{attributes} + '>' + std::string{content} + "</rdf:Description>";
        return {.type = "mime", .contentType = "application/rdf+xml", .payload = {xml.begin(), xml.end()}};
    }

    constexpr std::array<std::uint32_t, 2> IDS{17, 42};

    Hyprheic::TH24Result                   read(std::string_view attributes, std::string_view content = {}) {
        const auto block = packet(attributes, content);
        return Hyprheic::readH24Schedule(std::span{&block, 1}, IDS);
    }

    std::string encodedPlist(plist_t root, std::string_view placeholder = {}, std::string_view duplicate = {}) {
        char*                                                  raw    = nullptr;
        std::uint32_t                                          size   = 0;
        const auto                                             status = plist_to_bin(root, &raw, &size);
        const std::unique_ptr<char, decltype(&plist_mem_free)> binary{raw, plist_mem_free};
        require(status == PLIST_ERR_SUCCESS && binary, "could not encode test schedule");
        std::string bytes{binary.get(), size};
        if (!placeholder.empty()) {
            // Rename a short ASCII key after serialization so both entries survive.
            std::string key(1, static_cast<char>(0x50 + placeholder.size()));
            key += placeholder;
            const auto pos = bytes.find(key);
            require(pos != std::string::npos && placeholder.size() == duplicate.size(), "could not insert duplicate plist key");
            bytes.replace(pos + 1, placeholder.size(), duplicate);
        }
        const std::unique_ptr<gchar, decltype(&g_free)> base64{g_base64_encode(reinterpret_cast<const guchar*>(bytes.data()), bytes.size()), g_free};
        return base64.get();
    }

    TPlist schedulePlist(plist_t time, plist_t index) {
        TPlist     root{plist_new_dict(), plist_free};
        const auto table = plist_new_array();
        const auto entry = plist_new_dict();
        plist_dict_set_item(entry, "i", index);
        plist_dict_set_item(entry, "t", time);
        plist_array_append_item(table, entry);
        plist_dict_set_item(root.get(), "ti", table);
        return root;
    }

    std::string encodedSchedule(plist_t time, plist_t index, plist_t annotation = nullptr) {
        const auto root = schedulePlist(time, index);
        if (annotation)
            plist_dict_set_item(root.get(), "annotation", annotation);
        return encodedPlist(root.get());
    }

    std::string encodedSchedule(double time, std::int64_t index, plist_t annotation = nullptr) {
        return encodedSchedule(plist_new_real(time), plist_new_int(index), annotation);
    }

    void largeTimetable() {
        constexpr std::uint32_t ENTRIES = 2048;
        const TPlist            root{plist_new_dict(), plist_free};
        const auto              table = plist_new_array();
        plist_dict_set_item(root.get(), "ti", table);
        plist_t last = nullptr;
        for (auto i = ENTRIES; i > 0; --i) {
            last = plist_new_dict();
            plist_dict_set_item(last, "i", plist_new_uint((i - 1) % IDS.size()));
            plist_dict_set_item(last, "t", plist_new_real(static_cast<double>(i - 1) / 86400.));
            plist_array_append_item(table, last);
        }
        const auto parse = [&] { return read({}, "<alt:h24>" + encodedPlist(root.get()) + "</alt:h24>"); };
        const auto good  = parse();
        if (!good || !*good)
            throw std::runtime_error("could not read valid large timetable");
        const auto& entries = **good;
        require(entries.size() == ENTRIES, "valid large timetable lost entries");
        for (std::uint32_t i = 0; i < ENTRIES; ++i) {
            require(entries[i].time == std::chrono::seconds{i} && entries[i].itemId == IDS[i % IDS.size()], "large timetable did not preserve sorted time and item pairs");
        }

        plist_dict_set_item(last, "t", plist_new_string("invalid"));
        const auto bad = parse();
        require(!bad && bad.error() == "invalid time of day", "invalid final entry did not reject the whole timetable");
    }

    std::string appearance(std::int64_t light, std::int64_t dark, bool inH24 = false) {
        const TPlist root{plist_new_dict(), plist_free};
        const auto   map = inH24 ? plist_new_dict() : root.get();
        plist_dict_set_item(map, "l", plist_new_int(light));
        plist_dict_set_item(map, "d", plist_new_int(dark));
        if (inH24)
            plist_dict_set_item(root.get(), "ap", map);
        return encodedPlist(root.get());
    }

    void appearanceMappings() {
        const auto apr = packet({}, "<alt:apr>" + appearance(0, 1) + "</alt:apr>");
        const auto h24 = packet({}, "<alt:h24>" + appearance(0, 1, true) + "</alt:h24>");
        for (const auto& block : {apr, h24}) {
            require(Hyprheic::readAppearanceItem(std::span{&block, 1}, IDS, false) == 17, "missing light appearance mapping");
            require(Hyprheic::readAppearanceItem(std::span{&block, 1}, IDS, true) == 42, "missing dark appearance mapping");
        }
        require(!Hyprheic::readH24Schedule(std::span{&h24, 1}, IDS), "appearance-only h24 must not become a timetable");
        const auto       conflict = packet({}, "<alt:h24>" + appearance(1, 1, true) + "</alt:h24>");
        const std::array both{apr, conflict};
        require(!Hyprheic::readAppearanceItem(both, IDS, false), "conflicting light still was selected");
        require(Hyprheic::readAppearanceItem(both, IDS, true) == 42, "unambiguous dark still was lost");
        const auto invalid = packet({}, "<alt:apr>" + appearance(-1, 2) + "</alt:apr>");
        const auto broken  = packet(R"(alt:apr="!")");
        for (const auto& block : {invalid, broken, packet({})}) {
            require(!Hyprheic::readAppearanceItem(std::span{&block, 1}, IDS, false), "invalid light still was selected");
            require(!Hyprheic::readAppearanceItem(std::span{&block, 1}, IDS, true), "invalid dark still was selected");
        }
    }

    void duplicateAppearanceKeys() {
        const TPlist root{plist_new_dict(), plist_free};
        const auto   map = plist_new_dict();
        plist_dict_set_item(map, "l", plist_new_int(0));
        plist_dict_set_item(map, "d", plist_new_int(1));
        plist_dict_set_item(map, "x", plist_new_int(1));
        const auto apr = packet({}, "<alt:apr>" + encodedPlist(map, "x", "l") + "</alt:apr>");
        plist_dict_set_item(root.get(), "ap", map);
        const auto h24 = packet({}, "<alt:h24>" + encodedPlist(root.get(), "x", "l") + "</alt:h24>");
        require(!Hyprheic::readAppearanceItem(std::span{&apr, 1}, IDS, false), "duplicate light keys were accepted in apr");
        require(!Hyprheic::readAppearanceItem(std::span{&h24, 1}, IDS, false), "duplicate light keys were accepted in h24.ap");
        for (const auto& block : {apr, h24})
            require(Hyprheic::readAppearanceItem(std::span{&block, 1}, IDS, true) == 42, "unique dark key was ignored alongside duplicate light keys");

        const std::array mixed{apr, packet({}, "<alt:h24>" + appearance(0, 1, true) + "</alt:h24>")};
        require(!Hyprheic::readAppearanceItem(mixed, IDS, false), "another mapping hid duplicate light keys");
    }

    void duplicateAppearanceParents() {
        const auto root   = schedulePlist(plist_new_real(0.5), plist_new_int(1));
        const auto first  = plist_new_dict();
        const auto second = plist_new_dict();
        plist_dict_set_item(first, "l", plist_new_int(0));
        plist_dict_set_item(second, "l", plist_new_int(1));
        plist_dict_set_item(root.get(), "ap", first);
        plist_dict_set_item(root.get(), "xx", second);
        const auto h24 = packet({}, "<alt:h24>" + encodedPlist(root.get(), "xx", "ap") + "</alt:h24>");
        using namespace std::chrono_literals;
        const auto schedule = Hyprheic::readH24Schedule(std::span{&h24, 1}, IDS);
        require(schedule && *schedule && (**schedule).size() == 1 && (**schedule)[0].time == 12h && (**schedule)[0].itemId == 42,
                "duplicate h24.ap keys invalidated a usable timetable");
        require(!Hyprheic::readAppearanceItem(std::span{&h24, 1}, IDS, false), "duplicate h24.ap keys did not trigger fallback");
    }

    void exactAppearanceKeys() {
        const TPlist               map{plist_new_dict(), plist_free};
        constexpr std::string_view LOOKALIKE{"l\0x", 3};
        plist_dict_set_item(map.get(), "key", plist_new_int(1));
        const auto withoutExact = packet({}, "<alt:apr>" + encodedPlist(map.get(), "key", LOOKALIKE) + "</alt:apr>");
        plist_dict_set_item(map.get(), "l", plist_new_int(0));
        const auto withExact = packet({}, "<alt:apr>" + encodedPlist(map.get(), "key", LOOKALIKE) + "</alt:apr>");
        const bool ignored   = !Hyprheic::readAppearanceItem(std::span{&withoutExact, 1}, IDS, false);
        const bool selected  = Hyprheic::readAppearanceItem(std::span{&withExact, 1}, IDS, false) == 17;
        if (!ignored && !selected)
            throw std::runtime_error("NUL-containing key was selected alone and hid an exact light key");
        require(ignored, "NUL-containing key was selected without an exact light key");
        require(selected, "NUL-containing key hid an exact light key");
    }
}

int main() try {
    using namespace std::chrono_literals;
    appearanceMappings();
    duplicateAppearanceKeys();
    duplicateAppearanceParents();
    exactAppearanceKeys();
    largeTimetable();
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

    const auto        repeated = plist_new_array();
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
