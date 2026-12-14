// Mouse pointer on the front end's button lists (main menu, Settings options,
// Campaign ...), SOCOM FTB UCUS-98615 v1.01. Included by socom_hud_options.inc.
//
// Measured 2026-10-06 (RAM dumps of the main menu and Settings > options
// against DX12 frames):
//   * every list button is a UI-script text widget (vtable 0x08C5906C) on the
//     heap: widget+0x20 text, +0x24 length, +0x60 / +0x64 colour (1.0 / 1.0
//     on the focused button of the active list, 0.89 / 0.945 on the others;
//     lists that are not up keep 1.0 everywhere or 0.89 everywhere), +0xE0
//     its scene node;
//   * the node holds a local transform (translation x at +0x40, y at +0x44)
//     and its parent at +0x78; all buttons of one list share the parent;
//   * buttons sit at local x -10 and y 4.2, 2.8, 1.4 ... (1.4 apart) and the
//     front-end camera puts local y at PSP y = 133.7 - 16.43 * y (main menu
//     and Settings rows both land on 64.7, 87.7, ... 225.7), the button column
//     spanning about x 70..229.
// Hovering a button steps the game's own focus there with UP / DOWN; clicking
// it selects (X) once it has the focus.

constexpr std::uint32_t kUiTextWidgetVtable = 0x08C5906Cu;
constexpr std::uint32_t kUiHeapStart = 0x09000000u;
constexpr std::uint32_t kUiHeapEnd = 0x0A000000u;
constexpr float kFrontEndRowOriginY = 133.7f;
constexpr float kFrontEndRowScale = 16.43f;
constexpr float kFrontEndRowHalfHeight = 11.0f;
constexpr float kFrontEndColumnLeft = 62.0f;
constexpr float kFrontEndColumnRight = 236.0f;

struct FrontEndButton {
    std::uint32_t widget{};
    std::uint32_t node{};
};

struct FrontEndPointerState {
    std::vector<FrontEndButton> buttons;  // cached list-button widgets
    std::uint64_t next_scan_vblank{};
    int target{-1};                       // row the pointer wants focused
    bool click_pending{};
    std::uint64_t next_tap_vblank{};
    std::uint64_t target_deadline{};
} front_end_pointer;

std::uint32_t host_le32(const std::uint8_t *source) {
    std::uint32_t value;
    std::memcpy(&value, source, 4u);  // PSP and x64 are both little-endian
    return value;
}

float guest_float(const psprecomp::GuestMemory &memory, std::uint32_t address) {
    return std::bit_cast<float>(memory.load32(address));
}

// Finds every list-button widget on the UI heap. Run on entering the front
// end and every couple of seconds, since screens build their lists lazily.
void scan_front_end_buttons(const psprecomp::GuestMemory &memory) {
    front_end_pointer.buttons.clear();
    const std::uint8_t *heap = memory.raw_pointer(kUiHeapStart, kUiHeapEnd - kUiHeapStart);
    if (heap == nullptr) return;
    for (std::uint32_t offset = 0u; offset + 0x100u < kUiHeapEnd - kUiHeapStart; offset += 4u) {
        if (host_le32(heap + offset) != kUiTextWidgetVtable) continue;
        const std::uint32_t widget = kUiHeapStart + offset;
        const std::uint32_t node = host_le32(heap + offset + 0xE0u);
        if (node < kUiHeapStart || node + 0x80u >= kUiHeapEnd) continue;
        const float local_x = guest_float(memory, node + 0x40u);
        if (std::fabs(local_x + 10.0f) > 0.5f) continue;  // not a list button
        front_end_pointer.buttons.push_back({widget, node});
    }
}

struct FrontEndRow {
    float y{};
    bool focused{};
    std::uint32_t widget{};
};

struct FrontEndMember {
    float local_y{};
    float colour{};
    std::uint32_t widget{};
};

// The active list: buttons under one parent with exactly one focused colour
// and at least one unfocused. Rows come back top to bottom.
std::vector<FrontEndRow> active_front_end_list(const psprecomp::GuestMemory &memory) {
    std::unordered_map<std::uint32_t, std::vector<FrontEndMember>> groups;  // by parent node
    for (const FrontEndButton &button : front_end_pointer.buttons) {
        if (memory.load32(button.widget) != kUiTextWidgetVtable) continue;
        const float colour = guest_float(memory, button.widget + 0x60u);
        const float local_y = guest_float(memory, button.node + 0x44u);
        if (!std::isfinite(colour) || !std::isfinite(local_y)) continue;
        groups[memory.load32(button.node + 0x78u)].push_back({local_y, colour, button.widget});
    }
    std::vector<FrontEndRow> best;
    for (auto &[parent, members] : groups) {
        int focused = 0, unfocused = 0;
        for (const FrontEndMember &member : members) {
            if (member.colour > 0.99f) ++focused;
            else if (member.colour > 0.85f && member.colour < 0.93f) ++unfocused;
        }
        if (focused != 1 || unfocused < 1) continue;
        std::sort(members.begin(), members.end(),
                  [](const FrontEndMember &a, const FrontEndMember &b) { return a.local_y > b.local_y; });
        std::vector<FrontEndRow> rows;
        for (const FrontEndMember &member : members)
            rows.push_back({kFrontEndRowOriginY - kFrontEndRowScale * member.local_y, member.colour > 0.99f,
                            member.widget});
        if (rows.size() > best.size()) best = std::move(rows);
    }
    return best;
}

// A list button's label: widget+0x20 points at the text, widget+0x24 holds
// its length (a label patched shorter in UISP.ZDB stops at its NUL padding).
std::string front_end_button_text(const psprecomp::GuestMemory &memory, std::uint32_t widget) {
    const std::uint32_t text = memory.load32(widget + 0x20u);
    const std::uint32_t length = memory.load32(widget + 0x24u);
    if (length == 0u || length > 64u || !memory.contains(text, length)) return {};
    std::string label;
    for (std::uint32_t index = 0u; index < length; ++index) {
        const std::uint8_t value = memory.load8(text + index);
        if (value == 0u) break;
        label.push_back(static_cast<char>(value));
    }
    return label;
}

// The focused button widget of the list that is up (0 when none), from a fresh
// scan of the UI heap. For one-off checks (a menu command), not per frame.
std::uint32_t focused_front_end_button(const psprecomp::GuestMemory &memory) {
    scan_front_end_buttons(memory);
    front_end_pointer.next_scan_vblank = display_vblank_index + 30u;
    for (const FrontEndRow &row : active_front_end_list(memory))
        if (row.focused) return row.widget;
    return 0u;
}

// Cheap per-frame check of a widget found earlier: still a list button with
// this label and the focused colour.
bool front_end_button_focused(const psprecomp::GuestMemory &memory, std::uint32_t widget, std::string_view label) {
    if (widget == 0u || !memory.contains(widget, 0x100u) || memory.load32(widget) != kUiTextWidgetVtable) return false;
    return guest_float(memory, widget + 0x60u) > 0.99f && front_end_button_text(memory, widget) == label;
}

// Returns true when a click landed on the button column of a list (it then
// belongs to the list). Any other click is left to the caller, which maps it
// to X so dialogs ("OK", "CONTINUE") and prompts work from anywhere.
bool update_front_end_pointer(const psprecomp::GuestMemory &memory, const PspPoint &point, bool moved,
                              bool clicked) {
    constexpr std::uint32_t kUp = 0x0010u, kDown = 0x0040u, kCross = 0x4000u;
    FrontEndPointerState &fe = front_end_pointer;
    // The heap scan only runs while the mouse is in use (at most every half
    // second), so keyboard / pad play never pays for it.
    if ((moved || clicked) && display_vblank_index >= fe.next_scan_vblank) {
        scan_front_end_buttons(memory);
        fe.next_scan_vblank = display_vblank_index + 30u;
    }
    if (!moved && !clicked && fe.target < 0) return false;
    const std::vector<FrontEndRow> rows = active_front_end_list(memory);
    if (rows.empty()) {
        fe.target = -1;
        fe.click_pending = false;
        return false;
    }
    const bool in_column = point.valid && point.x >= kFrontEndColumnLeft && point.x <= kFrontEndColumnRight &&
                           point.y >= rows.front().y - kFrontEndRowHalfHeight &&
                           point.y <= rows.back().y + kFrontEndRowHalfHeight;
    int hovered = -1;
    if (in_column) {
        for (std::size_t index = 0; index < rows.size(); ++index)
            if (std::fabs(point.y - rows[index].y) <= kFrontEndRowHalfHeight) hovered = static_cast<int>(index);
    }
    if ((moved || clicked) && hovered >= 0) {
        fe.target = hovered;
        fe.target_deadline = display_vblank_index + 90u;
    }
    if (clicked) fe.click_pending = hovered >= 0;
    int focused = -1;
    for (std::size_t index = 0; index < rows.size(); ++index)
        if (rows[index].focused) focused = static_cast<int>(index);
    if (fe.target >= 0 && display_vblank_index > fe.target_deadline) {
        fe.target = -1;  // could not reach it (disabled row, list changed)
        fe.click_pending = false;
    }
    if (fe.target >= 0 && focused >= 0 && display_vblank_index >= fe.next_tap_vblank) {
        if (focused != fe.target) {
            tap_game_button(fe.target < focused ? kUp : kDown);
            fe.next_tap_vblank = display_vblank_index + 6u;
        } else {
            if (fe.click_pending) {
                tap_game_button(kCross);
                fe.next_tap_vblank = display_vblank_index + 10u;
            }
            fe.click_pending = false;
            fe.target = -1;
        }
    }
    return clicked && in_column;
}
