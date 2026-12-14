#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace socom {

enum class GameRootSource {
    None,             // nothing found: the caller runs the import dialog
    CommandLine,      // socom-ftb <game_root> | <BOOT.BIN> [game_root]
    Settings,         // [Game] Root= in the player's settings.ini
    Imported,         // %LOCALAPPDATA%\SOCOM-FTB\<variant>\game (in-app import)
    PspDataBesideExe, // legacy <exe_dir>\PSP_DATA
};

struct BootstrapPaths {
    std::filesystem::path psp_executable;
    std::filesystem::path game_root;
    GameRootSource source{GameRootSource::None};
    // socom-ftb <file.iso> (or an ISO dropped on the executable): import it.
    std::filesystem::path iso_to_import;
};

[[nodiscard]] const char *game_root_source_name(GameRootSource source) noexcept;

// Resolution order: positional command-line arguments, then the configured
// root, then the default import location, then the legacy PSP_DATA folder
// beside the executable. Never the current directory, never a path baked into
// the build. `positional` excludes the program name and --options.
[[nodiscard]] BootstrapPaths resolve_bootstrap_paths(
    const std::vector<std::filesystem::path> &positional,
    const std::filesystem::path &executable_directory,
    const std::filesystem::path &configured_root);

// The BOOT.BIN below a game root.
[[nodiscard]] std::filesystem::path boot_bin_path(const std::filesystem::path &game_root);

} // namespace socom
