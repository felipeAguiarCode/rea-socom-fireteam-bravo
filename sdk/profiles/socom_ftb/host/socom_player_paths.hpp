#pragma once

// kVariantId, kVariantBootSha256 and the other variant identities come from
// config/variants/ucus98615_v101.toml through the generated build info.
#include "socom_build_info.hpp"

#include <filesystem>
#include <string_view>

namespace socom {

// Player data root (ADR-0011): %LOCALAPPDATA%\SOCOM-FTB\<variant>. Everything
// the player owns lives below it -- saves, config, savestates, logs, the
// imported game, mods -- and never inside the immutable versioned package.
//
// PSPRECOMP_SAVEDATA_DIR=<dir> isolates a test session: the root becomes its
// parent, exactly as config\ and savestates\ have always been derived.
[[nodiscard]] std::filesystem::path player_data_root();

// <root>\<name>, created on demand. Returns the path even if creation fails;
// the caller's own open/write reports the error.
[[nodiscard]] std::filesystem::path player_data_directory(std::string_view name);

// Default destination of the in-app ISO import.
[[nodiscard]] std::filesystem::path imported_game_root();

} // namespace socom
