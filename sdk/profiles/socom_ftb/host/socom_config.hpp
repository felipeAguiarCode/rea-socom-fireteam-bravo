#pragma once

#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <vector>

namespace socom {

enum class DisplayResolutionMode : std::uint8_t {
    PspNative,
    Custom,
    Desktop,
    // Window sized to fit the monitor's work area at the PSP shape.
    Auto,
};

enum class DisplayAspectMode : std::uint8_t {
    Preserve,
    Stretch,
};

enum class DisplayUpscaleFilter : std::uint8_t {
    Nearest,
    Bilinear,
};

enum class InternalResolutionMode : std::uint8_t {
    PspNative,
    Scale,
    Custom,
    Desktop,
};

enum class RenderingBackend : std::uint8_t {
    Software,
    DirectX12,
};

// Performance overlay (F9 cycles it, OPTIONS > VIDEO / AUDIO > FPS COUNTER):
// Fps is the game's own frame rate; Full adds the 1% low, the slowest frame,
// CPU and present time, draw calls and the render settings.
enum class FpsCounterMode : std::uint8_t {
    Off,
    Fps,
    Full,
};

// Every default below is the tested shipping value: the build has a single
// source of defaults (docs/11-packaging.md section 1), and the reference copy
// in the package (app/defaults/settings.ini) is generated from these with
// socom-ftb --write-default-settings.
struct DisplayConfiguration {
    bool enabled{true};
    DisplayResolutionMode resolution_mode{DisplayResolutionMode::Auto};
    std::uint32_t custom_width{1440u};
    std::uint32_t custom_height{816u};
    // Borderless fullscreen on the window's monitor (Alt+Enter / F11 toggle).
    bool fullscreen{false};
    DisplayAspectMode aspect_mode{DisplayAspectMode::Preserve};
    DisplayUpscaleFilter upscale_filter{DisplayUpscaleFilter::Bilinear};
    bool integer_scale{false};
    // Present synchronized to the monitor refresh. Off presents as soon as a
    // vblank's frame is ready (tearing allowed where supported).
    bool vsync{false};
    // Keep running while the window is in the background. Off pauses the
    // game (no audio, no simulation) until the window is focused again.
    bool run_in_background{false};
    // Performance overlay in the top-left corner ([Display] ShowFPS: Off, Fps
    // or Full; true / false from older settings read as Fps / Off).
    FpsCounterMode fps_counter{FpsCounterMode::Off};
    // Size of the final image (MODS > UI / DISPLAY > RESOLUTION), independent
    // of the internal 3D resolution. 0x0 is Auto: the image is the window.
    std::uint32_t output_width{0u};
    std::uint32_t output_height{0u};
};

struct PresentationRectangle {
    std::int32_t x{};
    std::int32_t y{};
    std::int32_t width{};
    std::int32_t height{};
};

struct DisplaySurfaceDimensions {
    std::uint32_t width{480u};
    std::uint32_t height{272u};
};

[[nodiscard]] DisplaySurfaceDimensions resolve_display_surface_dimensions(
    const DisplayConfiguration &configuration) noexcept;

[[nodiscard]] PresentationRectangle calculate_presentation_rectangle(
    std::uint32_t client_width, std::uint32_t client_height,
    std::uint32_t source_width, std::uint32_t source_height,
    DisplayAspectMode aspect_mode, bool integer_scale) noexcept;

// Where the game picture goes, for the renderer and the mouse alike. With an
// output resolution the picture is first fitted into a W x H image (the final
// output) and that image is fitted into the window; Auto fits the picture
// straight into the window, as before.
struct OutputImageLayout {
    // The W x H image needs its own pass (it is not exactly the window).
    bool intermediate{false};
    std::uint32_t image_width{};
    std::uint32_t image_height{};
    PresentationRectangle target_in_image{};
    PresentationRectangle image_in_client{};
    PresentationRectangle target_in_client{};
};

[[nodiscard]] OutputImageLayout calculate_output_image_layout(
    std::uint32_t client_width, std::uint32_t client_height,
    std::uint32_t source_width, std::uint32_t source_height,
    const DisplayConfiguration &display) noexcept;

struct InternalResolutionDimensions {
    std::uint32_t width{480u};
    std::uint32_t height{272u};
};

struct RenderingConfiguration {
    RenderingBackend backend{RenderingBackend::DirectX12};
    InternalResolutionMode internal_resolution_mode{InternalResolutionMode::Scale};
    std::uint32_t internal_scale{3u};
    std::uint32_t internal_width{1440u};
    std::uint32_t internal_height{816u};
    // Anisotropic sampling of the game's own mip chain, 1 to 16. The PSP had
    // none. Only mipmapped world textures, DirectX 12 backend only.
    std::uint32_t anisotropic_filtering{1u};
    // Multisample count for the 3D render target: 1, 2, 4, 8 or 16, clamped
    // to what the adapter supports. 1 is the configuration every regression
    // run used.
    std::uint32_t msaa{1u};
    // Depth buffer precision in bits: 16 (the PSP's), 24 or 32 (float).
    std::uint32_t depth_precision{24u};
    // How far missions are drawn, as a multiple of each level's own view
    // distance and fog (1 = the PSP's), applied when a mission starts
    // (socom_draw_distance.inc). 8, the maximum, by default at the user's
    // request (2026-12-14); it held ~60 FPS in the measured missions
    // (docs/05 section 13.7).
    float draw_distance{8.0f};
    std::uint32_t texture_cache_entries{8192u};
    std::uint32_t texture_cache_mb{512u};
    // Hardware-transform frontend: world/view/projection and viewport on the GPU.
    bool hardware_transform{true};
    // Native Direct3D 12 GE path (decoded PSP textures, framebuffer feedback,
    // direct swapchain present, depth precision, MSAA).
    bool dx12_ge_color{true};
    bool experimental_gpu_color_preview{false};
    bool gpu_geometry_debug_colors{false};
    std::uint64_t dump_gpu_frame_vblank{0u};
};

[[nodiscard]] InternalResolutionDimensions resolve_internal_resolution(
    const RenderingConfiguration &configuration) noexcept;

struct AudioConfiguration {
    bool enabled{true};
    // Percent of the guest's own volume. 100 reproduces the PSP mix.
    std::uint32_t volume{100u};
    // Queue-health log in the logs folder (one line every two seconds).
    bool diagnostics{false};
    std::uint32_t prebuffer_blocks{8u};
    std::uint32_t recovery_prebuffer_blocks{14u};
};

struct TimingConfiguration {
    // Presentation target. The guest always observes the PSP's ~59.94 Hz
    // vblank (docs/06-timing-and-60fps.md); this paces the host side.
    std::uint32_t frame_rate{60u};
    bool realtime_speed_diagnostics{false};
    std::uint64_t realtime_speed_interval_vblanks{240u};
};

struct DiagnosticsConfiguration {
    // Text log in %LOCALAPPDATA%\SOCOM-FTB\<variant>\logs: startup, device
    // and present errors, missing assets, HLE failures. Never game content.
    bool log_to_file{true};
    std::string log_file{"socom-ftb.log"};
    bool flush_every_line{true};
};

// Horizontal widening of the 3D view for monitors wider than the PSP screen
// (Hor+, docs/05-graphics-and-widescreen.md). Off reproduces the PSP picture
// with side bars.
struct WidescreenConfiguration {
    bool enabled{false};
    // 0/0 means "auto": derive the ratio from the presentation surface.
    std::uint32_t aspect_x{0u};
    std::uint32_t aspect_y{0u};
};

// The aspect of the PSP screen the game composes for: 480x272.
inline constexpr float kGameNativeAspectRatio = 480.0f / 272.0f;

struct ControlsConfiguration {
    // Mouse look: MouseSensitivity x 0.00016 radians per mouse count.
    std::uint32_t mouse_sensitivity{12u};
    bool invert_camera_y{false};
};

// Where the player's copy of the game lives (the folder holding PSP_GAME).
// Empty: the in-app import location, %LOCALAPPDATA%\SOCOM-FTB\<variant>\game.
struct GameConfiguration {
    std::filesystem::path root{};
};

// Texture dump/replacement (socom_texture_packs.hpp). Replacements are always
// used when present; Dump writes every new texture to textures\dump.
struct TexturesConfiguration {
    bool dump{false};
};

// HUD layout (only the game's own for now) and crosshair shape
// (MODS > UI / DISPLAY).
enum class HudStyle : std::uint8_t {
    Original,
};

// Original keeps the game's reticle; the others replace it with a crosshair
// drawn by the PC overlay at the reticle's centre.
enum class CrosshairStyle : std::uint8_t {
    Original,
    Dot,
    Cross,
    CrossDot,
    Circle,
    CircleDot,
    TShape,   // a cross without the top arm
    Chevron,  // an inverted V under the aim point
    Count
};

enum class CrosshairColor : std::uint8_t { Original, White, Green, Red, Cyan, Yellow, Magenta, Count };

struct InterfaceConfiguration {
    HudStyle hud_style{HudStyle::Original};
    CrosshairStyle crosshair{CrosshairStyle::Original};
    CrosshairColor crosshair_color{CrosshairColor::Original};
    std::uint32_t crosshair_size{100u};     // percent, 50..200
    std::uint32_t crosshair_opacity{100u};  // percent, 20..100
    // Open and close with the game's own reticle spread (moving, firing).
    bool crosshair_dynamic{true};
    // Thin dark edge so the crosshair reads on bright ground.
    bool crosshair_outline{true};
};

// Choices of MODS > UI / DISPLAY.
inline constexpr std::uint32_t kMenuInternalScaleMax = 4u;
inline constexpr std::uint32_t kAntiAliasingOnSamples = 4u;

inline constexpr std::uint32_t kSettingsSchemaVersion = 1u;

struct SocomConfiguration {
    ControlsConfiguration controls{};
    DisplayConfiguration display{};
    RenderingConfiguration rendering{};
    AudioConfiguration audio{};
    TimingConfiguration timing{};
    DiagnosticsConfiguration diagnostics{};
    WidescreenConfiguration widescreen{};
    GameConfiguration game{};
    TexturesConfiguration textures{};
    InterfaceConfiguration ui{};
    // Last file applied (the most specific layer that existed).
    std::filesystem::path source_path{};
    // Every layer that was read, in order.
    std::vector<std::filesystem::path> loaded_files{};
    // The player's settings.ini, where in-game changes are written.
    std::filesystem::path settings_path{};
    // settings.ini declared a schema this build does not know: it is read
    // but never rewritten (docs/11-packaging.md section 1).
    bool settings_read_only{false};
    // --safe-mode: built-in defaults only, no mods, default HUD.
    bool safe_mode{false};
    std::filesystem::path executable_directory{};
    bool initialized{false};
    bool loaded_from_file{false};
    std::vector<std::string> warnings{};
};

// Parses one INI on top of the built-in defaults, without touching the
// process-global configuration. Exposed for tests and tools.
[[nodiscard]] SocomConfiguration load_socom_configuration(const std::filesystem::path &path);

// Applies one INI on top of `config` (missing file: no change).
void apply_socom_configuration_file(SocomConfiguration &config, const std::filesystem::path &path);

struct ConfigurationOptions {
    bool safe_mode{false};
    // settings.ini presets of active mods, in load order: applied before the
    // player's own settings.ini, so the player's choices win.
    std::vector<std::filesystem::path> preset_layers{};
};

// Layers, each optional, later wins:
//   1. built-in defaults;
//   2. <executable_dir>\SocomFTB.ini (developer or portable override; the
//      published package does not ship one);
//   3. settings presets of active mods (options.preset_layers);
//   4. %LOCALAPPDATA%\SOCOM-FTB\<variant>\config\settings.ini (the player's).
// PSPRECOMP_CONFIG=<file> replaces 2 and 3 with that one file (test runs).
// --safe-mode keeps only 1. A corrupt settings.ini is moved aside as
// settings.ini.corrupt-<timestamp> and its last backup is used instead.
void initialize_socom_configuration(const std::filesystem::path &executable_directory,
                                    const ConfigurationOptions &options = {});

[[nodiscard]] const SocomConfiguration &socom_configuration();

struct SettingUpdate {
    std::string section;  // "Display"
    std::string key;      // "Fullscreen"
    std::string value;    // "true"
};

// Writes keys to the player's settings.ini, keeping every other line and
// comment, and applies them to the in-memory configuration. The write is
// atomic (temporary file, then replace) and the previous file is kept as
// settings.ini.bak. Refused in safe mode and for a newer-schema file.
bool update_player_settings(std::initializer_list<SettingUpdate> updates, std::string *error = nullptr);

// The built-in defaults as a commented settings.ini.
[[nodiscard]] std::string default_settings_text();

[[nodiscard]] const char *display_resolution_mode_name(DisplayResolutionMode mode) noexcept;
[[nodiscard]] const char *display_aspect_mode_name(DisplayAspectMode mode) noexcept;
[[nodiscard]] const char *display_upscale_filter_name(DisplayUpscaleFilter filter) noexcept;
[[nodiscard]] const char *internal_resolution_mode_name(InternalResolutionMode mode) noexcept;
[[nodiscard]] const char *rendering_backend_name(RenderingBackend backend) noexcept;
[[nodiscard]] const char *fps_counter_mode_name(FpsCounterMode mode) noexcept;
// Rendering.DrawDistance as written to settings.ini ("4", "1.5").
[[nodiscard]] std::string draw_distance_text(float factor);
inline constexpr float kDrawDistanceMin = 1.0f;
inline constexpr float kDrawDistanceMax = 8.0f;
[[nodiscard]] const char *hud_style_name(HudStyle style) noexcept;
[[nodiscard]] const char *crosshair_style_name(CrosshairStyle style) noexcept;
[[nodiscard]] const char *crosshair_color_name(CrosshairColor color) noexcept;

// "Auto" or "1920x1080".
[[nodiscard]] std::string output_resolution_text(std::uint32_t width, std::uint32_t height);

// Resolved widescreen ratio, or 0 when the correction is off. "auto" resolves
// against the surface the game is actually presented on.
[[nodiscard]] float resolve_widescreen_aspect_ratio(
    const SocomConfiguration &configuration,
    std::uint32_t surface_width, std::uint32_t surface_height) noexcept;

// The Hor+ factor this process runs with, resolved once by
// initialize_socom_configuration() from [Widescreen] and the display: the
// presented aspect divided by 480:272, or 1 when widescreen is off or the
// screen is not wider than the PSP's. Changing it needs a restart (the
// render targets are sized from it).
[[nodiscard]] float active_widescreen_factor() noexcept;

// How much wider than the PSP screen the game is shown: 1 when the correction
// is off or the target already has the PSP shape.
[[nodiscard]] float widescreen_stretch_factor(
    const SocomConfiguration &configuration,
    std::uint32_t surface_width, std::uint32_t surface_height) noexcept;

} // namespace socom
