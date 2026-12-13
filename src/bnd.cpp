#include "archive_api.hpp"
#include "dependencies.hpp"

#include <json-glib/json-glib.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <fcntl.h>
#include <elf.h>
#include <spawn.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

namespace fs = std::filesystem;
using Strings = std::vector<std::string>;

[[noreturn]] void fail(const std::string &message) {
    throw std::runtime_error(message);
}

[[noreturn]] void system_fail(const std::string &action) {
    throw std::system_error(errno, std::generic_category(), action);
}

class Fd {
public:
    Fd(const fs::path &path, int flags, mode_t mode = 0600)
        : value_(open(path.c_str(), flags | O_CLOEXEC, mode)) {
        if (value_ < 0) system_fail(path.string());
    }
    ~Fd() { close(value_); }
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
    int get() const { return value_; }
private:
    int value_;
};

class TempDirectory {
public:
    explicit TempDirectory(const fs::path &parent) {
        auto pattern = (parent / ".bnd-XXXXXX").string();
        if (!mkdtemp(pattern.data())) system_fail("mkdtemp");
        path = std::move(pattern);
    }
    ~TempDirectory() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    TempDirectory(const TempDirectory &) = delete;
    TempDirectory &operator=(const TempDirectory &) = delete;
    fs::path path;
};

fs::path data_home() {
    if (const char *xdg = getenv("XDG_DATA_HOME"); xdg && fs::path(xdg).is_absolute())
        return xdg;
    if (const char *home = getenv("HOME"); home && *home)
        return fs::path(home) / ".local/share";
    fail("не задан HOME");
}

std::string package_id(std::string id) {
    static const std::regex pattern("[a-z0-9][a-z0-9._-]{0,199}");
    if (!std::regex_match(id, pattern)) fail("некорректный идентификатор");
    return id;
}

fs::path relative_path(std::string_view text) {
    const fs::path path(text);
    if (path.empty() || path.is_absolute())
        fail("недопустимый путь в пакете");
    fs::path result;
    for (const auto &part : path) {
        if (part == "..") fail("недопустимый путь в пакете");
        if (!part.empty() && part != ".") result /= part;
    }
    if (result.empty()) fail("пустой путь в пакете");
    return result;
}

fs::path payload_path(std::string_view text) {
    const auto path = relative_path(text);
    auto part = path.begin();
    if (*part++ != "files" || (part != path.end() && *part == ".bnd-manifest.json"))
        fail("недопустимый путь в пакете: " + path.string());
    return path;
}

void check_symlink_target(const fs::path &path, const fs::path &target) {
    bool has_name = false;
    auto parent = path.parent_path();
    if (target.empty() || target.is_absolute())
        fail("недопустимая цель ссылки: " + path.string());
    for (const auto &part : target) {
        if (part == "..") {
            if (has_name || parent == "files")
                fail("недопустимый переход '..' в цели ссылки: " + path.string());
            parent = parent.parent_path();
        } else if (part != "." && !part.empty()) {
            has_name = true;
        }
    }
    payload_path((path.parent_path() / target).lexically_normal().string());
}

struct JsonDeleter {
    void operator()(JsonObject *value) const { json_object_unref(value); }
};
using Json = std::unique_ptr<JsonObject, JsonDeleter>;

std::string string_field(JsonObject *object, const char *key, bool required = false) {
    JsonNode *value = json_object_get_member(object, key);
    if (!value && !required) return {};
    if (!value || json_node_get_value_type(value) != G_TYPE_STRING)
        fail(std::string("неверное поле манифеста: ") + key);
    std::string result = json_node_get_string(value);
    if (required && result.find_first_not_of(" \t\r\n") == std::string::npos)
        fail(std::string("пустое поле манифеста: ") + key);
    return result;
}

struct Dependency {
    std::string name, min_version;
    std::map<std::string, Strings> abi;

    bool constrained() const { return !min_version.empty() || !abi.empty(); }
};

struct Manifest {
    Json json;
    std::string id, name, version, kind;
    fs::path entry, icon;
    std::vector<Dependency> dependencies;
};

Dependency parse_dependency(JsonNode *node) {
    Dependency dependency;
    if (json_node_get_value_type(node) == G_TYPE_STRING) {
        dependency.name = json_node_get_string(node);
        return dependency;
    }
    if (!JSON_NODE_HOLDS_OBJECT(node)) fail("неверное поле dependencies");

    static const std::regex release("[0-9]+(\\.[0-9]+)*");
    static const std::regex soname("[A-Za-z0-9_][A-Za-z0-9_.+-]*\\.so(\\.[A-Za-z0-9_.+-]+)?");
    static const std::regex version_node("[A-Za-z0-9_][A-Za-z0-9_.+-]*");
    JsonObject *object = json_node_get_object(node);
    JsonObjectIter iter;
    json_object_iter_init(&iter, object);
    const gchar *field;
    JsonNode *value;
    while (json_object_iter_next(&iter, &field, &value)) {
        const std::string_view key = field;
        if (key != "name" && key != "min_version" && key != "abi")
            fail("неизвестное поле зависимости: " + std::string(field));
    }
    dependency.name = string_field(object, "name", true);
    if (json_object_has_member(object, "min_version")) {
        dependency.min_version = string_field(object, "min_version", true);
        if (dependency.min_version.size() > 128 || !std::regex_match(dependency.min_version, release))
            fail(dependency.name + ": min_version должен быть числом с точками, например 6.8.0");
    }
    if (auto *abi = json_object_get_member(object, "abi")) {
        if (!JSON_NODE_HOLDS_OBJECT(abi)) fail(dependency.name + ": abi должен быть объектом JSON");
        json_object_iter_init(&iter, json_node_get_object(abi));
        while (json_object_iter_next(&iter, &field, &value)) {
            if (std::string_view(field).size() > 255 || !std::regex_match(field, soname) || !JSON_NODE_HOLDS_ARRAY(value))
                fail(dependency.name + ": ожидается SONAME и массив версий ABI: " + field);
            auto &versions = dependency.abi[field];
            JsonArray *array = json_node_get_array(value);
            for (guint i = 0; i < json_array_get_length(array); ++i) {
                JsonNode *item = json_array_get_element(array, i);
                const char *version = json_node_get_value_type(item) == G_TYPE_STRING ? json_node_get_string(item) : nullptr;
                if (!version || std::string_view(version).size() > 255 || !std::regex_match(version, version_node))
                    fail(dependency.name + ": неверное имя версии ABI для " + field);
                versions.emplace_back(version);
            }
        }
    }
    if (!dependency.constrained()) fail(dependency.name + ": укажи min_version или abi, либо используй строку");
    return dependency;
}

Manifest parse_manifest(const std::string &text) {
    g_autoptr(JsonParser) parser = json_parser_new();
    g_autoptr(GError) error = nullptr;
    if (!json_parser_load_from_data(parser, text.data(), text.size(), &error))
        fail(std::string("неверный манифест: ") + error->message);
    JsonNode *root = json_parser_get_root(parser);
    if (!root || !JSON_NODE_HOLDS_OBJECT(root)) fail("неверный манифест BND");
    JsonObject *object = json_node_get_object(root);
    Manifest result;
    result.json.reset(json_object_ref(object));
    result.id = package_id(string_field(object, "id", true));
    result.name = json_object_has_member(object, "name")
        ? string_field(object, "name", true)
        : (result.id == "bnd-chess" ? "BND Chess" : result.id);
    json_object_set_string_member(object, "name", result.name.c_str());
    result.version = string_field(object, "version", true);
    result.kind = json_object_has_member(object, "kind") ? string_field(object, "kind", true) : "python";
    if (result.kind != "python" && result.kind != "native") fail("неподдерживаемый тип приложения");
    const auto entry = string_field(object, "entry", true);
    if (entry.find_first_of("\r\n") != std::string::npos) fail("неверный entry");
    result.entry = relative_path(entry);
    if (json_object_has_member(object, "icon")) {
        const auto icon = string_field(object, "icon", true);
        if (icon.find_first_of("\r\n\t") != std::string::npos)
            fail("неверный путь к иконке");
        result.icon = relative_path(icon);
        const auto extension = result.icon.extension();
        if (extension != ".png" && extension != ".svg" && extension != ".xpm")
            fail("иконка должна быть в формате PNG, SVG или XPM");
    }
    const auto architecture = string_field(object, "architecture");
    if (!architecture.empty()) {
        utsname host{};
        if (uname(&host) != 0) system_fail("uname");
        if (architecture != host.machine) fail("неподходящая архитектура: " + architecture);
    }
    JsonNode *deps = json_object_get_member(object, "dependencies");
    if (!deps || !JSON_NODE_HOLDS_ARRAY(deps)) fail("неверное поле dependencies");
    JsonArray *array = json_node_get_array(deps);
    for (guint i = 0; i < json_array_get_length(array); ++i)
        result.dependencies.push_back(parse_dependency(json_array_get_element(array, i)));
    return result;
}

std::string json_text(JsonObject *object) {
    g_autoptr(JsonNode) root = json_node_new(JSON_NODE_OBJECT);
    json_node_set_object(root, object);
    g_autoptr(JsonGenerator) generator = json_generator_new();
    json_generator_set_root(generator, root);
    g_autofree char *data = json_generator_to_data(generator, nullptr);
    return data;
}

std::string read_manifest_file(const fs::path &path) {
    if (!fs::is_regular_file(path) || fs::file_size(path) > 65536)
        fail("ожидается манифест до 64 КиБ: " + path.string());
    std::ifstream input(path);
    if (!input) fail("не удалось открыть " + path.string());
    return std::string(std::istreambuf_iterator<char>(input), {});
}

struct stat regular_file(const Fd &file) {
    struct stat info{};
    if (fstat(file.get(), &info) != 0) system_fail("fstat");
    if (!S_ISREG(info.st_mode)) fail("ожидается обычный файл");
    return info;
}

void check_unchanged(const Fd &file, const struct stat &initial) {
    const auto current = regular_file(file);
    if (current.st_size != initial.st_size ||
        current.st_mtim.tv_sec != initial.st_mtim.tv_sec || current.st_mtim.tv_nsec != initial.st_mtim.tv_nsec ||
        current.st_ctim.tv_sec != initial.st_ctim.tv_sec || current.st_ctim.tv_nsec != initial.st_ctim.tv_nsec)
        fail("архив изменился во время проверки или чтения");
}

std::string checksum(const Fd &file, const struct stat &initial) {
    g_autoptr(GChecksum) digest = g_checksum_new(G_CHECKSUM_SHA256);
    if (!digest) fail("не удалось инициализировать SHA-256");
    std::array<guchar, 65536> buffer;
    for (off_t offset = 0; offset < initial.st_size;) {
        const auto limit = std::min<off_t>(buffer.size(), initial.st_size - offset);
        const auto count = pread(file.get(), buffer.data(), limit, offset);
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) system_fail("чтение архива для SHA-256");
        if (count == 0) fail("архив изменился во время проверки SHA-256");
        g_checksum_update(digest, buffer.data(), count);
        offset += count;
    }
    check_unchanged(file, initial);
    return g_checksum_get_string(digest);
}

std::string normalize_checksum(std::string digest) {
    if (digest.size() != 64 || !std::ranges::all_of(digest, [](char c) { return g_ascii_isxdigit(c); }))
        fail("SHA-256 должен содержать 64 шестнадцатеричные цифры");
    std::ranges::transform(digest, digest.begin(), [](char c) { return g_ascii_tolower(c); });
    return digest;
}

std::optional<std::string> checksum_sidecar(const fs::path &archive) {
    auto path = archive;
    path += ".sha256";
    if (!fs::exists(fs::symlink_status(path))) return std::nullopt;
    const Fd file(path, O_RDONLY | O_NONBLOCK);
    const auto info = regular_file(file);
    if (info.st_size > 8192) fail("слишком большой файл контрольной суммы: " + path.string());
    std::string line(info.st_size, '\0');
    for (size_t offset = 0; offset < line.size();) {
        const auto count = read(file.get(), line.data() + offset, line.size() - offset);
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) system_fail(path.string());
        if (count == 0) fail("файл контрольной суммы изменился во время чтения");
        offset += count;
    }
    check_unchanged(file, info);
    if (line.ends_with('\n')) line.pop_back();
    if (line.ends_with('\r')) line.pop_back();
    if (line.find_first_of("\r\n") != std::string::npos || line.find('\0') != std::string::npos)
        fail("ожидается одна контрольная сумма в " + path.string());
    if (line.size() > 66 && line[64] == ' ' && (line[65] == ' ' || line[65] == '*'))
        line.resize(64);
    return normalize_checksum(std::move(line));
}

void verify_checksum(const Fd &file, const struct stat &initial, const std::string &expected) {
    const auto actual = checksum(file, initial);
    if (actual != expected)
        fail("SHA-256 не совпадает. Ожидалось " + expected + ", получено " + actual);
}

class Bundle {
public:
    explicit Bundle(const fs::path &path, const std::optional<std::string> &expected = std::nullopt)
        : fd_(path, O_RDONLY | O_NONBLOCK), reader_(archive_read_new(), archive_read_free) {
        const auto info = regular_file(fd_);
        if (expected) {
            verify_checksum(fd_, info, *expected);
            verified_ = info;
        }
        if (!reader_) fail("не удалось создать архивный декодер");
        for (const auto enable : {archive_read_support_filter_gzip,
                                  archive_read_support_filter_xz,
                                  archive_read_support_filter_zstd}) {
            const int status = enable(reader_.get());
            if (status < ARCHIVE_WARN) check(status);
        }
        check(archive_read_support_format_tar(reader_.get()));
        check(archive_read_open_fd(reader_.get(), fd_.get(), 64 * 1024));
    }

    Manifest manifest() {
        auto *entry = next();
        if (!entry || !archive_entry_pathname(entry) ||
            std::string_view(archive_entry_pathname(entry)) != "manifest.json" ||
            archive_entry_filetype(entry) != S_IFREG || archive_entry_hardlink(entry) ||
            archive_entry_size(entry) < 0 || archive_entry_size(entry) > 65536)
            fail("архив BND должен начинаться с manifest.json (до 64 КиБ)");
        std::string text;
        consume([&](const char *data, size_t count) { text.append(data, count); });
        if (verified_) check_unchanged(fd_, *verified_);
        return parse_manifest(text);
    }

    void extract_files(const fs::path &root) {
        std::map<fs::path, fs::path> symlinks;
        std::map<fs::path, fs::path> hardlinks;
        while (auto *entry = next()) {
            const char *raw = archive_entry_pathname(entry);
            if (!raw) fail("не читается имя файла архива");
            const auto path = payload_path(raw);
            const auto type = archive_entry_filetype(entry);
            const auto destination = root / path;
            const char *hard_target = archive_entry_hardlink(entry);
            if (path == "files" && (type != S_IFDIR || hard_target))
                fail("files должен быть каталогом");
            if (hard_target || type == S_IFLNK) {
                if (symlinks.contains(path) || hardlinks.contains(path))
                    fail("ссылка повторяется в архиве: " + path.string());
                fs::create_directories(destination.parent_path());
                if (hard_target) {
                    if (type != S_IFREG && type != 0)
                        fail("недопустимый тип жёсткой ссылки: " + path.string());
                    hardlinks.emplace(path, payload_path(hard_target));
                } else {
                    const char *target = archive_entry_symlink(entry);
                    if (!target) fail("нет цели ссылки: " + path.string());
                    check_symlink_target(path, target);
                    symlinks.emplace(path, target);
                }
                continue;
            }
            if (type == S_IFDIR) {
                fs::create_directories(destination);
                continue;
            }
            if (type != S_IFREG) fail("недопустимый файл в архиве: " + path.string());
            fs::create_directories(destination.parent_path());
            const Fd output(destination, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW);
            consume([&](const char *data, size_t count) {
                while (count) {
                    const auto written = write(output.get(), data, count);
                    if (written < 0 && errno == EINTR) continue;
                    if (written <= 0) system_fail(destination.string());
                    data += written;
                    count -= written;
                }
            });
            const mode_t perms = 0644 | (archive_entry_perm(entry) & 0111);
            if (fchmod(output.get(), perms) != 0) system_fail(destination.string());
        }

        while (!hardlinks.empty()) {
            std::vector<fs::path> chain;
            std::set<fs::path> visited;
            auto target = hardlinks.begin()->first;
            for (;;) {
                const auto link = hardlinks.find(target);
                if (link == hardlinks.end()) break;
                if (!visited.insert(target).second)
                    fail("цикл жёстких ссылок: " + target.string());
                chain.push_back(target);
                target = link->second;
            }
            if (!fs::is_regular_file(fs::symlink_status(root / target)))
                fail("цель жёсткой ссылки не является файлом: " + target.string());
            for (const auto &path : chain) {
                fs::create_hard_link(root / target, root / path);
                hardlinks.erase(path);
            }
        }

        // All parents were created before any symbolic link could be traversed.
        for (const auto &[path, target] : symlinks)
            fs::create_symlink(target, root / path);
        for (const auto &[path, target] : symlinks) {
            const auto status = fs::status(root / path);
            if (!fs::is_regular_file(status) && !fs::is_directory(status))
                fail("ссылка не ведёт к файлу или каталогу: " + path.string());
        }
        if (verified_) check_unchanged(fd_, *verified_);
    }

private:
    void check(int status) {
        if (status == ARCHIVE_OK) return;
        const char *message = archive_error_string(reader_.get());
        fail(message ? message : "не удалось прочитать архив BND");
    }
    archive_entry *next() {
        archive_entry *entry = nullptr;
        const int status = archive_read_next_header(reader_.get(), &entry);
        if (status == ARCHIVE_EOF) return nullptr;
        check(status);
        return entry;
    }
    template<class Consumer> void consume(Consumer handle) {
        std::array<char, 65536> buffer;
        for (;;) {
            const auto size = archive_read_data(reader_.get(), buffer.data(), buffer.size());
            if (!size) return;
            if (size < 0) check(-1);
            handle(buffer.data(), static_cast<size_t>(size));
        }
    }
    Fd fd_;
    std::unique_ptr<archive, decltype(&archive_read_free)> reader_;
    std::optional<struct stat> verified_;
};

std::vector<char *> argv_for(const Strings &arguments) {
    std::vector<char *> argv;
    for (const auto &argument : arguments) argv.push_back(const_cast<char *>(argument.c_str()));
    argv.push_back(nullptr);
    return argv;
}

int command(const Strings &arguments, bool quiet = false) {
    const auto argv = argv_for(arguments);
    posix_spawn_file_actions_t actions;
    const auto init = posix_spawn_file_actions_init(&actions);
    if (init) throw std::system_error(init, std::generic_category(), arguments.front());
    int error = quiet ? posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0) : 0;
    pid_t pid{};
    if (!error) error = posix_spawnp(&pid, argv.front(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (error) throw std::system_error(error, std::generic_category(), arguments.front());
    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) system_fail("waitpid");
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

void checked_command(const Strings &arguments) {
    const int status = command(arguments);
    if (status) fail(arguments.front() + " завершился с кодом " + std::to_string(status));
}

constexpr auto nix_ld = "/run/current-system/sw/share/nix-ld/lib/ld.so";
constexpr auto nix_ld_libraries = "/run/current-system/sw/share/nix-ld/lib";

bool nix_loader_available() {
    const char *loader = getenv("NIX_LD");
    return fs::is_regular_file(loader && *loader ? loader : nix_ld);
}

void install_nix_dependencies(const Strings &packages, const fs::path &link) {
    std::string inputs, qt_plugins;
    for (const auto &package : packages) {
        inputs += " pkgs." + package;
        if (package == "qt5.qtbase" || package == "qt5.qtsvg" ||
            package == "qt6.qtbase" || package == "qt6.qtsvg") {
            const auto qt = package.substr(0, 3);
            qt_plugins += " \"${pkgs." + package + "}/${pkgs." + qt + ".qtbase.qtPluginPrefix}\"";
        }
    }
    const auto expression = "let pkgs = import <nixpkgs> {}; deps = [" + inputs +
        " ]; in pkgs.writeText \"bnd-runtime\" (pkgs.lib.concatStringsSep \"\\n\" ["
        " (pkgs.lib.makeLibraryPath deps) (pkgs.lib.makeBinPath deps)"
        " (pkgs.lib.concatStringsSep \":\" [" + qt_plugins + " ]) ] + \"\\n\")";
    fs::create_directories(link.parent_path());
    checked_command({"nix-build", "--expr", expression, "--out-link", link.string()});
    if (!fs::is_regular_file(link)) fail("Nix не создал ссылку на зависимости");
}

struct DependencyPlan {
    Strings command, installed, missing, unchecked, errors;
    std::map<std::string, Strings> mappings;
    Strings compatibility, pending_checks, manual;
    bool chess = false;
    bool apt_rpm = false;

    std::string_view query_manager() const {
        if (apt_rpm) return "apt-rpm";
        return command.front();
    }
};

std::optional<int> query_packages(const Strings &args, gchar **output = nullptr) {
    auto argv = argv_for(args);
    auto flags = G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL;
    if (!output) flags |= G_SPAWN_STDOUT_TO_DEV_NULL;
    int status;
    g_auto(GStrv) env = g_environ_setenv(g_get_environ(), "LC_ALL", "C", TRUE);
    if (!g_spawn_sync(nullptr, argv.data(), env, GSpawnFlags(flags), nullptr, nullptr,
                      output, nullptr, &status, nullptr) || !WIFEXITED(status))
        return std::nullopt;
    return WEXITSTATUS(status);
}

bool rpm_backend(std::string_view manager) {
    return manager == "dnf" || manager == "zypper" || manager == "apt-rpm";
}

std::optional<bool> package_installed(std::string_view manager, const std::string &package) {
    if (manager == "apt-get") {
        g_autofree gchar *output = nullptr;
        const auto status = query_packages({"dpkg-query", "-W", "-f=${db:Status-Status}", "--", package}, &output);
        if (status == 0) return output && std::string_view(output) == "installed";
        if (status == 1) return false;
        return std::nullopt;
    }

    Strings query;
    if (rpm_backend(manager)) query = {"/usr/bin/rpm", "-q", "--", package};
    else if (manager == "pacman") query = {"pacman", "-Q", "--", package};
    else if (manager == "xbps-install") query = {"xbps-query", "-p", "pkgver", package};
    else if (manager == "emerge") query = {"portageq", "has_version", "/", package};
    else if (manager == "apk") query = {"apk", "info", "--installed", package};
    else return std::nullopt;

    const auto status = query_packages(query);
    if (status == 0) return true;
    if (status == 1) return false;
    return std::nullopt;
}

std::string query_output(const Strings &args) {
    g_autofree gchar *output = nullptr;
    if (query_packages(args, &output) != 0 || !output) return {};
    return g_strstrip(output);
}

bool supports_compatibility(std::string_view manager) {
    return rpm_backend(manager) || manager == "apt-get" || manager == "pacman" ||
        manager == "xbps-install" || manager == "emerge";
}

std::string installed_version(std::string_view manager, const std::string &package) {
    if (rpm_backend(manager)) {
        utsname host{};
        if (uname(&host) != 0) system_fail("uname");
        const auto arch = package.ends_with(".i686") ? "i686" :
            (std::string_view(host.machine) == "armv7l" ? "armv7hl" : host.machine);
        std::istringstream records(query_output({"/usr/bin/rpm", "-q", "--qf", "%{VERSION}\\t%{ARCH}\\n", "--", package}));
        std::string version, candidate_arch, candidate;
        while (records >> version >> candidate_arch) {
            if (candidate_arch != arch && candidate_arch != "noarch") continue;
            if (!candidate.empty() && candidate != version) return {};
            candidate = version;
        }
        return candidate;
    }
    if (manager == "apt-get") return query_output({"dpkg-query", "-W", "-f=${Version}", "--", package});
    if (manager == "pacman") {
        std::istringstream result(query_output({"pacman", "-Q", "--", package}));
        std::string name, version;
        if (result >> name >> version && name == package) return version;
        return {};
    }
    if (manager == "emerge") {
        const auto installed = query_output({"portageq", "best_version", "/", package});
        const auto prefix = package.substr(0, package.find_first_of(":[")) + '-';
        return installed.starts_with(prefix) ? installed.substr(prefix.size()) : std::string{};
    }
    const auto release = query_output({"xbps-query", "-p", "pkgver", package});
    const auto prefix = package + '-';
    return release.starts_with(prefix) ? release.substr(prefix.size()) : std::string{};
}

std::optional<bool> version_at_least(std::string version, const std::string &minimum) {
    static const std::regex prefix(R"(^(?:[0-9]+:)?([0-9]+(?:\.[0-9]+)*)(.*)$)");
    std::smatch match;
    if (!std::regex_match(version, match, prefix)) return std::nullopt;
    std::istringstream actual(match[1].str()), required(minimum);
    std::string have, want;
    const auto significant_digits = [](const std::string &digits) {
        const auto nonzero = digits.find_first_not_of('0');
        return nonzero == std::string::npos ? std::string_view{} : std::string_view(digits).substr(nonzero);
    };
    for (;;) {
        const bool more_actual = static_cast<bool>(std::getline(actual, have, '.'));
        const bool more_required = static_cast<bool>(std::getline(required, want, '.'));
        if (!more_actual && !more_required) break;
        const auto a = more_actual ? significant_digits(have) : std::string_view{};
        const auto b = more_required ? significant_digits(want) : std::string_view{};
        if (a.size() != b.size()) return a.size() > b.size();
        if (a != b) return a > b;
    }
    auto suffix = dependency_key(match[2].str());
    if (suffix.find('~') != std::string::npos) return false;
    const auto text = suffix.find_first_not_of("._+-");
    if (text == std::string::npos) return true;
    const auto label = std::string_view(suffix).substr(text);
    return !label.starts_with("rc") && !label.starts_with("alpha") && !label.starts_with("beta") &&
        !label.starts_with("pre") && !label.starts_with("dev") && !label.starts_with("snapshot");
}

Strings package_paths(std::string_view manager, const std::string &package) {
    Strings args;
    if (rpm_backend(manager)) args = {"/usr/bin/rpm", "-ql", "--", package};
    else if (manager == "apt-get") args = {"dpkg-query", "-L", "--", package};
    else if (manager == "pacman") args = {"pacman", "-Qql", "--", package};
    else if (manager == "emerge") {
        const auto installed = query_output({"portageq", "best_version", "/", package});
        if (installed.empty()) return {};
        args = {"portageq", "contents", "/", installed};
    } else args = {"xbps-query", "-f", package};
    std::istringstream listing(query_output(args));
    Strings paths;
    std::string line;
    while (std::getline(listing, line)) {
        if (manager == "xbps-install") line = line.substr(0, line.find(" -> "));
        if (line.starts_with('/')) paths.push_back(line);
    }
    return paths;
}

std::optional<std::array<unsigned char, 4>> elf_target(const fs::path &path) {
    std::array<unsigned char, 20> header{};
    std::ifstream input(path, std::ios::binary);
    if (!input.read(reinterpret_cast<char *>(header.data()), header.size()) ||
        header[0] != 0x7f || header[1] != 'E' || header[2] != 'L' || header[3] != 'F')
        return std::nullopt;
    return std::array{header[4], header[5], header[18], header[19]};
}

bool library_provides_abi(const fs::path &path, const std::string &soname, const Strings &required, bool i686) {
    static const auto native_target = elf_target("/proc/self/exe");
    auto target = native_target;
    if (i686) {
        if (!target || (*target)[1] != ELFDATA2LSB || (*target)[3] != 0 ||
            ((*target)[2] != EM_X86_64 && (*target)[2] != EM_386)) return false;
        (*target)[0] = ELFCLASS32;
        (*target)[2] = EM_386;
    }
    if (!target || elf_target(path) != target) return false;
    std::istringstream elf(query_output({"readelf", "-WdV", "--", path.string()}));
    std::string line;
    std::set<std::string> versions;
    bool found_soname = false, in_definitions = false;
    while (std::getline(elf, line)) {
        if (line.find("(SONAME)") != std::string::npos)
            found_soname = line.ends_with("[" + soname + "]");
        if (line.starts_with("Version ")) in_definitions = line.starts_with("Version definition section ");
        const auto name = line.find("  Name: ");
        if (in_definitions && name != std::string::npos) versions.insert(line.substr(name + 8));
    }
    return found_soname && std::ranges::all_of(required, [&](const auto &version) { return versions.contains(version); });
}

void check_compatibility(const Dependency &dependency, const Strings &packages, DependencyPlan &plan) {
    const auto manager = plan.query_manager();
    if (!supports_compatibility(manager)) {
        plan.errors.push_back(dependency.name + ": проверка версий и ABI пока недоступна для " + plan.command.front());
        return;
    }
    if (packages.empty()) {
        plan.errors.push_back(dependency.name + ": нет системных пакетов для проверки совместимости");
        return;
    }
    bool pending = false;
    const bool i686 = canonical_dependency(dependency.name).ends_with(":i686");
    Strings paths;
    for (const auto &package : packages) {
        if (std::ranges::find(plan.missing, package) != plan.missing.end()) {
            pending = true;
            continue;
        }
        if (std::ranges::find(plan.unchecked, package) != plan.unchecked.end()) {
            plan.errors.push_back(dependency.name + ": не удалось проверить установку пакета " + package);
            continue;
        }
        if (!dependency.min_version.empty()) {
            const auto version = installed_version(manager, package);
            const auto meets = version_at_least(version, dependency.min_version);
            const auto requirement = package + " >= " + dependency.min_version;
            if (!meets) plan.errors.push_back(dependency.name + ": не удалось определить версию для " + requirement);
            else if (!*meets) plan.errors.push_back(dependency.name + ": требуется " + requirement +
                ", установлена версия " + version + "; обнови системный пакет");
            else plan.compatibility.push_back(requirement + " (установлена " + version + ")");
        }
        if (!dependency.abi.empty()) {
            auto files = package_paths(manager, package);
            paths.insert(paths.end(), std::make_move_iterator(files.begin()), std::make_move_iterator(files.end()));
        }
    }
    if (!dependency.abi.empty() && query_packages({"readelf", "--version"}) != 0) {
        plan.errors.push_back(dependency.name + ": для проверки ABI нужен GNU readelf (binutils)");
        return;
    }
    for (const auto &[soname, versions] : dependency.abi) {
        const bool found = std::ranges::any_of(paths, [&](const fs::path &path) {
            return path.filename() == soname && fs::is_regular_file(path) &&
                library_provides_abi(path, soname, versions, i686);
        });
        std::string requirement = soname;
        for (const auto &version : versions) requirement += " " + version;
        if (found) plan.compatibility.push_back(dependency.name + ": ABI " + requirement);
        else if (!pending) plan.errors.push_back(dependency.name + ": не найден совместимый ABI " + requirement);
    }
    if (pending) plan.pending_checks.push_back(dependency.name);
}

DependencyPlan plan_dependencies(const Manifest &manifest, const fs::path &base, bool manual_deps = false) {
    DependencyPlan plan;
    if (manifest.dependencies.empty() && !manual_deps) return plan;
    const auto backend = system_backend();
    if (backend.command.empty()) {
        for (const auto &dependency : manifest.dependencies)
            plan.manual.push_back(dependency.name);
        if (!manual_deps)
            plan.errors.push_back("установи зависимости вручную и повтори с bnd install --manual-deps");
        return plan;
    }
    if (manual_deps) fail("--manual-deps поддерживается только на Linux From Scratch");
    plan.command = backend.command;
    plan.apt_rpm = backend.apt_rpm;
    const auto manager = plan.query_manager();
    std::set<std::string> seen_dependencies, seen_packages;
    std::vector<std::pair<const Dependency *, const Strings *>> constraints;
    Strings packages;
    for (const auto &dependency : manifest.dependencies) {
        const auto name = canonical_dependency(dependency.name);
        const bool first = seen_dependencies.insert(name).second;
        const auto match = backend.packages.find(name);
        if (match == backend.packages.end()) {
            if (!first) continue;
            if (manager == "apk" && (name.starts_with("glibc:") || name == "localsend:runtime"))
                plan.errors.push_back(dependency.name + ": Alpine использует musl, нужна сборка для musl");
            else if (name == "glibc:core" || (name == "localsend:runtime" && !backend.packages.contains("glibc:core")))
                plan.errors.push_back(dependency.name + ": приложению нужна glibc");
            else
                plan.errors.push_back(dependency.name + ": нет соответствия для этого дистрибутива. Доступные имена: bnd deps");
            continue;
        }
        if (dependency.constrained()) constraints.emplace_back(&dependency, &match->second);
        if (!first) continue;
        plan.mappings.emplace(dependency.name, match->second);
        for (const auto &package : match->second)
            if (seen_packages.insert(package).second) packages.push_back(package);
    }
    if (manager == "nix-build") {
        if (manifest.kind != "native") plan.errors.push_back("адаптер NixOS пока поддерживает пакеты BND типа native");
        else if (!nix_loader_available())
            plan.errors.push_back("включи programs.nix-ld.enable в конфигурации NixOS и примени её через nixos-rebuild switch");
        else if (std::erase(packages, "glibc"))
            plan.installed.push_back("glibc");
        plan.unchecked = std::move(packages);
        for (const auto &[dependency, mapping] : constraints) check_compatibility(*dependency, *mapping, plan);
        return plan;
    }

    std::optional<std::set<std::string>> solus_installed;
    if (manager == "eopkg" && !packages.empty()) {
        g_autofree gchar *output = nullptr;
        if (query_packages({"eopkg", "--no-color", "list-installed"}, &output) == 0 && output) {
            solus_installed.emplace();
            std::istringstream lines(output);
            std::string line, name;
            while (std::getline(lines, line)) {
                std::istringstream columns(line);
                if (columns >> name) solus_installed->insert(name);
            }
        }
    }
    for (const auto &package : packages) {
        const auto installed = solus_installed ? std::optional(solus_installed->contains(package)) :
            package_installed(manager, package);
        if (installed == true) plan.installed.push_back(package);
        else if (installed == false) plan.missing.push_back(package);
        else plan.unchecked.push_back(package);
    }
    for (const auto &[dependency, mapping] : constraints) check_compatibility(*dependency, *mapping, plan);
    plan.chess = seen_dependencies.contains("chess:core") &&
        !fs::is_regular_file(base / "bnd/shared/chess/__init__.py");
    return plan;
}

void print_packages(const char *label, const Strings &packages) {
    if (packages.empty()) return;
    std::cout << label << ':';
    for (const auto &package : packages) std::cout << ' ' << package;
    std::cout << '\n';
}

void preview_install(const Manifest &manifest, const fs::path &base, bool manual_deps) {
    std::cout << manifest.name << ' ' << manifest.version << " (" << manifest.id << ")\n";
    if (fs::exists(fs::symlink_status(base / "bnd/apps" / manifest.id)))
        fail("пакет уже установлен; сначала удалите его");
    const auto plan = plan_dependencies(manifest, base, manual_deps);
    if (!plan.manual.empty()) {
        print_packages("Зависимости для ручной проверки", plan.manual);
        if (!plan.errors.empty()) fail(plan.errors.front());
        std::cout << "BND не проверял установку, версии или ABI этих зависимостей.\n";
        return;
    }
    if (plan.command.empty()) {
        std::cout << "В манифесте нет зависимостей.\n";
        return;
    }
    print_packages("Пакетный менеджер", plan.command);
    for (const auto &[name, packages] : plan.mappings) print_packages(name.c_str(), packages);
    print_packages("Уже установлены", plan.installed);
    print_packages("Потребуются системные пакеты", plan.missing);
    print_packages(plan.command.front() == "nix-build" ? "Будут переданы Nix" : "Статус не определён", plan.unchecked);
    for (const auto &item : plan.compatibility) std::cout << "Совместимость подтверждена: " << item << '\n';
    print_packages("Будут проверены после установки системных пакетов", plan.pending_checks);
    if (plan.chess) std::cout << "Общая библиотека BND: chess==1.11.2 (PyPI)\n";
    for (const auto &error : plan.errors) std::cout << "Ошибка: " << error << '\n';
    if (!plan.errors.empty()) fail("зависимости разрешены не полностью");
}

Strings graphical_install_command(const Strings &command) {
    const auto &manager = command.front();
    fs::path executable;
    for (const auto *directory : {"/usr/bin", "/usr/sbin", "/sbin", "/bin"}) {
        const auto candidate = fs::path(directory) / manager;
        if (access(candidate.c_str(), X_OK) == 0) {
            executable = candidate;
            break;
        }
    }
    if (executable.empty() || access("/usr/bin/pkexec", X_OK) != 0)
        fail("для установки системных зависимостей нужен Polkit и " + manager +
             "; можно установить пакет через bnd install в терминале");

    Strings args = {"/usr/bin/pkexec", "--disable-internal-agent", executable.string()};
    if (manager == "zypper") args.push_back("--non-interactive");
    else if (manager == "eopkg") args.push_back("--yes-all");
    else if (manager == "emerge") args.push_back("--ask=n");
    args.insert(args.end(), command.begin() + 1, command.end());
    if (manager == "dnf") args.push_back("--assume-yes");
    else if (manager == "apt-get") args.push_back("-y");
    else if (manager == "pacman") args.push_back("--noconfirm");
    else if (manager == "xbps-install") args.push_back("-y");
    return args;
}
bool install_dependencies(const Manifest &manifest, const fs::path &base, bool gui, bool manual_deps) {
    auto plan = plan_dependencies(manifest, base, manual_deps);
    if (!plan.errors.empty()) fail(plan.errors.front());
    print_packages("Зависимости для ручной проверки", plan.manual);
    if (plan.command.empty()) return false;
    const auto &manager = plan.command.front();
    if (manager == "nix-build") {
        install_nix_dependencies(plan.unchecked, base / "bnd/nix" / manifest.id);
        return true;
    }
    auto &packages = plan.missing;
    packages.insert(packages.end(), plan.unchecked.begin(), plan.unchecked.end());
    if (!packages.empty()) {
        Strings args = gui ? graphical_install_command(plan.command) : plan.command;
        if (!gui && geteuid() != 0)
            args.insert(args.begin(), manager == "apk" && access("/usr/bin/doas", X_OK) == 0 ? "/usr/bin/doas" : "sudo");
        args.insert(args.end(), packages.begin(), packages.end());
        print_packages("Потребуются системные пакеты", packages);
        std::cout << std::flush;
        checked_command(args);
        if (std::ranges::any_of(manifest.dependencies, &Dependency::constrained)) {
            const auto checked = plan_dependencies(manifest, base);
            if (!checked.errors.empty()) fail(checked.errors.front());
            if (!checked.pending_checks.empty())
                fail("после установки остались непроверенные зависимости: " + checked.pending_checks.front());
        }
    }
    if (plan.chess) {
        const auto shared = base / "bnd/shared";
        if (!fs::is_regular_file(shared / "chess/__init__.py")) {
            fs::create_directories(shared);
            const Fd lock(shared / ".install.lock", O_CREAT | O_RDWR | O_NOFOLLOW);
            if (flock(lock.get(), LOCK_EX) != 0) system_fail("блокировка общей библиотеки");
            if (!fs::is_regular_file(shared / "chess/__init__.py"))
                checked_command({"/usr/bin/python3", "-m", "pip", "install", "--target", shared.string(), "chess==1.11.2"});
        }
    }
    return false;
}

std::string desktop_value(std::string_view value) {
    std::string result;
    for (const char ch : value) {
        if (ch == '\\') result += "\\\\";
        else if (ch == '\n' || ch == '\r' || ch == '\t') result += ' ';
        else result += ch;
    }
    return result;
}

std::string desktop_arg(std::string_view value) {
    std::string quoted = "\"";
    for (const char ch : value) {
        if (ch == '%' ) quoted += '%';
        if (ch == '\\' || ch == '"' || ch == '`' || ch == '$') quoted += '\\';
        if (ch == '\n' || ch == '\r' || ch == '\t') fail("недопустимый символ в пути запуска");
        quoted += ch;
    }
    return desktop_value(quoted + '"');
}

void write_text(const fs::path &path, const std::string &data) {
    std::ofstream file(path);
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file << data;
    file.close();
}

void write_launcher(const fs::path &base, const fs::path &destination,
                    const fs::path &launcher, const Manifest &manifest, bool nix_runtime) {
    std::string exec;
    if (nix_runtime) {
        exec = "/usr/bin/env " + desktop_arg("XDG_DATA_HOME=" + base.string()) + " " +
            "bnd run " + desktop_arg(manifest.id);
    } else {
        if (manifest.kind == "python")
            exec = "/usr/bin/env " + desktop_arg("PYTHONPATH=" + (base / "bnd/shared").string()) + " /usr/bin/python3 ";
        exec += desktop_arg((destination / manifest.entry).string());
    }
    const std::string categories = manifest.id == "bnd-chess" ? "Game;BoardGame;" : "Utility;";
    fs::create_directories(launcher.parent_path());
    const TempDirectory staging(launcher.parent_path());
    const auto temporary = staging.path / "launcher.desktop";
    const auto icon = manifest.icon.empty() ? std::string{} :
        "Icon=" + desktop_value((destination / manifest.icon).string()) + "\n";
    write_text(temporary, "[Desktop Entry]\nType=Application\nName=" + desktop_value(manifest.name) +
        "\nExec=" + exec + "\n" + icon + "Terminal=false\nCategories=" + categories + "\n");
    fs::rename(temporary, launcher);
}

void install_bundle(const fs::path &base, Bundle &bundle, const Manifest &manifest, bool gui, bool manual_deps) {
    const auto apps = base / "bnd/apps";
    const auto destination = apps / manifest.id;
    if (fs::exists(fs::symlink_status(destination))) fail("пакет уже установлен; сначала удалите его");
    fs::create_directories(apps);
    const TempDirectory staging(apps);
    bundle.extract_files(staging.path);
    const auto payload = staging.path / "files";
    const auto entry = payload / manifest.entry;
    if (!fs::is_regular_file(entry)) fail("файл запуска отсутствует в пакете");
    if (manifest.kind == "native" && access(entry.c_str(), X_OK) != 0)
        fail("у файла запуска нет права на выполнение");
    if (!manifest.icon.empty() && !fs::is_regular_file(payload / manifest.icon))
        fail("файл иконки отсутствует в пакете: " + manifest.icon.string());
    write_text(payload / ".bnd-manifest.json", json_text(manifest.json.get()));
    const auto nix_link = base / "bnd/nix" / manifest.id;
    bool moved = false;
    try {
        if (fs::is_symlink(nix_link)) fs::remove(nix_link);
        const bool nix_runtime = install_dependencies(manifest, base, gui, manual_deps);
        fs::rename(payload, destination);
        moved = true;
        write_launcher(base, destination, base / "applications" / ("bnd-" + manifest.id + ".desktop"), manifest, nix_runtime);
    } catch (...) {
        std::error_code ignored;
        if (fs::is_symlink(nix_link, ignored)) fs::remove(nix_link, ignored);
        if (moved) fs::rename(destination, payload);
        throw;
    }
    std::cout << "Установлен: " << manifest.id << '\n';
}

void apply_nix_runtime(const fs::path &link) {
    if (!fs::is_symlink(link)) return;
    std::ifstream runtime(link);
    std::string libraries, binaries, plugins;
    if (!std::getline(runtime, libraries) || !std::getline(runtime, binaries) || !std::getline(runtime, plugins))
        fail("ссылка на зависимости Nix недоступна; переустанови пакет");

    const char *loader = getenv("NIX_LD");
    if ((!loader || !*loader) && setenv("NIX_LD", nix_ld, 1) != 0) system_fail("NIX_LD");
    const auto prepend = [](const char *name, std::string paths, const char *fallback = "") {
        const char *value = getenv(name);
        if (!value || !*value) value = fallback;
        if (*value) paths += (paths.empty() ? "" : ":") + std::string(value);
        if (!paths.empty() && setenv(name, paths.c_str(), 1) != 0) system_fail(name);
    };
    prepend("NIX_LD_LIBRARY_PATH", libraries, nix_ld_libraries);
    prepend("PATH", binaries);
    if (!plugins.empty()) prepend("QT_PLUGIN_PATH", plugins);
}

void launch(const fs::path &base, const std::string &id) {
    const auto app = base / "bnd/apps" / id;
    const auto metadata = app / ".bnd-manifest.json";
    std::string kind = "python";
    fs::path entry = "chess_app.py";
    if (fs::is_regular_file(metadata)) {
        const auto manifest = parse_manifest(read_manifest_file(metadata));
        if (manifest.id != id) fail("неверный идентификатор установленного пакета");
        kind = manifest.kind;
        entry = manifest.entry;
    } else if (id != "bnd-chess" || !fs::is_regular_file(app / entry)) {
        fail("пакет не установлен");
    }
    apply_nix_runtime(base / "bnd/nix" / id);
    const auto program = (app / entry).string();
    Strings args = {program};
    if (kind == "python") {
        if (setenv("PYTHONPATH", (base / "bnd/shared").c_str(), 1) != 0) system_fail("setenv");
        args.insert(args.begin(), "/usr/bin/python3");
    }
    const auto argv = argv_for(args);
    execv(argv.front(), argv.data());
    system_fail(program);
}
std::optional<Manifest> installed_manifest(const fs::path &app) {
    if (!fs::is_directory(fs::symlink_status(app))) return std::nullopt;

    const auto id = app.filename().string();
    const auto metadata = app / ".bnd-manifest.json";
    if (fs::exists(fs::symlink_status(metadata))) {
        auto manifest = parse_manifest(read_manifest_file(metadata));
        if (manifest.id != id) fail("идентификатор пакета не совпадает с именем каталога");
        return manifest;
    }

    if (id == "bnd-chess" && fs::is_regular_file(app / "chess_app.py")) {
        Manifest manifest;
        manifest.id = id;
        manifest.name = "BND Chess";
        manifest.version = "неизвестна";
        manifest.kind = "python";
        manifest.entry = "chess_app.py";
        return manifest;
    }
    return std::nullopt;
}
void help() {
    std::cout << "Использование:\n"
                 "  bnd build [--auto-deps] [--checksum] [--compression xz|zstd|gzip] КАТАЛОГ ПАКЕТ.bnd\n"
                 "  bnd inspect ПАКЕТ.bnd\n"
                 "  bnd checksum ПАКЕТ.bnd\n"
                 "  bnd verify ПАКЕТ.bnd [SHA256]\n"
                 "  bnd deps [ИМЯ | --aliases | --catalog]\n"
                 "  bnd install [--dry-run | --gui] [--manual-deps] [--sha256 SHA256] ПАКЕТ.bnd\n"
                 "  bnd run ID\n"
                 "  bnd remove ID\n"
                 "  bnd list\n"
                 "  bnd info ID\n";
}

void run(const Strings &args) {
    if (args.empty() || args.front() == "--help" || args.front() == "-h") {
        help();
        return;
    }
    const auto &action = args.front();
    if (action == "deps") {
        if (args.size() > 2) fail("использование: bnd deps [ИМЯ | --aliases | --catalog]");
        if (args.size() == 2 && args[1] == "--catalog") {
            for (const auto &[name, target] : dependency_catalog())
                std::cout << name << " -> " << target << '\n';
            return;
        }
        if (args.size() == 2 && args[1] == "--aliases") {
            for (const auto &[alias, target] : dependency_aliases())
                std::cout << alias << " -> " << target << '\n';
            return;
        }
        const auto backend = system_backend();
        if (backend.command.empty()) {
            std::cout << "Linux From Scratch: установи зависимости вручную. Имена: bnd deps --catalog.\n";
            return;
        }
        const auto print = [](const std::string &name, const Strings &packages) {
            std::cout << name << ':';
            for (const auto &package : packages) std::cout << ' ' << package;
            std::cout << '\n';
        };
        if (args.size() == 2) {
            const auto name = canonical_dependency(args[1]);
            const auto match = backend.packages.find(name);
            if (match == backend.packages.end()) fail("неизвестная зависимость: " + args[1]);
            print(name, match->second);
        } else {
            for (const auto &[name, packages] : backend.packages) print(name, packages);
        }
        return;
    }
    if (action == "checksum" || action == "verify") {
        const bool verify = action == "verify";
        if (args.size() < 2 || args.size() > (verify ? 3 : 2))
            fail(verify ? "использование: bnd verify ПАКЕТ.bnd [SHA256]" :
                          "использование: bnd checksum ПАКЕТ.bnd");
        const fs::path path = args[1];
        const Fd file(path, O_RDONLY | O_NONBLOCK);
        const auto info = regular_file(file);
        if (!verify) {
            std::cout << checksum(file, info) << '\n';
            return;
        }
        const auto expected = args.size() == 3 ? std::optional(normalize_checksum(args[2])) :
            checksum_sidecar(path);
        if (!expected) fail("не найден файл " + path.string() + ".sha256; укажи SHA-256 явно");
        verify_checksum(file, info, *expected);
        std::cout << "SHA-256 совпадает: " << path.string() << '\n';
        return;
    }
    if (action == "build") {
        const std::string usage = "использование: bnd build [--auto-deps] [--checksum] [--compression xz|zstd|gzip] КАТАЛОГ ПАКЕТ.bnd";
        std::string_view compression = "xz";
        bool write_checksum = false, auto_deps = false;
        size_t first = 1;
        while (first < args.size() && args[first].starts_with('-')) {
            const auto &option = args[first++];
            if (option == "--") break;
            if (option == "--checksum") write_checksum = true;
            else if (option == "--auto-deps") auto_deps = true;
            else if (option == "--compression" && first < args.size()) compression = args[first++];
            else fail(usage);
        }
        if (args.size() != first + 2) fail(usage);

        std::string compressor;
        if (compression == "xz") compressor = "xz -6 -T4";
        else if (compression == "zstd") compressor = "zstd -q -6 -T2";
        else if (compression == "gzip") compressor = "gzip";
        else fail("неизвестный алгоритм сжатия: " + std::string(compression));

        const auto source = fs::canonical(args[first]);
        parse_manifest(read_manifest_file(source / "manifest.json"));
        if (!fs::is_directory(source / "files")) fail("не найден каталог files");
        const auto output = fs::absolute(args[first + 1]);
        const TempDirectory stage(output.parent_path());
        const auto temporary = stage.path / "package.bnd";
        auto manifest_dir = source;
        if (auto_deps) {
            manifest_dir = stage.path;
            const auto executable = fs::read_symlink("/proc/self/exe");
            const auto installed_converter = executable.parent_path() / "bnd-convert";
            const auto source_converter = executable.parent_path() / "tools/bnd-convert";
            Strings scanner = {"bnd-convert"};
            if (access(installed_converter.c_str(), X_OK) == 0)
                scanner = {installed_converter.string()};
            else if (fs::is_regular_file(source_converter))
                scanner = {"python3", source_converter.string()};
            scanner.insert(scanner.end(), {"--scan-deps", source.string(),
                (manifest_dir / "manifest.json").string(), executable.string()});
            checked_command(scanner);
            parse_manifest(read_manifest_file(manifest_dir / "manifest.json"));
        }
        checked_command({"tar", "--format=pax", "--use-compress-program", compressor,
                         "-cf", temporary.string(), "-C", manifest_dir.string(), "manifest.json",
                         "-C", source.string(), "files"});
        const Fd publish_lock(output.parent_path(), O_RDONLY | O_DIRECTORY);
        while (flock(publish_lock.get(), LOCK_EX) != 0)
            if (errno != EINTR) system_fail("блокировка каталога сборки");
        auto sidecar = output;
        sidecar += ".sha256";
        const auto temporary_sum = stage.path / "package.sha256";
        // Keep an existing sidecar in sync when replacing its archive.
        write_checksum = write_checksum || fs::exists(fs::symlink_status(sidecar));
        if (write_checksum) {
            if (fs::is_directory(fs::symlink_status(sidecar)))
                fail("путь для контрольной суммы занят каталогом: " + sidecar.string());
            const Fd file(temporary, O_RDONLY);
            write_text(temporary_sum, checksum(file, regular_file(file)) + '\n');
        }
        fs::rename(temporary, output);
        if (write_checksum) fs::rename(temporary_sum, sidecar);
        std::cout << "Создан: " << args[first + 1] << '\n';
        if (write_checksum) std::cout << "Создана контрольная сумма: " << sidecar.string() << '\n';
        return;
    }

    const auto base = data_home();
    const auto apps = base / "bnd/apps";
    const auto locks = base / "bnd/locks";
     if (action == "list") {
        if (args.size() != 1) fail("использование: bnd list");

        std::vector<fs::path> packages;
        if (fs::exists(apps)) {
            for (const auto &entry : fs::directory_iterator(apps)) {
                if (!entry.path().filename().string().starts_with('.'))
                    packages.push_back(entry.path());
            }
        }
        std::ranges::sort(packages);

        bool found = false;
        for (const auto &app : packages) {
            try {
                const auto manifest = installed_manifest(app);
                if (!manifest) continue;
                std::cout << manifest->id << '\t' << manifest->version
                          << '\t' << manifest->name << '\n';
                found = true;
            } catch (const std::runtime_error &error) {
                std::cerr << "bnd: " << app.filename().string() << ": " << error.what() << '\n';
            }
        }
        if (!found) std::cout << "Нет пакетов для отображения.\n";
        return;
    }

    if (action == "info") {
        if (args.size() != 2) fail("использование: bnd info ID");

        const auto id = package_id(args[1]);
        const auto app = apps / id;
        const auto manifest = installed_manifest(app);
        if (!manifest) fail("пакет не установлен: " + id);

        std::cout << "ID: " << manifest->id << '\n'
                  << "Название: " << manifest->name << '\n'
                  << "Версия: " << manifest->version << '\n'
                  << "Тип: " << manifest->kind << '\n'
                  << "Каталог: " << app.string() << '\n'
                  << "Файл запуска: " << (app / manifest->entry).string() << '\n';
        return;
    }

    if (action == "inspect" || action == "run" || action == "remove") {
        if (args.size() != 2) fail("ожидается один аргумент для " + action);
        if (action == "inspect") {
            Bundle bundle(args[1]);
            auto manifest = bundle.manifest();
            const auto destination = apps / manifest.id;
            json_object_set_boolean_member(manifest.json.get(), "installed", fs::is_directory(destination));
            const auto metadata = destination / ".bnd-manifest.json";
            if (fs::is_regular_file(metadata)) {
                const auto installed = parse_manifest(read_manifest_file(metadata));
                json_object_set_string_member(manifest.json.get(), "installed_version", installed.version.c_str());
            }
            std::cout << json_text(manifest.json.get()) << '\n';
        } else if (action == "run") {
            launch(base, package_id(args[1]));
        } else {
            const auto id = package_id(args[1]);
            fs::create_directories(locks);
            const Fd lock(locks / (id + ".lock"), O_CREAT | O_RDWR | O_NOFOLLOW);
            if (flock(lock.get(), LOCK_EX | LOCK_NB) != 0) system_fail("пакет занят");
            if (!fs::is_directory(apps / id)) fail("пакет не установлен");
            fs::remove_all(apps / id);
            fs::remove(base / "applications" / ("bnd-" + id + ".desktop"));
            fs::remove(base / "bnd/nix" / id);
            std::cout << "Удалён: " << id << '\n';
        }
        return;
    }

    if (action != "install") fail("неизвестная команда: " + action);
    std::string archive, expected_id, expected_version;
    std::optional<std::string> expected_digest;
    bool gui = false, dry_run = false, manual_deps = false, options = true;
    for (size_t i = 1; i < args.size(); ++i) {
        const auto &arg = args[i];
        if (options && arg == "--") options = false;
        else if (options && arg == "--gui") gui = true;
        else if (options && arg == "--dry-run") dry_run = true;
        else if (options && arg == "--manual-deps") manual_deps = true;
        else if (options && arg == "--sha256") {
            if (++i == args.size()) fail("пропущено значение для --sha256");
            expected_digest = normalize_checksum(args[i]);
        }
        else if (options && (arg == "--expected-id" || arg == "--expected-version")) {
            if (++i == args.size()) fail("пропущено значение для " + arg);
            (arg == "--expected-id" ? expected_id : expected_version) = args[i];
        } else if (!archive.empty() || (options && arg.starts_with('-'))) {
            fail("неизвестный аргумент: " + arg);
        } else {
            archive = arg;
        }
    }
    if (archive.empty()) fail("укажи архив .bnd");
    if (gui && dry_run) fail("используй только один из флагов --gui и --dry-run");
    if (gui && manual_deps) fail("--manual-deps доступен только при установке из терминала");
    if (!expected_digest) expected_digest = checksum_sidecar(archive);
    Bundle bundle(archive, expected_digest);
    const auto manifest = bundle.manifest();
    if ((!expected_id.empty() && manifest.id != expected_id) ||
        (!expected_version.empty() && manifest.version != expected_version))
        fail("пакет изменился после открытия карточки");
    if (dry_run) {
        preview_install(manifest, base, manual_deps);
        return;
    }
    fs::create_directories(locks);
    const Fd lock(locks / (manifest.id + ".lock"), O_CREAT | O_RDWR | O_NOFOLLOW);
    if (flock(lock.get(), LOCK_EX | LOCK_NB) != 0) system_fail("пакет занят");
    install_bundle(base, bundle, manifest, gui, manual_deps);
}

int main(int argc, char **argv) {
    try {
        run(Strings(argv + 1, argv + argc));
    } catch (const std::exception &error) {
        std::cerr << "bnd: " << error.what() << '\n';
        return 1;
    }
}
