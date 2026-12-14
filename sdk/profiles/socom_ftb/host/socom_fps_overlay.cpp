#include "socom_fps_overlay.hpp"

#include "ge_gpu_backend.hpp"
#include "socom_config.hpp"
#include "socom_performance.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

namespace socom {
namespace {

struct TargetCandidate {
    GeGpuDrawDescriptor draw{};
};

struct TrackedTarget {
    std::uint32_t address{};
    TargetCandidate candidate{};
};
constexpr std::size_t kMaxTrackedTargets = 16u;
std::array<TrackedTarget, kMaxTrackedTargets> g_targets{};
std::size_t g_target_count{};
// Offset 0 is a real target (the front end renders to VRAM base 0x04000000),
// so "nothing observed yet" needs a value no masked address can take.
constexpr std::uint32_t kNoTarget = 0xFFFFFFFFu;
std::uint32_t g_last_observed_target{kNoTarget};

void clear_targets() noexcept {
    g_target_count = 0u;
    g_last_observed_target = kNoTarget;
}

TargetCandidate *find_target(std::uint32_t address) noexcept {
    for (std::size_t i = 0u; i < g_target_count; ++i)
        if (g_targets[i].address == address) return &g_targets[i].candidate;
    return nullptr;
}
std::mutex g_panel_mutex;
OverlayPanel g_panel;

// Where the panel was last drawn, for mouse hit tests (guarded by
// g_panel_mutex). first_row is sticky: a long list only scrolls when the
// selection leaves the visible rows, so a row under a hovering pointer stays
// put.
struct PanelGeometry {
    bool valid{};
    float x0{}, y0{}, x1{}, y1{};
    bool table{};
    int first_row{};
    int visible_rows{};
    float rows_top{};
    float row_height{};
    float first_value_x{};
    float value_width{};
    int columns{};
    float bar_x0{}, bar_x1{};
    std::vector<bool> slider_rows;
    bool hint_valid{};
    float hint_x0{}, hint_y0{}, hint_x1{}, hint_y1{};
    std::string title;
} g_geometry;

[[nodiscard]] FpsCounterMode fps_mode() noexcept {
    const SocomConfiguration &config = socom_configuration();
    return config.initialized ? config.display.fps_counter : FpsCounterMode::Off;
}

// The performance readout is drawn for the FPS counter or a running benchmark.
[[nodiscard]] bool fps_enabled() noexcept {
    return fps_mode() != FpsCounterMode::Off || performance_benchmark_running();
}

std::atomic<bool> g_crosshair_active{false};
OverlayCrosshair g_crosshair;
bool g_crosshair_in_game = false;
bool g_crosshair_preview = false;

[[nodiscard]] bool panel_active() noexcept {
    std::lock_guard<std::mutex> guard(g_panel_mutex);
    return g_panel.visible || !g_panel.hint.empty();
}

// Five columns, seven rows, most-significant bit = leftmost column. A small
// built-in font keeps the overlay independent of the game's font assets.
// '^' is drawn as the PSP triangle-button mark.
struct Glyph {
    char character;
    std::array<std::uint8_t, 7> rows;
};

constexpr std::array<Glyph, 53> kGlyphs{{
    {'0', {0x0Eu, 0x11u, 0x13u, 0x15u, 0x19u, 0x11u, 0x0Eu}},
    {'1', {0x04u, 0x0Cu, 0x04u, 0x04u, 0x04u, 0x04u, 0x0Eu}},
    {'2', {0x0Eu, 0x11u, 0x01u, 0x02u, 0x04u, 0x08u, 0x1Fu}},
    {'3', {0x1Eu, 0x01u, 0x01u, 0x0Eu, 0x01u, 0x01u, 0x1Eu}},
    {'4', {0x02u, 0x06u, 0x0Au, 0x12u, 0x1Fu, 0x02u, 0x02u}},
    {'5', {0x1Fu, 0x10u, 0x10u, 0x1Eu, 0x01u, 0x01u, 0x1Eu}},
    {'6', {0x0Eu, 0x10u, 0x10u, 0x1Eu, 0x11u, 0x11u, 0x0Eu}},
    {'7', {0x1Fu, 0x01u, 0x02u, 0x04u, 0x08u, 0x08u, 0x08u}},
    {'8', {0x0Eu, 0x11u, 0x11u, 0x0Eu, 0x11u, 0x11u, 0x0Eu}},
    {'9', {0x0Eu, 0x11u, 0x11u, 0x0Fu, 0x01u, 0x01u, 0x0Eu}},
    {'A', {0x0Eu, 0x11u, 0x11u, 0x1Fu, 0x11u, 0x11u, 0x11u}},
    {'B', {0x1Eu, 0x11u, 0x11u, 0x1Eu, 0x11u, 0x11u, 0x1Eu}},
    {'C', {0x0Eu, 0x11u, 0x10u, 0x10u, 0x10u, 0x11u, 0x0Eu}},
    {'D', {0x1Eu, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x1Eu}},
    {'E', {0x1Fu, 0x10u, 0x10u, 0x1Eu, 0x10u, 0x10u, 0x1Fu}},
    {'F', {0x1Fu, 0x10u, 0x10u, 0x1Eu, 0x10u, 0x10u, 0x10u}},
    {'G', {0x0Eu, 0x11u, 0x10u, 0x17u, 0x11u, 0x11u, 0x0Fu}},
    {'H', {0x11u, 0x11u, 0x11u, 0x1Fu, 0x11u, 0x11u, 0x11u}},
    {'I', {0x0Eu, 0x04u, 0x04u, 0x04u, 0x04u, 0x04u, 0x0Eu}},
    {'J', {0x07u, 0x02u, 0x02u, 0x02u, 0x02u, 0x12u, 0x0Cu}},
    {'K', {0x11u, 0x12u, 0x14u, 0x18u, 0x14u, 0x12u, 0x11u}},
    {'L', {0x10u, 0x10u, 0x10u, 0x10u, 0x10u, 0x10u, 0x1Fu}},
    {'M', {0x11u, 0x1Bu, 0x15u, 0x15u, 0x11u, 0x11u, 0x11u}},
    {'N', {0x11u, 0x11u, 0x19u, 0x15u, 0x13u, 0x11u, 0x11u}},
    {'O', {0x0Eu, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x0Eu}},
    {'P', {0x1Eu, 0x11u, 0x11u, 0x1Eu, 0x10u, 0x10u, 0x10u}},
    {'Q', {0x0Eu, 0x11u, 0x11u, 0x11u, 0x15u, 0x12u, 0x0Du}},
    {'R', {0x1Eu, 0x11u, 0x11u, 0x1Eu, 0x14u, 0x12u, 0x11u}},
    {'S', {0x0Fu, 0x10u, 0x10u, 0x0Eu, 0x01u, 0x01u, 0x1Eu}},
    {'T', {0x1Fu, 0x04u, 0x04u, 0x04u, 0x04u, 0x04u, 0x04u}},
    {'U', {0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x0Eu}},
    {'V', {0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x0Au, 0x04u}},
    {'W', {0x11u, 0x11u, 0x11u, 0x15u, 0x15u, 0x15u, 0x0Au}},
    {'X', {0x11u, 0x11u, 0x0Au, 0x04u, 0x0Au, 0x11u, 0x11u}},
    {'Y', {0x11u, 0x11u, 0x11u, 0x0Au, 0x04u, 0x04u, 0x04u}},
    {'Z', {0x1Fu, 0x01u, 0x02u, 0x04u, 0x08u, 0x10u, 0x1Fu}},
    {' ', {0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u}},
    {':', {0x00u, 0x0Cu, 0x0Cu, 0x00u, 0x0Cu, 0x0Cu, 0x00u}},
    {'-', {0x00u, 0x00u, 0x00u, 0x1Fu, 0x00u, 0x00u, 0x00u}},
    {'/', {0x01u, 0x01u, 0x02u, 0x04u, 0x08u, 0x10u, 0x10u}},
    {'.', {0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x0Cu}},
    {'>', {0x08u, 0x04u, 0x02u, 0x01u, 0x02u, 0x04u, 0x08u}},
    {'<', {0x02u, 0x04u, 0x08u, 0x10u, 0x08u, 0x04u, 0x02u}},
    {'^', {0x04u, 0x04u, 0x0Au, 0x0Au, 0x11u, 0x11u, 0x1Fu}},
    {'(', {0x02u, 0x04u, 0x08u, 0x08u, 0x08u, 0x04u, 0x02u}},
    {')', {0x08u, 0x04u, 0x02u, 0x02u, 0x02u, 0x04u, 0x08u}},
    {'!', {0x04u, 0x04u, 0x04u, 0x04u, 0x04u, 0x00u, 0x04u}},
    {'+', {0x00u, 0x04u, 0x04u, 0x1Fu, 0x04u, 0x04u, 0x00u}},
    {'=', {0x00u, 0x00u, 0x1Fu, 0x00u, 0x1Fu, 0x00u, 0x00u}},
    {'\'', {0x04u, 0x04u, 0x08u, 0x00u, 0x00u, 0x00u, 0x00u}},
    {',', {0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x04u, 0x08u}},
    {'?', {0x0Eu, 0x11u, 0x01u, 0x02u, 0x04u, 0x00u, 0x04u}},
    {'%', {0x18u, 0x19u, 0x02u, 0x04u, 0x08u, 0x13u, 0x03u}},
}};

[[nodiscard]] const Glyph *glyph_for(char character) noexcept {
    if (character >= 'a' && character <= 'z') character = static_cast<char>(character - 'a' + 'A');
    for (const Glyph &glyph : kGlyphs)
        if (glyph.character == character) return &glyph;
    return nullptr;
}

// Vertex colours are packed A,B,G,R (red in the low byte), as the GE path does.
constexpr std::uint32_t abgr(std::uint32_t r, std::uint32_t g, std::uint32_t b, std::uint32_t a = 0xFFu) {
    return (a << 24u) | (b << 16u) | (g << 8u) | r;
}

void emit_quad(std::vector<GeGpuVertex> &vertices, float x0, float y0,
               float x1, float y1, std::uint32_t color) {
    GeGpuVertex a{}, b{}, c{}, d{};
    a.x = x0; a.y = y0; a.z = 0.0f; a.rgba = color;
    b.x = x1; b.y = y0; b.z = 0.0f; b.rgba = color;
    c.x = x1; c.y = y1; c.z = 0.0f; c.rgba = color;
    d.x = x0; d.y = y1; d.z = 0.0f; d.rgba = color;
    vertices.push_back(a); vertices.push_back(b); vertices.push_back(c);
    vertices.push_back(a); vertices.push_back(c); vertices.push_back(d);
}

[[nodiscard]] float text_width(std::string_view text, float scale) noexcept {
    return text.empty() ? 0.0f : (static_cast<float>(text.size()) * 6.0f - 1.0f) * scale;
}

void emit_text(std::vector<GeGpuVertex> &vertices, std::string_view text,
               float origin_x, float origin_y, float scale,
               std::uint32_t color) {
    float pen_x = origin_x;
    for (const char character : text) {
        const Glyph *glyph = glyph_for(character);
        if (glyph != nullptr) {
            for (std::size_t row = 0; row < glyph->rows.size(); ++row) {
                for (std::size_t column = 0; column < 5u; ++column) {
                    if ((glyph->rows[row] & (1u << (4u - column))) == 0u) continue;
                    const float x = pen_x + static_cast<float>(column) * scale;
                    const float y = origin_y + static_cast<float>(row) * scale;
                    emit_quad(vertices, x, y, x + scale, y + scale, color);
                }
            }
        }
        pen_x += 6.0f * scale;
    }
}

// A thick segment from (x0,y0) to (x1,y1) as two triangles (PSP pixels).
void emit_line(std::vector<GeGpuVertex> &vertices, float x0, float y0, float x1, float y1, float thickness,
               std::uint32_t color) {
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length <= 0.0f) return;
    const float nx = -dy / length * thickness * 0.5f;
    const float ny = dx / length * thickness * 0.5f;
    GeGpuVertex a{}, b{}, c{}, d{};
    a.x = x0 + nx; a.y = y0 + ny; a.rgba = color;
    b.x = x1 + nx; b.y = y1 + ny; b.rgba = color;
    c.x = x1 - nx; c.y = y1 - ny; c.rgba = color;
    d.x = x0 - nx; d.y = y0 - ny; d.rgba = color;
    vertices.push_back(a); vertices.push_back(b); vertices.push_back(c);
    vertices.push_back(a); vertices.push_back(c); vertices.push_back(d);
}

// A ring between `inner` and `outer` radius (PSP pixels).
void emit_ring(std::vector<GeGpuVertex> &vertices, float centre_x, float centre_y, float inner, float outer,
               std::uint32_t color) {
    constexpr int kSegments = 32;
    constexpr float kTau = 6.28318531f;
    for (int segment = 0; segment < kSegments; ++segment) {
        const float a0 = kTau * static_cast<float>(segment) / kSegments;
        const float a1 = kTau * static_cast<float>(segment + 1) / kSegments;
        GeGpuVertex p0{}, p1{}, p2{}, p3{};
        p0.x = centre_x + inner * std::cos(a0); p0.y = centre_y + inner * std::sin(a0); p0.rgba = color;
        p1.x = centre_x + outer * std::cos(a0); p1.y = centre_y + outer * std::sin(a0); p1.rgba = color;
        p2.x = centre_x + outer * std::cos(a1); p2.y = centre_y + outer * std::sin(a1); p2.rgba = color;
        p3.x = centre_x + inner * std::cos(a1); p3.y = centre_y + inner * std::sin(a1); p3.rgba = color;
        vertices.push_back(p0); vertices.push_back(p1); vertices.push_back(p2);
        vertices.push_back(p0); vertices.push_back(p2); vertices.push_back(p3);
    }
}

// Filled disc as a triangle list (PSP pixels).
void emit_disc(std::vector<GeGpuVertex> &vertices, float centre_x, float centre_y, float radius,
               std::uint32_t color) {
    constexpr int kSegments = 16;
    constexpr float kTau = 6.28318531f;
    for (int segment = 0; segment < kSegments; ++segment) {
        const float a0 = kTau * static_cast<float>(segment) / kSegments;
        const float a1 = kTau * static_cast<float>(segment + 1) / kSegments;
        GeGpuVertex centre{}, first{}, second{};
        centre.x = centre_x;
        centre.y = centre_y;
        centre.rgba = color;
        first.x = centre_x + radius * std::cos(a0);
        first.y = centre_y + radius * std::sin(a0);
        first.rgba = color;
        second.x = centre_x + radius * std::cos(a1);
        second.y = centre_y + radius * std::sin(a1);
        second.rgba = color;
        vertices.push_back(centre);
        vertices.push_back(first);
        vertices.push_back(second);
    }
}

// One PC crosshair centred on (x, y). Sizes are PSP pixels at 100%, picked
// next to the game's reticle (ticks 6.3 px long, 2 px thick, 7.2 px from the
// centre, centre dot 2.7 px; measured 2026-10-07); the spread only widens the
// gap / ring, unscaled, like the game's own ticks.
void emit_crosshair(std::vector<GeGpuVertex> &vertices, const OverlayCrosshair &c, float x, float y,
                    bool original_preview) {
    const std::uint32_t alpha = static_cast<std::uint32_t>(std::lround(std::clamp(c.opacity, 0.0f, 1.0f) * 255.0f));
    std::uint32_t color = abgr(c.r, c.g, c.b, alpha);
    const std::uint32_t edge_color = abgr(0, 0, 0, static_cast<std::uint32_t>(alpha * 0.55f));
    const float s = std::clamp(c.scale, 0.25f, 4.0f);
    const float edge = c.outline ? 0.55f : 0.0f;
    float gap = 3.5f * s + c.spread;
    float arm = 5.0f * s;
    float thickness = 1.1f * s;
    const float dot_radius = 1.0f * s;
    CrosshairStyle style = c.style;
    std::uint32_t dot_color = color;
    if (original_preview) {
        // The game's reticle as drawn at rest: four light ticks and an orange dot.
        style = CrosshairStyle::CrossDot;
        gap = 7.2f + c.spread;
        arm = 6.3f;
        thickness = 2.0f;
        color = abgr(0xE6, 0xBE, 0x6E);
        dot_color = abgr(0xFF, 0xAA, 0x00);
    }
    const auto arms = [&](bool top) {
        const float half = thickness * 0.5f;
        for (int pass = c.outline ? 0 : 1; pass < 2; ++pass) {
            const float grow = pass == 0 ? edge : 0.0f;
            const std::uint32_t paint = pass == 0 ? edge_color : color;
            emit_quad(vertices, x + gap - grow, y - half - grow, x + gap + arm + grow, y + half + grow, paint);
            emit_quad(vertices, x - gap - arm - grow, y - half - grow, x - gap + grow, y + half + grow, paint);
            emit_quad(vertices, x - half - grow, y + gap - grow, x + half + grow, y + gap + arm + grow, paint);
            if (top) emit_quad(vertices, x - half - grow, y - gap - arm - grow, x + half + grow, y - gap + grow, paint);
        }
    };
    const auto dot = [&](float radius) {
        if (c.outline) emit_disc(vertices, x, y, radius + edge, edge_color);
        emit_disc(vertices, x, y, radius, dot_color);
    };
    const auto ring = [&]() {
        const float radius = 6.0f * s + c.spread;
        const float half = 0.55f * s;
        if (c.outline) emit_ring(vertices, x, y, radius - half - edge, radius + half + edge, edge_color);
        emit_ring(vertices, x, y, radius - half, radius + half, color);
    };
    switch (style) {
    case CrosshairStyle::Dot: dot(original_preview ? 1.35f : 1.35f * s); break;
    case CrosshairStyle::Cross: arms(true); break;
    case CrosshairStyle::CrossDot: arms(true); dot(original_preview ? 1.35f : dot_radius); break;
    case CrosshairStyle::Circle: ring(); break;
    case CrosshairStyle::CircleDot: ring(); dot(dot_radius); break;
    case CrosshairStyle::TShape: arms(false); break;
    case CrosshairStyle::Chevron: {
        // Apex just under the aim point, arms going down and out.
        const float apex = 1.0f * s + c.spread * 0.5f;
        const float reach = 4.5f * s;
        for (int pass = c.outline ? 0 : 1; pass < 2; ++pass) {
            const float width = thickness + (pass == 0 ? edge * 2.0f : 0.0f);
            const std::uint32_t paint = pass == 0 ? edge_color : color;
            emit_line(vertices, x, y + apex, x - reach, y + apex + reach, width, paint);
            emit_line(vertices, x, y + apex, x + reach, y + apex + reach, width, paint);
        }
        break;
    }
    default: break;
    }
}

void emit_shadowed_text(std::vector<GeGpuVertex> &vertices, std::string_view text, float x, float y,
                        float scale, std::uint32_t color) {
    emit_text(vertices, text, x + scale * 0.6f, y + scale * 0.6f, scale, abgr(0, 0, 0, 0xC0));
    emit_text(vertices, text, x, y, scale, color);
}

std::string triangles_text(double triangles) {
    char text[32]{};
    if (triangles >= 1000000.0) std::snprintf(text, sizeof(text), "%.2fM", triangles / 1000000.0);
    else if (triangles >= 1000.0) std::snprintf(text, sizeof(text), "%.1fK", triangles / 1000.0);
    else std::snprintf(text, sizeof(text), "%.0f", triangles);
    return text;
}

// The performance readout in the screen's top-left corner, laid out in
// screen units (the caller maps x to the framebuffer). FPS: the game's frame
// rate, green from 55, yellow from 30, red below. FULL adds the 1% low and
// the slowest frame of the last half second, CPU and present time per frame,
// draw calls and triangles, and the 3D size, MSAA and draw distance. A
// running benchmark shows its time and how to stop it.
void emit_performance(std::vector<GeGpuVertex> &vertices, FpsCounterMode mode) {
    const PerformanceSummary summary = performance_summary();
    std::vector<std::string> lines;
    char text[96]{};
    if (mode == FpsCounterMode::Full) {
        if (summary.valid) {
            std::snprintf(text, sizeof(text), "1%% LOW %.1f  MAX %.1f MS", std::clamp(summary.low_1_percent_fps, 0.0, 999.9),
                          std::clamp(summary.frame_ms_max, 0.0, 9999.9));
            lines.emplace_back(text);
            std::snprintf(text, sizeof(text), "CPU %.1f MS  PRESENT %.1f MS", summary.cpu_ms_avg, summary.present_ms_avg);
            lines.emplace_back(text);
            std::snprintf(text, sizeof(text), "DRAWS %.0f  TRIANGLES ", summary.draws_avg);
            lines.emplace_back(std::string(text) + triangles_text(summary.triangles_avg));
        }
        const GeGpuBackendReport report = ge_gpu_backend_report();
        const SocomConfiguration &config = socom_configuration();
        const std::string msaa = report.dx12_msaa_samples > 1u ? std::to_string(report.dx12_msaa_samples) + "X" : "OFF";
        std::snprintf(text, sizeof(text), "3D %uX%u  MSAA %s  DRAW DIST %sX", report.offscreen_width,
                      report.offscreen_height, msaa.c_str(), draw_distance_text(config.rendering.draw_distance).c_str());
        lines.emplace_back(text);
    }
    if (performance_benchmark_running()) {
        std::snprintf(text, sizeof(text), "BENCHMARK %.0f S - SHIFT+F9 STOPS", performance_benchmark_seconds());
        lines.emplace_back(text);
    }

    std::string fps_line;
    std::uint32_t fps_color = abgr(0xFF, 0xF8, 0xE8);
    if (mode != FpsCounterMode::Off) {
        if (summary.valid) {
            std::snprintf(text, sizeof(text), "FPS %.1f", std::clamp(summary.fps, 0.0, 999.9));
            fps_color = summary.fps >= 55.0   ? abgr(0x78, 0xF0, 0x78)
                        : summary.fps >= 30.0 ? abgr(0xF0, 0xE0, 0x50)
                                              : abgr(0xFF, 0x60, 0x50);
        } else {
            std::snprintf(text, sizeof(text), "FPS --.-");
        }
        fps_line = text;
    }

    constexpr float kLeft = 8.0f;
    constexpr float kTop = 8.0f;
    constexpr float kFpsScale = 1.5f;
    constexpr float kLineHeight = 9.0f;
    const float fps_height = fps_line.empty() ? 0.0f : 7.0f * kFpsScale + 3.0f;
    if (!lines.empty()) {
        float width = text_width(fps_line, kFpsScale);
        for (const std::string &line : lines) width = std::max(width, text_width(line, 1.0f));
        const float height = fps_height + static_cast<float>(lines.size()) * kLineHeight - 2.0f;
        emit_quad(vertices, kLeft - 4.0f, kTop - 4.0f, kLeft + width + 4.0f, kTop + height + 4.0f,
                  abgr(0x08, 0x0A, 0x06, 0xA0));
    }
    if (!fps_line.empty()) {
        emit_text(vertices, fps_line, kLeft + 1.0f, kTop + 1.0f, kFpsScale, abgr(0, 0, 0, 0xFF));
        emit_text(vertices, fps_line, kLeft, kTop, kFpsScale, fps_color);
    }
    float y = kTop + fps_height;
    for (const std::string &line : lines) {
        emit_shadowed_text(vertices, line, kLeft, y, 1.0f, abgr(0xE8, 0xEC, 0xE0));
        y += kLineHeight;
    }
}

// Panel styled after the game's own dialogs: dark olive translucent box,
// olive border, yellow title, highlighted selection bar. Two layouts: a
// LABEL ... VALUE list (HUD toggles) and a table with column titles
// (CONTROLS). Both scroll so the selected row stays in view.
void emit_panel(std::vector<GeGpuVertex> &vertices, const OverlayPanel &panel) {
    const bool table = !panel.column_titles.empty();
    const bool placed = panel.has_rect;
    const bool compact = panel.compact && !table && !placed;
    const float row_scale = placed ? 1.0f : table ? 1.1f : compact ? 1.15f : 1.4f;
    const float row_height = placed ? 11.0f : table ? 12.0f : compact ? 13.0f : 16.0f;
    const int row_count = static_cast<int>(panel.rows.size());
    const float header_estimate = placed ? 44.0f : table ? 42.0f : 34.0f;
    const float tail_estimate = 14.0f + 24.0f;
    const int max_visible = placed
        ? std::max(1, static_cast<int>((panel.rect_y1 - panel.rect_y0 - header_estimate - tail_estimate) / row_height))
        : table ? 15 : compact ? 16 : 11;
    const int visible = std::min(row_count, max_visible);
    int first = 0;
    {
        std::lock_guard<std::mutex> guard(g_panel_mutex);
        if (g_geometry.title == panel.title) first = g_geometry.first_row;
    }
    if (panel.selected < first) first = panel.selected;
    if (panel.selected >= first + visible) first = panel.selected - visible + 1;
    first = std::clamp(first, 0, std::max(0, row_count - visible));
    const float header = header_estimate;
    const float tail = (panel.status.empty() && !placed && !panel.keep_status_room ? 0.0f : 14.0f) + 24.0f;
    const float width = placed ? panel.rect_x1 - panel.rect_x0 : table ? 456.0f
                       : panel.width > 0.0f ? panel.width : 250.0f;
    const float height =
        placed ? panel.rect_y1 - panel.rect_y0 : header + row_height * static_cast<float>(visible) + tail;
    const float x0 = placed ? panel.rect_x0 : (480.0f - width) * 0.5f;
    const float y0 = placed ? panel.rect_y0 : std::max(6.0f, (272.0f - height) * 0.5f);
    const float x1 = x0 + width;
    const float y1 = y0 + height;
    const std::uint32_t border = abgr(0x8A, 0x8A, 0x4A);
    const std::uint32_t yellow = abgr(0xE8, 0xD8, 0x60);
    const std::uint32_t text = abgr(0xD8, 0xE0, 0xC8);
    const std::uint32_t bright = abgr(0xFF, 0xFF, 0xE0);
    emit_quad(vertices, x0 - 2.0f, y0 - 2.0f, x1 + 2.0f, y1 + 2.0f, border);
    emit_quad(vertices, x0, y0, x1, y1, abgr(0x1C, 0x24, 0x14, placed ? 0xFF : 0xF0));
    emit_shadowed_text(vertices, panel.title, x0 + 12.0f, y0 + 8.0f, placed ? 1.3f : table ? 1.6f : 1.8f, yellow);
    if (row_count > visible && panel.selected >= 0) {
        const std::string position = std::to_string(panel.selected + 1) + "/" + std::to_string(row_count);
        emit_shadowed_text(vertices, position, x1 - 12.0f - text_width(position, 1.1f), y0 + 10.0f, 1.1f, text);
    }
    emit_quad(vertices, x0 + 10.0f, y0 + 24.0f, x1 - 10.0f, y0 + 25.0f, border);

    // Table columns: the label, then the values evenly spaced to the right.
    const float label_x = x0 + 10.0f;
    const float first_value_x = x0 + (panel.label_column > 0.0f ? panel.label_column : placed ? 140.0f : 150.0f);
    const float value_width = table && !panel.column_titles.empty()
        ? (x1 - 8.0f - first_value_x) / static_cast<float>(panel.column_titles.size()) : 0.0f;
    if (table) {
        for (std::size_t column = 0; column < panel.column_titles.size(); ++column)
            emit_shadowed_text(vertices, panel.column_titles[column],
                               first_value_x + value_width * static_cast<float>(column), y0 + (placed ? 31.0f : 29.0f),
                               1.0f, yellow);
    }
    // Slider bars share one column, left of the right-aligned value.
    const float bar_x1 = x1 - 16.0f - text_width("200%", row_scale) - 8.0f;
    const float bar_x0 = bar_x1 - 104.0f;
    for (int index = first; index < first + visible; ++index) {
        const float row_y = y0 + header + row_height * static_cast<float>(index - first);
        const bool selected = index == panel.selected;
        const OverlayRow &row = panel.rows[static_cast<std::size_t>(index)];
        if (row.header) {
            emit_shadowed_text(vertices, row.label, x0 + 12.0f, row_y + 1.0f, row_scale * 0.9f, yellow);
            emit_quad(vertices, x0 + 12.0f, row_y + row_height - 4.0f, x1 - 12.0f, row_y + row_height - 3.0f, border);
            continue;
        }
        if (!table && row.slider >= 0) {
            const float fill = std::clamp(static_cast<float>(row.slider) / 200.0f, 0.0f, 1.0f);
            const float bar_top = row_y + 1.0f;
            const float bar_bottom = row_y + row_height - 5.0f;
            emit_quad(vertices, bar_x0, bar_top, bar_x1, bar_bottom, abgr(0x0C, 0x10, 0x08, 0xF0));
            emit_quad(vertices, bar_x0, bar_top, bar_x0 + (bar_x1 - bar_x0) * fill, bar_bottom,
                      selected ? abgr(0xC8, 0xC0, 0x50) : abgr(0x78, 0x88, 0x40));
            // 100% (the original game) is marked on every bar.
            const float vanilla = bar_x0 + (bar_x1 - bar_x0) * 0.5f;
            emit_quad(vertices, vanilla - 0.5f, bar_top - 1.0f, vanilla + 0.5f, bar_bottom + 1.0f, yellow);
        }
        if (selected)
            emit_quad(vertices, x0 + 6.0f, row_y - 2.0f, x1 - 6.0f, row_y + row_height - 3.0f,
                      abgr(0x6A, 0x7A, 0x30, 0xD0));
        emit_shadowed_text(vertices, row.label, table ? label_x : x0 + 16.0f, row_y, row_scale,
                           selected ? bright : text);
        if (table) {
            for (std::size_t column = 0; column < row.values.size(); ++column) {
                const float cell_x = first_value_x + value_width * static_cast<float>(column);
                const bool cell = selected && static_cast<int>(column) == panel.selected_column;
                if (cell)
                    emit_quad(vertices, cell_x - 3.0f, row_y - 2.0f, cell_x + value_width - 5.0f,
                              row_y + row_height - 3.0f, abgr(0xB0, 0xA0, 0x30, 0xE0));
                const std::string &value = row.values[column];
                emit_shadowed_text(vertices, value.empty() ? std::string("-") : value, cell_x, row_y, row_scale,
                                   cell ? abgr(0x10, 0x10, 0x08) : value.empty() ? abgr(0x80, 0x80, 0x78) : text);
            }
        } else if (!row.values.empty() && !row.values[0].empty()) {
            const std::string &value = row.values[0];
            const std::uint32_t value_color = value == "ON" ? abgr(0x78, 0xE8, 0x78)
                : value == "OFF" ? abgr(0xA0, 0xA0, 0x98) : text;
            emit_shadowed_text(vertices, value, x1 - 16.0f - text_width(value, row_scale), row_y, row_scale,
                               value_color);
        }
    }
    {
        std::lock_guard<std::mutex> guard(g_panel_mutex);
        g_geometry.valid = true;
        g_geometry.x0 = x0;
        g_geometry.y0 = y0;
        g_geometry.x1 = x1;
        g_geometry.y1 = y1;
        g_geometry.table = table;
        g_geometry.first_row = first;
        g_geometry.visible_rows = visible;
        g_geometry.rows_top = y0 + header - 2.0f;
        g_geometry.row_height = row_height;
        g_geometry.first_value_x = first_value_x;
        g_geometry.value_width = value_width;
        g_geometry.columns = static_cast<int>(panel.column_titles.size());
        g_geometry.bar_x0 = bar_x0;
        g_geometry.bar_x1 = bar_x1;
        g_geometry.slider_rows.assign(panel.rows.size(), false);
        for (std::size_t row = 0; row < panel.rows.size(); ++row)
            g_geometry.slider_rows[row] = !table && panel.rows[row].slider >= 0;
        g_geometry.title = panel.title;
    }
    if (!panel.status.empty())
        emit_shadowed_text(vertices, panel.status, x0 + 12.0f, y1 - 34.0f, 1.2f, yellow);
    if (!panel.footer.empty())
        emit_shadowed_text(vertices, panel.footer, x1 - 12.0f - text_width(panel.footer, 1.1f), y1 - 14.0f, 1.1f,
                           yellow);
}

} // namespace

void overlay_set_panel(const OverlayPanel &panel) {
    std::lock_guard<std::mutex> guard(g_panel_mutex);
    g_panel = panel;
    if (!panel.visible) g_geometry.valid = false;
}

OverlayHit overlay_hit_test(float x, float y) {
    std::lock_guard<std::mutex> guard(g_panel_mutex);
    OverlayHit hit;
    const PanelGeometry &g = g_geometry;
    if (!g_panel.visible) {
        hit.hint = g.hint_valid && !g_panel.hint.empty() && x >= g.hint_x0 && x <= g.hint_x1 && y >= g.hint_y0 &&
                   y <= g.hint_y1;
        return hit;
    }
    if (!g.valid || x < g.x0 || x > g.x1 || y < g.y0 || y > g.y1) return hit;
    hit.inside = true;
    if (g.row_height <= 0.0f || y < g.rows_top) return hit;
    const int offset = static_cast<int>((y - g.rows_top) / g.row_height);
    if (offset < 0 || offset >= g.visible_rows) return hit;
    hit.row = g.first_row + offset;
    if (g.table && g.value_width > 0.0f && x >= g.first_value_x - 3.0f) {
        const int column = static_cast<int>((x - g.first_value_x + 3.0f) / g.value_width);
        if (column >= 0 && column < g.columns) hit.column = column;
    }
    if (hit.row >= 0 && static_cast<std::size_t>(hit.row) < g.slider_rows.size() &&
        g.slider_rows[static_cast<std::size_t>(hit.row)] && g.bar_x1 > g.bar_x0 && x >= g.bar_x0 - 4.0f &&
        x <= g.bar_x1 + 4.0f)
        hit.slider = std::clamp((x - g.bar_x0) / (g.bar_x1 - g.bar_x0), 0.0f, 1.0f);
    return hit;
}

void overlay_set_crosshair(const OverlayCrosshair &crosshair, bool in_game, bool preview) noexcept {
    {
        std::lock_guard<std::mutex> guard(g_panel_mutex);
        g_crosshair = crosshair;
        g_crosshair_in_game = in_game && crosshair.style != CrosshairStyle::Original;
        g_crosshair_preview = preview;
    }
    g_crosshair_active.store(in_game || preview, std::memory_order_relaxed);
}

void fps_overlay_observe_draw(const GeGpuDrawDescriptor &draw,
                              std::uint32_t vertex_weight) noexcept {
    if ((!fps_enabled() && !panel_active() && !g_crosshair_active.load(std::memory_order_relaxed)) || draw.clear_mode ||
        vertex_weight == 0u)
        return;
    const std::uint32_t target = draw.framebuffer_address & 0x001FFFF0u;
    // The overlay only needs framebuffer layout; every other state field is
    // overwritten when the glyphs are emitted. Heavy world frames can contain
    // ~1000 draws to the same target, so do not linearly scan/copy a descriptor
    // on each one. The first non-clear draw for a target is sufficient.
    if (g_last_observed_target == target) return;
    g_last_observed_target = target;
    if (find_target(target) != nullptr) return;
    if (g_target_count >= g_targets.size()) return;
    TrackedTarget &tracked = g_targets[g_target_count++];
    tracked.address = target;
    tracked.candidate = TargetCandidate{};
    tracked.candidate.draw = draw;
}

void fps_overlay_render_frame(std::uint32_t selected_framebuffer) noexcept {
    const bool show_fps = fps_enabled();
    OverlayPanel panel;
    {
        std::lock_guard<std::mutex> guard(g_panel_mutex);
        panel = g_panel;
    }
    const bool show_panel = panel.visible || !panel.hint.empty();
    OverlayCrosshair crosshair;
    bool crosshair_in_game = false;
    bool crosshair_preview = false;
    {
        std::lock_guard<std::mutex> guard(g_panel_mutex);
        crosshair = g_crosshair;
        crosshair_in_game = g_crosshair_in_game && !panel.visible;
        crosshair_preview = g_crosshair_preview && panel.visible;
    }
    const bool show_dot = crosshair_in_game || crosshair_preview;
    static const bool trace = std::getenv("PSPRECOMP_OVERLAY_TRACE") != nullptr;
    static std::uint32_t trace_frames = 0u;
    if (trace && (++trace_frames % 60u) == 0u) {
        std::fprintf(stderr, "[overlay] panel=%d hint=%d ready=%d display=0x%08X targets=%zu:", panel.visible ? 1 : 0,
                     panel.hint.empty() ? 0 : 1, ge_gpu_backend_graphics_ready() ? 1 : 0, selected_framebuffer,
                     g_target_count);
        for (std::size_t i = 0u; i < g_target_count; ++i) std::fprintf(stderr, " 0x%06X", g_targets[i].address);
        std::fprintf(stderr, "\n");
    }
    if ((!show_fps && !show_panel && !show_dot) || !ge_gpu_backend_graphics_ready()) {
        clear_targets();
        return;
    }

    const std::uint32_t target = selected_framebuffer & 0x001FFFF0u;
    TargetCandidate *found = find_target(target);
    if (found == nullptr) {
        clear_targets();
        return;
    }
    GeGpuDrawDescriptor draw = found->draw;
    clear_targets();

    static thread_local std::vector<GeGpuVertex> vertices;
    vertices.clear();
    vertices.reserve(4096u);
    // Drawn first, under a panel; its vertices are the first `readout` ones.
    if (show_fps) emit_performance(vertices, fps_mode());
    const std::size_t readout = vertices.size();
    if (crosshair_in_game) emit_crosshair(vertices, crosshair, 240.0f, 136.0f, false);
    if (panel.visible) emit_panel(vertices, panel);
    if (crosshair_preview) {
        // Beside the panel, on a dark square of its own.
        constexpr float kPreviewX = 456.0f;
        constexpr float kPreviewY = 136.0f;
        emit_quad(vertices, kPreviewX - 22.0f, kPreviewY - 22.0f, kPreviewX + 22.0f, kPreviewY + 22.0f,
                  abgr(0x20, 0x24, 0x18, 0xE0));
        emit_quad(vertices, kPreviewX - 22.0f, kPreviewY - 22.0f, kPreviewX + 22.0f, kPreviewY - 21.0f,
                  abgr(0x9A, 0x96, 0x4A));
        emit_quad(vertices, kPreviewX - 22.0f, kPreviewY + 21.0f, kPreviewX + 22.0f, kPreviewY + 22.0f,
                  abgr(0x9A, 0x96, 0x4A));
        emit_crosshair(vertices, crosshair, kPreviewX, kPreviewY, crosshair.style == CrosshairStyle::Original);
    }
    else if (!panel.hint.empty()) {
        emit_shadowed_text(vertices, panel.hint, 44.0f, 255.0f, 1.4f, abgr(0xE8, 0xD8, 0x60));
        std::lock_guard<std::mutex> guard(g_panel_mutex);
        g_geometry.hint_valid = true;
        g_geometry.hint_x0 = 40.0f;
        g_geometry.hint_y0 = 251.0f;
        g_geometry.hint_x1 = 48.0f + text_width(panel.hint, 1.4f);
        g_geometry.hint_y1 = 268.0f;
    }
    if (vertices.empty()) return;
    // Hor+ widescreen presents the 480-wide screen k times wider; the panel
    // is laid out in PSP coordinates like the game's own HUD, so it is pulled
    // back into the central box the same way (hit tests stay in PSP space).
    // The performance readout is laid out in screen units (480k wide) from
    // the left edge, so it stays in the screen's corner at its own shape: x/k.
    if (const float k = active_widescreen_factor(); k > 1.0001f) {
        for (std::size_t i = 0u; i < vertices.size(); ++i) {
            GeGpuVertex &vertex = vertices[i];
            vertex.x = i < readout ? vertex.x / k : 240.0f + (vertex.x - 240.0f) / k;
        }
    }

    draw.primitive = 3u;
    draw.vertex_count = static_cast<std::uint32_t>(vertices.size());
    draw.vertex_type = 0u;
    draw.through = true;
    draw.widescreen_hud = false;
    draw.texture_enabled = false;
    draw.texture_address = 0u;
    draw.texture_format = 0u;
    draw.texture_content_signature = 0u;
    draw.texture_use_alpha = false;
    draw.texture_double_color = false;
    // Standard PSP ADD / SRC_ALPHA / ONE_MINUS_SRC_ALPHA for the translucent panel.
    draw.blend_enabled = true;
    draw.blend_equation = 0u;
    draw.blend_source_factor = 2u;
    draw.blend_dest_factor = 3u;
    draw.color_write_mask = 0u;
    draw.alpha_test_enabled = false;
    draw.depth_test_enabled = false;
    draw.depth_write_enabled = false;
    draw.fog_enabled = false;
    draw.clear_mode = false;
    draw.scissor_x0 = 0;
    draw.scissor_y0 = 0;
    draw.scissor_x1 = 479;
    draw.scissor_y1 = 271;
    ge_gpu_backend_accumulate_color_triangles(draw, vertices);
}

} // namespace socom
