#include "psprecomp/common.hpp"
#include "psprecomp/elf32.hpp"
#include "psprecomp/runtime.hpp"
#include "psprecomp/sha256.hpp"
#include "audio_output.hpp"
#include "display_window.hpp"
#include "ge_gpu_backend.hpp"
#include "socom_profile.hpp"
#include "socom_config.hpp"
#include "socom_bootstrap_paths.hpp"
#include "socom_build_info.hpp"
#include "socom_game_import.hpp"
#include "socom_player_paths.hpp"
#include "socom_mods.hpp"
#include "socom_texture_packs.hpp"
#include "host_sampling_profiler.hpp"
#include "socom_runtime_log.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstdio>
#include <ctime>
#include <limits>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#include <shellapi.h>
#endif

namespace {

// Crash report destination, fixed before anything can fault so the filter
// only formats and writes: %LOCALAPPDATA%\SOCOM-FTB\<variant>\logs.
std::wstring crash_report_directory;

#ifdef _WIN32
LONG WINAPI socom_unhandled_exception_filter(EXCEPTION_POINTERS *info) noexcept {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t name[64]{};
    swprintf_s(name, L"crash-%04u%02u%02u-%02u%02u%02u.txt", now.wYear, now.wMonth, now.wDay, now.wHour,
               now.wMinute, now.wSecond);
    std::filesystem::path output = crash_report_directory.empty()
        ? std::filesystem::path(name) : std::filesystem::path(crash_report_directory) / name;

    FILE *file = nullptr;
    _wfopen_s(&file, output.c_str(), L"wb");
    if (file != nullptr) {
        const unsigned long code = info != nullptr && info->ExceptionRecord != nullptr
            ? info->ExceptionRecord->ExceptionCode : 0ul;
        const void *address = info != nullptr && info->ExceptionRecord != nullptr
            ? info->ExceptionRecord->ExceptionAddress : nullptr;
        std::fprintf(file, "SOCOM FTB PC %s (%s%s) unhandled exception\r\n", socom::kBuildVersion,
                     socom::kBuildCommit, socom::kBuildDirty ? "+local-changes" : "");
        const auto module_base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
        const auto exception_pc = reinterpret_cast<std::uintptr_t>(address);
        const auto module_rva = exception_pc >= module_base ? exception_pc - module_base : 0u;
        std::fprintf(file, "code=0x%08lX address=%p host_thread=%lu\r\n",
                     code, address, static_cast<unsigned long>(GetCurrentThreadId()));
        std::fprintf(file, "module_base=%016llX module_rva=0x%llX\r\n",
                     static_cast<unsigned long long>(module_base),
                     static_cast<unsigned long long>(module_rva));
        if (info != nullptr && info->ExceptionRecord != nullptr &&
            info->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
            info->ExceptionRecord->NumberParameters >= 2u) {
            const ULONG_PTR operation = info->ExceptionRecord->ExceptionInformation[0];
            const ULONG_PTR fault_address = info->ExceptionRecord->ExceptionInformation[1];
            const char *operation_name = operation == 0u ? "read" :
                (operation == 1u ? "write" : (operation == 8u ? "execute" : "unknown"));
            std::fprintf(file, "access=%s fault_address=%016llX\r\n", operation_name,
                         static_cast<unsigned long long>(fault_address));
        }
        std::fprintf(file, "guest_dispatch_pc=0x%08X guest_thread_uid=%d guest_thread_name=%s\r\n",
                     psprecomp::runtime_dispatch_pc(), psprecomp::runtime_thread_uid(),
                     psprecomp::runtime_thread_name());
#if defined(_M_X64)
        if (info != nullptr && info->ContextRecord != nullptr) {
            const CONTEXT &c = *info->ContextRecord;
            std::fprintf(file,
                         "RIP=%016llX RSP=%016llX RBP=%016llX RAX=%016llX RBX=%016llX RCX=%016llX RDX=%016llX\r\n",
                         static_cast<unsigned long long>(c.Rip),
                         static_cast<unsigned long long>(c.Rsp),
                         static_cast<unsigned long long>(c.Rbp),
                         static_cast<unsigned long long>(c.Rax),
                         static_cast<unsigned long long>(c.Rbx),
                         static_cast<unsigned long long>(c.Rcx),
                         static_cast<unsigned long long>(c.Rdx));
        }
#endif
        std::fflush(file);
        std::fclose(file);
    }
    std::wstring text = L"SOCOM FTB stopped because of an internal error.\n\nA crash report was written to:\n";
    text += output.wstring();
    MessageBoxW(nullptr, text.c_str(), L"SOCOM FTB", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

std::uint64_t configured_max_dispatches() {
    // A direct double-click has no launcher script to override this. Keep the
    // old environment variable for diagnostics, but make the normal default
    // long-lived enough for an actual play session.
    constexpr std::uint64_t default_limit = 0xFFFFFFFFFFFFFFFFull;
    const char *text = std::getenv("PSPRECOMP_MAX_DISPATCHES");
    if (text == nullptr || *text == '\0') return default_limit;

    errno = 0;
    char *end = nullptr;
    const unsigned long long parsed = std::strtoull(text, &end, 0);
    if (errno == ERANGE || end == text || *end != '\0' || parsed == 0u ||
        parsed > std::numeric_limits<std::uint64_t>::max()) {
        throw psprecomp::Error(std::string("Invalid PSPRECOMP_MAX_DISPATCHES value: ") + text);
    }
    return static_cast<std::uint64_t>(parsed);
}

std::filesystem::path native_executable_directory() {
#ifdef _WIN32
    std::wstring buffer(512u, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(
            nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0u)
            throw psprecomp::Error("GetModuleFileNameW failed while locating socom-ftb.exe");
        if (length < buffer.size() - 1u) {
            buffer.resize(length);
            return std::filesystem::path(buffer).parent_path();
        }
        buffer.resize(buffer.size() * 2u);
    }
#else
    return std::filesystem::current_path();
#endif
}

// Command line, read as UTF-16 so a game folder with accents or non-Latin
// characters reaches std::filesystem intact (TEST-WS-003).
struct CommandLine {
    std::vector<std::filesystem::path> positional;
    bool console{};
    bool safe_mode{};
    bool version{};
    bool help{};
    bool reset_settings{};
    std::filesystem::path write_default_settings;
    std::vector<std::string> unknown;
};

CommandLine parse_command_line(int argc, char **argv) {
    std::vector<std::filesystem::path> arguments;
#ifdef _WIN32
    (void)argc;
    (void)argv;
    int count = 0;
    if (wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &count); wide != nullptr) {
        for (int index = 1; index < count; ++index) arguments.emplace_back(wide[index]);
        LocalFree(wide);
    }
#else
    for (int index = 1; index < argc; ++index) arguments.emplace_back(argv[index]);
#endif
    CommandLine parsed;
    for (std::size_t index = 0; index < arguments.size(); ++index) {
        const std::string text = arguments[index].string();
        if (text == "--console") parsed.console = true;
        else if (text == "--safe-mode") parsed.safe_mode = true;
        else if (text == "--version") parsed.version = true;
        else if (text == "--reset-settings") parsed.reset_settings = true;
        else if (text == "--help" || text == "-h" || text == "/?") parsed.help = true;
        else if (text == "--write-default-settings" && index + 1u < arguments.size())
            parsed.write_default_settings = arguments[++index];
        else if (text.rfind("--", 0u) == 0u) parsed.unknown.push_back(text);
        else parsed.positional.push_back(arguments[index]);
    }
    return parsed;
}

#ifdef _WIN32
// The executable is a GUI program: a double-click must not open a console.
// --console attaches one for diagnostics; output already redirected by the
// caller (test scripts use "> stdout.txt 2> stderr.txt") is left alone.
void attach_console_if_requested(bool requested) {
    if (!requested) return;
    const bool redirected = GetFileType(GetStdHandle(STD_ERROR_HANDLE)) != FILE_TYPE_UNKNOWN;
    if (redirected) return;
    if (!AttachConsole(ATTACH_PARENT_PROCESS) && !AllocConsole()) return;
    FILE *ignored = nullptr;
    freopen_s(&ignored, "CONOUT$", "w", stdout);
    freopen_s(&ignored, "CONOUT$", "w", stderr);
    std::ios::sync_with_stdio(true);
}
#endif

constexpr const char *kUsage =
    "socom-ftb [options] [game folder | BOOT.BIN [game folder] | disc image.iso]\n"
    "\n"
    "  game folder      folder that holds PSP_GAME (as created by the import)\n"
    "  disc image.iso   import this ISO, then play\n"
    "\n"
    "  --safe-mode                 built-in settings only: no settings.ini, no mods,\n"
    "                              default HUD (hold Shift while starting does the same)\n"
    "  --write-default-settings F  write the built-in defaults to F and exit\n"
    "  --console                   show a console with diagnostic output\n"
    "  --reset-settings            restore every PC setting to its default (the current\n"
    "                              files move to config\\backup-<date>; saves are kept)\n"
    "  --version                   print the version and exit\n"
    "\n"
    "Player data: %LOCALAPPDATA%\\SOCOM-FTB\\ucus98615_v101 (saves, config, savestates,\n"
    "logs, mods, the imported game).\n";

// Output already goes somewhere visible: a console or a redirected file/pipe.
bool standard_output_visible() {
#ifdef _WIN32
    return GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_UNKNOWN;
#else
    return true;
#endif
}

void show_message(const std::string &text, bool error) {
#ifdef _WIN32
    if (standard_output_visible()) {
        (error ? std::cerr : std::cout) << text << "\n";
        return;
    }
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(std::max(length, 1)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide.data(), length);
    MessageBoxW(nullptr, wide.c_str(), L"SOCOM FTB", MB_OK | MB_SETFOREGROUND |
                (error ? MB_ICONERROR : MB_ICONINFORMATION));
#endif
    (error ? std::cerr : std::cout) << text << "\n";
}

bool shift_held_at_start() {
#ifdef _WIN32
    return (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0 && std::getenv("PSPRECOMP_TEST_INPUT_ONLY") == nullptr;
#else
    return false;
#endif
}

// Settles which game folder to run, importing the player's ISO when needed.
// Returns an empty path when the player cancelled the setup.
std::filesystem::path settle_game_root(socom::BootstrapPaths &paths, const std::filesystem::path &executable_directory,
                                       const CommandLine &command_line) {
    const socom::SocomConfiguration &configuration = socom::socom_configuration();
#ifdef _WIN32
    const std::filesystem::path import_destination = socom::imported_game_root();
    if (!paths.iso_to_import.empty() ||
        (paths.source == socom::GameRootSource::None && std::getenv("PSPRECOMP_NO_SETUP_DIALOG") == nullptr)) {
        const std::filesystem::path imported = socom::run_game_setup_dialog(import_destination, paths.iso_to_import);
        if (imported.empty()) return {};
        paths = socom::resolve_bootstrap_paths({}, executable_directory, configuration.game.root);
    }
#endif
    if (paths.source == socom::GameRootSource::None) {
        throw psprecomp::Error(
            "No SOCOM FTB game data was found.\n"
            "Start socom-ftb.exe and select your ISO, or pass the game folder on the command line:\n"
            "  socom-ftb <folder that holds PSP_GAME>");
    }
    if (std::getenv("PSPRECOMP_ALLOW_INCOMPLETE_ROOT") != nullptr ||
        std::getenv("PSPRECOMP_ALLOW_UNKNOWN_VARIANT") != nullptr)
        return paths.game_root;
    std::string error;
    if (socom::validate_game_root(paths.game_root, error)) return paths.game_root;
#ifdef _WIN32
    // A broken import (deleted files, a different game) is repaired by
    // importing again; a folder named on the command line is the caller's.
    if (paths.source != socom::GameRootSource::CommandLine && command_line.positional.empty() &&
        std::getenv("PSPRECOMP_NO_SETUP_DIALOG") == nullptr) {
        const std::wstring prompt = L"The game files could not be used:\n\n" +
            std::filesystem::path(error).wstring() + L"\n\nImport your ISO again?";
        if (MessageBoxW(nullptr, prompt.c_str(), L"SOCOM FTB", MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND) == IDYES) {
            const std::filesystem::path imported = socom::run_game_setup_dialog(import_destination);
            if (imported.empty()) return {};
            paths = socom::resolve_bootstrap_paths({}, executable_directory, {});
            if (socom::validate_game_root(paths.game_root, error)) return paths.game_root;
        } else {
            return {};
        }
    }
#endif
    (void)command_line;
    throw psprecomp::Error(error);
}

void print_gpu_report() {
    const socom::GeGpuBackendReport gpu_final = socom::ge_gpu_backend_report();
    if (gpu_final.active == socom::GeGpuBackendKind::DirectX12) {
        std::cout << "GE DirectX12: frames=" << gpu_final.game_frames
                  << " draws=" << gpu_final.game_draw_calls
                  << " triangles=" << gpu_final.game_triangles
                  << " vertices=" << gpu_final.game_vertices
                  << " hw_draws=" << gpu_final.hw_transform_draw_calls
                  << " pipelines=" << gpu_final.unique_pipeline_keys
                  << " target=" << gpu_final.offscreen_width << 'x' << gpu_final.offscreen_height
                  << " msaa=" << gpu_final.dx12_msaa_samples
                  << " depth=" << gpu_final.dx12_depth_bits
                  << " resolves=" << gpu_final.dx12_resolves
                  << " textured_pending=" << gpu_final.game_textured_draws_without_texture
                  << " readback_bytes=" << gpu_final.game_frame_readback_bytes
                  << "\n";
    }
    if (gpu_final.active == socom::GeGpuBackendKind::DirectX12) {
        std::cout << "GE GPU backend: draws=" << gpu_final.draw_calls
                  << " vertices=" << gpu_final.vertices
                  << " textured=" << gpu_final.textured_draw_calls
                  << " pipelines=" << gpu_final.unique_pipeline_keys
                  << " textures=" << gpu_final.unique_texture_keys
                  << " texture_images=" << gpu_final.unique_texture_image_keys
                  << " shared_texture_images=" << gpu_final.shared_texture_images
                  << " ring=" << gpu_final.draw_ring_capacity
                  << " overwrites=" << gpu_final.draw_ring_overwrites
                  << " transfer_ready=" << gpu_final.transfer_self_test_passed
                  << " graphics_ready=" << gpu_final.offscreen_self_test_passed
                  << " offscreen=" << gpu_final.offscreen_width << "x" << gpu_final.offscreen_height
                  << " offscreen_pixels=" << gpu_final.offscreen_changed_pixels
                  << " offscreen_checksum=" << gpu_final.offscreen_checksum
                  << " upload_capacity=" << gpu_final.upload_capacity_bytes
                  << " frames_in_flight=" << gpu_final.frames_in_flight_capacity
                  << " staged_draws=" << gpu_final.staged_draw_calls
                  << " staged_vertices=" << gpu_final.staged_vertices
                  << " staged_bytes=" << gpu_final.staged_bytes
                  << " upload_wraps=" << gpu_final.upload_wraps
                  << " transfer_submissions=" << gpu_final.transfer_submissions
                  << " transfer_bytes=" << gpu_final.transfer_bytes
                  << " rejected=" << gpu_final.rejected_gpu_draws
                  << " game_frames=" << gpu_final.game_frames
                  << " game_draws=" << gpu_final.game_draw_calls
                  << " game_triangles=" << gpu_final.game_triangles
                  << " game_vertices=" << gpu_final.game_vertices
                  << " hw_transform_draws=" << gpu_final.hw_transform_draw_calls
                  << " hw_transform_vertices=" << gpu_final.hw_transform_vertices
                  << " hw_transform_prim_batches=" << gpu_final.hw_transform_prim_batches
                  << " hw_transform_unique_vertices_decoded=" << gpu_final.hw_transform_unique_vertices_decoded
                  << " hw_transform_index_reuses=" << gpu_final.hw_transform_index_reuses
                  << " game_changed_pixels=" << gpu_final.game_frame_changed_pixels
                  << " game_checksum=" << gpu_final.game_frame_checksum
                  << " texture_decode_requests=" << gpu_final.texture_decode_requests
                  << " texture_cache_hits=" << gpu_final.texture_cache_hits
                  << " decoded_textures=" << gpu_final.decoded_texture_uploads
                  << " decoded_texture_bytes=" << gpu_final.decoded_texture_bytes
                  << " decoded_t4=" << gpu_final.decoded_t4_textures
                  << " decoded_t8=" << gpu_final.decoded_t8_textures
                  << " texture_images=" << gpu_final.texture_images_created
                  << " texture_image_uploads=" << gpu_final.texture_image_uploads
                  << " texture_image_upload_bytes=" << gpu_final.texture_image_upload_bytes
                  << " descriptor_layout=" << gpu_final.texture_descriptor_layout_created
                  << " descriptor_pool=" << gpu_final.texture_descriptor_pool_created
                  << " textured_shaders=" << gpu_final.textured_shader_modules_created
                  << " textured_pipeline=" << gpu_final.textured_pipeline_created
                  << " depth_image=" << gpu_final.depth_image_created
                  << " depth_memory=" << gpu_final.depth_image_memory_bound
                  << " depth_view=" << gpu_final.depth_image_view_created
                  << " depth_attachment=" << gpu_final.depth_attachment_active
                  << " depth_pipeline_variants=" << gpu_final.depth_pipeline_variants_created
                  << " depth_tested_game_draws=" << gpu_final.depth_tested_game_draw_calls
                  << " depth_writing_game_draws=" << gpu_final.depth_writing_game_draw_calls
                  << " alpha_shader=" << gpu_final.alpha_test_shader_active
                  << " alpha_tested_game_draws=" << gpu_final.alpha_tested_game_draw_calls
                  << " blend_active=" << gpu_final.standard_alpha_blend_pipeline_active
                  << " blend_variants=" << gpu_final.blend_pipeline_variants_created
                  << " standard_blended_game_draws=" << gpu_final.standard_alpha_blended_game_draw_calls
                  << " fixed_replace_blended_game_draws=" << gpu_final.fixed_replace_blended_game_draw_calls
                  << " additive_blended_game_draws=" << gpu_final.additive_blended_game_draw_calls
                  << " unsupported_blend_game_draws=" << gpu_final.unsupported_blend_game_draw_calls
                  << " texture_function_active=" << gpu_final.observed_texture_function_shader_active
                  << " complete_texture_functions=" << gpu_final.complete_texture_function_shader_active
                  << " modulate_texture_game_draws=" << gpu_final.modulate_texture_game_draw_calls
                  << " decal_texture_game_draws=" << gpu_final.decal_texture_game_draw_calls
                  << " blend_texture_game_draws=" << gpu_final.blend_texture_game_draw_calls
                  << " replace_texture_game_draws=" << gpu_final.replace_texture_game_draw_calls
                  << " add_texture_game_draws=" << gpu_final.add_texture_game_draw_calls
                  << " double_color_texture_game_draws=" << gpu_final.double_color_texture_game_draw_calls
                  << " unsupported_texture_function_game_draws=" << gpu_final.unsupported_texture_function_game_draw_calls
                  << " color_mask_active=" << gpu_final.color_write_mask_pipeline_active
                  << " color_mask_variants=" << gpu_final.color_mask_pipeline_variants_created
                  << " masked_color_game_draws=" << gpu_final.masked_color_game_draw_calls
                  << " unsupported_partial_color_masks=" << gpu_final.unsupported_partial_color_mask_game_draw_calls
                  << " base_texture_formats=" << gpu_final.base_texture_formats_active
                  << " decoded_direct16=" << gpu_final.decoded_direct16_textures
                  << " decoded_direct32=" << gpu_final.decoded_direct32_textures
                  << " decoded_indexed16=" << gpu_final.decoded_indexed16_textures
                  << " decoded_indexed32=" << gpu_final.decoded_indexed32_textures
                  << " compressed_texture_formats=" << gpu_final.compressed_texture_formats_active
                  << " decoded_dxt1=" << gpu_final.decoded_dxt1_textures
                  << " decoded_dxt3=" << gpu_final.decoded_dxt3_textures
                  << " decoded_dxt5=" << gpu_final.decoded_dxt5_textures
                  << " mipmap_state=" << gpu_final.mipmap_state_active
                  << " mipmapped_game_draws=" << gpu_final.mipmapped_game_draw_calls
                  << " mip_linear_game_draws=" << gpu_final.mip_linear_game_draw_calls
                  << " full_mip_chain=" << gpu_final.full_mip_chain_active
                  << " uploaded_mip_levels=" << gpu_final.uploaded_mip_levels
                  << " automatic_lod_game_draws=" << gpu_final.automatic_lod_game_draw_calls
                  << " fixed_lod_game_draws=" << gpu_final.fixed_lod_game_draw_calls
                  << " slope_lod_game_draws=" << gpu_final.slope_lod_game_draw_calls
                  << " selected_nonzero_mip_game_draws=" << gpu_final.selected_nonzero_mip_game_draw_calls
                  << " framebuffer_targets=" << gpu_final.framebuffer_targets_observed
                  << " dx12_framebuffer_targets=" << gpu_final.dx12_native_framebuffer_targets
                  << " dx12_gpu_feedback=" << gpu_final.dx12_gpu_feedback_draws
                  << " dx12_self_feedback=" << gpu_final.dx12_self_feedback_snapshots
                  << " presented_target=0x" << std::hex << gpu_final.presented_framebuffer_target << std::dec
                  << " gpu_window_presented=" << gpu_final.gpu_frame_presented_to_window
                  << " release_candidate_ready=" << gpu_final.release_candidate_ready
                  << " fog_shader=" << gpu_final.fog_shader_active
                  << " fogged_game_draws=" << gpu_final.fogged_game_draw_calls
                  << " texture_samplers=" << gpu_final.texture_samplers_created
                  << " descriptor_sets=" << gpu_final.texture_descriptor_sets_allocated
                  << " textured_game_draws=" << gpu_final.textured_game_draw_calls
                  << " textured_game_triangles=" << gpu_final.textured_game_triangles
                  << " textured_game_vertices=" << gpu_final.textured_game_vertices
                  << " unbound_textured_draws=" << gpu_final.game_textured_draws_without_texture
                  << " rejected_texture_decodes=" << gpu_final.rejected_texture_decodes
                  << " evicted_textures=" << gpu_final.evicted_textures
                  << " recycled_descriptor_sets=" << gpu_final.recycled_texture_descriptor_sets
                  << " last_texture=" << gpu_final.last_texture_width << 'x'
                  << gpu_final.last_texture_height << " fmt="
                  << gpu_final.last_texture_format
                  << " texture_checksum=" << gpu_final.last_texture_checksum << "\n";
    }
}

int run(const CommandLine &command_line) {
    const std::filesystem::path executable_directory = native_executable_directory();
    if (command_line.version) {
        show_message(std::string("SOCOM: U.S. Navy SEALs Fireteam Bravo (PC) ") + socom::kBuildVersion + "\n" +
                     "Static recompilation of UCUS-98615 v1.01 (PSPRecomp " + socom::kBuildCommit +
                     (socom::kBuildDirty ? "+local-changes" : "") + ", built " + socom::kBuildDate + ")", false);
        return 0;
    }
    if (command_line.help || !command_line.unknown.empty()) {
        std::string text = kUsage;
        for (const std::string &option : command_line.unknown) text = "Unknown option " + option + "\n\n" + text;
        show_message(text, !command_line.unknown.empty());
        return command_line.unknown.empty() ? 0 : 2;
    }
    if (command_line.reset_settings) {
        // Restore defaults (docs/11 section 1): the player's PC settings move
        // aside, never deleted; saves, save states and mods stay untouched.
        const std::filesystem::path config = socom::player_data_root() / "config";
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        localtime_s(&local, &now);
        char stamp[32]{};
        std::strftime(stamp, sizeof(stamp), "backup-%Y%m%d-%H%M%S", &local);
        const std::filesystem::path backup = config / stamp;
        std::size_t moved = 0u;
        std::error_code ec;
        for (const char *name : {"settings.ini", "settings.ini.bak", "hud.ini", "controls.ini", "gameplay_mods.ini"}) {
            if (!std::filesystem::exists(config / name, ec)) continue;
            std::filesystem::create_directories(backup, ec);
            std::filesystem::rename(config / name, backup / name, ec);
            if (!ec) ++moved;
        }
        show_message(moved == 0u ? std::string("All settings were already at their defaults.")
                                 : "Settings restored to defaults. The previous files are in\n" + backup.string(),
                     false);
        return 0;
    }
    if (!command_line.write_default_settings.empty()) {
        std::ofstream output(command_line.write_default_settings, std::ios::binary | std::ios::trunc);
        output << socom::default_settings_text();
        return output ? 0 : 1;
    }

    crash_report_directory = socom::player_data_directory("logs").wstring();
    const bool safe_mode = command_line.safe_mode || shift_held_at_start();
    // Mods first: their settings presets are a configuration layer. Safe mode
    // does not read the mods folder at all.
    (void)socom::mods_scan(safe_mode);
    socom::initialize_socom_configuration(executable_directory, {safe_mode, socom::mod_settings_presets()});
    const socom::SocomConfiguration &configuration = socom::socom_configuration();
    socom::runtime_log_initialize(configuration);
    socom::runtime_log_line(std::string("player data=") + socom::player_data_root().string());

    socom::BootstrapPaths paths =
        socom::resolve_bootstrap_paths(command_line.positional, executable_directory, configuration.game.root);
    const std::filesystem::path root = settle_game_root(paths, executable_directory, command_line);
    if (root.empty()) {
        socom::runtime_log_line("setup cancelled: no game data");
        return 0;
    }
    const std::filesystem::path executable = paths.psp_executable;
    socom::mods_build_overlay(root);
    socom::texture_packs_initialize(socom::mod_texture_folders());
    socom::runtime_log_line(std::string("bootstrap executable=") + executable.string());
    socom::runtime_log_line(std::string("bootstrap root=") + root.string() + " (" +
                            socom::game_root_source_name(paths.source) + ")");
    socom::runtime_log_line(std::string("rendering backend=") +
                            socom::rendering_backend_name(configuration.rendering.backend));

    const std::string executable_sha256 = psprecomp::sha256_file(executable);
    if (executable_sha256 != socom::kVariantBootSha256) {
        if (std::getenv("PSPRECOMP_ALLOW_UNKNOWN_VARIANT") == nullptr)
            throw psprecomp::Error("Unsupported executable (SHA-256 " + executable_sha256 + "). This build only runs the " +
                                   std::string(socom::kVariantId) + " BOOT.BIN (SHA-256 " + socom::kVariantBootSha256 + ").");
        std::cerr << "WARNING: executable SHA-256 " << executable_sha256 << " is not the validated "
                  << socom::kVariantId << " BOOT.BIN; continuing by request\n";
    }
    psprecomp::Elf32Image elf = psprecomp::Elf32Image::from_file(executable);
    psprecomp::Runtime runtime(32u * 1024u * 1024u);
    runtime.set_game_root(root);
    const auto relocations = elf.load_and_relocate(runtime.memory(), psprecomp::kDefaultPspUserLoadBase);
    std::uint64_t image_end = 0u;
    for (std::size_t index = 0; index < elf.segments().size(); ++index) {
        const auto &segment = elf.segments()[index];
        if (segment.type != 1u) continue;  // PT_LOAD
        const std::uint64_t start = elf.segment_runtime_address(index, psprecomp::kDefaultPspUserLoadBase);
        image_end = std::max(image_end, start + segment.memory_size);
    }
    if (image_end == 0u || image_end > 0x0A000000ull)
        throw psprecomp::Error("Invalid PSP ELF load image extent");
    const std::uint32_t user_arena_start =
        static_cast<std::uint32_t>((image_end + 0xFFu) & ~0xFFull);
    psprecomp::register_generated_functions(runtime);
    socom::install_profile(runtime, user_arena_start);

    std::string gpu_backend_error;
    if (!socom::initialize_ge_gpu_backend(gpu_backend_error))
        throw psprecomp::Error("Could not start Direct3D 12: " + gpu_backend_error +
                               "\n\nA GPU with Direct3D 12 support and an up-to-date driver are required.");
    const socom::GeGpuBackendReport gpu_start = socom::ge_gpu_backend_report();
    socom::runtime_log_line(std::string("ge backend requested=") +
                            socom::ge_gpu_backend_name(gpu_start.requested) +
                            " active=" + socom::ge_gpu_backend_name(gpu_start.active));
    socom::runtime_log_line(std::string("ge backend status=") + gpu_start.message);

    const socom::InternalResolutionDimensions internal_resolution =
        socom::resolve_internal_resolution(configuration.rendering);
    std::cout << "SOCOM FTB PC " << socom::kBuildVersion << " (" << socom::kBuildCommit
              << (socom::kBuildDirty ? "+local-changes" : "") << ")\n"
              << "Game root:  " << root.string() << " (" << socom::game_root_source_name(paths.source) << ")\n"
              << "Executable: " << executable.string() << "\n"
              << "SHA-256:    " << executable_sha256 << " (" << socom::kVariantId << ")\n"
              << "Entry:      " << psprecomp::hex32(elf.runtime_entry()) << "\n"
              << "Relocs:     " << relocations.total << " (invalid " << relocations.invalid << ", unsupported "
              << relocations.unsupported << ")\n"
              << "Functions:  " << runtime.function_count() << "\n"
              << "Player data: " << socom::player_data_root().string() << (configuration.safe_mode ? " (SAFE MODE)" : "") << "\n"
              << "GE backend: requested " << socom::ge_gpu_backend_name(gpu_start.requested) << ", active "
              << socom::ge_gpu_backend_name(gpu_start.active) << " (" << gpu_start.message << ")\n"
              << "Display:    " << socom::display_resolution_mode_name(configuration.display.resolution_mode) << " / "
              << socom::display_aspect_mode_name(configuration.display.aspect_mode) << " / "
              << socom::display_upscale_filter_name(configuration.display.upscale_filter)
              << (configuration.display.fullscreen ? " / fullscreen" : " / windowed")
              << (configuration.display.vsync ? " / vsync" : "") << "\n"
              << "Internal:   " << internal_resolution.width << 'x' << internal_resolution.height << " ("
              << socom::internal_resolution_mode_name(configuration.rendering.internal_resolution_mode)
              << "), MSAA " << configuration.rendering.msaa << "x requested\n";
    for (const std::filesystem::path &layer : configuration.loaded_files)
        std::cout << "Config:     " << layer.string() << "\n";
    for (const std::string &warning : configuration.warnings)
        std::cerr << "settings warning: " << warning << "\n";

    if (runtime.function_count() == 0u)
        throw psprecomp::Error("No recompiled SOCOM functions are linked into this build.");
    if (const auto module = elf.find_module_info(runtime.memory(), psprecomp::kDefaultPspUserLoadBase)) {
        runtime.cpu().set_gpr(28, module->gp);
    } else {
        throw psprecomp::Error("PSP module info not found after relocation");
    }
    // install_profile() establishes the loader/module thread stack.
    // VFPU prefixes start at the identity, as on the PSP (CORE-03).
    runtime.cpu().eat_vfpu_prefixes();
    runtime.cpu().set_gpr(31, 0u);
    runtime.cpu().set_gpr(4, 0u);
    runtime.cpu().set_gpr(5, 0u);
    const std::uint64_t max_dispatches = configured_max_dispatches();
    socom::display_window_start();
    socom::install_display_heartbeat();
    socom::install_starvation_preemption();
    socom::start_host_sampling_profiler_if_requested();
    runtime.run(elf.runtime_entry(), max_dispatches);
    const bool shutdown_diag = std::getenv("PSPRECOMP_SHUTDOWN_DIAG") != nullptr;
    if (shutdown_diag) std::cerr << "[shutdown] runtime-run-returned\n";
    const std::string stop_reason = runtime.stop_reason();
    std::cout << "Runtime stopped: " << stop_reason << "\n";
    socom::runtime_log_line("runtime stopped: " + stop_reason);
    psprecomp::report_counted_pcs();
    runtime.report_hle_histogram();
    socom::report_disc_read_stats();
    socom::report_present_stats();
    print_gpu_report();
    {
        const socom::TexturePackStatus textures = socom::texture_pack_status();
        socom::runtime_log_line("textures: replaced uploads=" + std::to_string(textures.replaced_uploads) +
                                " rejected files=" + std::to_string(textures.rejected_files) +
                                " dumped=" + std::to_string(textures.dumped_files));
        socom::texture_packs_shutdown();
    }
    socom::audio_output_shutdown();

    const bool user_closed = stop_reason == "Display window closed by the user";
    const bool failed = !user_closed && !stop_reason.empty();
    if (failed) {
        // Tell the player now, then close the window: the last frame stays on
        // screen behind the dialog instead of a frozen "stopped" window.
        std::string text = "SOCOM FTB stopped unexpectedly:\n\n" + stop_reason;
        const std::filesystem::path log = socom::runtime_log_path();
        if (!log.empty()) text += "\n\nLog: " + log.string();
        const bool automated = std::getenv("PSPRECOMP_TEST_INPUT_ONLY") != nullptr ||
                               std::getenv("PSPRECOMP_CONTROL_FILE") != nullptr;
        if (!automated) {
            show_message(text, true);
#ifdef _WIN32
            if (std::getenv("PSPRECOMP_WINDOW_HOLD") == nullptr) _putenv_s("PSPRECOMP_WINDOW_HOLD", "0");
#endif
        }
    }
    if (shutdown_diag) std::cerr << "[shutdown] before-display-shutdown\n";
    socom::display_window_shutdown();
    socom::shutdown_ge_gpu_backend();
    if (shutdown_diag) std::cerr << "[shutdown] after-gpu-shutdown\n";
    socom::runtime_log_shutdown();
    return failed ? 4 : 0;
}

} // namespace

int main(int argc, char **argv) {
    const CommandLine command_line = parse_command_line(argc, argv);
#ifdef _WIN32
    attach_console_if_requested(command_line.console);
    SetUnhandledExceptionFilter(&socom_unhandled_exception_filter);
    // The vblank pacer sleeps most of each 16.7 ms period. Since Windows 10
    // 2004 timer resolution is per process and defaults to 15.6 ms, so without
    // this request a sleep could overshoot by almost a whole frame: measured as
    // a p95 frame time of ~35 ms while the guest's own work fit in ~15 ms.
    timeBeginPeriod(1u);
#endif
    try {
        return run(command_line);
    } catch (const std::exception &e) {
        socom::runtime_log_line(std::string("fatal: ") + e.what());
#ifdef _WIN32
        if (std::getenv("PSPRECOMP_TEST_INPUT_ONLY") == nullptr && std::getenv("PSPRECOMP_CONTROL_FILE") == nullptr)
            socom::show_error_dialog("SOCOM FTB", e.what());
#endif
        std::cerr << "SocomFTB error: " << e.what() << "\n";
        return 1;
    }
}
