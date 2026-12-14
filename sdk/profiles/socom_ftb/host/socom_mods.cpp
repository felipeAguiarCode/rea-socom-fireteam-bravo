#include "socom_mods.hpp"

#include "socom_player_paths.hpp"
#include "socom_runtime_log.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <unordered_map>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace socom {
namespace {

constexpr std::uintmax_t kMaxManifestBytes = 64u * 1024u;
constexpr std::size_t kMaxFilesPerMod = 50000u;
constexpr std::uintmax_t kMaxDataFileBytes = 512ull << 20u;

std::string trim(std::string text) {
    const auto space = [](unsigned char ch) { return std::isspace(ch) != 0; };
    text.erase(text.begin(), std::find_if_not(text.begin(), text.end(), space));
    text.erase(std::find_if_not(text.rbegin(), text.rend(), space).base(), text.end());
    return text;
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return text;
}

std::vector<std::string> split_list(const std::string &text) {
    std::vector<std::string> items;
    std::string item;
    std::istringstream stream(text);
    while (std::getline(stream, item, ',')) {
        item = trim(item);
        if (!item.empty()) items.push_back(item);
    }
    return items;
}

// Ordered INI: sections of (key, value) in file order.
using IniSection = std::vector<std::pair<std::string, std::string>>;
using Ini = std::map<std::string, IniSection>;

bool read_ini(const std::filesystem::path &path, Ini &ini, std::uintmax_t max_bytes) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return false;
    if (std::filesystem::file_size(path, ec) > max_bytes || ec) return false;
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::string line;
    std::string section;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() >= 3u && static_cast<unsigned char>(line[0]) == 0xEFu) line.erase(0u, 3u);
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = lower(trim(line.substr(1u, line.size() - 2u)));
            ini[section];
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        ini[section].emplace_back(trim(line.substr(0u, equals)), trim(line.substr(equals + 1u)));
    }
    return true;
}

std::string ini_value(const Ini &ini, const std::string &section, const std::string &key) {
    const auto found = ini.find(section);
    if (found == ini.end()) return {};
    for (const auto &[name, value] : found->second)
        if (lower(name) == lower(key)) return value;
    return {};
}

bool valid_id(const std::string &id) {
    if (id.empty() || id.size() > 64u) return false;
    return std::all_of(id.begin(), id.end(), [](unsigned char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' || ch == '-';
    });
}

// SemVer core (major.minor.patch); pre-release tags compare as lower.
bool parse_version(const std::string &text, std::array<int, 3> &out, bool &prerelease) {
    out = {0, 0, 0};
    prerelease = text.find('-') != std::string::npos;
    std::istringstream stream(text.substr(0u, text.find('-')));
    std::string part;
    for (int index = 0; index < 3; ++index) {
        if (!std::getline(stream, part, '.') || part.empty() ||
            !std::all_of(part.begin(), part.end(), [](unsigned char ch) { return std::isdigit(ch) != 0; }))
            return false;
        out[static_cast<std::size_t>(index)] = std::stoi(part);
    }
    return true;
}

int compare_versions(const std::string &a, const std::string &b) {
    std::array<int, 3> va{}, vb{};
    bool pa = false, pb = false;
    if (!parse_version(a, va, pa) || !parse_version(b, vb, pb)) return 0;
    if (va != vb) return va < vb ? -1 : 1;
    if (pa != pb) return pa ? -1 : 1;
    return 0;
}

bool is_reparse_point(const std::filesystem::path &path) {
#if defined(_WIN32)
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0u;
#else
    std::error_code ec;
    return std::filesystem::is_symlink(path, ec);
#endif
}

bool executable_extension(const std::filesystem::path &path) {
    static const std::set<std::string> kCode = {".dll", ".exe", ".com", ".bat", ".cmd", ".ps1", ".psm1", ".vbs",
                                                ".js",  ".jse", ".wsf", ".msi", ".scr", ".lua", ".py",  ".sys",
                                                ".cpl", ".ocx", ".asi", ".reg", ".lnk", ".hta"};
    return kCode.count(lower(path.extension().string())) != 0u;
}

bool reserved_windows_name(const std::string &name) {
    static const std::set<std::string> kReserved = {"con", "prn", "aux", "nul", "com1", "com2", "com3", "com4",
                                                    "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2",
                                                    "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
    return kReserved.count(lower(std::filesystem::path(name).stem().string())) != 0u;
}

struct ScannedMod {
    ModInfo info;
    std::vector<std::string> requires_;   // "id" or "id>=x.y.z"
    std::vector<std::string> conflicts;
    // data\ files: relative game path (lower case) -> file
    std::vector<std::pair<std::string, std::filesystem::path>> data;
    std::vector<std::string> texture_names;  // lower-case file names, for conflict reports
};

// Validates one mod folder (REQ-MOD-001/007/009). Returns false with
// info.problem set when the mod cannot be used.
bool scan_mod(const std::filesystem::path &folder, ScannedMod &mod) {
    ModInfo &info = mod.info;
    info.folder = folder;
    info.id = folder.filename().string();
    if (is_reparse_point(folder)) {
        info.problem = "the mod folder is a link";
        return false;
    }
    Ini manifest;
    if (!read_ini(folder / "mod.ini", manifest, kMaxManifestBytes)) {
        info.problem = "missing or unreadable mod.ini";
        return false;
    }
    const std::string id = ini_value(manifest, "mod", "Id");
    info.name = ini_value(manifest, "mod", "Name");
    info.version = ini_value(manifest, "mod", "Version");
    info.author = ini_value(manifest, "mod", "Author");
    info.license = ini_value(manifest, "mod", "License");
    if (info.name.empty()) info.name = info.id;
    if (!valid_id(id) || id != info.id) {
        info.problem = "Id must be lower case [a-z0-9._-], at most 64 characters, and equal the folder name";
        return false;
    }
    std::array<int, 3> parsed{};
    bool prerelease = false;
    if (!parse_version(info.version, parsed, prerelease)) {
        info.problem = "Version is not SemVer (e.g. 1.0.0)";
        return false;
    }
    if (info.license.empty()) {
        info.problem = "License is required";
        return false;
    }
    const std::string api = ini_value(manifest, "mod", "ApiVersion");
    if (api.empty() || !std::all_of(api.begin(), api.end(), [](unsigned char ch) { return std::isdigit(ch) != 0; }) ||
        std::stoul(api) == 0u) {
        info.problem = "ApiVersion is required (1)";
        return false;
    }
    if (std::stoul(api) > kModApiVersion) {
        info.problem = "needs mod API " + api + "; this version supports " + std::to_string(kModApiVersion);
        return false;
    }
    if (lower(ini_value(manifest, "mod", "Variant")) != kVariantId) {
        info.problem = std::string("Variant must be ") + kVariantId;
        return false;
    }
    if (const std::string boot = lower(ini_value(manifest, "mod", "BootSha256")); !boot.empty() && boot != kVariantBootSha256) {
        info.problem = "made for another BOOT.BIN";
        return false;
    }
    if (const std::string priority = ini_value(manifest, "mod", "Priority"); !priority.empty()) {
        try {
            info.priority = std::clamp(std::stoi(priority), -1000000, 1000000);
        } catch (...) {
            info.problem = "Priority must be an integer";
            return false;
        }
    }
    std::set<std::string> permissions;
    for (const std::string &permission : split_list(lower(ini_value(manifest, "mod", "Permissions")))) {
        if (permission == "code") {
            info.problem = "asks for permission 'code': executable mods are not supported";
            return false;
        }
        if (permission != "textures" && permission != "hud" && permission != "config" && permission != "data") {
            info.problem = "unknown permission '" + permission + "'";
            return false;
        }
        permissions.insert(permission);
    }
    for (const std::string &item : split_list(ini_value(manifest, "mod", "Requires"))) mod.requires_.push_back(lower(item));
    for (const std::string &item : split_list(ini_value(manifest, "mod", "Conflicts"))) mod.conflicts.push_back(lower(item));

    // Walk every file once: no links, no code, bounded size.
    std::error_code ec;
    std::size_t files = 0u;
    for (auto it = std::filesystem::recursive_directory_iterator(folder, ec);
         it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) {
            info.problem = "cannot read the mod folder";
            return false;
        }
        const std::filesystem::path &path = it->path();
        if (is_reparse_point(path)) {
            info.problem = "contains a link or junction: " + path.lexically_relative(folder).generic_string();
            return false;
        }
        if (reserved_windows_name(path.filename().string()) || path.filename().string().find(':') != std::string::npos) {
            info.problem = "contains a reserved file name: " + path.lexically_relative(folder).generic_string();
            return false;
        }
        if (!it->is_regular_file(ec)) continue;
        if (++files > kMaxFilesPerMod) {
            info.problem = "more than 50000 files";
            return false;
        }
        if (executable_extension(path)) {
            info.problem = "contains a program or script (" + path.filename().string() + "); mods cannot run code";
            return false;
        }
    }

    const std::filesystem::path textures = folder / "textures";
    info.has_textures = std::filesystem::is_directory(textures, ec);
    info.has_hud = std::filesystem::is_regular_file(folder / "hud.ini", ec);
    info.has_settings = std::filesystem::is_regular_file(folder / "settings.ini", ec);
    const std::filesystem::path data = folder / "data";
    const bool has_data = std::filesystem::is_directory(data, ec);
    const auto require = [&](bool used, const char *permission, const char *what) {
        if (used && permissions.count(permission) == 0u) {
            info.problem = std::string(what) + " needs permission '" + permission + "'";
            return false;
        }
        return true;
    };
    if (!require(info.has_textures, "textures", "textures\\") || !require(info.has_hud, "hud", "hud.ini") ||
        !require(info.has_settings, "config", "settings.ini") || !require(has_data, "data", "data\\"))
        return false;

    if (info.has_textures) {
        for (auto it = std::filesystem::recursive_directory_iterator(textures, ec);
             it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (it->is_regular_file(ec) && lower(it->path().extension().string()) == ".png")
                mod.texture_names.push_back(lower(it->path().filename().string()));
        }
    }
    if (has_data) {
        for (auto it = std::filesystem::recursive_directory_iterator(data, ec);
             it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (!it->is_regular_file(ec)) continue;
            const std::string relative = it->path().lexically_relative(data).generic_string();
            if (relative.empty() || relative.rfind("..", 0u) == 0u || relative.find(':') != std::string::npos) {
                info.problem = "data\\ path escapes the mod folder";
                return false;
            }
            if (!mod_data_path_allowed(relative)) {
                info.problem = "data\\" + relative + " is not a replaceable game file";
                return false;
            }
            if (std::filesystem::file_size(it->path(), ec) > kMaxDataFileBytes) {
                info.problem = "data\\" + relative + " is larger than 512 MiB";
                return false;
            }
            mod.data.emplace_back(lower(relative), it->path());
        }
        info.data_files = mod.data.size();
    }
    return true;
}

struct ModsState {
    std::mutex mutex;
    ModLoadReport report;
    std::vector<ScannedMod> scanned;  // same order as report.mods
    std::unordered_map<std::string, std::filesystem::path> overlay;  // lower relative game path -> file
    std::filesystem::path game_root;
    std::filesystem::path list_file;
    // Pending choices for the next start: (id, enabled) in order.
    std::vector<std::pair<std::string, bool>> pending;
    bool scanned_once{};
};

ModsState &state() {
    static ModsState s;
    return s;
}

std::uint64_t fnv_text(std::uint64_t hash, const std::string &text) {
    for (const unsigned char ch : text) {
        hash ^= ch;
        hash *= 0x100000001B3ull;
    }
    return hash;
}

ModLoadReport plan_from_scan(const std::filesystem::path &mods_folder, const std::filesystem::path &list_file,
                             bool safe_mode, std::vector<ScannedMod> *scanned_out) {
    ModLoadReport report;
    report.safe_mode = safe_mode;
    if (safe_mode) return report;  // never opens mods\ (TEST-MOD-005)
    std::error_code ec;
    if (!std::filesystem::is_directory(mods_folder, ec)) return report;

    std::vector<ScannedMod> mods;
    std::vector<std::filesystem::path> folders;
    for (const auto &entry : std::filesystem::directory_iterator(mods_folder, ec))
        if (entry.is_directory(ec)) folders.push_back(entry.path());
    std::sort(folders.begin(), folders.end());
    for (const std::filesystem::path &folder : folders) {
        ScannedMod mod;
        if (!scan_mod(folder, mod)) mod.info.active = false;
        else mod.info.active = true;  // provisional: still needs the list, dependencies and conflicts
        mods.push_back(std::move(mod));
    }

    // Player's order and on/off.
    Ini list;
    std::vector<std::pair<std::string, bool>> choices;
    if (read_ini(list_file, list, 1u << 20u)) {
        for (const auto &[id, value] : list["mods"]) {
            const std::string v = lower(value);
            choices.emplace_back(lower(id), !(v == "off" || v == "0" || v == "false" || v == "no"));
        }
    }
    std::vector<ScannedMod> ordered;
    for (const auto &[id, enabled] : choices) {
        const auto found = std::find_if(mods.begin(), mods.end(), [&](const ScannedMod &m) { return m.info.id == id; });
        if (found == mods.end()) continue;
        found->info.enabled = enabled;
        ordered.push_back(std::move(*found));
        mods.erase(found);
    }
    // New mods: by priority (higher first), then id; enabled by default.
    std::sort(mods.begin(), mods.end(), [](const ScannedMod &a, const ScannedMod &b) {
        if (a.info.priority != b.info.priority) return a.info.priority > b.info.priority;
        return a.info.id < b.info.id;
    });
    for (ScannedMod &mod : mods) ordered.push_back(std::move(mod));

    const auto find_index = [&](const std::string &id) -> int {
        for (std::size_t index = 0; index < ordered.size(); ++index)
            if (ordered[index].info.id == id) return static_cast<int>(index);
        return -1;
    };
    // Dependencies and conflicts, iterated until stable: disabling one mod can
    // break the dependencies of another.
    for (ScannedMod &mod : ordered)
        if (!mod.info.enabled) mod.info.active = false;
    bool changed = true;
    while (changed) {
        changed = false;
        for (ScannedMod &mod : ordered) {
            if (!mod.info.active) continue;
            for (const std::string &requirement : mod.requires_) {
                const std::size_t at = requirement.find(">=");
                const std::string id = trim(requirement.substr(0u, at));
                const std::string minimum = at == std::string::npos ? std::string{} : trim(requirement.substr(at + 2u));
                const int index = find_index(id);
                std::string why;
                if (index < 0) why = "requires " + id + ", which is not installed";
                else if (!ordered[static_cast<std::size_t>(index)].info.active) why = "requires " + id + ", which is not active";
                else if (!minimum.empty() && compare_versions(ordered[static_cast<std::size_t>(index)].info.version, minimum) < 0)
                    why = "requires " + id + " " + minimum + " or newer";
                if (!why.empty()) {
                    mod.info.active = false;
                    mod.info.problem = why;
                    changed = true;
                    break;
                }
            }
            if (!mod.info.active) continue;
            for (const std::string &other : mod.conflicts) {
                const int index = find_index(other);
                if (index >= 0 && ordered[static_cast<std::size_t>(index)].info.active) {
                    mod.info.active = false;
                    mod.info.problem = "incompatible with " + other;
                    changed = true;
                    break;
                }
            }
        }
    }
    // Dependencies load first (stable). A cycle disables every mod in it.
    std::vector<ScannedMod> final_order;
    std::set<std::string> placed;
    std::set<std::string> visiting;
    std::function<bool(std::size_t)> place = [&](std::size_t index) -> bool {
        ScannedMod &mod = ordered[index];
        if (placed.count(mod.info.id) != 0u) return true;
        if (visiting.count(mod.info.id) != 0u) return false;
        visiting.insert(mod.info.id);
        bool ok = true;
        if (mod.info.active) {
            for (const std::string &requirement : mod.requires_) {
                const int dependency = find_index(trim(requirement.substr(0u, requirement.find(">="))));
                if (dependency >= 0 && !place(static_cast<std::size_t>(dependency))) ok = false;
            }
        }
        visiting.erase(mod.info.id);
        if (!ok) {
            mod.info.active = false;
            mod.info.problem = "dependency cycle";
        }
        if (placed.insert(mod.info.id).second) final_order.push_back(mod);
        return ok;
    };
    for (std::size_t index = 0; index < ordered.size(); ++index) (void)place(index);
    // A dependent of a cycle member was placed before the member failed.
    for (ScannedMod &mod : final_order) {
        if (!mod.info.active) continue;
        for (const std::string &requirement : mod.requires_) {
            const std::string id = trim(requirement.substr(0u, requirement.find(">=")));
            const auto dependency = std::find_if(final_order.begin(), final_order.end(),
                                                 [&](const ScannedMod &m) { return m.info.id == id; });
            if (dependency == final_order.end() || !dependency->info.active) {
                mod.info.active = false;
                mod.info.problem = "requires " + id + ", which is not active";
            }
        }
    }

    // Conflicts between active mods: later wins (data paths, texture names).
    std::unordered_map<std::string, std::string> data_owner;
    std::unordered_map<std::string, std::string> texture_owner;
    report.plan_hash = 0xCBF29CE484222325ull;
    for (const ScannedMod &mod : final_order) {
        report.plan_hash = fnv_text(report.plan_hash, mod.info.id + "@" + mod.info.version + (mod.info.active ? ":on;" : ":off;"));
        if (!mod.info.active) continue;
        for (const auto &[path, file] : mod.data) {
            if (const auto found = data_owner.find(path); found != data_owner.end())
                report.conflicts.push_back("data/" + path + ": " + mod.info.id + " over " + found->second);
            data_owner[path] = mod.info.id;
        }
        for (const std::string &name : mod.texture_names) {
            if (const auto found = texture_owner.find(name); found != texture_owner.end() && found->second != mod.info.id)
                report.conflicts.push_back("texture " + name + ": " + mod.info.id + " over " + found->second);
            texture_owner[name] = mod.info.id;
        }
    }
    report.data_overrides = data_owner.size();
    for (const ScannedMod &mod : final_order) report.mods.push_back(mod.info);
    if (scanned_out != nullptr) *scanned_out = std::move(final_order);
    return report;
}

bool write_list(const std::filesystem::path &path, const std::vector<std::pair<std::string, bool>> &list,
                std::string *error) {
    std::ostringstream text;
    text << "; SOCOM FTB PC mod list: load order (later wins) and on/off.\r\n"
         << "; Written by the game; the previous list is mods.ini.bak.\r\n"
         << "[Meta]\r\nSchemaVersion=1\r\n\r\n[Mods]\r\n";
    for (const auto &[id, enabled] : list) text << id << '=' << (enabled ? "on" : "off") << "\r\n";
    const std::string content = text.str();
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::filesystem::path temporary = path;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output.write(content.data(), static_cast<std::streamsize>(content.size()));
        if (!output) {
            if (error != nullptr) *error = "cannot write " + temporary.string();
            return false;
        }
    }
    std::filesystem::path backup = path;
    backup += ".bak";
#if defined(_WIN32)
    const bool ok = std::filesystem::exists(path, ec)
        ? ReplaceFileW(path.c_str(), temporary.c_str(), backup.c_str(), REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr) != 0
        : MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    if (std::filesystem::exists(path, ec)) std::filesystem::copy_file(path, backup, std::filesystem::copy_options::overwrite_existing, ec);
    std::filesystem::rename(temporary, path, ec);
    const bool ok = !ec;
#endif
    if (!ok && error != nullptr) *error = "cannot replace " + path.string();
    return ok;
}

} // namespace

bool mod_data_path_allowed(const std::string &relative_path) {
    // SPIKE-MOD-002, first allowlist: the five full-motion videos, read by
    // file name and decoded by the host (sceMpeg + FFmpeg). ZDB/BNK/ZAR/TEX
    // containers are not decoded yet and cannot be replaced.
    const std::string path = lower(relative_path);
    static const std::string kMovies = "psp_game/usrdir/run/movies/common/";
    if (path.rfind(kMovies, 0u) != 0u) return false;
    const std::string name = path.substr(kMovies.size());
    return name.find('/') == std::string::npos && name.size() > 4u && name.substr(name.size() - 4u) == ".pmf";
}

ModLoadReport plan_mods(const std::filesystem::path &mods_folder, const std::filesystem::path &list_file,
                        bool safe_mode) {
    return plan_from_scan(mods_folder, list_file, safe_mode, nullptr);
}

const ModLoadReport &mods_scan(bool safe_mode) {
    ModsState &s = state();
    std::lock_guard lock(s.mutex);
    s.list_file = player_data_root() / "config" / "mods.ini";
    s.report = plan_from_scan(player_data_root() / "mods", s.list_file, safe_mode, &s.scanned);
    s.pending.clear();
    for (const ModInfo &mod : s.report.mods) s.pending.emplace_back(mod.id, mod.enabled);
    s.scanned_once = true;
    return s.report;
}

const ModLoadReport &mods_report() { return state().report; }

void mods_build_overlay(const std::filesystem::path &game_root) {
    ModsState &s = state();
    std::lock_guard lock(s.mutex);
    s.game_root = game_root;
    s.overlay.clear();
    for (const ScannedMod &mod : s.scanned) {
        if (!mod.info.active) continue;
        for (const auto &[path, file] : mod.data) s.overlay[path] = file;  // later wins
    }
    std::ostringstream line;
    line << "mods: " << s.report.mods.size() << " found, "
         << std::count_if(s.report.mods.begin(), s.report.mods.end(), [](const ModInfo &m) { return m.active; })
         << " active, " << s.overlay.size() << " data override(s), plan " << std::hex << s.report.plan_hash
         << (s.report.safe_mode ? " (safe mode: mods folder not read)" : "");
    runtime_log_line(line.str());
    for (const ModInfo &mod : s.report.mods) {
        std::string status = mod.active ? "active" : (!mod.enabled ? "off" : "rejected: " + mod.problem);
        runtime_log_line("mod " + mod.id + " " + mod.version + " (" + mod.license + "): " + status);
    }
    for (const std::string &conflict : s.report.conflicts) runtime_log_line("mod conflict: " + conflict);
}

std::filesystem::path mod_overlay_resolve(const std::filesystem::path &native_path) {
    ModsState &s = state();
    if (s.overlay.empty() || s.game_root.empty()) return native_path;
    const std::filesystem::path relative = native_path.lexically_normal().lexically_relative(s.game_root.lexically_normal());
    if (relative.empty() || relative.native().starts_with(std::filesystem::path("..").native())) return native_path;
    std::lock_guard lock(s.mutex);
    const auto found = s.overlay.find(lower(relative.generic_string()));
    return found == s.overlay.end() ? native_path : found->second;
}

std::vector<std::filesystem::path> mod_texture_folders() {
    ModsState &s = state();
    std::lock_guard lock(s.mutex);
    std::vector<std::filesystem::path> folders;
    for (const ScannedMod &mod : s.scanned)
        if (mod.info.active && mod.info.has_textures) folders.push_back(mod.info.folder / "textures");
    return folders;
}

std::vector<std::filesystem::path> mod_hud_presets() {
    ModsState &s = state();
    std::lock_guard lock(s.mutex);
    std::vector<std::filesystem::path> files;
    for (const ScannedMod &mod : s.scanned)
        if (mod.info.active && mod.info.has_hud) files.push_back(mod.info.folder / "hud.ini");
    return files;
}

std::vector<std::filesystem::path> mod_settings_presets() {
    ModsState &s = state();
    std::lock_guard lock(s.mutex);
    std::vector<std::filesystem::path> files;
    for (const ScannedMod &mod : s.scanned)
        if (mod.info.active && mod.info.has_settings) files.push_back(mod.info.folder / "settings.ini");
    return files;
}

bool mods_set_enabled(const std::string &id, bool enabled, std::string *error) {
    ModsState &s = state();
    std::lock_guard lock(s.mutex);
    if (s.report.safe_mode) {
        if (error != nullptr) *error = "safe mode";
        return false;
    }
    const auto found = std::find_if(s.pending.begin(), s.pending.end(), [&](const auto &item) { return item.first == id; });
    if (found == s.pending.end()) {
        if (error != nullptr) *error = "unknown mod " + id;
        return false;
    }
    found->second = enabled;
    return write_list(s.list_file, s.pending, error);
}

bool mods_move(const std::string &id, int delta, std::string *error) {
    ModsState &s = state();
    std::lock_guard lock(s.mutex);
    if (s.report.safe_mode) {
        if (error != nullptr) *error = "safe mode";
        return false;
    }
    const auto found = std::find_if(s.pending.begin(), s.pending.end(), [&](const auto &item) { return item.first == id; });
    if (found == s.pending.end()) return false;
    const auto index = static_cast<std::ptrdiff_t>(found - s.pending.begin());
    const std::ptrdiff_t target = std::clamp<std::ptrdiff_t>(index + delta, 0, static_cast<std::ptrdiff_t>(s.pending.size()) - 1);
    if (target == index) return true;
    std::swap(s.pending[static_cast<std::size_t>(index)], s.pending[static_cast<std::size_t>(target)]);
    return write_list(s.list_file, s.pending, error);
}

bool mods_rollback(std::string *error) {
    ModsState &s = state();
    std::lock_guard lock(s.mutex);
    std::filesystem::path backup = s.list_file;
    backup += ".bak";
    Ini list;
    if (!read_ini(backup, list, 1u << 20u)) {
        if (error != nullptr) *error = "no previous list";
        return false;
    }
    std::vector<std::pair<std::string, bool>> previous;
    for (const auto &[id, value] : list["mods"]) {
        const std::string v = lower(value);
        previous.emplace_back(lower(id), !(v == "off" || v == "0" || v == "false" || v == "no"));
    }
    // Mods installed since the backup keep their current state at the end.
    for (const auto &item : s.pending)
        if (std::none_of(previous.begin(), previous.end(), [&](const auto &p) { return p.first == item.first; }))
            previous.push_back(item);
    s.pending = previous;
    return write_list(s.list_file, s.pending, error);
}

std::vector<ModInfo> mods_pending_list() {
    ModsState &s = state();
    std::lock_guard lock(s.mutex);
    std::vector<ModInfo> list;
    for (const auto &[id, enabled] : s.pending) {
        const auto found = std::find_if(s.report.mods.begin(), s.report.mods.end(), [&](const ModInfo &m) { return m.id == id; });
        if (found == s.report.mods.end()) continue;
        ModInfo info = *found;
        info.enabled = enabled;
        list.push_back(std::move(info));
    }
    return list;
}

} // namespace socom
