// Public tests of the SOCOM FTB profile's PC layer (docs/10-testing.md):
// settings (TEST-CFG-*), the mod loader (TEST-MOD-*) and texture packs
// (TEST-TEX-*). Synthetic fixtures only: no game data, no GPU, no window.
// Every case runs in a fresh temporary folder that stands in for
// %LOCALAPPDATA%\SOCOM-FTB\<variant> (PSPRECOMP_SAVEDATA_DIR=<root>\saves).

#include "socom_config.hpp"
#include "socom_mods.hpp"
#include "socom_performance.hpp"
#include "socom_player_paths.hpp"
#include "socom_texture_packs.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {

int failures = 0;
int checks = 0;

void check(bool condition, const std::string &what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "  FAIL: " << what << "\n";
    }
}

std::string read_text(const fs::path &path) {
    std::ifstream input(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

void write_text(const fs::path &path, const std::string &text) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << text;
}

fs::path g_root;

// The player data root is fixed for the process (as in the game); each case
// cleans the parts it uses.
void reset_root() {
    std::error_code ec;
    for (const char *name : {"config", "mods", "textures", "logs"}) fs::remove_all(g_root / name, ec);
}

void run(const char *name, const std::function<void()> &test) {
    reset_root();
    const int before = failures;
    test();
    std::cout << (failures == before ? "PASS " : "FAIL ") << name << "\n";
}

std::string manifest(const std::string &id, const std::string &extra = "", const std::string &version = "1.0.0") {
    return "[Mod]\nId=" + id + "\nName=" + id + "\nVersion=" + version +
           "\nAuthor=test\nLicense=CC0-1.0\nApiVersion=1\nVariant=ucus98615_v101\n" + extra;
}

const socom::ModInfo *find_mod(const socom::ModLoadReport &report, const std::string &id) {
    for (const socom::ModInfo &mod : report.mods)
        if (mod.id == id) return &mod;
    return nullptr;
}

} // namespace

int main() {
    g_root = fs::temp_directory_path() / ("socom_profile_tests_" + std::to_string(
#if defined(_WIN32)
        GetCurrentProcessId()
#else
        0
#endif
        ));
    fs::remove_all(g_root);
    fs::create_directories(g_root / "saves");
    const std::string saves = (g_root / "saves").string();
#if defined(_WIN32)
    _putenv_s("PSPRECOMP_SAVEDATA_DIR", saves.c_str());
    _putenv_s("PSPRECOMP_CONFIG", "");
#endif
    const fs::path exe_dir = g_root / "app";
    fs::create_directories(exe_dir);
    const fs::path settings = g_root / "config" / "settings.ini";

    run("TEST-CFG-001 missing settings -> built-in defaults, nothing written", [&] {
        socom::initialize_socom_configuration(exe_dir);
        const socom::SocomConfiguration &c = socom::socom_configuration();
        check(c.rendering.backend == socom::RenderingBackend::DirectX12, "default backend DX12");
        check(c.rendering.internal_scale == 3u && c.rendering.msaa == 1u, "default scale 3, MSAA 1");
        check(c.display.resolution_mode == socom::DisplayResolutionMode::Auto, "default window Auto");
        check(!fs::exists(settings), "settings.ini not created by reading");
        check(c.settings_path == settings, "settings path under the player root");
    });

    run("TEST-CFG-001b update creates settings.ini with schema and keeps other lines", [&] {
        socom::initialize_socom_configuration(exe_dir);
        check(socom::update_player_settings({{"Display", "VSync", "true"}}), "first update");
        std::string text = read_text(settings);
        check(text.find("SchemaVersion=1") != std::string::npos, "schema written");
        check(text.find("VSync=true") != std::string::npos, "key written");
        write_text(settings, text + "; player comment\r\n[Audio]\r\nVolume=80\r\n");
        socom::initialize_socom_configuration(exe_dir);
        check(socom::socom_configuration().display.vsync, "VSync read back");
        check(socom::socom_configuration().audio.volume == 80u, "manual edit read");
        check(socom::update_player_settings({{"Audio", "Volume", "120"}, {"Display", "ShowFPS", "true"}}), "second update");
        text = read_text(settings);
        check(text.find("; player comment") != std::string::npos, "comment preserved");
        check(text.find("Volume=120") != std::string::npos && text.find("Volume=80") == std::string::npos, "value replaced in place");
        check(fs::exists(fs::path(settings.string() + ".bak")), "previous file kept as .bak");
        check(read_text(fs::path(settings.string() + ".bak")).find("Volume=80") != std::string::npos, ".bak is the previous version");
        check(socom::socom_configuration().audio.volume == 120u &&
                  socom::socom_configuration().display.fps_counter == socom::FpsCounterMode::Fps,
              "applied in memory");
    });

    run("TEST-CFG-002 corrupt settings -> moved aside, last backup used", [&] {
        write_text(fs::path(settings.string() + ".bak"), "[Meta]\r\nSchemaVersion=1\r\n[Rendering]\r\nInternalScale=5\r\n");
        std::string garbage = "[Rendering]\r\nInternalScale=2";
        garbage.push_back('\0');
        garbage += "\x01\x02\xFF";
        write_text(settings, garbage);
        socom::initialize_socom_configuration(exe_dir);
        check(socom::socom_configuration().rendering.internal_scale == 5u, "backup values used");
        bool corrupt_kept = false;
        for (const auto &entry : fs::directory_iterator(settings.parent_path()))
            if (entry.path().filename().string().rfind("settings.ini.corrupt-", 0u) == 0u) corrupt_kept = true;
        check(corrupt_kept, "original preserved as settings.ini.corrupt-<timestamp>");
        check(read_text(settings).find("InternalScale=5") != std::string::npos, "settings.ini restored from backup");
    });

    run("TEST-CFG-003 failed write keeps the previous file intact", [&] {
        socom::initialize_socom_configuration(exe_dir);
        check(socom::update_player_settings({{"Audio", "Volume", "90"}}), "baseline write");
        const std::string before = read_text(settings);
        // The temporary file cannot be created: a folder of the same name.
        fs::create_directories(fs::path(settings.string() + ".tmp"));
        std::string error;
        check(!socom::update_player_settings({{"Audio", "Volume", "10"}}, &error), "write reported as failed");
        check(!error.empty(), "error message given");
        check(read_text(settings) == before, "settings.ini byte-identical after the failure");
        fs::remove_all(fs::path(settings.string() + ".tmp"));
    });

    run("TEST-CFG-004/005 newer schema -> read-only, never rewritten", [&] {
        write_text(settings, "[Meta]\r\nSchemaVersion=7\r\n[Audio]\r\nVolume=33\r\n");
        socom::initialize_socom_configuration(exe_dir);
        check(socom::socom_configuration().settings_read_only, "read-only flag");
        check(socom::socom_configuration().audio.volume == 33u, "known keys still read");
        const std::string before = read_text(settings);
        check(!socom::update_player_settings({{"Audio", "Volume", "50"}}), "update refused");
        check(read_text(settings) == before, "file untouched");
    });

    run("TEST-CFG-006 safe mode -> built-in defaults, nothing saved", [&] {
        write_text(settings, "[Meta]\r\nSchemaVersion=1\r\n[Rendering]\r\nInternalScale=6\r\n");
        socom::initialize_socom_configuration(exe_dir, {true});
        check(socom::socom_configuration().safe_mode, "safe mode flag");
        check(socom::socom_configuration().rendering.internal_scale == 3u, "player file ignored");
        check(!socom::update_player_settings({{"Rendering", "InternalScale", "2"}}), "saving refused in safe mode");
        check(read_text(settings).find("InternalScale=6") != std::string::npos, "player file untouched");
    });

    run("CFG layers: exe overlay < mod preset < player settings", [&] {
        write_text(exe_dir / "SocomFTB.ini", "[Audio]\r\nVolume=70\r\n[Rendering]\r\nMSAA=2\r\n[Display]\r\nVSync=true\r\n");
        const fs::path preset = g_root / "preset.ini";
        write_text(preset, "[Audio]\r\nVolume=60\r\n[Rendering]\r\nMSAA=4\r\n");
        write_text(settings, "[Meta]\r\nSchemaVersion=1\r\n[Audio]\r\nVolume=50\r\n");
        socom::initialize_socom_configuration(exe_dir, {false, {preset}});
        const socom::SocomConfiguration &c = socom::socom_configuration();
        check(c.audio.volume == 50u, "player wins over preset and overlay");
        check(c.rendering.msaa == 4u, "preset wins over the exe overlay");
        check(c.display.vsync, "exe overlay wins over defaults");
        fs::remove(exe_dir / "SocomFTB.ini");
    });

    run("CFG default settings text parses back to the defaults", [&] {
        const fs::path file = g_root / "defaults.ini";
        write_text(file, socom::default_settings_text());
        const socom::SocomConfiguration parsed = socom::load_socom_configuration(file);
        const socom::SocomConfiguration defaults;
        check(parsed.warnings.empty(), "no warnings parsing the generated defaults");
        check(parsed.rendering.internal_scale == defaults.rendering.internal_scale &&
              parsed.display.resolution_mode == defaults.display.resolution_mode &&
              parsed.audio.volume == defaults.audio.volume && parsed.timing.frame_rate == defaults.timing.frame_rate,
              "round trip");
        check(parsed.display.output_width == 0u && parsed.ui.crosshair == socom::CrosshairStyle::Original,
              "output resolution Auto, crosshair Original");
        check(parsed.display.fps_counter == defaults.display.fps_counter &&
                  parsed.rendering.draw_distance == defaults.rendering.draw_distance,
              "FPS counter and draw distance round trip");
    });

    run("TEST-CFG-009 UI / DISPLAY keys: output resolution, anti-aliasing, crosshair", [&] {
        const fs::path file = g_root / "display.ini";
        write_text(file, "[Display]\r\nOutputResolution=1920x1080\r\n[Rendering]\r\nMSAA=8\r\nAntiAliasing=On\r\n"
                         "[Interface]\r\nHudStyle=Original\r\nCrosshair=Dot\r\n");
        const socom::SocomConfiguration a = socom::load_socom_configuration(file);
        check(a.warnings.empty(), "no warnings");
        check(a.display.output_width == 1920u && a.display.output_height == 1080u, "1920x1080 read");
        check(a.rendering.msaa == socom::kAntiAliasingOnSamples, "AntiAliasing=On -> MSAA 4 (later line wins)");
        check(a.ui.crosshair == socom::CrosshairStyle::Dot, "Crosshair=Dot");
        write_text(file, "[Display]\r\nOutputResolution=auto\r\n[Rendering]\r\nAntiAliasing=Off\r\nAntiAliasing=SMAA\r\n");
        const socom::SocomConfiguration b = socom::load_socom_configuration(file);
        check(b.display.output_width == 0u && b.rendering.msaa == 1u && b.warnings.empty(),
              "Auto, AntiAliasing=Off -> MSAA 1, legacy SMAA value ignored silently");
        write_text(file, "[Display]\r\nOutputResolution=1920*1080\r\n[Interface]\r\nCrosshair=Star\r\n");
        const socom::SocomConfiguration c = socom::load_socom_configuration(file);
        check(c.warnings.size() == 2u && c.display.output_width == 0u && c.ui.crosshair == socom::CrosshairStyle::Original,
              "invalid values warned and ignored");
        check(socom::output_resolution_text(0u, 0u) == "Auto" && socom::output_resolution_text(1280u, 720u) == "1280x720",
              "resolution text");
        write_text(file, "[Interface]\r\nCrosshair=CircleDot\r\nCrosshairColor=Green\r\nCrosshairSize=150\r\n"
                         "CrosshairOpacity=60\r\nCrosshairSpread=Static\r\nCrosshairOutline=false\r\n");
        const socom::SocomConfiguration d = socom::load_socom_configuration(file);
        check(d.warnings.empty() && d.ui.crosshair == socom::CrosshairStyle::CircleDot &&
                  d.ui.crosshair_color == socom::CrosshairColor::Green && d.ui.crosshair_size == 150u &&
                  d.ui.crosshair_opacity == 60u && !d.ui.crosshair_dynamic && !d.ui.crosshair_outline,
              "crosshair style, colour, size, opacity, spread and outline read");
        write_text(file, "[Interface]\r\nCrosshair=T\r\nCrosshairSize=300\r\nCrosshairOpacity=5\r\n");
        const socom::SocomConfiguration e = socom::load_socom_configuration(file);
        check(e.ui.crosshair == socom::CrosshairStyle::TShape && e.warnings.size() == 2u && e.ui.crosshair_size == 100u &&
                  e.ui.crosshair_opacity == 100u,
              "T read; size and opacity out of range warned, defaults kept");
        write_text(settings, "[Meta]\r\nSchemaVersion=1\r\n");
        socom::initialize_socom_configuration(exe_dir);
        check(socom::update_player_settings({{"Display", "OutputResolution", "2560x1440"},
                                             {"Interface", "Crosshair", "Dot"}}), "menu write");
        check(socom::socom_configuration().display.output_width == 2560u &&
              socom::socom_configuration().ui.crosshair == socom::CrosshairStyle::Dot, "applied in memory");
        const std::string text = read_text(settings);
        check(text.find("[Interface]") != std::string::npos && text.find("Crosshair=Dot") != std::string::npos &&
              text.find("OutputResolution=2560x1440") != std::string::npos, "written to settings.ini");
    });

    run("TEST-CFG-010 internal scale 1..4 and output image layout", [&] {
        socom::RenderingConfiguration rendering;
        const std::uint32_t widths[] = {480u, 960u, 1440u, 1920u};
        for (std::uint32_t scale = 1u; scale <= 4u; ++scale) {
            rendering.internal_scale = scale;
            const socom::InternalResolutionDimensions d = socom::resolve_internal_resolution(rendering);
            check(d.width == widths[scale - 1u] && d.height == 272u * scale,
                  "scale " + std::to_string(scale) + " -> " + std::to_string(d.width) + "x" + std::to_string(d.height));
        }
        socom::DisplayConfiguration display;
        // Auto: the picture fits the window directly, as before.
        socom::OutputImageLayout l = socom::calculate_output_image_layout(1920u, 1080u, 1440u, 816u, display);
        const socom::PresentationRectangle direct =
            socom::calculate_presentation_rectangle(1920u, 1080u, 1440u, 816u, display.aspect_mode, false);
        check(!l.intermediate && l.target_in_client.x == direct.x && l.target_in_client.width == direct.width,
              "Auto = the old rectangle");
        // 1280x720 in a 1920x1080 window: a 1280x720 image scaled 1.5x.
        display.output_width = 1280u;
        display.output_height = 720u;
        l = socom::calculate_output_image_layout(1920u, 1080u, 1440u, 816u, display);
        check(l.intermediate && l.image_width == 1280u && l.image_in_client.width == 1920u &&
              l.image_in_client.height == 1080u, "image fills the 16:9 window, own pass");
        check(l.target_in_image.height == 720u && l.target_in_client.height == 1080u &&
              std::abs(l.target_in_client.width - 1906) <= 1, "picture fitted in the image, then scaled to the window");
        // Window exactly the output size: one pass.
        l = socom::calculate_output_image_layout(1280u, 720u, 1440u, 816u, display);
        check(!l.intermediate && l.image_in_client.width == 1280u, "window == output -> no extra pass");
        // 16:9 output on a 16:10 window: bars above and below the image.
        l = socom::calculate_output_image_layout(1920u, 1200u, 1440u, 816u, display);
        check(l.image_in_client.y == 60 && l.image_in_client.height == 1080, "16:9 image letterboxed in 16:10");
    });

    run("TEST-CFG-011 FPS counter modes and draw distance", [&] {
        const fs::path file = g_root / "performance.ini";
        write_text(file, "[Display]\r\nShowFPS=Full\r\n[Rendering]\r\nDrawDistance=6\r\n");
        const socom::SocomConfiguration a = socom::load_socom_configuration(file);
        check(a.warnings.empty() && a.display.fps_counter == socom::FpsCounterMode::Full &&
                  a.rendering.draw_distance == 6.0f,
              "ShowFPS=Full, DrawDistance=6");
        write_text(file, "[Display]\r\nShowFPS=true\r\n[Rendering]\r\nDrawDistance=Original\r\n");
        const socom::SocomConfiguration b = socom::load_socom_configuration(file);
        check(b.warnings.empty() && b.display.fps_counter == socom::FpsCounterMode::Fps &&
                  b.rendering.draw_distance == 1.0f,
              "older ShowFPS=true -> Fps; Original -> 1");
        write_text(file, "[Display]\r\nFpsCounter=off\r\n[Rendering]\r\nDrawDistance=2.5x\r\n");
        const socom::SocomConfiguration c = socom::load_socom_configuration(file);
        check(c.warnings.empty() && c.display.fps_counter == socom::FpsCounterMode::Off &&
                  c.rendering.draw_distance == 2.5f,
              "FpsCounter=off, DrawDistance=2.5x");
        write_text(file, "[Display]\r\nShowFPS=Maybe\r\n[Rendering]\r\nDrawDistance=12\r\nDrawDistance=0.5\r\n");
        const socom::SocomConfiguration d = socom::load_socom_configuration(file);
        const socom::SocomConfiguration defaults;
        check(d.warnings.size() == 3u && d.display.fps_counter == defaults.display.fps_counter &&
                  d.rendering.draw_distance == defaults.rendering.draw_distance,
              "invalid values warned, defaults kept");
        check(defaults.display.fps_counter == socom::FpsCounterMode::Off && defaults.rendering.draw_distance == 8.0f,
              "defaults: counter off, draw distance 8");
        check(socom::draw_distance_text(4.0f) == "4" && socom::draw_distance_text(1.5f) == "1.5",
              "draw distance text");
        check(std::string(socom::fps_counter_mode_name(socom::FpsCounterMode::Full)) == "Full", "mode name");
    });

    run("TEST-PERF-001 frame meter: FPS, slowest frame, 1% low", [&] {
        socom::PerformanceMeter meter;
        double now = 0.0;
        for (int i = 0; i < 60; ++i) {
            const double ms = i % 20 == 19 ? 33.4 : 16.7;  // three slow frames in 60
            now += ms / 1000.0;
            meter.add({ms, 4.0, 1.0, 400u, 60000u}, now);
        }
        const socom::PerformanceSummary &s = meter.summary();
        check(s.valid, "readout published after half a second");
        check(s.fps > 50.0 && s.fps < 60.0, "FPS " + std::to_string(s.fps));
        check(s.frame_ms_max == 33.4, "slowest frame of the window");
        check(s.cpu_ms_avg == 4.0 && s.present_ms_avg == 1.0 && s.draws_avg == 400.0 && s.triangles_avg == 60000.0,
              "per-frame averages");
        check(std::abs(s.low_1_percent_fps - 1000.0 / 33.4) < 1e-9, "1% low = 99th percentile frame time");
        check(socom::frame_time_percentile({}, 99.0) == 0.0 && socom::frame_time_percentile({5.0}, 99.0) == 5.0,
              "percentile edge cases");
        meter.reset();
        check(!meter.summary().valid, "reset");
    });

    run("TEST-PERF-002 benchmark summary and CSV", [&] {
        std::vector<socom::PerformanceFrame> frames(100u, socom::PerformanceFrame{16.0, 3.0, 1.0, 10u, 20u});
        frames[40].frame_ms = 40.0;
        frames[70].frame_ms = 40.0;
        const socom::BenchmarkResult r = socom::summarize_benchmark(frames);
        check(r.frames == 100u && std::abs(r.seconds - 1.648) < 1e-9, "frames and duration");
        check(std::abs(r.fps_avg - 100000.0 / 1648.0) < 1e-9, "average FPS = frames / time");
        check(r.low_1_percent_fps == 25.0 && r.frame_ms_max == 40.0, "1% low and slowest frame");
        check(socom::format_benchmark_summary(r) == "AVG 60.7 FPS  1% LOW 25.0  MAX 40.0 MS",
              "summary " + socom::format_benchmark_summary(r));
        const fs::path csv = g_root / "logs" / "bench.csv";
        check(socom::write_benchmark_csv(csv, frames), "CSV written");
        const std::string text = read_text(csv);
        check(text.rfind("frame,time_s,frame_ms,cpu_ms,present_ms,draws,triangles\r\n", 0u) == 0u, "header");
        check(text.find("\r\n1,0.0160,16.000,3.000,1.000,10,20\r\n") != std::string::npos, "first row");
        check(static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n')) == 101u, "one row per frame");
    });

    run("TEST-PERF-003 benchmark start / stop writes logs/benchmark-*.csv", [&] {
        socom::performance_benchmark_start();
        check(socom::performance_benchmark_running(), "running");
        for (int i = 0; i < 30; ++i) socom::performance_record_frame({16.7, 3.0, 1.0, 5u, 7u});
        check(std::abs(socom::performance_benchmark_seconds() - 0.501) < 1e-9, "recorded time");
        std::string summary;
        fs::path written;
        check(socom::performance_benchmark_stop(&summary, &written), "stopped with frames");
        check(!socom::performance_benchmark_running(), "stopped");
        check(summary.rfind("AVG 59.9 FPS", 0u) == 0u, "summary " + summary);
        check(written.parent_path() == g_root / "logs" && written.filename().string().rfind("benchmark-", 0u) == 0u &&
                  fs::exists(written),
              "CSV under logs: " + written.string());
        std::string unused;
        check(!socom::performance_benchmark_stop(&unused), "a second stop records nothing");
    });

    const fs::path mods = g_root / "mods";
    const fs::path list = g_root / "config" / "mods.ini";

    run("TEST-MOD-001 deterministic plan, order rules", [&] {
        write_text(mods / "b.second" / "mod.ini", manifest("b.second", "Priority=5\n"));
        write_text(mods / "a.first" / "mod.ini", manifest("a.first", "Priority=5\n"));
        write_text(mods / "z.high" / "mod.ini", manifest("z.high", "Priority=50\n"));
        const auto one = socom::plan_mods(mods, list, false);
        const auto two = socom::plan_mods(mods, list, false);
        check(one.plan_hash == two.plan_hash, "same input -> same plan hash");
        check(one.mods.size() == 3u && one.mods[0].id == "z.high" && one.mods[1].id == "a.first" &&
              one.mods[2].id == "b.second", "unlisted: priority desc, then id");
        write_text(list, "[Meta]\nSchemaVersion=1\n[Mods]\nb.second=on\na.first=off\n");
        const auto three = socom::plan_mods(mods, list, false);
        check(three.mods[0].id == "b.second" && three.mods[1].id == "a.first" && three.mods[2].id == "z.high",
              "explicit list order first, new mods after");
        check(!find_mod(three, "a.first")->active && find_mod(three, "a.first")->problem.empty(), "off is not an error");
        check(three.plan_hash != one.plan_hash, "a different plan hashes differently");
    });

    run("TEST-MOD-002 dependencies, incompatibilities, cycles", [&] {
        write_text(mods / "base" / "mod.ini", manifest("base", "", "1.2.0"));
        write_text(mods / "needs.base" / "mod.ini", manifest("needs.base", "Requires=base>=1.0.0\nPriority=100\n"));
        write_text(mods / "needs.newer" / "mod.ini", manifest("needs.newer", "Requires=base>=2.0.0\n"));
        write_text(mods / "needs.missing" / "mod.ini", manifest("needs.missing", "Requires=nothere\n"));
        write_text(mods / "hates.base" / "mod.ini", manifest("hates.base", "Conflicts=base\n"));
        write_text(mods / "cycle.a" / "mod.ini", manifest("cycle.a", "Requires=cycle.b\n"));
        write_text(mods / "cycle.b" / "mod.ini", manifest("cycle.b", "Requires=cycle.a\n"));
        const auto plan = socom::plan_mods(mods, list, false);
        check(find_mod(plan, "needs.base")->active, "satisfied dependency active");
        int base_at = -1, dependent_at = -1;
        for (int i = 0; i < static_cast<int>(plan.mods.size()); ++i) {
            if (plan.mods[static_cast<std::size_t>(i)].id == "base") base_at = i;
            if (plan.mods[static_cast<std::size_t>(i)].id == "needs.base") dependent_at = i;
        }
        check(base_at >= 0 && base_at < dependent_at, "dependency loads before the dependent despite priority");
        check(!find_mod(plan, "needs.newer")->active && find_mod(plan, "needs.newer")->problem.find("2.0.0") != std::string::npos,
              "version too low -> disabled with reason");
        check(!find_mod(plan, "needs.missing")->active, "missing dependency -> disabled");
        check(!find_mod(plan, "hates.base")->active && find_mod(plan, "hates.base")->problem.find("incompatible") != std::string::npos,
              "incompatibility -> disabled");
        check(!find_mod(plan, "cycle.a")->active && !find_mod(plan, "cycle.b")->active, "cycle disables both");
    });

    run("TEST-MOD-003/010 invalid manifests and code are rejected with a reason", [&] {
        write_text(mods / "noini" / "readme.txt", "x");
        write_text(mods / "Bad.Id" / "mod.ini", manifest("Bad.Id"));
        write_text(mods / "wrong.folder" / "mod.ini", manifest("other.id"));
        write_text(mods / "future.api" / "mod.ini",
                   "[Mod]\nId=future.api\nVersion=1.0.0\nLicense=MIT\nApiVersion=9\nVariant=ucus98615_v101\n");
        write_text(mods / "no.license" / "mod.ini", "[Mod]\nId=no.license\nVersion=1.0.0\nApiVersion=1\nVariant=ucus98615_v101\n");
        write_text(mods / "other.game" / "mod.ini", manifest("other.game").replace(
                       manifest("other.game").find("ucus98615_v101"), 14, "ulus10160_v100"));
        write_text(mods / "wants.code" / "mod.ini", manifest("wants.code", "Permissions=textures,code\n"));
        write_text(mods / "ships.dll" / "mod.ini", manifest("ships.dll", "Permissions=textures\n"));
        write_text(mods / "ships.dll" / "textures" / "hook.dll", "MZ");
        write_text(mods / "no.permission" / "mod.ini", manifest("no.permission"));
        write_text(mods / "no.permission" / "textures" / "a.png", "x");
        const auto plan = socom::plan_mods(mods, list, false);
        for (const char *id : {"noini", "Bad.Id", "wrong.folder", "future.api", "no.license", "other.game", "wants.code",
                               "ships.dll", "no.permission"}) {
            const socom::ModInfo *mod = find_mod(plan, id);
            check(mod != nullptr && !mod->active && !mod->problem.empty(), std::string("rejected with reason: ") + id);
        }
        check(find_mod(plan, "future.api")->problem.find("API") != std::string::npos, "future API explained");
        check(find_mod(plan, "ships.dll")->problem.find("program") != std::string::npos, "DLL explained");
    });

    run("TEST-MOD-005 safe mode does not read the mods folder", [&] {
        write_text(mods / "fine" / "mod.ini", manifest("fine"));
        const auto plan = socom::plan_mods(mods, list, true);
        check(plan.safe_mode && plan.mods.empty(), "no mods planned in safe mode");
    });

    run("TEST-MOD-006 data overlay: allowlist and resolution", [&] {
        check(socom::mod_data_path_allowed("PSP_GAME/USRDIR/RUN/MOVIES/COMMON/Credits.pmf"), "movie allowed");
        check(!socom::mod_data_path_allowed("PSP_GAME/USRDIR/RUN/GLOBAL.ZDB"), "ZDB not allowed");
        check(!socom::mod_data_path_allowed("PSP_GAME/SYSDIR/BOOT.BIN"), "BOOT.BIN not allowed");
        check(!socom::mod_data_path_allowed("PSP_GAME/USRDIR/RUN/MOVIES/COMMON/sub/x.pmf"), "no subfolders");
        write_text(mods / "movie.swap" / "mod.ini", manifest("movie.swap", "Permissions=data\n"));
        write_text(mods / "movie.swap" / "data" / "PSP_GAME" / "USRDIR" / "RUN" / "MOVIES" / "COMMON" / "Credits.pmf", "MOD");
        write_text(mods / "bad.data" / "mod.ini", manifest("bad.data", "Permissions=data\n"));
        write_text(mods / "bad.data" / "data" / "PSP_GAME" / "USRDIR" / "RUN" / "GLOBAL.ZDB", "x");
        const auto plan = socom::plan_mods(mods, list, false);
        check(find_mod(plan, "movie.swap")->active && find_mod(plan, "movie.swap")->data_files == 1u, "allowlisted override active");
        check(!find_mod(plan, "bad.data")->active && find_mod(plan, "bad.data")->problem.find("not a replaceable") != std::string::npos,
              "non-allowlisted override rejects the mod");
        // The process-wide loader against a fake game folder.
        socom::mods_scan(false);
        const fs::path game = g_root / "game";
        write_text(game / "PSP_GAME" / "USRDIR" / "RUN" / "MOVIES" / "COMMON" / "Credits.pmf", "ORIGINAL");
        socom::mods_build_overlay(game);
        const fs::path original = game / "PSP_GAME" / "USRDIR" / "RUN" / "MOVIES" / "COMMON" / "Credits.pmf";
        const fs::path resolved = socom::mod_overlay_resolve(game / "PSP_GAME/USRDIR/RUN/MOVIES/COMMON/CREDITS.PMF");
        check(read_text(resolved) == "MOD", "overlay resolves (case-insensitive) to the mod file");
        check(socom::mod_overlay_resolve(game / "PSP_GAME/USRDIR/RUN/GLOBAL.ZDB") == game / "PSP_GAME/USRDIR/RUN/GLOBAL.ZDB",
              "other files untouched");
        check(read_text(original) == "ORIGINAL", "original never modified");
    });

    run("TEST-MOD-004 enable/disable and rollback restore the previous list", [&] {
        write_text(mods / "one" / "mod.ini", manifest("one"));
        write_text(mods / "two" / "mod.ini", manifest("two"));
        socom::mods_scan(false);
        check(socom::mods_set_enabled("one", false), "disable one");
        const std::string after_disable = read_text(list);
        check(after_disable.find("one=off") != std::string::npos, "list written");
        check(socom::mods_move("two", -1), "move two first");
        check(read_text(list).find("two=on") < read_text(list).find("one=off"), "order written");
        check(socom::mods_rollback(), "rollback");
        check(read_text(list) == after_disable, "rollback restores exactly the previous list");
        const auto plan = socom::plan_mods(mods, list, false);
        check(!find_mod(plan, "one")->active && find_mod(plan, "two")->active, "next start follows the list");
    });

    run("TEST-MOD-009 links inside a mod are refused", [&] {
        write_text(mods / "linky" / "mod.ini", manifest("linky", "Permissions=textures\n"));
        fs::create_directories(mods / "linky" / "textures");
        std::error_code ec;
        fs::create_directories(g_root / "outside");
        const fs::path link = mods / "linky" / "textures" / "escape";
        fs::create_directory_symlink(g_root / "outside", link, ec);
#if defined(_WIN32)
        if (ec) {
            // A directory junction needs no privilege (symlinks need Developer
            // Mode or elevation); both are reparse points.
            const std::wstring command = L"cmd /c mklink /J \"" + link.wstring() + L"\" \"" +
                                         (g_root / "outside").wstring() + L"\" >nul";
            if (_wsystem(command.c_str()) == 0) ec.clear();
        }
#endif
        if (ec || !fs::exists(link)) {
            std::cout << "  (skipped: no symlink or junction could be created)\n";
            return;
        }
        const auto plan = socom::plan_mods(mods, list, false);
        check(!find_mod(plan, "linky")->active && find_mod(plan, "linky")->problem.find("link") != std::string::npos,
              "symlink rejects the mod");
    });

    run("TEST-TEX-001/004 content id, PNG round trip, replacement chain", [&] {
        std::vector<std::byte> pixels(8u * 4u * 4u);
        for (std::size_t i = 0; i < pixels.size(); ++i) pixels[i] = static_cast<std::byte>((i * 37u) & 0xFFu);
        const std::uint64_t id = socom::texture_content_id(pixels, 8u, 4u);
        check(id == socom::texture_content_id(pixels, 8u, 4u), "id is stable");
        check(id != socom::texture_content_id(pixels, 4u, 8u), "size is part of the id");
        const std::string name = socom::texture_file_name(id, 8u, 4u);
        check(name.rfind("8x4_", 0u) == 0u && name.size() == 4u + 16u + 4u, "file name format");
        const fs::path png = g_root / "textures" / "replacements" / name;
        fs::create_directories(png.parent_path());
        std::string error;
        check(socom::write_png_rgba8(png, 8u, 4u, pixels, error), "PNG written: " + error);
        socom::TextureReplacement image;
        check(socom::read_png_rgba8(png, image, error), "PNG read: " + error);
        check(image.width == 8u && image.height == 4u && image.rgba8 == pixels, "lossless round trip");
        const auto chain = socom::build_replacement_chain(image, 3u);
        check(chain.size() == (8u * 4u + 4u * 2u + 2u * 1u) * 4u, "3-level chain size");
        std::error_code ec;
        fs::remove(png, ec);
        socom::TextureReplacement bad;
        write_text(g_root / "notpng.png", "not a png");
        check(!socom::read_png_rgba8(g_root / "notpng.png", bad, error), "invalid PNG rejected");
    });

    std::error_code ec;
    fs::remove_all(g_root, ec);
    std::cout << "socom profile tests: " << (checks - failures) << "/" << checks << " checks passed\n";
    return failures == 0 ? 0 : 1;
}
