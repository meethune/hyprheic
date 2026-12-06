#include "wallpaper-select.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <gio/gio.h>
#include <json-glib/json-glib.h>
#include <stdexcept>
#include <string_view>
#include <thread>

std::optional<std::string> Hyprheic::chooseHeic() {
    constexpr auto PORTAL  = "org.freedesktop.portal.Desktop";
    constexpr auto DESKTOP = "/org/freedesktop/portal/desktop";
    constexpr auto REQUEST = "org.freedesktop.portal.Request";

    g_autoptr(GError) error        = nullptr;
    g_autoptr(GDBusConnection) bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &error);
    if (!bus)
        throw std::runtime_error(std::string("Could not connect to the session bus: ") + error->message);
    g_dbus_connection_set_exit_on_close(bus, FALSE);

    struct SPortalOwner {
        std::string name;
        bool        vanished = false;
    } owner;
    struct SNameWatch {
        guint id;
        ~SNameWatch() {
            g_bus_unwatch_name(id);
        }
    } watch{g_bus_watch_name_on_connection(
        bus, PORTAL, G_BUS_NAME_WATCHER_FLAGS_AUTO_START, [](GDBusConnection*, const char*, const char* name, gpointer data) { static_cast<SPortalOwner*>(data)->name = name; },
        [](GDBusConnection*, const char*, gpointer data) { static_cast<SPortalOwner*>(data)->vanished = true; }, &owner, nullptr)};

    auto* context = g_main_context_get_thread_default();
    while (owner.name.empty() && !owner.vanished && !g_dbus_connection_is_closed(bus))
        g_main_context_iteration(context, TRUE);
    if (owner.name.empty() || owner.vanished)
        throw std::runtime_error("The desktop file chooser portal is not available on the session bus.");

    g_autofree char* uuid  = g_uuid_string_random();
    auto             token = std::string("hyprheic_") + uuid;
    std::ranges::replace(token, '-', '_');

    g_autoptr(GVariant) response = nullptr;
    struct SResponse {
        std::string path;
        GVariant*&  value;
    } request{{}, response};

    // Queue responses before OpenFile, then dispatch only after we know the
    // returned handle. This also works with older portals that ignore the token.
    struct SSubscription {
        GDBusConnection* connection;
        guint            id;
        ~SSubscription() {
            g_dbus_connection_signal_unsubscribe(connection, id);
        }
    } subscription{bus,
                   g_dbus_connection_signal_subscribe(
                       bus, owner.name.c_str(), REQUEST, "Response", nullptr, nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
                       [](GDBusConnection*, const char*, const char* path, const char*, const char*, GVariant* parameters, gpointer data) {
                           auto& state = *static_cast<SResponse*>(data);
                           if (!state.value && state.path == path)
                               state.value = g_variant_ref(parameters);
                       },
                       &request, nullptr)};

    GVariantBuilder patterns;
    g_variant_builder_init(&patterns, G_VARIANT_TYPE("a(us)"));
    g_variant_builder_add(&patterns, "(us)", 0u, "*.[hH][eE][iI][cC]");
    g_variant_builder_add(&patterns, "(us)", 1u, "image/heic");
    GVariantBuilder filters;
    g_variant_builder_init(&filters, G_VARIANT_TYPE("a(sa(us))"));
    g_variant_builder_add(&filters, "(sa(us))", "HEIC images", &patterns);

    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&options, "{sv}", "handle_token", g_variant_new_string(token.c_str()));
    g_variant_builder_add(&options, "{sv}", "multiple", g_variant_new_boolean(FALSE));
    g_variant_builder_add(&options, "{sv}", "filters", g_variant_builder_end(&filters));

    g_autoptr(GVariant) opened =
        g_dbus_connection_call_sync(bus, owner.name.c_str(), DESKTOP, "org.freedesktop.portal.FileChooser", "OpenFile",
                                    g_variant_new("(ssa{sv})", "", "Select a HEIC wallpaper", &options), G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE, -1, nullptr, &error);
    if (!opened)
        throw std::runtime_error(std::string("Could not open the desktop file chooser: ") + error->message);

    const char* handle = nullptr;
    g_variant_get(opened, "(&o)", &handle);
    request.path = handle;

    while (!response && !owner.vanished && !g_dbus_connection_is_closed(bus))
        g_main_context_iteration(context, TRUE);
    if (!response)
        throw std::runtime_error("The session bus or desktop file chooser portal disconnected while choosing a file.");
    return parseChooserResponse(response);
}

std::optional<std::string> Hyprheic::parseChooserResponse(GVariant* response) {
    if (!response || !g_variant_is_of_type(response, G_VARIANT_TYPE("(ua{sv})")))
        throw std::runtime_error("The file chooser returned a malformed response.");

    guint32 code                = 0;
    g_autoptr(GVariant) results = nullptr;
    g_variant_get(response, "(u@a{sv})", &code, &results);
    if (code == 1)
        return std::nullopt;
    if (code != 0)
        throw std::runtime_error("File chooser failed (response " + std::to_string(code) + ").");

    g_autoptr(GVariant) uris = g_variant_lookup_value(results, "uris", G_VARIANT_TYPE_STRING_ARRAY);
    if (!uris || g_variant_n_children(uris) != 1)
        throw std::runtime_error("Expected exactly one file from the chooser.");

    const char* uri = nullptr;
    g_variant_get_child(uris, 0, "&s", &uri);
    if (std::string_view(uri).find_first_of("?#") != std::string_view::npos)
        throw std::runtime_error("The chooser did not return a local file URI.");

    g_autofree char* host = nullptr;
    g_autofree char* path = g_filename_from_uri(uri, &host, nullptr);
    if (!path || !g_path_is_absolute(path) || (host && *host && g_ascii_strcasecmp(host, "localhost") != 0))
        throw std::runtime_error("The chooser did not return a local file URI.");
    return std::string(path);
}

std::string Hyprheic::parseFocusedOutput(std::string_view json) {
    constexpr auto MALFORMED     = "Hyprland returned a malformed monitor list.";
    g_autoptr(JsonParser) parser = json_parser_new();
    if (json.empty() || !json_parser_load_from_data(parser, json.data(), json.size(), nullptr))
        throw std::runtime_error(MALFORMED);

    auto* root = json_parser_get_root(parser);
    if (!root || !JSON_NODE_HOLDS_ARRAY(root))
        throw std::runtime_error(MALFORMED);
    auto*       monitors = json_node_get_array(root);
    std::string output;
    for (guint i = 0; i < json_array_get_length(monitors); ++i) {
        auto* entry = json_array_get_element(monitors, i);
        if (!JSON_NODE_HOLDS_OBJECT(entry))
            throw std::runtime_error(MALFORMED);
        auto* monitor = json_node_get_object(entry);
        auto* focused = json_object_get_member(monitor, "focused");
        if (!focused || json_node_get_value_type(focused) != G_TYPE_BOOLEAN)
            throw std::runtime_error(MALFORMED);
        if (!json_node_get_boolean(focused))
            continue;
        if (!output.empty())
            throw std::runtime_error("More than one focused output was reported by Hyprland.");
        auto*       name     = json_object_get_member(monitor, "name");
        const auto* nameText = name && json_node_get_value_type(name) == G_TYPE_STRING ? json_node_get_string(name) : nullptr;
        if (!nameText || !*nameText)
            throw std::runtime_error("The focused output has no name.");
        output = nameText;
    }
    if (output.empty())
        throw std::runtime_error("No focused output was reported by Hyprland.");
    return output;
}

static std::string bytesToString(GBytes* bytes) {
    gsize       size = 0;
    const auto* data = static_cast<const char*>(g_bytes_get_data(bytes, &size));
    return size ? std::string(data, size) : std::string{};
}

static bool communicateUntil(GSubprocess* child, Hyprheic::TCommandDeadline deadline, GBytes** out, GBytes** diagnostic, GError** error) {
    g_autoptr(GMainContext) context      = g_main_context_new();
    g_autoptr(GMainContextPusher) pusher = g_main_context_pusher_new(context);
    g_autoptr(GCancellable) cancellation = g_cancellable_new();
    g_autoptr(GSource) timer             = g_timeout_source_new(0);
    g_source_set_callback(
        timer,
        [](gpointer data) -> gboolean {
            g_cancellable_cancel(G_CANCELLABLE(data));
            return G_SOURCE_REMOVE;
        },
        cancellation, nullptr);
    const auto remaining = std::max(std::chrono::microseconds::zero(), std::chrono::ceil<std::chrono::microseconds>(deadline - std::chrono::steady_clock::now()));
    g_source_set_ready_time(timer, g_get_monotonic_time() + remaining.count());
    g_source_attach(timer, context);

    g_autoptr(GAsyncResult) result = nullptr;
    g_subprocess_communicate_async(
        child, nullptr, cancellation, [](GObject*, GAsyncResult* reply, gpointer data) { *static_cast<GAsyncResult**>(data) = G_ASYNC_RESULT(g_object_ref(reply)); }, &result);
    while (!result)
        g_main_context_iteration(context, TRUE);
    g_source_destroy(timer);
    // Cancel pipe I/O as well as stopping the child so a pipe held open by
    // another process cannot keep the selector waiting after the deadline.
    if (g_cancellable_is_cancelled(cancellation))
        g_subprocess_force_exit(child);
    return g_subprocess_communicate_finish(child, result, out, diagnostic, error);
}

Hyprheic::TCommandResult Hyprheic::runCommand(const std::vector<std::string>& args, std::optional<TCommandDeadline> deadline) {
    if (args.empty() || args.front().empty())
        return std::unexpected("No executable specified.");
    if (deadline && std::chrono::steady_clock::now() >= *deadline)
        return std::unexpected("The command deadline expired.");
    std::vector<const char*> argv;
    argv.reserve(args.size() + 1);
    for (const auto& arg : args)
        argv.push_back(arg.c_str());
    argv.push_back(nullptr);

    g_autoptr(GError) error      = nullptr;
    const auto flags             = static_cast<GSubprocessFlags>(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_PIPE);
    g_autoptr(GSubprocess) child = g_subprocess_newv(argv.data(), flags, &error);
    if (!child)
        return std::unexpected(error->message);

    g_autoptr(GBytes) out        = nullptr;
    g_autoptr(GBytes) diagnostic = nullptr;
    const bool communicated =
        deadline ? communicateUntil(child, *deadline, &out, &diagnostic, &error) : g_subprocess_communicate(child, nullptr, nullptr, &out, &diagnostic, &error);
    if (!communicated)
        return std::unexpected(error->message);
    if (g_subprocess_get_successful(child))
        return bytesToString(out);
    if (g_bytes_get_size(diagnostic))
        return std::unexpected(bytesToString(diagnostic));
    if (g_bytes_get_size(out))
        return std::unexpected(bytesToString(out));
    if (g_subprocess_get_if_signaled(child))
        return std::unexpected("Process terminated by signal " + std::to_string(g_subprocess_get_term_sig(child)) + '.');
    return std::unexpected("Process exited with status " + std::to_string(g_subprocess_get_exit_status(child)) + '.');
}

static std::string siblingInspector() {
    std::error_code error;
    const auto      self = std::filesystem::read_symlink("/proc/self/exe", error);
    if (error || !self.is_absolute())
        throw std::runtime_error("Could not locate the bundled heic-inspect via /proc/self/exe" + (error ? ": " + error.message() : std::string(".")));
    return (self.parent_path() / "heic-inspect").string();
}

static std::string_view hyprctlReply(std::string_view reply) {
    // hyprctl prints the socket response with one additional newline. A path
    // in the response may itself end in whitespace, including a newline.
    if (reply.ends_with('\n'))
        reply.remove_suffix(1);
    return reply;
}

static bool validRequestToken(std::string_view token) {
    constexpr std::size_t GENERATION_LENGTH = 32;
    if (token.size() <= GENERATION_LENGTH + 1 || token[GENERATION_LENGTH] != ':' ||
        token.substr(0, GENERATION_LENGTH).find_first_not_of("0123456789abcdef") != std::string_view::npos)
        return false;

    const auto seq = token.substr(GENERATION_LENGTH + 1);
    if (seq.front() == '0')
        return false;
    std::uint64_t number  = 0;
    const auto [end, err] = std::from_chars(seq.data(), seq.data() + seq.size(), number);
    return err == std::errc{} && end == seq.data() + seq.size() && number != 0;
}

static bool validReloadOutput(std::string_view output) {
    return !output.empty() && output.find_first_of("/ \t\r\n\v\f") == std::string_view::npos && !output.contains('\0');
}

static std::string requestApplication(const Hyprheic::TRunCommand& run, const std::string& instance, const std::string& output, std::string_view path) {
    using namespace std::chrono_literals;
    constexpr auto QUEUED            = std::string_view("queued ");
    constexpr auto APPLIED           = std::string_view("applied\n");
    constexpr auto FAILED            = std::string_view("failed ");
    constexpr auto PLUGIN_NOT_LOADED = "Application unavailable: the Hyprheic plugin is not loaded.";

    if (!validReloadOutput(output))
        return "Application failed: the output name cannot be sent to Hyprheic.";

    const auto deadline = std::chrono::steady_clock::now() + 2s;
    // hyprctl joins argv with spaces and discards every standalone "--". Keep the
    // verb and output together so even an output named "--" survives intact.
    const auto queued = run({"hyprctl", "-i", instance, "hyprheic", "reload " + output}, deadline);
    if (std::chrono::steady_clock::now() >= deadline)
        return "Application unavailable: the reload request was not acknowledged before the wait expired.";
    if (!queued)
        return "Application unavailable: " + std::string(hyprctlReply(queued.error()));

    constexpr auto INVALID_ACK = "Application unavailable: unexpected reload acknowledgment.";
    if (!queued->ends_with('\n'))
        return INVALID_ACK;
    const auto ack = hyprctlReply(*queued);
    if (ack == "unknown request")
        return PLUGIN_NOT_LOADED;
    if (ack.starts_with(FAILED) && ack.size() > FAILED.size())
        return "Application failed: " + std::string(ack.substr(FAILED.size()));
    if (!ack.starts_with(QUEUED))
        return INVALID_ACK;
    const std::string token(ack.substr(QUEUED.size()));
    if (!validRequestToken(token))
        return INVALID_ACK;

    constexpr auto INVALID_STATUS = "Application unavailable: unexpected reload status.";
    while (std::chrono::steady_clock::now() < deadline) {
        const auto status = run({"hyprctl", "-i", instance, "hyprheic", "status", token}, deadline);
        if (std::chrono::steady_clock::now() >= deadline)
            break;
        if (!status)
            return "Application unavailable: " + std::string(hyprctlReply(status.error()));
        const auto reply = hyprctlReply(*status);
        if (!status->ends_with('\n'))
            return INVALID_STATUS;
        if (reply.starts_with(APPLIED)) {
            const auto payload = reply.substr(APPLIED.size());
            const auto newline = payload.find('\n');
            if (newline == std::string_view::npos)
                return INVALID_STATUS;
            const auto appliedOutput = payload.substr(0, newline);
            const auto appliedPath   = payload.substr(newline + 1);
            if (!validReloadOutput(appliedOutput) || !appliedPath.starts_with('/') || appliedPath.contains('\0'))
                return INVALID_STATUS;
            if (appliedOutput != output)
                return "Application failed: Hyprheic reported a different output.";
            if (appliedPath != path)
                return "Application failed: Hyprheic reported a different wallpaper path.";
            return "Applied wallpaper on " + output + '.';
        }
        if (reply.starts_with(FAILED) && reply.size() > FAILED.size())
            return "Application failed: " + std::string(reply.substr(FAILED.size()));
        if (reply == "superseded")
            return "Application superseded by a newer reload.";
        if (reply == "unknown")
            return "Application unavailable: Hyprheic does not recognize the request.";
        if (reply == "unknown request")
            return PLUGIN_NOT_LOADED;
        if (reply != "pending")
            return INVALID_STATUS;
        std::this_thread::sleep_until(std::min(deadline, std::chrono::steady_clock::now() + 50ms));
    }
    return "Application pending: the wait for confirmation expired.";
}

std::optional<Hyprheic::SSelectionResult> Hyprheic::inspectSelection(const std::optional<std::string>& path, std::string_view instance, const TRunCommand& run,
                                                                     const TSaveSelection& save, std::string_view inspector) {
    if (!path)
        return std::nullopt;

    // hyprctl interprets -i without an underscore as a numeric instance index.
    if (!instance.contains('_') || !std::ranges::all_of(instance, [](char c) { return g_ascii_isalnum(c) || c == '_' || c == '-'; }))
        throw std::runtime_error("Missing or invalid launching HYPRLAND_INSTANCE_SIGNATURE.");
    const auto monitors = run({"hyprctl", "-i", std::string(instance), "-j", "monitors"}, std::nullopt);
    if (!monitors)
        throw std::runtime_error("Could not query the launching Hyprland instance: " + monitors.error());
    const auto output = parseFocusedOutput(*monitors);

    const auto summary = run({inspector.empty() ? siblingInspector() : std::string(inspector), *path}, std::nullopt);
    if (!summary)
        return SSelectionResult{false, "HEIC inspection failed for " + output + ":\n\n" + summary.error()};

    try {
        save(output, *path);
    } catch (const std::runtime_error& error) { return SSelectionResult{false, "Could not save the selection for " + output + ": " + error.what() + "\n\n" + *summary}; }
    return SSelectionResult{true, "Saved selection for " + output + ".\n" + requestApplication(run, std::string(instance), output, *path) + "\n\n" + *summary};
}
