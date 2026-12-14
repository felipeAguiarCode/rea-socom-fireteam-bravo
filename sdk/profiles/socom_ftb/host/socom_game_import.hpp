#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace socom {

struct GameImportProgress {
    std::uint64_t done_bytes{};
    std::uint64_t total_bytes{};
    const char *phase{""};  // "Checking image", "Copying", "Verifying"
};

struct GameImportResult {
    bool ok{};
    bool cancelled{};
    std::string error;
    std::string iso_sha256;
    bool iso_known{};       // the exact validated dump (kVariantIsoSha256)
    std::string boot_sha256;
    std::uint64_t files{};
    std::uint64_t bytes{};
};

// Copies PSP_GAME/ (without the firmware updater under SYSDIR/UPDATE) out of
// the user's own ISO9660 image into `destination`, the same tree
// tools/prepare_game.py produces. The image is opened read-only with shared
// read access and is never written; its size and timestamp are compared before
// and after. Files land in "<destination>.partial" first and the folder is
// renamed into place only after BOOT.BIN matched the validated variant, so an
// interrupted import never leaves a half-copied game behind.
//
// `progress` is called from the importing thread; returning false cancels.
[[nodiscard]] GameImportResult import_game_from_iso(
    const std::filesystem::path &iso, const std::filesystem::path &destination,
    const std::function<bool(const GameImportProgress &)> &progress);

// A usable game root: PARAM.SFO and the data containers the boot path opens,
// plus BOOT.BIN with the validated SHA-256. `boot_sha256` receives the hash.
[[nodiscard]] bool validate_game_root(const std::filesystem::path &root, std::string &error,
                                      std::string *boot_sha256 = nullptr);

#if defined(_WIN32)
// First-run flow for a packaged build with no game configured: explains what
// is needed, asks for the ISO and imports it to `destination` behind a
// progress window. Returns the imported root, or an empty path when the player
// cancels. Errors are shown to the player before returning empty.
[[nodiscard]] std::filesystem::path run_game_setup_dialog(const std::filesystem::path &destination,
                                                          const std::filesystem::path &suggested_iso = {});

// Modal error box with the log location appended.
void show_error_dialog(const std::string &title, const std::string &message);
#endif

} // namespace socom
