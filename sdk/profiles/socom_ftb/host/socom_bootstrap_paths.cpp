#include "socom_bootstrap_paths.hpp"

#include "socom_player_paths.hpp"

#include <algorithm>
#include <cctype>
#include <system_error>

namespace socom {
namespace {

bool has_boot_bin(const std::filesystem::path &root) {
    std::error_code error;
    return !root.empty() && std::filesystem::is_regular_file(boot_bin_path(root), error);
}

bool is_iso_file(const std::filesystem::path &path) {
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    std::error_code error;
    return extension == ".iso" && std::filesystem::is_regular_file(path, error);
}

} // namespace

const char *game_root_source_name(GameRootSource source) noexcept {
    switch (source) {
    case GameRootSource::None: return "none";
    case GameRootSource::CommandLine: return "command line";
    case GameRootSource::Settings: return "settings.ini [Game] Root";
    case GameRootSource::Imported: return "imported game folder";
    case GameRootSource::PspDataBesideExe: return "PSP_DATA beside the executable";
    }
    return "unknown";
}

std::filesystem::path boot_bin_path(const std::filesystem::path &game_root) {
    return game_root / "PSP_GAME" / "SYSDIR" / "BOOT.BIN";
}

BootstrapPaths resolve_bootstrap_paths(const std::vector<std::filesystem::path> &positional,
                                       const std::filesystem::path &executable_directory,
                                       const std::filesystem::path &configured_root) {
    if (!positional.empty()) {
        const std::filesystem::path &first = positional[0];
        if (positional.size() == 1u && is_iso_file(first)) {
            BootstrapPaths paths;
            paths.iso_to_import = first;
            return paths;
        }
        std::error_code error;
        // A single directory argument is the game root (the folder holding
        // PSP_GAME/), which is what the import and prepare_game.py produce.
        if (positional.size() == 1u && std::filesystem::is_directory(first, error))
            return {boot_bin_path(first), first, GameRootSource::CommandLine, {}};
        std::filesystem::path root;
        if (positional.size() >= 2u) {
            root = positional[1];
        } else {
            // <root>/PSP_GAME/SYSDIR/BOOT.BIN -> <root>
            root = first.parent_path().parent_path();
            if (root.filename() == "PSP_GAME") root = root.parent_path();
        }
        return {first, root, GameRootSource::CommandLine, {}};
    }
    if (has_boot_bin(configured_root))
        return {boot_bin_path(configured_root), configured_root, GameRootSource::Settings, {}};
    if (const std::filesystem::path imported = imported_game_root(); has_boot_bin(imported))
        return {boot_bin_path(imported), imported, GameRootSource::Imported, {}};
    if (const std::filesystem::path legacy = executable_directory / "PSP_DATA"; has_boot_bin(legacy))
        return {boot_bin_path(legacy), legacy, GameRootSource::PspDataBesideExe, {}};
    return {};
}

} // namespace socom
