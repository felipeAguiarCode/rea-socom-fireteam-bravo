#pragma once

#include "socom_config.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace socom {

struct GeGpuDrawDescriptor;

// Records render targets touched during the current guest frame. The overlay
// is emitted only when that same frame actually touched the displayed target,
// so enabling it cannot turn intentionally repeated vblanks into new GPU
// frames.
void fps_overlay_observe_draw(const GeGpuDrawDescriptor &draw,
                              std::uint32_t vertex_weight) noexcept;

// Host-drawn menu panel (PSP 480x272 coordinates), used where the game's own
// UI cannot be extended -- the main menu's Settings screen, whose options are
// UI-script data rather than code, and the PC options opened from the pause
// menu. A row is a label plus values: one value is drawn right-aligned
// (ON/OFF lists); with column_titles set the values form a table whose cell
// selected_column of the selected row is highlighted (CONTROLS). Long lists
// scroll to keep the selection visible.
struct OverlayRow {
    std::string label;
    std::vector<std::string> values;
    // List layout only: a percentage bar (0..200, 100 marked) drawn left of
    // the value, and section titles (not selectable, drawn in the title colour).
    int slider{-1};
    bool header{};
};
struct OverlayPanel {
    bool visible{};
    std::string title;
    std::vector<OverlayRow> rows;
    std::vector<std::string> column_titles;
    int selected{};
    int selected_column{-1};
    // Line under the rows (e.g. "PRESS A KEY FOR FIRE"), highlighted.
    std::string status;
    std::string footer;
    // One line shown at the bottom while the panel is closed (empty: none).
    std::string hint;
    // Fixed placement (PSP pixels) instead of centred, drawn opaque: used to
    // lay the CONTROLS table over a screen of the game's own UI.
    bool has_rect{};
    float rect_x0{}, rect_y0{}, rect_x1{}, rect_y1{};
    // Width of a table's label column (0: the default 140/150 px), so short
    // labels such as "SLOT 3" leave the value columns more room.
    float label_column{};
    // List layout: panel width (0: 250 px) and tighter rows for long lists.
    float width{};
    bool compact{};
    // The status line keeps its room while empty, so rows do not move under
    // the pointer when a notice comes or goes (panels whose values change on
    // a click).
    bool keep_status_room{};
};
void overlay_set_panel(const OverlayPanel &panel);

// MODS > UI / DISPLAY > CROSSHAIR: a PC crosshair drawn where the game's
// reticle is (its centre, measured at PSP 240,136), in place of the reticle,
// while the game itself shows the reticle. Drawn in PSP coordinates like the
// HUD, so its size on screen does not depend on the internal resolution.
struct OverlayCrosshair {
    CrosshairStyle style{CrosshairStyle::Original};
    std::uint8_t r{0xFF}, g{0xAA}, b{0x00};
    float opacity{1.0f};
    float scale{1.0f};
    // Extra opening in PSP pixels: the game's own spread when moving / firing.
    float spread{0.0f};
    bool outline{true};
};

// `in_game`: drawn at the reticle centre this frame. `preview`: a sample of
// it drawn beside an open panel (MODS > UI / DISPLAY); with style Original
// the preview shows the game's reticle shape.
void overlay_set_crosshair(const OverlayCrosshair &crosshair, bool in_game, bool preview) noexcept;

// Mouse hit test against the panel as last drawn (PSP 480x272 coordinates).
// row: index into rows (-1: none); column: table cell (-1: label / none);
// hint: over the closed panel's hint line; inside: over the panel box.
struct OverlayHit {
    bool inside{};
    bool hint{};
    int row{-1};
    int column{-1};
    // Over a slider bar: position along it, 0..1 (-1 elsewhere).
    float slider{-1.0f};
};
[[nodiscard]] OverlayHit overlay_hit_test(float x, float y);

// Draws the FPS counter (when enabled in the config) and the panel/hint into
// the current displayed target. Call once per presented frame, before the
// GPU frame is finished.
void fps_overlay_render_frame(std::uint32_t selected_framebuffer) noexcept;

} // namespace socom
