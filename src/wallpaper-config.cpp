#include "wallpaper-config.hpp"

#include <glib/gstdio.h>
#include <json-glib/json-glib.h>

#include <array>
#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

[[noreturn]] static void fileError(const char* action, const fs::path& path, int error) {
    throw std::runtime_error(std::string{action} + " " + path.string() + ": " + g_strerror(error));
}

class CSelectionFd {
  public:
    explicit CSelectionFd(int fd) : m_fd(fd) {
        ;
    }

    ~CSelectionFd() {
        if (m_fd >= 0)
            close(m_fd);
    }

    CSelectionFd(const CSelectionFd&)            = delete;
    CSelectionFd& operator=(const CSelectionFd&) = delete;

    int           get() const {
        return m_fd;
    }

    void closeChecked(const fs::path& path) {
        // On Linux close releases the descriptor even if it reports an I/O error.
        if (close(std::exchange(m_fd, -1)) < 0)
            fileError("Close", path, errno);
    }

  private:
    int m_fd;
};

static void requireRegularFile(int fd, const fs::path& path) {
    struct stat info{};
    if (fstat(fd, &info) < 0)
        fileError("Stat", path, errno);
    if (!S_ISREG(info.st_mode))
        throw std::runtime_error("Not a regular file: " + path.string());
}

static bool isUtf8(std::string_view text) {
    // With an explicit length GLib also rejects embedded NUL bytes.
    return text.empty() || g_utf8_validate_len(text.data(), text.size(), nullptr);
}

static std::size_t countMembers(std::string_view text, const fs::path& path) {
    // JSON-GLib exposes C strings, accepts raw control bytes, and collapses duplicate
    // members. Check literals and count separators before the parser can lose information.
    bool        quoted  = false;
    std::size_t members = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char byte = text[i];
        if (byte == '"')
            quoted = !quoted;
        else if (quoted && byte == '\\') {
            if (text.substr(++i).starts_with("u0000"))
                throw std::runtime_error("NUL escape in " + path.string());
        } else if (quoted && static_cast<unsigned char>(byte) < 0x20)
            throw std::runtime_error("Unescaped control character in " + path.string());
        else if (!quoted && byte == ':')
            ++members;
        else if (!quoted && (byte == '-' || (byte >= '0' && byte <= '9'))) {
            // The only numeric values in this schema are frame integers. Check
            // before JSON-GLib reduces them to signed 64-bit values.
            std::int64_t frame      = 0;
            const auto [end, error] = std::from_chars(text.data() + i, text.data() + text.size(), frame);
            if (error != std::errc{} || !std::in_range<std::size_t>(frame) || (end != text.data() + text.size() && (*end == '.' || *end == 'e' || *end == 'E')))
                throw std::runtime_error("Expected a nonnegative frame integer in range in " + path.string());
            i = static_cast<std::size_t>(end - text.data()) - 1;
        }
    }
    return members;
}

static const char* asString(JsonNode* node) {
    return node && JSON_NODE_HOLDS_VALUE(node) && json_node_get_value_type(node) == G_TYPE_STRING ? json_node_get_string(node) : nullptr;
}

static Hyprheic::TWallpaperSelections parseSelections(JsonObject* object, std::size_t members, const fs::path& path) {
    using namespace Hyprheic;
    TWallpaperSelections selections;
    auto                 parsedMembers = static_cast<std::size_t>(json_object_get_size(object));

    JsonObjectIter       iter{};
    const char*          output = nullptr;
    JsonNode*            value  = nullptr;
    json_object_iter_init(&iter, object);
    while (json_object_iter_next(&iter, &output, &value)) {
        const auto invalid = [&](std::string_view reason) {
            return std::runtime_error("Invalid selection for '" + std::string{output} + "' in " + path.string() + ": " + std::string{reason});
        };
        if (!*output || !isUtf8(output))
            throw invalid("expected a nonempty UTF-8 output name");
        SWallpaperSelection setting;
        const char*         wallpaper = asString(value);
        if (JSON_NODE_HOLDS_OBJECT(value)) {
            auto* entry = json_node_get_object(value);
            parsedMembers += json_object_get_size(entry);
            wallpaper         = asString(json_object_get_member(entry, "path"));
            const auto* scale = json_object_get_member(entry, "scale");
            const auto* frame = json_object_get_member(entry, "frame");
            if (json_object_get_size(entry) != 1U + (scale != nullptr) + (frame != nullptr))
                throw invalid("expected only path, scale and frame");
            if (scale) {
                const char* name = asString(json_object_get_member(entry, "scale"));
                if (!name || (std::string_view{name} != "zoom" && std::string_view{name} != "letterbox"))
                    throw invalid("scale must be zoom or letterbox");
                if (std::string_view{name} == "letterbox")
                    setting.scale = EWallpaperScale::LETTERBOX;
            }
            if (frame) {
                auto* node = json_object_get_member(entry, "frame");
                if (!JSON_NODE_HOLDS_VALUE(node) || json_node_get_value_type(node) != G_TYPE_INT64 || !std::in_range<std::size_t>(json_node_get_int(node)))
                    throw invalid("frame must be a nonnegative integer in range");
                setting.frame = static_cast<std::size_t>(json_node_get_int(node));
            }
        }
        if (!wallpaper || wallpaper[0] != '/' || !isUtf8(wallpaper))
            throw invalid("expected an absolute UTF-8 path");
        setting.path = wallpaper;
        selections.emplace(output, std::move(setting));
    }
    if (members != parsedMembers)
        throw std::runtime_error("Invalid or duplicate selection field in " + path.string());
    return selections;
}

using CJsonNode = std::unique_ptr<JsonNode, decltype(&json_node_unref)>;

static std::pair<CJsonNode, Hyprheic::TWallpaperSelections> readSelection(const fs::path& path) {
    const CSelectionFd file{g_open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0)};
    if (file.get() < 0) {
        if (errno == ENOENT) {
            CJsonNode root{json_node_new(JSON_NODE_OBJECT), json_node_unref};
            json_node_take_object(root.get(), json_object_new());
            return {std::move(root), Hyprheic::TWallpaperSelections{}};
        }
        fileError("Open", path, errno);
    }
    requireRegularFile(file.get(), path);

    std::string            contents;
    std::array<char, 4096> buffer{};
    for (;;) {
        const auto count = read(file.get(), buffer.data(), buffer.size());
        if (count < 0 && errno == EINTR)
            continue;
        if (count < 0)
            fileError("Read", path, errno);
        if (count == 0)
            break;
        contents.append(buffer.data(), static_cast<std::size_t>(count));
    }
    if (contents.size() > static_cast<std::size_t>(std::numeric_limits<gssize>::max()))
        throw std::runtime_error("Selection file is too large: " + path.string());
    if (!isUtf8(contents))
        throw std::runtime_error("Expected UTF-8 JSON without NUL bytes in " + path.string());

    const auto                                                   members = countMembers(contents, path);

    const std::unique_ptr<JsonParser, decltype(&g_object_unref)> parser{json_parser_new(), g_object_unref};
    json_parser_set_strict(parser.get(), true);
    GError*                                                error  = nullptr;
    const auto                                             loaded = json_parser_load_from_data(parser.get(), contents.c_str(), static_cast<gssize>(contents.size()), &error);
    const std::unique_ptr<GError, decltype(&g_error_free)> diagnostic{error, g_error_free};
    if (!loaded)
        throw std::runtime_error("Parse " + path.string() + ": " + diagnostic->message);
    CJsonNode root{json_parser_steal_root(parser.get()), json_node_unref};
    if (!root || !JSON_NODE_HOLDS_OBJECT(root.get()))
        throw std::runtime_error("Expected a JSON object in " + path.string());
    auto selections = parseSelections(json_node_get_object(root.get()), members, path);
    return {std::move(root), std::move(selections)};
}

static void replaceSelection(const fs::path& path, std::string_view contents) {
    const auto stage = path.string() + ".tmp";
    // Only the lock holder uses this reserved name. Discard any interrupted write;
    // never follow or truncate an existing entry at the staging path.
    if (g_unlink(stage.c_str()) < 0 && errno != ENOENT)
        fileError("Remove stale staging file", stage, errno);
    CSelectionFd file{g_open(stage.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600)};
    if (file.get() < 0)
        fileError("Create staging file", stage, errno);
    std::unique_ptr<const char, decltype(&g_unlink)> cleanup{stage.c_str(), g_unlink};

    while (!contents.empty()) {
        const auto count = write(file.get(), contents.data(), contents.size());
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            fileError("Write", stage, count < 0 ? errno : EIO);
        contents.remove_prefix(static_cast<std::size_t>(count));
    }
    int synced = -1;
    do {
        synced = fsync(file.get());
    } while (synced < 0 && errno == EINTR);
    if (synced < 0)
        fileError("Sync", stage, errno);
    file.closeChecked(stage);
    if (g_rename(stage.c_str(), path.c_str()) < 0)
        fileError("Replace", path, errno);
    cleanup.release();
}

static fs::path configBase() {
    const auto* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && fs::path{xdg}.is_absolute())
        return xdg;
    const auto* home = std::getenv("HOME");
    if (!home || !*home)
        home = g_get_home_dir();
    if (!home || !fs::path{home}.is_absolute())
        throw std::runtime_error("Cannot determine an absolute home directory");
    return fs::path{home} / ".config";
}

fs::path Hyprheic::selectionConfigPath() {
    return configBase() / "hypr/hyprheic/selection.json";
}

Hyprheic::TWallpaperSelections Hyprheic::readSelections(const fs::path& file) {
    return readSelection(file).second;
}

void Hyprheic::saveSelection(std::string_view output, std::string_view path) {
    if (output.empty() || !isUtf8(output))
        throw std::runtime_error("Expected a nonempty UTF-8 output name without NUL bytes");
    if (!path.starts_with('/') || !isUtf8(path))
        throw std::runtime_error("Expected an absolute UTF-8 wallpaper path without NUL bytes");

    const auto selectionPath = selectionConfigPath();
    const auto directory     = selectionPath.parent_path();
    const auto lockPath      = selectionPath.string() + ".lock";
    if (g_mkdir_with_parents(directory.c_str(), 0700) < 0)
        fileError("Create config directory", directory, errno);
    // Lock a separate inode, which remains stable across atomic renames.
    const CSelectionFd lock{g_open(lockPath.c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600)};
    if (lock.get() < 0)
        fileError("Open lock", lockPath, errno);
    requireRegularFile(lock.get(), lockPath);
    while (flock(lock.get(), LOCK_EX) < 0) {
        if (errno != EINTR)
            fileError("Acquire lock", lockPath, errno);
    }

    const auto [root, selections] = readSelection(selectionPath);
    const auto previous           = selections.find(output);
    const bool letterbox          = previous != selections.end() && previous->second.scale == EWallpaperScale::LETTERBOX;
    const auto frame              = previous != selections.end() && previous->second.path == path ? previous->second.frame : 0;
    auto*      entry              = json_object_new();
    json_object_set_string_member(entry, "path", std::string{path}.c_str());
    json_object_set_string_member(entry, "scale", letterbox ? "letterbox" : "zoom");
    json_object_set_int_member(entry, "frame", static_cast<gint64>(frame));
    json_object_set_object_member(json_node_get_object(root.get()), std::string{output}.c_str(), entry);
    const std::unique_ptr<char, decltype(&g_free)> json{json_to_string(root.get(), false), g_free};
    if (!json)
        throw std::runtime_error("Serialize " + selectionPath.string());
    replaceSelection(selectionPath, json.get());
}
