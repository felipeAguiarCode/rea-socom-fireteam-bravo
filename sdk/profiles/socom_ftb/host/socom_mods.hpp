#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace socom {

// Declarative mod loader (docs/09-modding.md, ADR-0007). A mod is a folder
// %LOCALAPPDATA%\SOCOM-FTB\<variant>\mods\<id>\ with a mod.ini manifest and
// any of these resources:
//   textures\      texture pack (socom_texture_packs.hpp)      permission textures
//   hud.ini        HUD preset, same keys as config\hud.ini      permission hud
//   settings.ini   settings preset, same keys as settings.ini   permission config
//   data\...       file overrides for allowlisted game paths    permission data
// No code is ever loaded: a manifest asking for "code", or any executable or
// script file inside the folder, rejects the mod (REQ-MOD-007).
//
// config\mods.ini holds the player's order and on/off choices; it is written
// atomically and the previous list is kept as mods.ini.bak (rollback).
// Changes apply at the next start. Safe mode never opens mods\.

inline constexpr std::uint32_t kModApiVersion = 1u;

struct ModInfo {
    std::string id;
    std::string name;
    std::string version;
    std::string author;
    std::string license;
    std::filesystem::path folder;
    int priority{};
    bool enabled{true};       // the player's choice (mods.ini)
    bool active{};            // enabled and valid: applied this session
    std::string problem;      // why it is not active (empty when active or just disabled)
    bool has_textures{};
    bool has_hud{};
    bool has_settings{};
    std::size_t data_files{};
};

struct ModLoadReport {
    bool safe_mode{};
    std::vector<ModInfo> mods;            // load order; later wins
    std::vector<std::string> conflicts;   // "<resource>: <winner> over <loser>"
    std::size_t data_overrides{};
    std::uint64_t plan_hash{};            // same mods + order -> same hash (TEST-MOD-001)
};

// Reads the manifests and the active list and decides the load plan. Call
// once, before the configuration (settings presets are a config layer).
const ModLoadReport &mods_scan(bool safe_mode);
[[nodiscard]] const ModLoadReport &mods_report();

// Builds the read-only VFS overlay of the active mods' data\ files against
// the game folder (after it is known).
void mods_build_overlay(const std::filesystem::path &game_root);

// A game file path as the HLE resolved it (<game_root>/PSP_GAME/...) -> the
// active mod's replacement, or the same path when no mod overrides it.
[[nodiscard]] std::filesystem::path mod_overlay_resolve(const std::filesystem::path &native_path);

// Active mods' resources, in load order.
[[nodiscard]] std::vector<std::filesystem::path> mod_texture_folders();
[[nodiscard]] std::vector<std::filesystem::path> mod_hud_presets();
[[nodiscard]] std::vector<std::filesystem::path> mod_settings_presets();

// Player's choices, saved for the next start.
bool mods_set_enabled(const std::string &id, bool enabled, std::string *error = nullptr);
bool mods_move(const std::string &id, int delta, std::string *error = nullptr);
bool mods_rollback(std::string *error = nullptr);
// The list as it will load at the next start (choices made this session).
[[nodiscard]] std::vector<ModInfo> mods_pending_list();

// Game paths a data\ override may replace (relative to the game folder,
// forward slashes, case-insensitive). Formats not decoded yet are excluded.
[[nodiscard]] bool mod_data_path_allowed(const std::string &relative_path);

// Testable core: plan a mods folder + list file without touching globals.
[[nodiscard]] ModLoadReport plan_mods(const std::filesystem::path &mods_folder,
                                      const std::filesystem::path &list_file, bool safe_mode);

} // namespace socom
