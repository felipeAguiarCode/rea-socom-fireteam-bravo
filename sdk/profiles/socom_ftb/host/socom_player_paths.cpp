#include "socom_player_paths.hpp"

#include <cstdlib>
#include <string>
#include <system_error>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#endif

namespace socom {
namespace {

std::filesystem::path environment_path(const wchar_t *name) {
#if defined(_WIN32)
    wchar_t *value = nullptr;
    std::size_t length = 0u;
    if (_wdupenv_s(&value, &length, name) != 0 || value == nullptr) return {};
    std::filesystem::path result = *value != L'\0' ? std::filesystem::path(value) : std::filesystem::path{};
    std::free(value);
    return result;
#else
    (void)name;
    return {};
#endif
}

std::filesystem::path local_app_data() {
#if defined(_WIN32)
    // The environment variable keeps test isolation simple (a session can
    // point LOCALAPPDATA elsewhere); the shell folder covers a stripped
    // environment such as a service or a scheduled task.
    std::filesystem::path path = environment_path(L"LOCALAPPDATA");
    if (!path.empty()) return path;
    PWSTR known = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &known)) && known != nullptr) {
        path = known;
        CoTaskMemFree(known);
        return path;
    }
#endif
    return {};
}

} // namespace

std::filesystem::path player_data_root() {
    static const std::filesystem::path root = [] {
        // Test sessions name their saves folder; config, savestates and logs
        // sit next to it (the layout every test script already uses).
        if (const char *saves = std::getenv("PSPRECOMP_SAVEDATA_DIR"); saves != nullptr && *saves != '\0')
            return std::filesystem::path(saves).parent_path();
        const std::filesystem::path base = local_app_data();
        if (!base.empty()) return base / "SOCOM-FTB" / kVariantId;
        // Last resort: the working directory, never the package folder.
        std::error_code error;
        return std::filesystem::current_path(error) / "SOCOM-FTB" / kVariantId;
    }();
    return root;
}

std::filesystem::path player_data_directory(std::string_view name) {
    std::filesystem::path path = player_data_root() / std::filesystem::path(std::string(name));
    std::error_code error;
    std::filesystem::create_directories(path, error);
    return path;
}

std::filesystem::path imported_game_root() {
    return player_data_root() / "game";
}

} // namespace socom
