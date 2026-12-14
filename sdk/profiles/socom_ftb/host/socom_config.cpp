#include "socom_config.hpp"

#include "socom_player_paths.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <limits>
#include <mutex>
#include <sstream>
#include <string_view>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// windows.h defines min/max as macros, which turns std::max(...) into a syntax
// error at the GetSystemMetrics calls below.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace socom {
namespace {

std::string trim_copy(std::string value) {
    const auto not_space = [](unsigned char ch) { return std::isspace(ch) == 0; };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), not_space));
    value.erase(std::find_if(value.rbegin(), value.rend(), not_space).base(), value.end());
    return value;
}

std::string lowercase_copy(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return value;
}

std::string strip_inline_comment(std::string value) {
    bool quoted = false;
    char quote = '\0';
    for (std::size_t index = 0; index < value.size(); ++index) {
        const char ch = value[index];
        if ((ch == '\'' || ch == '"')) {
            if (!quoted) {
                quoted = true;
                quote = ch;
            } else if (quote == ch) {
                quoted = false;
            }
            continue;
        }
        if (!quoted && (ch == ';' || ch == '#')) {
            value.resize(index);
            break;
        }
    }
    return trim_copy(std::move(value));
}

std::string unquote(std::string value) {
    if (value.size() >= 2u && (value.front() == '"' || value.front() == '\'') && value.back() == value.front())
        return value.substr(1u, value.size() - 2u);
    return value;
}

bool parse_bool(std::string value, bool &out) {
    value = lowercase_copy(trim_copy(std::move(value)));
    if (value == "1" || value == "true" || value == "yes" || value == "on") {
        out = true;
        return true;
    }
    if (value == "0" || value == "false" || value == "no" || value == "off") {
        out = false;
        return true;
    }
    return false;
}

bool parse_u32(std::string value, std::uint32_t minimum, std::uint32_t maximum,
               std::uint32_t &out) {
    value = trim_copy(std::move(value));
    if (value.empty()) return false;
    errno = 0;
    char *end = nullptr;
    const unsigned long parsed = std::strtoul(value.c_str(), &end, 10);
    if (errno == ERANGE || end == value.c_str() || *end != '\0' ||
        parsed < minimum || parsed > maximum) {
        return false;
    }
    out = static_cast<std::uint32_t>(parsed);
    return true;
}

bool parse_u64(std::string value, std::uint64_t minimum, std::uint64_t maximum,
               std::uint64_t &out) {
    value = trim_copy(std::move(value));
    if (value.empty()) return false;
    errno = 0;
    char *end = nullptr;
    const unsigned long long parsed = std::strtoull(value.c_str(), &end, 10);
    if (errno == ERANGE || end == value.c_str() || *end != '\0' ||
        parsed < minimum || parsed > maximum) {
        return false;
    }
    out = static_cast<std::uint64_t>(parsed);
    return true;
}

void warning(SocomConfiguration &config, const std::filesystem::path &file, std::size_t line,
             const std::string &message) {
    std::ostringstream stream;
    stream << file.filename().string() << " line " << line << ": " << message;
    config.warnings.push_back(stream.str());
}

struct ParseContext {
    SocomConfiguration &config;
    const std::filesystem::path &file;
    std::size_t line{};
    void warn(const std::string &message) const { warning(config, file, line, message); }
};

// "auto" (0x0) or "WIDTHxHEIGHT".
bool parse_output_resolution(const std::string &value, std::uint32_t &width, std::uint32_t &height) {
    const std::string text = lowercase_copy(trim_copy(value));
    if (text == "auto") {
        width = 0u;
        height = 0u;
        return true;
    }
    const std::size_t separator = text.find('x');
    if (separator == std::string::npos) return false;
    std::uint32_t parsed_width = 0u;
    std::uint32_t parsed_height = 0u;
    if (!parse_u32(text.substr(0u, separator), 320u, 16384u, parsed_width)) return false;
    if (!parse_u32(text.substr(separator + 1u), 180u, 16384u, parsed_height)) return false;
    width = parsed_width;
    height = parsed_height;
    return true;
}

void apply_display_key(const ParseContext &at, const std::string &key, const std::string &value) {
    SocomConfiguration &config = at.config;
    if (key == "enabled") {
        if (!parse_bool(value, config.display.enabled)) at.warn("Display.Enabled expects true/false");
        return;
    }
    if (key == "resolutionmode" || key == "resolution") {
        const std::string mode = lowercase_copy(trim_copy(value));
        if (mode == "psp" || mode == "pspnative" || mode == "nativepsp" || mode == "480x272")
            config.display.resolution_mode = DisplayResolutionMode::PspNative;
        else if (mode == "custom")
            config.display.resolution_mode = DisplayResolutionMode::Custom;
        else if (mode == "desktop" || mode == "native" || mode == "monitor")
            config.display.resolution_mode = DisplayResolutionMode::Desktop;
        else if (mode == "auto")
            config.display.resolution_mode = DisplayResolutionMode::Auto;
        else
            at.warn("Display.ResolutionMode expects Auto, PSP, Custom or Desktop");
        return;
    }
    if (key == "width") {
        if (!parse_u32(value, 320u, 16384u, config.display.custom_width))
            at.warn("Display.Width must be between 320 and 16384");
        return;
    }
    if (key == "height") {
        if (!parse_u32(value, 180u, 16384u, config.display.custom_height))
            at.warn("Display.Height must be between 180 and 16384");
        return;
    }
    if (key == "fullscreen" || key == "borderlessfullscreen") {
        if (!parse_bool(value, config.display.fullscreen)) at.warn("Display.Fullscreen expects true/false");
        return;
    }
    if (key == "aspectratio" || key == "aspectmode") {
        const std::string aspect = lowercase_copy(trim_copy(value));
        if (aspect == "preserve" || aspect == "keep" || aspect == "letterbox")
            config.display.aspect_mode = DisplayAspectMode::Preserve;
        else if (aspect == "stretch" || aspect == "fill")
            config.display.aspect_mode = DisplayAspectMode::Stretch;
        else
            at.warn("Display.AspectRatio expects Preserve or Stretch");
        return;
    }
    if (key == "upscalefilter" || key == "filter") {
        const std::string filter = lowercase_copy(trim_copy(value));
        if (filter == "nearest" || filter == "point" || filter == "pixel")
            config.display.upscale_filter = DisplayUpscaleFilter::Nearest;
        else if (filter == "bilinear" || filter == "linear" || filter == "smooth")
            config.display.upscale_filter = DisplayUpscaleFilter::Bilinear;
        else
            at.warn("Display.UpscaleFilter expects Nearest or Bilinear");
        return;
    }
    if (key == "integerscale") {
        if (!parse_bool(value, config.display.integer_scale)) at.warn("Display.IntegerScale expects true/false");
        return;
    }
    if (key == "vsync") {
        if (!parse_bool(value, config.display.vsync)) at.warn("Display.VSync expects true/false");
        return;
    }
    if (key == "runinbackground") {
        if (!parse_bool(value, config.display.run_in_background))
            at.warn("Display.RunInBackground expects true/false");
        return;
    }
    if (key == "showfps" || key == "fpscounter") {
        const std::string mode = lowercase_copy(trim_copy(value));
        bool enabled = false;
        if (mode == "full" || mode == "detailed")
            config.display.fps_counter = FpsCounterMode::Full;
        else if (mode == "fps" || mode == "on")
            config.display.fps_counter = FpsCounterMode::Fps;
        else if (mode == "off")
            config.display.fps_counter = FpsCounterMode::Off;
        else if (parse_bool(value, enabled))
            config.display.fps_counter = enabled ? FpsCounterMode::Fps : FpsCounterMode::Off;
        else
            at.warn("Display.ShowFPS expects Off, Fps or Full");
        return;
    }
    if (key == "outputresolution") {
        if (!parse_output_resolution(value, config.display.output_width, config.display.output_height))
            at.warn("Display.OutputResolution expects Auto or WIDTHxHEIGHT (320..16384 x 180..16384)");
        return;
    }
    at.warn("unknown [Display] key '" + key + "'");
}

void apply_rendering_key(const ParseContext &at, const std::string &key, const std::string &value) {
    SocomConfiguration &config = at.config;
    if (key == "backend" || key == "renderingbackend") {
        const std::string backend = lowercase_copy(trim_copy(value));
        if (backend == "software" || backend == "cpu")
            config.rendering.backend = RenderingBackend::Software;
        else if (backend == "directx12" || backend == "dx12" || backend == "d3d12" || backend == "gpu")
            config.rendering.backend = RenderingBackend::DirectX12;
        else
            at.warn("Rendering.Backend expects Software or DirectX12");
        return;
    }
    if (key == "internalresolutionmode" || key == "internalmode") {
        const std::string mode = lowercase_copy(trim_copy(value));
        if (mode == "psp" || mode == "pspnative" || mode == "480x272")
            config.rendering.internal_resolution_mode = InternalResolutionMode::PspNative;
        else if (mode == "scale" || mode == "scaled")
            config.rendering.internal_resolution_mode = InternalResolutionMode::Scale;
        else if (mode == "custom")
            config.rendering.internal_resolution_mode = InternalResolutionMode::Custom;
        else if (mode == "desktop" || mode == "native" || mode == "monitor")
            config.rendering.internal_resolution_mode = InternalResolutionMode::Desktop;
        else
            at.warn("Rendering.InternalResolutionMode expects PSP, Scale, Custom or Desktop");
        return;
    }
    if (key == "internalscale" || key == "scale") {
        if (!parse_u32(value, 1u, 8u, config.rendering.internal_scale))
            at.warn("Rendering.InternalScale must be between 1 and 8");
        return;
    }
    if (key == "msaa" || key == "multisampling") {
        std::uint32_t samples = 0u;
        if (!parse_u32(value, 1u, 16u, samples) ||
            (samples != 1u && samples != 2u && samples != 4u && samples != 8u && samples != 16u)) {
            at.warn("Rendering.MSAA expects 1, 2, 4, 8 or 16");
            return;
        }
        config.rendering.msaa = samples;
        return;
    }
    if (key == "hardwaretransform") {
        if (!parse_bool(value, config.rendering.hardware_transform))
            at.warn("Rendering.HardwareTransform expects true/false");
        return;
    }
    if (key == "dx12gecolor" || key == "directx12gecolor" || key == "nativege") {
        if (!parse_bool(value, config.rendering.dx12_ge_color)) at.warn("Rendering.DX12GEColor expects true/false");
        return;
    }
    if (key == "texturecacheentries" || key == "texturecachelimit") {
        if (!parse_u32(value, 256u, 32768u, config.rendering.texture_cache_entries))
            at.warn("Rendering.TextureCacheEntries must be between 256 and 32768");
        return;
    }
    if (key == "texturecachemb" || key == "texturecachememorymb") {
        if (!parse_u32(value, 32u, 2048u, config.rendering.texture_cache_mb))
            at.warn("Rendering.TextureCacheMB must be between 32 and 2048");
        return;
    }
    if (key == "depthprecision" || key == "depthbits") {
        std::uint32_t bits = 0u;
        if (!parse_u32(value, 16u, 32u, bits) || (bits != 16u && bits != 24u && bits != 32u)) {
            at.warn("Rendering.DepthPrecision expects 16, 24 or 32");
            return;
        }
        config.rendering.depth_precision = bits;
        return;
    }
    if (key == "drawdistance" || key == "viewdistance") {
        std::string text = lowercase_copy(trim_copy(value));
        if (text == "original") text = "1";
        if (!text.empty() && text.back() == 'x') text.pop_back();
        char *end = nullptr;
        const float factor = std::strtof(text.c_str(), &end);
        if (text.empty() || end == nullptr || *end != '\0' || !std::isfinite(factor) || factor < kDrawDistanceMin ||
            factor > kDrawDistanceMax) {
            at.warn("Rendering.DrawDistance must be between 1 (Original) and 8");
            return;
        }
        config.rendering.draw_distance = factor;
        return;
    }
    if (key == "anisotropicfiltering" || key == "anisotropy") {
        if (!parse_u32(value, 1u, 16u, config.rendering.anisotropic_filtering))
            at.warn("Rendering.AnisotropicFiltering must be between 1 and 16");
        return;
    }
    if (key == "internalwidth") {
        if (!parse_u32(value, 480u, 16384u, config.rendering.internal_width))
            at.warn("Rendering.InternalWidth must be between 480 and 16384");
        return;
    }
    if (key == "internalheight") {
        if (!parse_u32(value, 272u, 16384u, config.rendering.internal_height))
            at.warn("Rendering.InternalHeight must be between 272 and 16384");
        return;
    }
    if (key == "experimentalgpucolorpreview" || key == "gpucolorpreview") {
        if (!parse_bool(value, config.rendering.experimental_gpu_color_preview))
            at.warn("Rendering.ExperimentalGpuColorPreview expects true/false");
        return;
    }
    if (key == "geometrydebugcolors" || key == "gpugeometrydebugcolors") {
        if (!parse_bool(value, config.rendering.gpu_geometry_debug_colors))
            at.warn("Rendering.GeometryDebugColors expects true/false");
        return;
    }
    if (key == "dumpgpuframevblank" || key == "dumpinternalframevblank") {
        if (!parse_u64(value, 0u, 1000000000u, config.rendering.dump_gpu_frame_vblank))
            at.warn("Rendering.DumpGpuFrameVblank must be between 0 and 1000000000");
        return;
    }
    // AntiAliasing=On|Off is the menu's switch: multisampling at 4 samples or
    // none. Other values (SMAA, from the VCS Vulkan post-process path that
    // never ran on the DX12 backend) are still accepted silently.
    if (key == "antialiasing") {
        bool enabled = false;
        if (parse_bool(value, enabled)) config.rendering.msaa = enabled ? kAntiAliasingOnSamples : 1u;
        return;
    }
    if (key == "smaa") return;
    at.warn("unknown [Rendering] key '" + key + "'");
}

void apply_interface_key(const ParseContext &at, const std::string &key, const std::string &value) {
    SocomConfiguration &config = at.config;
    const std::string text = lowercase_copy(trim_copy(value));
    if (key == "hudstyle") {
        if (text == "original")
            config.ui.hud_style = HudStyle::Original;
        else
            at.warn("Interface.HudStyle expects Original");
        return;
    }
    if (key == "crosshair" || key == "crosshairstyle") {
        for (std::uint8_t i = 0u; i < static_cast<std::uint8_t>(CrosshairStyle::Count); ++i) {
            const auto style = static_cast<CrosshairStyle>(i);
            if (text == lowercase_copy(crosshair_style_name(style))) {
                config.ui.crosshair = style;
                return;
            }
        }
        at.warn("Interface.Crosshair expects Original, Dot, Cross, CrossDot, Circle, CircleDot, T or Chevron");
        return;
    }
    if (key == "crosshaircolor" || key == "crosshaircolour") {
        for (std::uint8_t i = 0u; i < static_cast<std::uint8_t>(CrosshairColor::Count); ++i) {
            const auto color = static_cast<CrosshairColor>(i);
            if (text == lowercase_copy(crosshair_color_name(color))) {
                config.ui.crosshair_color = color;
                return;
            }
        }
        at.warn("Interface.CrosshairColor expects Original, White, Green, Red, Cyan, Yellow or Magenta");
        return;
    }
    if (key == "crosshairsize") {
        if (!parse_u32(value, 50u, 200u, config.ui.crosshair_size))
            at.warn("Interface.CrosshairSize must be between 50 and 200 (percent)");
        return;
    }
    if (key == "crosshairopacity") {
        if (!parse_u32(value, 20u, 100u, config.ui.crosshair_opacity))
            at.warn("Interface.CrosshairOpacity must be between 20 and 100 (percent)");
        return;
    }
    if (key == "crosshairspread") {
        if (text == "dynamic") config.ui.crosshair_dynamic = true;
        else if (text == "static") config.ui.crosshair_dynamic = false;
        else at.warn("Interface.CrosshairSpread expects Dynamic or Static");
        return;
    }
    if (key == "crosshairoutline") {
        if (!parse_bool(value, config.ui.crosshair_outline)) at.warn("Interface.CrosshairOutline expects true/false");
        return;
    }
    at.warn("unknown [Interface] key '" + key + "'");
}

void apply_audio_key(const ParseContext &at, const std::string &key, const std::string &value) {
    SocomConfiguration &config = at.config;
    if (key == "enabled") {
        if (!parse_bool(value, config.audio.enabled)) at.warn("Audio.Enabled expects true/false");
        return;
    }
    if (key == "volume") {
        if (!parse_u32(value, 0u, 400u, config.audio.volume)) at.warn("Audio.Volume must be between 0 and 400 (percent)");
        return;
    }
    if (key == "diagnostics" || key == "performancelog") {
        if (!parse_bool(value, config.audio.diagnostics)) at.warn("Audio.Diagnostics expects true/false");
        return;
    }
    if (key == "prebufferblocks") {
        if (!parse_u32(value, 2u, 22u, config.audio.prebuffer_blocks))
            at.warn("Audio.PrebufferBlocks must be between 2 and 22");
        return;
    }
    if (key == "recoveryprebufferblocks") {
        if (!parse_u32(value, 2u, 22u, config.audio.recovery_prebuffer_blocks))
            at.warn("Audio.RecoveryPrebufferBlocks must be between 2 and 22");
        return;
    }
    at.warn("unknown [Audio] key '" + key + "'");
}

// Accepts "auto" or "x:y" (e.g. 21:9).
bool parse_aspect_ratio(const std::string &value, std::uint32_t &x, std::uint32_t &y) {
    if (lowercase_copy(trim_copy(value)) == "auto") { x = 0u; y = 0u; return true; }
    const std::size_t separator = value.find(':');
    if (separator == std::string::npos) return false;
    std::uint32_t parsed_x = 0u;
    std::uint32_t parsed_y = 0u;
    if (!parse_u32(value.substr(0u, separator), 1u, 1000u, parsed_x)) return false;
    if (!parse_u32(value.substr(separator + 1u), 1u, 1000u, parsed_y)) return false;
    // docs/05 section 8: ratios outside 1.2:1 .. 4:1 are refused.
    const double ratio = static_cast<double>(parsed_x) / static_cast<double>(parsed_y);
    if (ratio < 1.2 || ratio > 4.0) return false;
    x = parsed_x;
    y = parsed_y;
    return true;
}

void apply_controls_key(const ParseContext &at, const std::string &key, const std::string &value) {
    SocomConfiguration &config = at.config;
    if (key == "mousesensitivity") {
        if (!parse_u32(value, 1u, 100u, config.controls.mouse_sensitivity))
            at.warn("Controls.MouseSensitivity must be between 1 and 100");
        return;
    }
    if (key == "invertcameray") {
        if (!parse_bool(value, config.controls.invert_camera_y)) at.warn("Controls.InvertCameraY expects true/false");
        return;
    }
    // Keys inherited from the VCS fork; accepted so an old INI loads cleanly.
    if (key == "camerastick" || key == "mousecamera" || key == "moderncontrolscheme" ||
        key == "pedcamerauplimitdegrees" || key == "pedcamerauplimit")
        return;
    at.warn("unknown [Controls] key '" + key + "'");
}

void apply_widescreen_key(const ParseContext &at, const std::string &key, const std::string &value) {
    SocomConfiguration &config = at.config;
    if (key == "enabled") {
        if (!parse_bool(value, config.widescreen.enabled)) at.warn("Widescreen.Enabled expects true/false");
        return;
    }
    if (key == "aspectratio" || key == "forceaspectratio") {
        if (!parse_aspect_ratio(value, config.widescreen.aspect_x, config.widescreen.aspect_y))
            at.warn("Widescreen.AspectRatio expects 'auto' or 'x:y' between 1.2:1 and 4:1 (e.g. 21:9)");
        return;
    }
    at.warn("unknown [Widescreen] key '" + key + "'");
}

void apply_timing_key(const ParseContext &at, const std::string &key, const std::string &value) {
    SocomConfiguration &config = at.config;
    if (key == "framerate" || key == "fps" || key == "targetfps") {
        std::uint32_t frame_rate = 0u;
        if (!parse_u32(value, 30u, 240u, frame_rate) ||
            (frame_rate != 30u && frame_rate != 60u && frame_rate != 120u &&
             frame_rate != 200u && frame_rate != 240u)) {
            at.warn("Timing.FrameRate expects 30, 60, 120, 200 or 240");
            return;
        }
        config.timing.frame_rate = frame_rate;
        return;
    }
    if (key == "realtimespeeddiagnostics" || key == "showspeeddiagnostics") {
        if (!parse_bool(value, config.timing.realtime_speed_diagnostics))
            at.warn("Timing.RealtimeSpeedDiagnostics expects true/false");
        return;
    }
    if (key == "realtimespeedintervalvblanks" || key == "speedintervalvblanks") {
        if (!parse_u64(value, 1u, 36000u, config.timing.realtime_speed_interval_vblanks))
            at.warn("Timing.RealtimeSpeedIntervalVblanks must be between 1 and 36000");
        return;
    }
    at.warn("unknown [Timing] key '" + key + "'");
}

void apply_diagnostics_key(const ParseContext &at, const std::string &key, const std::string &value) {
    SocomConfiguration &config = at.config;
    if (key == "logtofile" || key == "enablelog" || key == "enabled") {
        if (!parse_bool(value, config.diagnostics.log_to_file)) at.warn("Diagnostics.LogToFile expects true/false");
        return;
    }
    if (key == "logfile" || key == "filename") {
        // A bare file name: the log always lives in the logs folder.
        const std::filesystem::path name = std::filesystem::path(unquote(trim_copy(value))).filename();
        if (name.empty())
            at.warn("Diagnostics.LogFile must be a file name");
        else
            config.diagnostics.log_file = name.string();
        return;
    }
    if (key == "flusheveryline" || key == "autoflush") {
        if (!parse_bool(value, config.diagnostics.flush_every_line))
            at.warn("Diagnostics.FlushEveryLine expects true/false");
        return;
    }
    at.warn("unknown [Diagnostics] key '" + key + "'");
}

void apply_textures_key(const ParseContext &at, const std::string &key, const std::string &value) {
    if (key == "dump") {
        if (!parse_bool(value, at.config.textures.dump)) at.warn("Textures.Dump expects true/false");
        return;
    }
    at.warn("unknown [Textures] key '" + key + "'");
}

void apply_game_key(const ParseContext &at, const std::string &key, const std::string &value) {
    if (key == "root" || key == "path" || key == "gameroot") {
        at.config.game.root = std::filesystem::u8path(unquote(trim_copy(value)));
        return;
    }
    at.warn("unknown [Game] key '" + key + "'");
}

// [Meta] SchemaVersion: returns the version declared by the file, 0 if none.
std::uint32_t apply_meta_key(const ParseContext &at, const std::string &key, const std::string &value) {
    if (key == "schemaversion") {
        std::uint32_t version = 0u;
        if (!parse_u32(value, 1u, 1000000u, version)) at.warn("Meta.SchemaVersion must be a positive integer");
        return version;
    }
    at.warn("unknown [Meta] key '" + key + "'");
    return 0u;
}

// Sections that belonged to the VCS fork's optional modules (Project2DFX,
// clouds, HDR). Silently accepted: an old INI must not spam warnings.
bool is_retired_section(const std::string &section) {
    static constexpr std::string_view kRetired[] = {
        "project2dfx", "project 2dfx", "lodlights", "lod lights", "trafficlights", "traffic lights",
        "blinkinglights", "blinking lights", "skygfx", "heliheight", "heli height", "drawdistance",
        "draw distance", "simulatehdr", "simulate hdr", "volumetricclouds", "volumetric clouds"};
    return std::find(std::begin(kRetired), std::end(kRetired), section) != std::end(kRetired);
}

// Returns false when the file exists but is not a text INI (binary garbage,
// NUL bytes): the caller treats it as corrupt. `schema` receives [Meta].
bool apply_file(SocomConfiguration &config, const std::filesystem::path &path, std::uint32_t *schema) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return true;
    std::string content((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (content.find('\0') != std::string::npos) return false;
    config.loaded_from_file = true;
    config.source_path = path;
    config.loaded_files.push_back(path);

    std::istringstream lines(content);
    std::string section;
    std::string raw_line;
    ParseContext at{config, path, 0u};
    while (std::getline(lines, raw_line)) {
        ++at.line;
        if (at.line == 1u && raw_line.size() >= 3u && static_cast<unsigned char>(raw_line[0]) == 0xEFu &&
            static_cast<unsigned char>(raw_line[1]) == 0xBBu && static_cast<unsigned char>(raw_line[2]) == 0xBFu)
            raw_line.erase(0u, 3u);
        std::string line = trim_copy(raw_line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = lowercase_copy(trim_copy(line.substr(1u, line.size() - 2u)));
            continue;
        }
        const std::size_t separator = line.find('=');
        if (separator == std::string::npos) {
            at.warn("expected key=value");
            continue;
        }
        const std::string key = lowercase_copy(trim_copy(line.substr(0u, separator)));
        // Paths keep their ';' and '#': only [Game] Root takes one.
        const std::string value = section == "game" ? trim_copy(line.substr(separator + 1u))
                                                    : strip_inline_comment(line.substr(separator + 1u));
        if (section == "display")
            apply_display_key(at, key, value);
        else if (section == "rendering")
            apply_rendering_key(at, key, value);
        else if (section == "audio")
            apply_audio_key(at, key, value);
        else if (section == "timing")
            apply_timing_key(at, key, value);
        else if (section == "diagnostics" || section == "logging")
            apply_diagnostics_key(at, key, value);
        else if (section == "widescreen")
            apply_widescreen_key(at, key, value);
        else if (section == "controls")
            apply_controls_key(at, key, value);
        else if (section == "game")
            apply_game_key(at, key, value);
        else if (section == "textures")
            apply_textures_key(at, key, value);
        else if (section == "interface")
            apply_interface_key(at, key, value);
        else if (section == "meta") {
            const std::uint32_t version = apply_meta_key(at, key, value);
            if (schema != nullptr && version != 0u) *schema = version;
        } else if (is_retired_section(section)) {
        } else if (section.empty())
            at.warn("key outside a section");
        else
            at.warn("unknown section [" + section + "]");
    }
    return true;
}

SocomConfiguration &global_configuration() {
    static SocomConfiguration config;
    return config;
}

std::mutex &global_configuration_mutex() {
    static std::mutex mutex;
    return mutex;
}

void set_environment_value(const char *name, const std::string &value) {
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

std::string timestamp_suffix() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    std::ostringstream out;
    out << std::put_time(&local, "%Y%m%d-%H%M%S");
    return out.str();
}

// Replace `path` with `content`: write a sibling temporary, flush it, then
// swap it in. ReplaceFileW keeps the old file as the backup in the same step.
bool write_file_atomically(const std::filesystem::path &path, const std::string &content,
                           const std::filesystem::path &backup, std::string &error) {
    std::filesystem::path temporary = path;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            error = "cannot create " + temporary.string();
            return false;
        }
        output.write(content.data(), static_cast<std::streamsize>(content.size()));
        output.flush();
        if (!output) {
            error = "cannot write " + temporary.string();
            return false;
        }
    }
#if defined(_WIN32)
    if (std::filesystem::exists(path)) {
        if (!ReplaceFileW(path.c_str(), temporary.c_str(), backup.empty() ? nullptr : backup.c_str(),
                          REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr)) {
            error = "cannot replace " + path.string() + " (error " + std::to_string(GetLastError()) + ")";
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            return false;
        }
        return true;
    }
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error = "cannot move " + temporary.string() + " into place";
        return false;
    }
    return true;
#else
    std::error_code ec;
    if (!backup.empty() && std::filesystem::exists(path)) std::filesystem::copy_file(path, backup,
        std::filesystem::copy_options::overwrite_existing, ec);
    std::filesystem::rename(temporary, path, ec);
    if (ec) error = ec.message();
    return !ec;
#endif
}

void export_runtime_environment(const SocomConfiguration &config) {
    // Explicit environment values remain authoritative for scripted runs.
    if (config.timing.realtime_speed_diagnostics && std::getenv("PSPRECOMP_REALTIME_SPEED_DIAG") == nullptr)
        set_environment_value("PSPRECOMP_REALTIME_SPEED_DIAG", "1");
    if (std::getenv("PSPRECOMP_REALTIME_SPEED_INTERVAL") == nullptr)
        set_environment_value("PSPRECOMP_REALTIME_SPEED_INTERVAL",
                              std::to_string(config.timing.realtime_speed_interval_vblanks));
    if (std::getenv("PSPRECOMP_GE_BACKEND") == nullptr)
        set_environment_value("PSPRECOMP_GE_BACKEND",
                              config.rendering.backend == RenderingBackend::DirectX12 ? "directx12" : "software");
    const InternalResolutionDimensions internal = resolve_internal_resolution(config.rendering);
    if (std::getenv("PSPRECOMP_INTERNAL_WIDTH") == nullptr)
        set_environment_value("PSPRECOMP_INTERNAL_WIDTH", std::to_string(internal.width));
    if (std::getenv("PSPRECOMP_INTERNAL_HEIGHT") == nullptr)
        set_environment_value("PSPRECOMP_INTERNAL_HEIGHT", std::to_string(internal.height));
    if (std::getenv("PSPRECOMP_GE_GPU_TEXTURE_DECODE_LIMIT") == nullptr)
        set_environment_value("PSPRECOMP_GE_GPU_TEXTURE_DECODE_LIMIT",
                              std::to_string(config.rendering.texture_cache_entries));
    if (std::getenv("PSPRECOMP_GE_GPU_TEXTURE_CACHE_MB") == nullptr)
        set_environment_value("PSPRECOMP_GE_GPU_TEXTURE_CACHE_MB", std::to_string(config.rendering.texture_cache_mb));
    if (config.rendering.experimental_gpu_color_preview && std::getenv("PSPRECOMP_GE_GPU_COLOR_PREVIEW") == nullptr)
        set_environment_value("PSPRECOMP_GE_GPU_COLOR_PREVIEW", "1");
    if (config.rendering.gpu_geometry_debug_colors && std::getenv("PSPRECOMP_GE_GPU_GEOMETRY_DEBUG_COLORS") == nullptr)
        set_environment_value("PSPRECOMP_GE_GPU_GEOMETRY_DEBUG_COLORS", "1");
    if (config.rendering.dump_gpu_frame_vblank != 0u && std::getenv("PSPRECOMP_GE_GPU_DUMP_VBLANK") == nullptr)
        set_environment_value("PSPRECOMP_GE_GPU_DUMP_VBLANK", std::to_string(config.rendering.dump_gpu_frame_vblank));
}

const char *bool_text(bool value) { return value ? "true" : "false"; }

float g_widescreen_factor = 1.0f;

} // namespace

DisplaySurfaceDimensions resolve_display_surface_dimensions(
    const DisplayConfiguration &configuration) noexcept {
    switch (configuration.resolution_mode) {
    case DisplayResolutionMode::PspNative:
        return {480u, 272u};
    case DisplayResolutionMode::Custom:
        return {std::clamp(configuration.custom_width, 320u, 16384u),
                std::clamp(configuration.custom_height, 180u, 16384u)};
    case DisplayResolutionMode::Auto:
    case DisplayResolutionMode::Desktop:
#if defined(_WIN32)
        return {static_cast<std::uint32_t>(std::max(320, GetSystemMetrics(SM_CXSCREEN))),
                static_cast<std::uint32_t>(std::max(180, GetSystemMetrics(SM_CYSCREEN)))};
#else
        return {std::clamp(configuration.custom_width, 320u, 16384u),
                std::clamp(configuration.custom_height, 180u, 16384u)};
#endif
    }
    return {480u, 272u};
}

PresentationRectangle calculate_presentation_rectangle(
    std::uint32_t client_width, std::uint32_t client_height,
    std::uint32_t source_width, std::uint32_t source_height,
    DisplayAspectMode aspect_mode, bool integer_scale) noexcept {
    if (client_width == 0u || client_height == 0u) return {};
    if (aspect_mode == DisplayAspectMode::Stretch || source_width == 0u || source_height == 0u) {
        return PresentationRectangle{0, 0, static_cast<std::int32_t>(client_width),
                                     static_cast<std::int32_t>(client_height)};
    }
    const double horizontal = static_cast<double>(client_width) / static_cast<double>(source_width);
    const double vertical = static_cast<double>(client_height) / static_cast<double>(source_height);
    double scale = std::min(horizontal, vertical);
    if (integer_scale && scale >= 1.0) scale = std::max(1.0, std::floor(scale));
    const std::uint32_t width = std::clamp<std::uint32_t>(
        static_cast<std::uint32_t>(std::llround(static_cast<double>(source_width) * scale)), 1u, client_width);
    const std::uint32_t height = std::clamp<std::uint32_t>(
        static_cast<std::uint32_t>(std::llround(static_cast<double>(source_height) * scale)), 1u, client_height);
    return PresentationRectangle{
        static_cast<std::int32_t>((client_width - width) / 2u),
        static_cast<std::int32_t>((client_height - height) / 2u),
        static_cast<std::int32_t>(width), static_cast<std::int32_t>(height)};
}

OutputImageLayout calculate_output_image_layout(
    std::uint32_t client_width, std::uint32_t client_height,
    std::uint32_t source_width, std::uint32_t source_height,
    const DisplayConfiguration &display) noexcept {
    OutputImageLayout layout;
    if (display.output_width == 0u || display.output_height == 0u) {
        layout.image_width = client_width;
        layout.image_height = client_height;
        layout.target_in_image = calculate_presentation_rectangle(client_width, client_height, source_width,
                                                                  source_height, display.aspect_mode,
                                                                  display.integer_scale);
        layout.image_in_client = {0, 0, static_cast<std::int32_t>(client_width),
                                  static_cast<std::int32_t>(client_height)};
        layout.target_in_client = layout.target_in_image;
        return layout;
    }
    layout.image_width = display.output_width;
    layout.image_height = display.output_height;
    layout.target_in_image = calculate_presentation_rectangle(display.output_width, display.output_height,
                                                              source_width, source_height, display.aspect_mode,
                                                              display.integer_scale);
    // The image keeps its own shape in the window unless the player asked
    // for a stretched picture.
    layout.image_in_client = calculate_presentation_rectangle(client_width, client_height, display.output_width,
                                                              display.output_height, display.aspect_mode, false);
    layout.intermediate = !(layout.image_in_client.width == static_cast<std::int32_t>(display.output_width) &&
                            layout.image_in_client.height == static_cast<std::int32_t>(display.output_height));
    const double scale_x = static_cast<double>(layout.image_in_client.width) / display.output_width;
    const double scale_y = static_cast<double>(layout.image_in_client.height) / display.output_height;
    layout.target_in_client = {
        layout.image_in_client.x + static_cast<std::int32_t>(std::lround(layout.target_in_image.x * scale_x)),
        layout.image_in_client.y + static_cast<std::int32_t>(std::lround(layout.target_in_image.y * scale_y)),
        static_cast<std::int32_t>(std::lround(layout.target_in_image.width * scale_x)),
        static_cast<std::int32_t>(std::lround(layout.target_in_image.height * scale_y))};
    return layout;
}

InternalResolutionDimensions resolve_internal_resolution(
    const RenderingConfiguration &configuration) noexcept {
    switch (configuration.internal_resolution_mode) {
    case InternalResolutionMode::PspNative:
        return {480u, 272u};
    case InternalResolutionMode::Scale: {
        // Hor+ widescreen renders anamorphically: the same 480x272 guest
        // screen into a target k times wider, presented at the wide aspect.
        const std::uint32_t scale = std::clamp(configuration.internal_scale, 1u, 8u);
        const double width = 480.0 * scale * std::max(1.0f, g_widescreen_factor);
        return {std::clamp<std::uint32_t>(static_cast<std::uint32_t>(std::lround(width / 2.0)) * 2u, 480u, 16384u),
                272u * scale};
    }
    case InternalResolutionMode::Custom:
        return {std::clamp(configuration.internal_width, 480u, 16384u),
                std::clamp(configuration.internal_height, 272u, 16384u)};
    case InternalResolutionMode::Desktop:
#if defined(_WIN32)
        return {static_cast<std::uint32_t>(std::max(480, GetSystemMetrics(SM_CXSCREEN))),
                static_cast<std::uint32_t>(std::max(272, GetSystemMetrics(SM_CYSCREEN)))};
#else
        return {std::clamp(configuration.internal_width, 480u, 16384u),
                std::clamp(configuration.internal_height, 272u, 16384u)};
#endif
    }
    return {480u, 272u};
}

void apply_socom_configuration_file(SocomConfiguration &config, const std::filesystem::path &path) {
    if (!apply_file(config, path, nullptr))
        config.warnings.push_back(path.filename().string() + " is not a text INI file; ignored");
}

SocomConfiguration load_socom_configuration(const std::filesystem::path &path) {
    SocomConfiguration config;
    config.source_path = path;
    apply_socom_configuration_file(config, path);
    return config;
}

void initialize_socom_configuration(const std::filesystem::path &executable_directory,
                                    const ConfigurationOptions &options) {
    SocomConfiguration loaded;
    loaded.executable_directory = executable_directory;
    loaded.safe_mode = options.safe_mode;
    loaded.settings_path = player_data_root() / "config" / "settings.ini";

    if (const char *override_path = std::getenv("PSPRECOMP_CONFIG");
        override_path != nullptr && *override_path != '\0') {
        // Test runs: exactly one file, and nothing is ever written.
        apply_socom_configuration_file(loaded, std::filesystem::u8path(override_path));
        loaded.settings_read_only = true;
    } else if (!options.safe_mode) {
        apply_socom_configuration_file(loaded, executable_directory / "SocomFTB.ini");
        for (const std::filesystem::path &preset : options.preset_layers) apply_socom_configuration_file(loaded, preset);
        std::uint32_t schema = 0u;
        if (!apply_file(loaded, loaded.settings_path, &schema)) {
            // Corrupt: keep it for inspection, fall back to the last backup.
            std::filesystem::path corrupt = loaded.settings_path;
            corrupt += ".corrupt-" + timestamp_suffix();
            std::error_code ec;
            std::filesystem::rename(loaded.settings_path, corrupt, ec);
            loaded.warnings.push_back("settings.ini was corrupt and was moved to " + corrupt.filename().string());
            std::filesystem::path backup = loaded.settings_path;
            backup += ".bak";
            schema = 0u;
            if (std::filesystem::exists(backup, ec) && apply_file(loaded, backup, &schema)) {
                std::filesystem::copy_file(backup, loaded.settings_path,
                                           std::filesystem::copy_options::overwrite_existing, ec);
                loaded.warnings.push_back("settings restored from settings.ini.bak");
            }
        }
        if (schema > kSettingsSchemaVersion) {
            loaded.settings_read_only = true;
            loaded.warnings.push_back("settings.ini was written by a newer version (schema " + std::to_string(schema) +
                                      "); it is used read-only and will not be changed by this version");
        }
    } else {
        loaded.settings_read_only = true;
    }
    loaded.initialized = true;
    {
        // Hor+: the presented aspect is the output resolution's when one is
        // set, else the monitor's for Auto/Desktop and fullscreen, the
        // configured window for Custom (or the forced ratio).
        DisplayConfiguration reference = loaded.display;
        if (reference.fullscreen) reference.resolution_mode = DisplayResolutionMode::Desktop;
        DisplaySurfaceDimensions surface = resolve_display_surface_dimensions(reference);
        if (loaded.display.output_width != 0u && loaded.display.output_height != 0u)
            surface = {loaded.display.output_width, loaded.display.output_height};
        g_widescreen_factor = widescreen_stretch_factor(loaded, surface.width, surface.height);
    }
    {
        std::lock_guard<std::mutex> guard(global_configuration_mutex());
        global_configuration() = std::move(loaded);
    }
    export_runtime_environment(global_configuration());
}

const SocomConfiguration &socom_configuration() {
    return global_configuration();
}

bool update_player_settings(std::initializer_list<SettingUpdate> updates, std::string *error) {
    std::lock_guard<std::mutex> guard(global_configuration_mutex());
    SocomConfiguration &config = global_configuration();
    auto fail = [&](std::string message) {
        if (error != nullptr) *error = std::move(message);
        return false;
    };
    if (config.safe_mode) return fail("safe mode: settings are not saved");
    if (config.settings_read_only || config.settings_path.empty())
        return fail("settings.ini is read-only for this version");

    // Current file as lines; each update replaces its key in its section or
    // is appended to the section (created at the end when missing).
    std::vector<std::string> lines;
    {
        std::ifstream input(config.settings_path, std::ios::binary);
        std::string line;
        while (input && std::getline(input, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(line);
        }
    }
    if (lines.empty()) {
        lines.push_back("; SOCOM FTB PC settings. Built-in defaults apply to every key not listed here;");
        lines.push_back("; see defaults\\settings.ini in the program folder for the full list.");
        lines.push_back("[Meta]");
        lines.push_back("SchemaVersion=" + std::to_string(kSettingsSchemaVersion));
    }
    for (const SettingUpdate &update : updates) {
        const std::string wanted_section = lowercase_copy(update.section);
        const std::string wanted_key = lowercase_copy(update.key);
        std::string section;
        std::ptrdiff_t section_end = -1;
        bool replaced = false;
        for (std::size_t index = 0; index < lines.size(); ++index) {
            const std::string trimmed = trim_copy(lines[index]);
            if (trimmed.size() >= 2u && trimmed.front() == '[' && trimmed.back() == ']') {
                section = lowercase_copy(trim_copy(trimmed.substr(1u, trimmed.size() - 2u)));
                continue;
            }
            if (section != wanted_section) continue;
            section_end = static_cast<std::ptrdiff_t>(index);
            const std::size_t separator = trimmed.find('=');
            if (separator == std::string::npos || trimmed[0] == ';' || trimmed[0] == '#') continue;
            if (lowercase_copy(trim_copy(trimmed.substr(0u, separator))) == wanted_key) {
                lines[index] = update.key + "=" + update.value;
                replaced = true;
                break;
            }
        }
        if (replaced) continue;
        if (section_end < 0) {
            // Section header present but empty, or absent.
            for (std::size_t index = 0; index < lines.size(); ++index) {
                const std::string trimmed = lowercase_copy(trim_copy(lines[index]));
                if (trimmed == "[" + wanted_section + "]") section_end = static_cast<std::ptrdiff_t>(index);
            }
        }
        if (section_end < 0) {
            lines.push_back("");
            lines.push_back("[" + update.section + "]");
            lines.push_back(update.key + "=" + update.value);
        } else {
            lines.insert(lines.begin() + section_end + 1, update.key + "=" + update.value);
        }
    }
    std::string content;
    for (const std::string &line : lines) content += line + "\r\n";

    std::error_code ec;
    std::filesystem::create_directories(config.settings_path.parent_path(), ec);
    std::filesystem::path backup = config.settings_path;
    backup += ".bak";
    std::string write_error;
    if (!write_file_atomically(config.settings_path, content, backup, write_error)) return fail(write_error);

    // Apply in memory the same way the loader does.
    for (const SettingUpdate &update : updates) {
        const std::string section = lowercase_copy(update.section);
        const std::string key = lowercase_copy(update.key);
        ParseContext at{config, config.settings_path, 0u};
        if (section == "display") apply_display_key(at, key, update.value);
        else if (section == "rendering") apply_rendering_key(at, key, update.value);
        else if (section == "audio") apply_audio_key(at, key, update.value);
        else if (section == "timing") apply_timing_key(at, key, update.value);
        else if (section == "diagnostics") apply_diagnostics_key(at, key, update.value);
        else if (section == "widescreen") apply_widescreen_key(at, key, update.value);
        else if (section == "controls") apply_controls_key(at, key, update.value);
        else if (section == "game") apply_game_key(at, key, update.value);
        else if (section == "textures") apply_textures_key(at, key, update.value);
        else if (section == "interface") apply_interface_key(at, key, update.value);
    }
    return true;
}

std::string default_settings_text() {
    const SocomConfiguration d;
    std::ostringstream out;
    out << "; SOCOM: U.S. Navy SEALs Fireteam Bravo (PC) -- built-in default settings.\r\n"
        << "; This file is a reference copy generated by socom-ftb --write-default-settings.\r\n"
        << "; The program does not read it. To change a setting, put the key under its\r\n"
        << "; section in %LOCALAPPDATA%\\SOCOM-FTB\\ucus98615_v101\\config\\settings.ini\r\n"
        << "; (most of them are also in the in-game PC OPTIONS menu).\r\n\r\n"
        << "[Meta]\r\nSchemaVersion=" << kSettingsSchemaVersion << "\r\n\r\n"
        << "[Game]\r\n; Folder that holds PSP_GAME. Empty: the in-app import folder.\r\nRoot=\r\n\r\n"
        << "[Display]\r\n"
        << "; Auto | PSP | Custom | Desktop (window size; Auto fits the monitor)\r\n"
        << "ResolutionMode=" << display_resolution_mode_name(d.display.resolution_mode) << "\r\n"
        << "Width=" << d.display.custom_width << "\r\nHeight=" << d.display.custom_height << "\r\n"
        << "; Borderless fullscreen (Alt+Enter or F11 toggles it while playing)\r\n"
        << "Fullscreen=" << bool_text(d.display.fullscreen) << "\r\n"
        << "; Preserve | Stretch\r\nAspectRatio=" << display_aspect_mode_name(d.display.aspect_mode) << "\r\n"
        << "; Nearest | Bilinear\r\nUpscaleFilter=" << display_upscale_filter_name(d.display.upscale_filter) << "\r\n"
        << "IntegerScale=" << bool_text(d.display.integer_scale) << "\r\n"
        << "VSync=" << bool_text(d.display.vsync) << "\r\n"
        << "RunInBackground=" << bool_text(d.display.run_in_background) << "\r\n"
        << "; Off | Fps | Full (adds 1% low, slowest frame, CPU and present time, draw\r\n"
        << "; calls). F9 cycles it while playing; Shift+F9 records a benchmark to\r\n"
        << "; logs\\benchmark-<date>-<time>.csv\r\n"
        << "ShowFPS=" << fps_counter_mode_name(d.display.fps_counter) << "\r\n"
        << "; Final image size, independent of the internal 3D resolution: Auto (the\r\n"
        << "; window) or WIDTHxHEIGHT; the menu offers 854x480, 1280x720, 1920x1080, 2560x1440\r\n"
        << "OutputResolution=" << output_resolution_text(d.display.output_width, d.display.output_height)
        << "\r\n\r\n"
        << "[Widescreen]\r\n"
        << "; Widen the 3D view on monitors wider than the PSP screen (Hor+)\r\n"
        << "Enabled=" << bool_text(d.widescreen.enabled) << "\r\n"
        << "; auto (the window's shape) or x:y between 1.2:1 and 4:1, e.g. 21:9\r\nAspectRatio=auto\r\n\r\n"
        << "[Rendering]\r\n"
        << "; DirectX12 | Software\r\nBackend=" << (d.rendering.backend == RenderingBackend::DirectX12 ? "DirectX12" : "Software") << "\r\n"
        << "HardwareTransform=" << bool_text(d.rendering.hardware_transform) << "\r\n"
        << "DX12GEColor=" << bool_text(d.rendering.dx12_ge_color) << "\r\n"
        << "; PSP | Scale | Custom | Desktop\r\n"
        << "InternalResolutionMode=" << internal_resolution_mode_name(d.rendering.internal_resolution_mode) << "\r\n"
        << "; Scale: 1..8 times 480x272 (the menu offers 1..4)\r\nInternalScale=" << d.rendering.internal_scale << "\r\n"
        << "InternalWidth=" << d.rendering.internal_width << "\r\nInternalHeight=" << d.rendering.internal_height << "\r\n"
        << "; Multisample anti-aliasing: 1 (off), 2, 4, 8 or 16. The menu's ANTI-ALIASING ON\r\n"
        << "; is 4; AntiAliasing=On|Off is accepted as well.\r\nMSAA=" << d.rendering.msaa << "\r\n"
        << "; 1..16\r\nAnisotropicFiltering=" << d.rendering.anisotropic_filtering << "\r\n"
        << "; 16, 24 or 32\r\nDepthPrecision=" << d.rendering.depth_precision << "\r\n"
        << "; How far missions are drawn: 1 (Original, the PSP's view distance and fog)\r\n"
        << "; to 8 times it. Applies when a mission starts.\r\n"
        << "DrawDistance=" << draw_distance_text(d.rendering.draw_distance) << "\r\n"
        << "TextureCacheEntries=" << d.rendering.texture_cache_entries << "\r\n"
        << "TextureCacheMB=" << d.rendering.texture_cache_mb << "\r\n\r\n"
        << "; The game runs and renders one frame per PSP vblank (59.94 Hz), measured;\r\n"
        << "; there is no frame-rate setting.\r\n\r\n"
        << "[Audio]\r\nEnabled=" << bool_text(d.audio.enabled) << "\r\n"
        << "; 0..400 percent of the game's own mix\r\nVolume=" << d.audio.volume << "\r\n"
        << "Diagnostics=" << bool_text(d.audio.diagnostics) << "\r\n"
        << "PrebufferBlocks=" << d.audio.prebuffer_blocks << "\r\n"
        << "RecoveryPrebufferBlocks=" << d.audio.recovery_prebuffer_blocks << "\r\n\r\n"
        << "[Controls]\r\n; 1..100; radians per mouse count = value x 0.00016\r\n"
        << "MouseSensitivity=" << d.controls.mouse_sensitivity << "\r\n"
        << "InvertCameraY=" << bool_text(d.controls.invert_camera_y) << "\r\n\r\n"
        << "[Interface]\r\n; Original (more HUD styles later)\r\nHudStyle=" << hud_style_name(d.ui.hud_style) << "\r\n"
        << "; Original (the game's reticle) | Dot | Cross | CrossDot | Circle | CircleDot | T | Chevron\r\nCrosshair="
        << crosshair_style_name(d.ui.crosshair) << "\r\n"
        << "; Original | White | Green | Red | Cyan | Yellow | Magenta (the PC crosshairs only)\r\nCrosshairColor="
        << crosshair_color_name(d.ui.crosshair_color) << "\r\n"
        << "; 50..200 percent\r\nCrosshairSize=" << d.ui.crosshair_size << "\r\n"
        << "; 20..100 percent\r\nCrosshairOpacity=" << d.ui.crosshair_opacity << "\r\n"
        << "; Dynamic (opens with the game's reticle when moving or firing) | Static\r\nCrosshairSpread="
        << (d.ui.crosshair_dynamic ? "Dynamic" : "Static") << "\r\n"
        << "CrosshairOutline=" << bool_text(d.ui.crosshair_outline) << "\r\n\r\n"
        << "[Textures]\r\n; Write every new texture to textures\\dump (for texture pack authors)\r\n"
        << "Dump=" << bool_text(d.textures.dump) << "\r\n\r\n"
        << "[Diagnostics]\r\nLogToFile=" << bool_text(d.diagnostics.log_to_file) << "\r\n"
        << "LogFile=" << d.diagnostics.log_file << "\r\n"
        << "FlushEveryLine=" << bool_text(d.diagnostics.flush_every_line) << "\r\n";
    return out.str();
}

const char *display_resolution_mode_name(DisplayResolutionMode mode) noexcept {
    switch (mode) {
    case DisplayResolutionMode::PspNative: return "PSP";
    case DisplayResolutionMode::Custom: return "Custom";
    case DisplayResolutionMode::Desktop: return "Desktop";
    case DisplayResolutionMode::Auto: return "Auto";
    }
    return "Unknown";
}

const char *display_aspect_mode_name(DisplayAspectMode mode) noexcept {
    switch (mode) {
    case DisplayAspectMode::Preserve: return "Preserve";
    case DisplayAspectMode::Stretch: return "Stretch";
    }
    return "Unknown";
}

const char *display_upscale_filter_name(DisplayUpscaleFilter filter) noexcept {
    switch (filter) {
    case DisplayUpscaleFilter::Nearest: return "Nearest";
    case DisplayUpscaleFilter::Bilinear: return "Bilinear";
    }
    return "Unknown";
}

const char *internal_resolution_mode_name(InternalResolutionMode mode) noexcept {
    switch (mode) {
    case InternalResolutionMode::PspNative: return "PSP";
    case InternalResolutionMode::Scale: return "Scale";
    case InternalResolutionMode::Custom: return "Custom";
    case InternalResolutionMode::Desktop: return "Desktop";
    }
    return "Unknown";
}

const char *rendering_backend_name(RenderingBackend backend) noexcept {
    switch (backend) {
    case RenderingBackend::Software: return "Software";
    case RenderingBackend::DirectX12: return "DirectX 12";
    }
    return "Unknown";
}

const char *fps_counter_mode_name(FpsCounterMode mode) noexcept {
    switch (mode) {
    case FpsCounterMode::Off: return "Off";
    case FpsCounterMode::Fps: return "Fps";
    case FpsCounterMode::Full: return "Full";
    }
    return "Off";
}

std::string draw_distance_text(float factor) {
    char text[32]{};
    std::snprintf(text, sizeof(text), "%g", static_cast<double>(factor));
    return text;
}

const char *hud_style_name(HudStyle style) noexcept {
    switch (style) {
    case HudStyle::Original: return "Original";
    }
    return "Original";
}

const char *crosshair_style_name(CrosshairStyle style) noexcept {
    switch (style) {
    case CrosshairStyle::Original: return "Original";
    case CrosshairStyle::Dot: return "Dot";
    case CrosshairStyle::Cross: return "Cross";
    case CrosshairStyle::CrossDot: return "CrossDot";
    case CrosshairStyle::Circle: return "Circle";
    case CrosshairStyle::CircleDot: return "CircleDot";
    case CrosshairStyle::TShape: return "T";
    case CrosshairStyle::Chevron: return "Chevron";
    case CrosshairStyle::Count: break;
    }
    return "Original";
}

const char *crosshair_color_name(CrosshairColor color) noexcept {
    switch (color) {
    case CrosshairColor::Original: return "Original";
    case CrosshairColor::White: return "White";
    case CrosshairColor::Green: return "Green";
    case CrosshairColor::Red: return "Red";
    case CrosshairColor::Cyan: return "Cyan";
    case CrosshairColor::Yellow: return "Yellow";
    case CrosshairColor::Magenta: return "Magenta";
    case CrosshairColor::Count: break;
    }
    return "Original";
}

std::string output_resolution_text(std::uint32_t width, std::uint32_t height) {
    if (width == 0u || height == 0u) return "Auto";
    return std::to_string(width) + "x" + std::to_string(height);
}

float active_widescreen_factor() noexcept { return g_widescreen_factor; }

float resolve_widescreen_aspect_ratio(const SocomConfiguration &configuration,
                                      std::uint32_t surface_width,
                                      std::uint32_t surface_height) noexcept {
    if (!configuration.widescreen.enabled) return 0.0f;
    if (configuration.widescreen.aspect_x != 0u && configuration.widescreen.aspect_y != 0u) {
        return static_cast<float>(configuration.widescreen.aspect_x) /
               static_cast<float>(configuration.widescreen.aspect_y);
    }
    if (surface_width == 0u || surface_height == 0u) return 0.0f;
    return static_cast<float>(surface_width) / static_cast<float>(surface_height);
}

float widescreen_stretch_factor(const SocomConfiguration &configuration,
                                std::uint32_t surface_width,
                                std::uint32_t surface_height) noexcept {
    const float aspect = resolve_widescreen_aspect_ratio(configuration, surface_width, surface_height);
    if (!(aspect > 0.0f)) return 1.0f;
    const float factor = aspect / kGameNativeAspectRatio;
    if (!std::isfinite(factor) || factor <= 1.0f) return 1.0f;
    return std::clamp(factor, 1.0f, 4.0f);
}

} // namespace socom
