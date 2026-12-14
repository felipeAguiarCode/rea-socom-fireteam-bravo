#include "display_window.hpp"
#include "dx12_presenter.hpp"
#include "ge_gpu_backend.hpp"
#include "socom_config.hpp"
#include "socom_controls.hpp"
#include "socom_runtime_log.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <iostream>
#include <string>
#include <vector>

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>
#include <condition_variable>
#include <thread>

namespace socom {
namespace {

constexpr std::uint32_t kPspSelect = 0x000001u;
constexpr std::uint32_t kPspStart = 0x000008u;
constexpr std::uint32_t kPspUp = 0x000010u;
constexpr std::uint32_t kPspRight = 0x000020u;
constexpr std::uint32_t kPspDown = 0x000040u;
constexpr std::uint32_t kPspLeft = 0x000080u;
constexpr std::uint32_t kPspLTrigger = 0x000100u;
constexpr std::uint32_t kPspRTrigger = 0x000200u;
constexpr std::uint32_t kPspTriangle = 0x001000u;
constexpr std::uint32_t kPspCircle = 0x002000u;
constexpr std::uint32_t kPspCross = 0x004000u;
constexpr std::uint32_t kPspSquare = 0x008000u;

constexpr UINT kMessagePresent = WM_APP + 1u;
constexpr UINT kMessageCursorMode = WM_APP + 2u;

struct KeyBinding {
    int virtual_key;
    std::uint32_t psp_button;
};

// Gameplay keys come from the remappable table in socom_controls.cpp, whose
// defaults follow Call of Duty: Modern Warfare wherever SOCOM has the same
// action (WASD, mouse aim, left button fires, right button aims, R reloads,
// F interacts, C / Ctrl stance, wheel and 1-5 switch weapons, Tab map, Esc
// pause) and the game's own CONTROLLER LAYOUT screen for what each PSP button
// does. These menu keys are fixed on top of it so the front end and the host
// panels can always be driven, whatever the player rebinds: the arrow keys
// are the D-pad, Enter confirms (X), Backspace backs out (Circle), Esc is
// START. Closing the window is Alt+F4.
constexpr KeyBinding kMenuKeys[] = {
    {VK_UP, kPspUp},       {VK_DOWN, kPspDown},
    {VK_LEFT, kPspLeft},   {VK_RIGHT, kPspRight},
    {VK_RETURN, kPspCross}, {VK_BACK, kPspCircle},
    {VK_ESCAPE, kPspStart},
};

// Test injection (control channel KEY / WHEEL): codes held down until a time.
struct InjectedKey {
    int code;
    std::chrono::steady_clock::time_point until;
};
std::mutex injected_mutex;
std::vector<InjectedKey> injected_keys;


struct WindowState {
    std::thread thread;
    std::mutex mutex;
    std::condition_variable ready_signal;
    std::vector<std::uint32_t> pixels;  // 0x00RRGGBB, top-down
    std::uint32_t width{};
    std::uint32_t height{};
    std::uint64_t frame_index{};
    std::atomic<HWND> window{nullptr};
    std::atomic<bool> ready{false};
    std::atomic<bool> focused{false};
    std::atomic<bool> borderless{false};
    std::atomic<bool> close_requested{false};
    // MODS > UI / DISPLAY > RESOLUTION in a window: the client is that size
    // (0 = Auto). Kept for leaving borderless fullscreen.
    std::atomic<std::uint32_t> output_width{0u};
    std::atomic<std::uint32_t> output_height{0u};
    // Raw mouse motion accumulated by the window thread and drained by the
    // guest's controller poll. Raw input rather than cursor position: the
    // cursor stops at the screen edge, and a camera that stops turning when
    // the pointer reaches the edge of a 3440-wide monitor is unusable.
    std::atomic<std::int32_t> mouse_dx{0};
    std::atomic<std::int32_t> mouse_dy{0};
    // Same raw counts, drained separately by the direct camera hook
    // (display_window_take_look_delta), which applies them to the player's
    // heading instead of turning them into a stick deflection.
    std::atomic<std::int32_t> look_dx{0};
    std::atomic<std::int32_t> look_dy{0};
    // Raw WM_MOUSEWHEEL delta. High-resolution wheels report fractions of a
    // WHEEL_DELTA notch; dividing each message by 120 rounded every one of
    // them to zero, so the wheel never did anything on those mice.
    // So the running total is kept and every crossing of a whole notch counts.
    std::atomic<std::int32_t> wheel_raw{0};
    // Whole notches, drained separately by the input poll and by key capture.
    std::atomic<std::int32_t> wheel_up_events{0};
    std::atomic<std::int32_t> wheel_down_events{0};
    std::atomic<std::int32_t> capture_wheel_up{0};
    std::atomic<std::int32_t> capture_wheel_down{0};
    // Weapon commands from the bindings, consumed by the profile.
    std::atomic<std::int32_t> weapon_step{0};
    std::atomic<std::int32_t> weapon_slot{0};
    // Menu pointer (display_window_set_menu_mode): cursor shown and free,
    // clicks and wheel queued for the profile instead of acting as bindings.
    std::atomic<bool> menu_mode{false};
    std::atomic<std::int32_t> menu_left_clicks{0};
    std::atomic<std::int32_t> menu_right_clicks{0};
    std::atomic<std::int32_t> menu_wheel{0};
    // Set while a movie is on screen; see display_window_set_aspect_lock.
    // Atomic because the guest thread raises it and the window thread paints.
    std::atomic<bool> aspect_lock{false};
    bool mouse_captured{false};
    std::string status{"booting"};
    DisplayConfiguration configuration{};
    int client_width{480};
    int client_height{272};
    // Back buffer for WM_PAINT. Filling the window black and then stretching
    // into it directly made the whole client flash black every frame, which is
    // very visible once the client is desktop sized.
    HDC back_buffer_dc{nullptr};
    HBITMAP back_buffer_bitmap{nullptr};
    HGDIOBJ back_buffer_previous{nullptr};
    int back_buffer_width{};
    int back_buffer_height{};
};

constexpr UINT_PTR kStatusTimer = 1u;

WindowState &window_state() {
    static WindowState state;
    return state;
}

bool injected_down(int code) {
    const std::lock_guard<std::mutex> guard(injected_mutex);
    const auto now = std::chrono::steady_clock::now();
    std::erase_if(injected_keys, [now](const InjectedKey &key) { return key.until < now; });
    for (const InjectedKey &key : injected_keys)
        if (key.code == code) return true;
    return false;
}

// PSPRECOMP_TEST_INPUT_ONLY: automated runs read only injected keys and never
// the physical keyboard/mouse/pad, so typing elsewhere cannot steer a test.
bool test_input_only() {
    static const bool enabled = std::getenv("PSPRECOMP_TEST_INPUT_ONLY") != nullptr;
    return enabled;
}

bool key_down(int virtual_key) noexcept {
    if (virtual_key <= 0 || virtual_key > 0xFF) return false;
    if (test_input_only()) return injected_down(virtual_key);
    return (GetAsyncKeyState(virtual_key) & 0x8000) != 0 || injected_down(virtual_key);
}

// XInput, loaded at run time. Linking it would make the executable refuse to
// start on a machine without the redistributable, for a feature that is
// optional by definition -- a missing gamepad is not an error.
struct XInputGamepad {
    std::uint16_t buttons;
    std::uint8_t left_trigger;
    std::uint8_t right_trigger;
    std::int16_t lx, ly, rx, ry;
};
struct XInputStatePacket {
    std::uint32_t packet;
    XInputGamepad gamepad;
};
using PfnXInputGetState = std::uint32_t(WINAPI *)(std::uint32_t, XInputStatePacket *);

[[nodiscard]] PfnXInputGetState xinput_get_state() noexcept {
    // Newest first: 1_4 ships with Windows 8 and later, 9_1_0 is the version
    // present on every machine since Vista, and 1_3 covers the old SDK
    // redistributable.
    static PfnXInputGetState resolved = [] () -> PfnXInputGetState {
        for (const wchar_t *name : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"}) {
            if (HMODULE module = LoadLibraryW(name)) {
                if (auto function = reinterpret_cast<PfnXInputGetState>(
                        reinterpret_cast<void *>(GetProcAddress(module, "XInputGetState"))))
                    return function;
            }
        }
        return nullptr;
    }();
    return resolved;
}

// Analog sticks arrive as signed 16-bit and leave as the PSP's 0..255 with 128
// at rest. The dead zone is applied before the rescale so the rest position is
// exactly 128 rather than a value that drifts by a unit or two.
[[nodiscard]] std::uint8_t stick_to_psp(std::int16_t value, bool invert) noexcept {
    constexpr int kDeadZone = 7849;  // XInput's own documented left-stick figure
    int magnitude = std::abs(static_cast<int>(value));
    if (magnitude <= kDeadZone) return 128u;
    magnitude = (magnitude - kDeadZone) * 32767 / (32767 - kDeadZone);
    int signed_value = value < 0 ? -magnitude : magnitude;
    if (invert) signed_value = -signed_value;
    return static_cast<std::uint8_t>(std::clamp(128 + signed_value * 127 / 32767, 0, 255));
}

// Control channel XPAD: a synthetic XInput state for automated runs, fed
// through exactly the path a physical controller takes (deadzone, triggers,
// bindings, menus). Expires after the requested time.
struct InjectedPad {
    std::mutex mutex;
    XInputGamepad gamepad{};
    std::chrono::steady_clock::time_point until{};
} injected_pad;

// First pad's buttons as socom_controls pad codes (triggers folded in as two
// extra bits), or false when no pad is connected.
bool read_pad(XInputStatePacket &packet, int &mask) {
    mask = 0;
    {
        std::lock_guard lock(injected_pad.mutex);
        if (std::chrono::steady_clock::now() < injected_pad.until) {
            packet = XInputStatePacket{};
            packet.gamepad = injected_pad.gamepad;
            mask = packet.gamepad.buttons;
            if (packet.gamepad.left_trigger > 64u) mask |= kPadLeftTrigger;
            if (packet.gamepad.right_trigger > 64u) mask |= kPadRightTrigger;
            return true;
        }
    }
    if (test_input_only()) return false;
    const PfnXInputGetState get_state = xinput_get_state();
    if (get_state == nullptr || get_state(0u, &packet) != 0u) return false;
    mask = packet.gamepad.buttons;
    if (packet.gamepad.left_trigger > 64u) mask |= kPadLeftTrigger;
    if (packet.gamepad.right_trigger > 64u) mask |= kPadRightTrigger;
    return true;
}

// Key capture for the CONTROLS panel: the first key, mouse button, wheel notch
// or pad button that goes down after display_window_begin_capture().
struct CaptureState {
    bool active{};
    std::array<bool, 256> keys_down{};
    int pad_mask{};
} capture_state;

int legacy_configured_scale() {
    const char *text = std::getenv("PSPRECOMP_WINDOW_SCALE");
    if (text == nullptr || *text == '\0') return 0;
    char *end = nullptr;
    const long value = std::strtol(text, &end, 10);
    if (end == text || *end != '\0' || value < 1 || value > 16) return 0;
    return static_cast<int>(value);
}

// Auto: the largest 480:272 (Hor+: wider) client that fills about 85% of the
// work area, so the first start is a comfortable window on any monitor size.
void auto_client_size(int &width, int &height) {
    const int desktop_width = std::max(1, GetSystemMetrics(SM_CXSCREEN));
    const int desktop_height = std::max(1, GetSystemMetrics(SM_CYSCREEN));
    RECT work{0, 0, desktop_width, desktop_height};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const double available_w = 0.85 * static_cast<double>(work.right - work.left);
    const double available_h = 0.85 * static_cast<double>(work.bottom - work.top);
    const double wide = 480.0 * std::max(1.0f, active_widescreen_factor());
    const double scale = std::max(1.0, std::min(available_w / wide, available_h / 272.0));
    width = static_cast<int>(wide * scale) & ~1;
    height = static_cast<int>(272.0 * scale) & ~1;
}

// Shrinks a client size that does not fit the work area (frame included),
// keeping its shape.
void fit_client_to_work_area(int &width, int &height, DWORD style, const RECT &work) {
    RECT bounds{0, 0, width, height};
    AdjustWindowRect(&bounds, style, FALSE);
    const int frame_width = (bounds.right - bounds.left) - width;
    const int frame_height = (bounds.bottom - bounds.top) - height;
    const int available_width = std::max(1, static_cast<int>(work.right - work.left) - frame_width);
    const int available_height = std::max(1, static_cast<int>(work.bottom - work.top) - frame_height);
    const double fit = std::min({1.0, static_cast<double>(available_width) / std::max(1, width),
                                 static_cast<double>(available_height) / std::max(1, height)});
    if (fit < 1.0) {
        width = std::max(1, static_cast<int>(std::floor(width * fit)));
        height = std::max(1, static_cast<int>(std::floor(height * fit)));
    }
}

// The window the [Display] window mode asks for (no output resolution):
// Desktop, Custom WxH, Auto or the PSP's 480x272; the legacy
// PSPRECOMP_WINDOW_SCALE still overrides it.
void configured_window_size(const DisplayConfiguration &configuration, int &width, int &height) {
    if (configuration.resolution_mode == DisplayResolutionMode::Desktop) {
        width = std::max(1, GetSystemMetrics(SM_CXSCREEN));
        height = std::max(1, GetSystemMetrics(SM_CYSCREEN));
    } else if (configuration.resolution_mode == DisplayResolutionMode::Custom) {
        width = static_cast<int>(configuration.custom_width);
        height = static_cast<int>(configuration.custom_height);
    } else if (configuration.resolution_mode == DisplayResolutionMode::Auto) {
        auto_client_size(width, height);
    } else {
        width = 480;
        height = 272;
    }
    const int legacy_scale = legacy_configured_scale();
    if (legacy_scale != 0) {
        width = 480 * legacy_scale;
        height = 272 * legacy_scale;
    }
}

// Windowed: client resized to `width` x `height` (0 = Auto: the configured
// window mode), shrunk to the window's monitor work area if needed, centred.
void resize_windowed_client(HWND window, std::uint32_t requested_width, std::uint32_t requested_height) {
    int width = static_cast<int>(requested_width);
    int height = static_cast<int>(requested_height);
    if (width == 0 || height == 0) configured_window_size(window_state().configuration, width, height);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &monitor)) return;
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE));
    fit_client_to_work_area(width, height, style, monitor.rcWork);
    RECT bounds{0, 0, width, height};
    AdjustWindowRect(&bounds, style, FALSE);
    const int window_w = bounds.right - bounds.left;
    const int window_h = bounds.bottom - bounds.top;
    const RECT &work = monitor.rcWork;
    const int x = static_cast<int>(work.left) + std::max(0, static_cast<int>(work.right - work.left) - window_w) / 2;
    const int y = static_cast<int>(work.top) + std::max(0, static_cast<int>(work.bottom - work.top) - window_h) / 2;
    SetWindowPos(window, nullptr, x, y, window_w, window_h, SWP_NOZORDER | SWP_NOOWNERZORDER);
}

void resolve_client_size(WindowState &state) {
    const int desktop_width = std::max(1, GetSystemMetrics(SM_CXSCREEN));
    const int desktop_height = std::max(1, GetSystemMetrics(SM_CYSCREEN));
    state.output_width.store(state.configuration.output_width, std::memory_order_relaxed);
    state.output_height.store(state.configuration.output_height, std::memory_order_relaxed);

    if (!state.configuration.fullscreen && state.configuration.output_width != 0u &&
        state.configuration.output_height != 0u) {
        // An output resolution in a window: the window is the image.
        state.client_width = static_cast<int>(state.configuration.output_width);
        state.client_height = static_cast<int>(state.configuration.output_height);
    } else if (state.configuration.fullscreen) {
        state.client_width = desktop_width;
        state.client_height = desktop_height;
    } else {
        // Backwards compatibility with the stage scripts that predate
        // SocomFTB.ini: an explicit legacy scale overrides the windowed client.
        configured_window_size(state.configuration, state.client_width, state.client_height);
    }
}

// Alt+Enter / F11: borderless fullscreen on the window's monitor and back. The
// DX12 swapchains follow the client rectangle every frame, so nothing else has
// to be told about the size change.
void toggle_borderless_fullscreen(HWND window) {
    WindowState &state = window_state();
    static WINDOWPLACEMENT previous{sizeof(WINDOWPLACEMENT)};
    static bool have_previous = false;
    static bool initialized = false;
    if (!initialized) {
        state.borderless.store(state.configuration.fullscreen, std::memory_order_relaxed);
        initialized = true;
    }
    const bool borderless = state.borderless.load(std::memory_order_relaxed);
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    if (!borderless) {
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &monitor)) return;
        have_previous = GetWindowPlacement(window, &previous) != FALSE;
        SetWindowLongPtrW(window, GWL_STYLE, (style & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW)) | WS_POPUP);
        SetWindowPos(window, HWND_TOP, monitor.rcMonitor.left, monitor.rcMonitor.top,
                     monitor.rcMonitor.right - monitor.rcMonitor.left,
                     monitor.rcMonitor.bottom - monitor.rcMonitor.top,
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        state.borderless.store(true, std::memory_order_relaxed);
        return;
    }
    SetWindowLongPtrW(window, GWL_STYLE, (style & ~static_cast<LONG_PTR>(WS_POPUP)) | WS_OVERLAPPEDWINDOW);
    const std::uint32_t output_width = state.output_width.load(std::memory_order_relaxed);
    const std::uint32_t output_height = state.output_height.load(std::memory_order_relaxed);
    if (output_width != 0u && output_height != 0u) {
        // An output resolution chosen while in fullscreen: the window takes it.
        SetWindowPos(window, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        resize_windowed_client(window, output_width, output_height);
    } else if (have_previous) {
        SetWindowPlacement(window, &previous);
        SetWindowPos(window, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else {
        // Started fullscreen: fall back to a 3x PSP client at the work-area origin.
        RECT bounds{0, 0, 1440, 816};
        AdjustWindowRect(&bounds, WS_OVERLAPPEDWINDOW, FALSE);
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        SetWindowPos(window, nullptr, work.left, work.top, bounds.right - bounds.left,
                     bounds.bottom - bounds.top, SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    state.borderless.store(false, std::memory_order_relaxed);
}

// Gameplay: the (hidden) cursor is confined to the client area so a fast turn
// cannot carry it onto another monitor and click away the focus. Menus and an
// unfocused window leave it free.
void apply_cursor_confinement(HWND window) {
    WindowState &state = window_state();
    if (state.menu_mode.load(std::memory_order_relaxed) || GetForegroundWindow() != window) {
        ClipCursor(nullptr);
        return;
    }
    RECT client{};
    GetClientRect(window, &client);
    POINT top_left{client.left, client.top};
    POINT bottom_right{client.right, client.bottom};
    ClientToScreen(window, &top_left);
    ClientToScreen(window, &bottom_right);
    const RECT screen{top_left.x, top_left.y, bottom_right.x, bottom_right.y};
    ClipCursor(&screen);
}

// PC OPTIONS > VIDEO asks the window thread for a mode (wparam: 1 fullscreen).
constexpr UINT kSetFullscreenMessage = WM_APP + 7u;
// MODS > UI / DISPLAY > RESOLUTION (wparam width, lparam height; 0 = Auto).
constexpr UINT kSetOutputSizeMessage = WM_APP + 8u;

LRESULT CALLBACK window_procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    WindowState &state = window_state();
    switch (message) {
    case kSetFullscreenMessage:
        if ((wparam != 0u) != state.borderless.load(std::memory_order_relaxed)) toggle_borderless_fullscreen(window);
        return 0;
    case kSetOutputSizeMessage:
        state.output_width.store(static_cast<std::uint32_t>(wparam), std::memory_order_relaxed);
        state.output_height.store(static_cast<std::uint32_t>(lparam), std::memory_order_relaxed);
        // Fullscreen keeps covering the monitor (the image is fitted into it);
        // the window takes the new size when fullscreen is left.
        if (!state.borderless.load(std::memory_order_relaxed))
            resize_windowed_client(window, static_cast<std::uint32_t>(wparam), static_cast<std::uint32_t>(lparam));
        return 0;
    case WM_SYSKEYDOWN:
        if (wparam == VK_RETURN && (lparam & (1 << 29)) != 0) {
            if ((lparam & (1 << 30)) == 0) toggle_borderless_fullscreen(window);  // ignore auto-repeat
            return 0;
        }
        if (wparam == VK_MENU) return 0;  // Alt is the walk key, not the menu bar
        break;
    case WM_SYSKEYUP:
        // Releasing Alt would otherwise enter the window-menu loop and freeze
        // input until the next click. Alt+F4 still arrives as WM_SYSKEYDOWN.
        if (wparam == VK_MENU) return 0;
        break;
    case WM_SYSCHAR:
        if (wparam == VK_RETURN) return 0;  // no "ding" for Alt+Enter
        break;
    case kMessagePresent:
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    case WM_SETFOCUS:
        state.focused.store(true, std::memory_order_relaxed);
        apply_cursor_confinement(window);
        return 0;
    case WM_KILLFOCUS:
        state.focused.store(false, std::memory_order_relaxed);
        ClipCursor(nullptr);
        return 0;
    case WM_SIZE:
    case WM_MOVE:
        if (state.focused.load(std::memory_order_relaxed)) apply_cursor_confinement(window);
        break;
    case kMessageCursorMode: {
        apply_cursor_confinement(window);
        // Entering a menu: start the pointer in the middle of the picture.
        if (wparam != 0u && GetForegroundWindow() == window) {
            RECT client{};
            GetClientRect(window, &client);
            POINT centre{(client.right - client.left) / 2, (client.bottom - client.top) / 2};
            ClientToScreen(window, &centre);
            SetCursorPos(centre.x, centre.y);
        }
        // Make the new cursor shape visible without waiting for a move.
        POINT cursor{};
        GetCursorPos(&cursor);
        SetCursorPos(cursor.x, cursor.y);
        return 0;
    }
    case WM_LBUTTONDOWN:
        if (state.menu_mode.load(std::memory_order_relaxed)) state.menu_left_clicks.fetch_add(1, std::memory_order_relaxed);
        return 0;
    case WM_RBUTTONDOWN:
        if (state.menu_mode.load(std::memory_order_relaxed)) state.menu_right_clicks.fetch_add(1, std::memory_order_relaxed);
        return 0;
    case WM_KEYDOWN:
        // Escape is the pause button (bound to Start). Alt+F4 and the window's
        // close box close; F11 toggles borderless fullscreen like Alt+Enter.
        if (wparam == VK_F11 && (lparam & (1 << 30)) == 0) toggle_borderless_fullscreen(window);
        return 0;
    case WM_INPUT: {
        // Raw mouse deltas. Sized from the message rather than assumed: the
        // header is followed by a union whose size differs between builds.
        UINT size = 0u;
        GetRawInputData(reinterpret_cast<HRAWINPUT>(lparam), RID_INPUT, nullptr,
                        &size, sizeof(RAWINPUTHEADER));
        if (size != 0u && size <= 256u) {
            alignas(8) std::byte buffer[256];
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lparam), RID_INPUT, buffer,
                                &size, sizeof(RAWINPUTHEADER)) == size) {
                const RAWINPUT *raw = reinterpret_cast<const RAWINPUT *>(buffer);
                if (raw->header.dwType == RIM_TYPEMOUSE &&
                    (raw->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) == 0) {
                    state.mouse_dx.fetch_add(raw->data.mouse.lLastX, std::memory_order_relaxed);
                    state.mouse_dy.fetch_add(raw->data.mouse.lLastY, std::memory_order_relaxed);
                    state.look_dx.fetch_add(raw->data.mouse.lLastX, std::memory_order_relaxed);
                    state.look_dy.fetch_add(raw->data.mouse.lLastY, std::memory_order_relaxed);
                }
            }
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        const int delta = GET_WHEEL_DELTA_WPARAM(wparam);
        const std::int32_t before = state.wheel_raw.fetch_add(delta, std::memory_order_relaxed);
        // Notch crossings of the running total, for key capture.
        const std::int32_t after = before + delta;
        const auto notch = [](std::int32_t value) { return value >= 0 ? value / WHEEL_DELTA : -((-value + WHEEL_DELTA - 1) / WHEEL_DELTA); };
        const std::int32_t crossed = notch(after) - notch(before);
        if (crossed != 0 && state.menu_mode.load(std::memory_order_relaxed))
            state.menu_wheel.fetch_add(crossed, std::memory_order_relaxed);
        if (crossed > 0) {
            state.wheel_up_events.fetch_add(crossed, std::memory_order_relaxed);
            state.capture_wheel_up.fetch_add(crossed, std::memory_order_relaxed);
        } else if (crossed < 0) {
            state.wheel_down_events.fetch_add(-crossed, std::memory_order_relaxed);
            state.capture_wheel_down.fetch_add(-crossed, std::memory_order_relaxed);
        }
        return 0;
    }
    case WM_SETCURSOR:
        // Hide the pointer over the client area: the mouse is aiming the
        // camera, not pointing at anything. Answering WM_SETCURSOR rather than
        // calling ShowCursor avoids its counter, which has to be balanced
        // exactly and leaves the cursor invisible everywhere if it is not.
        // The non-client area keeps its arrow so the title bar stays usable.
        if (LOWORD(lparam) == HTCLIENT) {
            SetCursor(state.menu_mode.load(std::memory_order_relaxed) ? LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)) : nullptr);
            return TRUE;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER: {
        if (wparam != kStatusTimer) break;
        // Automated runs ignore the physical keyboard, mouse and pad; say so,
        // so the window is never mistaken for a playable one.
        // The player sees the game's name; the dispatcher status (vblank,
        // dispatch count, PC) is for test sessions and PSPRECOMP_TITLE_STATUS.
        static const bool status_in_title =
            test_input_only() || std::getenv("PSPRECOMP_TITLE_STATUS") != nullptr;
        std::wstring title = test_input_only() ? L"[AUTOMATED TEST - KEYBOARD/MOUSE/PAD DISABLED] SOCOM FTB - "
                                               : L"SOCOM: U.S. Navy SEALs Fireteam Bravo";
        if (status_in_title) {
            if (!test_input_only()) title += L" - ";
            {
                std::lock_guard<std::mutex> guard(state.mutex);
                title.append(state.status.begin(), state.status.end());
            }
            title += L" - ";
            title += std::to_wstring(state.client_width);
            title += L"x";
            title += std::to_wstring(state.client_height);
        }
        wchar_t current[256]{};
        GetWindowTextW(window, current, 256);
        if (title != current) SetWindowTextW(window, title.c_str());
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC window_context = BeginPaint(window, &paint);
        RECT client{};
        GetClientRect(window, &client);
        // Once DirectX 12 owns presentation there is no GDI back buffer to
        // repaint. Begin/EndPaint still validates the update region; DWM keeps
        // the last flip-model swapchain image visible between presents.
        if (dx12_presenter_active()) {
            EndPaint(window, &paint);
            return 0;
        }
        const int client_w = std::max(1L, client.right - client.left);
        const int client_h = std::max(1L, client.bottom - client.top);
        std::lock_guard<std::mutex> guard(state.mutex);
        if (state.back_buffer_dc == nullptr || state.back_buffer_width != client_w ||
            state.back_buffer_height != client_h) {
            if (state.back_buffer_dc != nullptr) {
                SelectObject(state.back_buffer_dc, state.back_buffer_previous);
                DeleteObject(state.back_buffer_bitmap);
                DeleteDC(state.back_buffer_dc);
            }
            state.back_buffer_dc = CreateCompatibleDC(window_context);
            state.back_buffer_bitmap =
                CreateCompatibleBitmap(window_context, client_w, client_h);
            state.back_buffer_previous =
                SelectObject(state.back_buffer_dc, state.back_buffer_bitmap);
            state.back_buffer_width = client_w;
            state.back_buffer_height = client_h;
        }
        HDC context = state.back_buffer_dc != nullptr ? state.back_buffer_dc : window_context;
        if (state.width != 0u && state.height != 0u && !state.pixels.empty()) {
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = static_cast<LONG>(state.width);
            // Negative height selects a top-down DIB, matching our row order.
            info.bmiHeader.biHeight = -static_cast<LONG>(state.height);
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            FillRect(context, &client, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            const PresentationRectangle output = calculate_presentation_rectangle(
                static_cast<std::uint32_t>(std::max(0L, client.right - client.left)),
                static_cast<std::uint32_t>(std::max(0L, client.bottom - client.top)),
                state.width, state.height,
                state.aspect_lock.load(std::memory_order_relaxed)
                    ? DisplayAspectMode::Preserve
                    : state.configuration.aspect_mode,
                state.configuration.integer_scale);
            // HALFTONE is expensive and buys nothing when the blit is 1:1,
            // which is the normal case once the internal target matches the
            // client size.
            const bool scaling = output.width != static_cast<int>(state.width) ||
                                 output.height != static_cast<int>(state.height);
            if (scaling && state.configuration.upscale_filter == DisplayUpscaleFilter::Bilinear) {
                SetStretchBltMode(context, HALFTONE);
                SetBrushOrgEx(context, 0, 0, nullptr);
            } else {
                SetStretchBltMode(context, COLORONCOLOR);
            }
            StretchDIBits(context,
                          output.x, output.y, output.width, output.height,
                          0, 0, static_cast<int>(state.width), static_cast<int>(state.height),
                          state.pixels.data(), &info, DIB_RGB_COLORS, SRCCOPY);
        } else {
            FillRect(context, &client, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            const std::wstring message(state.status.begin(), state.status.end());
            SetBkMode(context, TRANSPARENT);
            SetTextColor(context, RGB(200, 200, 200));
            DrawTextW(context, message.c_str(), -1, &client,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        if (context != window_context)
            BitBlt(window_context, 0, 0, client_w, client_h, context, 0, 0, SRCCOPY);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_CLOSE:
        state.close_requested.store(true, std::memory_order_relaxed);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

void window_thread_main() {
    WindowState &state = window_state();
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = window_procedure;
    window_class.hInstance = instance;
    // The project does not define UNICODE, so IDC_ARROW expands to the ANSI
    // MAKEINTRESOURCE form; select the wide one explicitly.
    window_class.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    window_class.lpszClassName = L"SocomFTBDisplay";
    // Resource 1: the port's own icon (host/resources/socom-ftb.ico).
    window_class.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    window_class.hIconSm = window_class.hIcon;
    RegisterClassExW(&window_class);

    resolve_client_size(state);
    const DWORD style = state.configuration.fullscreen ? WS_POPUP : WS_OVERLAPPEDWINDOW;
    RECT bounds{0, 0, state.client_width, state.client_height};
    int window_x = 0;
    int window_y = 0;
    if (!state.configuration.fullscreen) {
        // Desktop resolution mode asks for a client as large as the monitor, and
        // the frame AdjustWindowRect adds on top of it made the window larger
        // than the screen. Placed at CW_USEDEFAULT it was also offset, so the
        // right and bottom of the client sat outside the monitor: the radar was
        // halved and the money/weapon icons were clipped by the screen edge, not
        // by the renderer. Fit the whole window inside the work area instead and
        // shrink the client by whatever the frame costs.
        // The shape is kept: an output resolution larger than the monitor
        // becomes a smaller window of the same aspect.
        RECT work{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        fit_client_to_work_area(state.client_width, state.client_height, style, work);
        bounds = RECT{0, 0, state.client_width, state.client_height};
        AdjustWindowRect(&bounds, style, FALSE);
        // Centered in the work area (the whole window, frame included).
        const int window_w = bounds.right - bounds.left;
        const int window_h = bounds.bottom - bounds.top;
        window_x = static_cast<int>(work.left) + std::max(0, static_cast<int>(work.right - work.left) - window_w) / 2;
        window_y = static_cast<int>(work.top) + std::max(0, static_cast<int>(work.bottom - work.top) - window_h) / 2;
    }
    const HWND window = CreateWindowExW(
        0, window_class.lpszClassName, L"SOCOM: U.S. Navy SEALs Fireteam Bravo",
        style, window_x, window_y,
        bounds.right - bounds.left, bounds.bottom - bounds.top,
        nullptr, nullptr, instance, nullptr);
    state.window.store(window, std::memory_order_release);
    {
        std::lock_guard<std::mutex> guard(state.mutex);
        state.ready.store(true, std::memory_order_release);
    }
    state.ready_signal.notify_all();
    if (window == nullptr) return;

    // Automated runs (PSPRECOMP_TEST_INPUT_ONLY) open behind whatever the user
    // is doing and never take the focus: their input is the control channel.
    if (test_input_only()) {
        ShowWindow(window, SW_SHOWNOACTIVATE);
        UpdateWindow(window);
    } else {
        ShowWindow(window, SW_SHOW);
        UpdateWindow(window);
        SetForegroundWindow(window);
        state.focused.store(true, std::memory_order_relaxed);
    }
    SetTimer(window, kStatusTimer, 250u, nullptr);

    // Raw mouse input for the camera. Registered on this window rather than
    // with RIDEV_INPUTSINK, so the game stops turning when you tab away.
    const RAWINPUTDEVICE mouse{0x01u, 0x02u, 0u, window};
    RegisterRawInputDevices(&mouse, 1u, sizeof(mouse));

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    state.window.store(nullptr, std::memory_order_release);
}

void ensure_window_started() {
    WindowState &state = window_state();
    static std::once_flag once;
    std::call_once(once, [&state] {
        state.configuration = socom_configuration().display;
        // Detached: the UI thread outlives every emulation stop path, and a
        // function-local static std::thread must never be destroyed joinable.
        state.thread = std::thread(window_thread_main);
        state.thread.detach();
        std::unique_lock<std::mutex> guard(state.mutex);
        state.ready_signal.wait(guard, [&state] { return state.ready.load(std::memory_order_acquire); });
    });
}

} // namespace

bool display_window_enabled() {
    static const bool enabled = [] {
        const char *text = std::getenv("PSPRECOMP_WINDOW");
        if (text != nullptr && *text != '\0') return std::string(text) != "0";
        const SocomConfiguration &configuration = socom_configuration();
        return configuration.initialized && configuration.display.enabled;
    }();
    return enabled;
}

void display_window_start() {
    if (!display_window_enabled()) return;
    ensure_window_started();
    if (socom_configuration().rendering.backend != RenderingBackend::DirectX12) return;

    WindowState &state = window_state();
    HWND window = state.window.load(std::memory_order_acquire);
    if (ge_gpu_backend_active()) {
        // Native GE owns the D3D12 queue/swapchain. Avoid creating a second
        // presenter/device for the same HWND.
        ge_gpu_backend_set_native_window(window);
        return;
    }

    // Native GE may have been intentionally disabled or may have failed its
    // feature probe. In non-strict play mode the stable software GE can still
    // be shown through the standalone D3D12 presenter.
    std::string error;
    if (window == nullptr || !dx12_presenter_initialize(window, error)) {
        runtime_log_error("dx12 initialize", error.empty() ? "window unavailable" : error);
        std::cerr << "[dx12] initialize failed at startup: "
                  << (error.empty() ? "window unavailable" : error) << "\n";
        return;
    }
    const Dx12PresenterStatus dx = dx12_presenter_status();
    std::cout << "DirectX 12 presenter:  " << dx.adapter_name
              << " / " << dx.frames_in_flight << " frames in flight"
              << (dx.tearing_supported ? " / tearing" : "") << "\n";
}

void display_window_set_aspect_lock(bool locked) noexcept {
    if (!display_window_enabled()) return;
    window_state().aspect_lock.store(locked, std::memory_order_relaxed);
}

void display_window_set_status(const char *status) {
    if (!display_window_enabled() || status == nullptr) return;
    WindowState &state = window_state();
    if (!state.ready.load(std::memory_order_acquire)) return;
    std::lock_guard<std::mutex> guard(state.mutex);
    state.status = status;
}

void display_window_present(const psprecomp::GuestMemory &memory,
                            const FramebufferDescription &description) {
    if (!display_window_enabled()) return;
    ensure_window_started();
    if (description.address == 0u || description.width == 0u || description.height == 0u ||
        description.stride == 0u) {
        return;
    }
    WindowState &state = window_state();
    const HWND window = state.window.load(std::memory_order_acquire);
    if (window == nullptr) return;

    if (socom_configuration().rendering.backend == RenderingBackend::DirectX12 &&
        !socom_configuration().rendering.dx12_ge_color) {
        if (!dx12_presenter_active()) {
            std::string error;
            if (!dx12_presenter_initialize(window, error)) {
                runtime_log_error("dx12 initialize", error);
                std::cerr << "[dx12] initialize failed: " << error << "\n";
            }
        }
        if (dx12_presenter_active()) {
            try {
                std::vector<std::byte> rgba = decode_framebuffer_rgba(memory, description);
                std::string error;
                if (!dx12_presenter_present_rgba(
                        rgba, description.width, description.height, state.configuration,
                        state.aspect_lock.load(std::memory_order_relaxed), error)) {
                    runtime_log_error("dx12 present", error);
                    std::cerr << "[dx12] present failed: " << error << "\n";
                    dx12_presenter_shutdown();
                } else {
                    return;
                }
            } catch (const std::exception &error) {
                runtime_log_error("dx12 framebuffer decode", error.what());
                std::cerr << "[dx12] framebuffer decode failed: " << error.what() << "\n";
                return;
            }
        }
    }

    std::vector<std::uint8_t> rgb;
    try {
        rgb = decode_framebuffer_rgb(memory, description);
    } catch (const std::exception &) {
        // A transient framebuffer pointer outside EDRAM must never take the
        // host down; the previous frame simply stays on screen.
        return;
    }

    const std::size_t pixel_count = static_cast<std::size_t>(description.width) * description.height;
    {
        std::lock_guard<std::mutex> guard(state.mutex);
        state.width = description.width;
        state.height = description.height;
        state.pixels.resize(pixel_count);
        for (std::size_t index = 0; index < pixel_count; ++index) {
            const std::uint32_t red = rgb[index * 3u + 0u];
            const std::uint32_t green = rgb[index * 3u + 1u];
            const std::uint32_t blue = rgb[index * 3u + 2u];
            state.pixels[index] = (red << 16u) | (green << 8u) | blue;
        }
        ++state.frame_index;
    }
    PostMessageW(window, kMessagePresent, 0, 0);
}

void display_window_present_rgba(std::span<const std::byte> rgba,
                                 std::uint32_t width,
                                 std::uint32_t height) {
    if (!display_window_enabled() || width == 0u || height == 0u) return;
    const std::size_t pixel_count = static_cast<std::size_t>(width) * height;
    if (rgba.size() < pixel_count * 4u) return;
    ensure_window_started();
    WindowState &state = window_state();
    const HWND window = state.window.load(std::memory_order_acquire);
    if (window == nullptr) return;
    if (socom_configuration().rendering.backend == RenderingBackend::DirectX12 &&
        !socom_configuration().rendering.dx12_ge_color) {
        if (!dx12_presenter_active()) {
            std::string error;
            if (!dx12_presenter_initialize(window, error)) {
                runtime_log_error("dx12 initialize", error);
                std::cerr << "[dx12] initialize failed: " << error << "\n";
            }
        }
        if (dx12_presenter_active()) {
            std::string error;
            if (!dx12_presenter_present_rgba(
                    rgba, width, height, state.configuration,
                    state.aspect_lock.load(std::memory_order_relaxed), error)) {
                runtime_log_error("dx12 present", error);
                std::cerr << "[dx12] present failed: " << error << "\n";
                dx12_presenter_shutdown();
            } else {
                return;
            }
        }
    }
    {
        std::lock_guard<std::mutex> guard(state.mutex);
        state.width = width;
        state.height = height;
        state.pixels.resize(pixel_count);
        // One 32-bit load and a red/blue swap per pixel. The byte-at-a-time
        // version cost several milliseconds per frame once the internal target
        // reached desktop resolution (a 3440x1440 frame is 4.95M pixels).
        for (std::size_t index = 0u; index < pixel_count; ++index) {
            std::uint32_t source = 0u;
            std::memcpy(&source, rgba.data() + index * 4u, sizeof(source));
            state.pixels[index] = (source & 0x0000FF00u) |
                                  ((source & 0x000000FFu) << 16u) |
                                  ((source >> 16u) & 0x000000FFu);
        }
        ++state.frame_index;
    }
    PostMessageW(window, kMessagePresent, 0, 0);
}

DisplayWindowSurface display_window_surface() {
    if (!display_window_enabled()) return {};
    ensure_window_started();
    WindowState &state = window_state();
    HWND window = state.window.load(std::memory_order_acquire);
    if (window == nullptr) return {};
    RECT client{};
    GetClientRect(window, &client);
    return {window, GetModuleHandleW(nullptr),
            static_cast<std::uint32_t>(std::max(0L, client.right - client.left)),
            static_cast<std::uint32_t>(std::max(0L, client.bottom - client.top))};
}

std::uint32_t display_window_buttons() {
    // Shares one reading with the analog path: the mouse buttons, the wheel
    // and the pad all live in that one reading.
    return display_window_input().buttons;
}

void display_window_analog(std::uint8_t &x, std::uint8_t &y) {
    const HostInputState input = display_window_input();
    x = input.analog_x;
    y = input.analog_y;
}

HostInputState display_window_input() {
    // The buttons and the analog stick are fetched by separate callers within
    // one controller poll, and the mouse deltas can only be drained once -- so
    // the reading is cached for a few milliseconds and both callers get the
    // same one. Shorter than a frame, so nothing here is ever perceptibly old.
    static std::mutex cache_mutex;
    static HostInputState cached{};
    static std::chrono::steady_clock::time_point cached_at{};
    const std::lock_guard<std::mutex> guard(cache_mutex);
    const auto now = std::chrono::steady_clock::now();
    if (cached_at.time_since_epoch().count() != 0 &&
        now - cached_at < std::chrono::milliseconds(4))
        return cached;
    cached_at = now;
    cached = HostInputState{};

    HostInputState input{};
    const auto publish = [&]() -> HostInputState & { cached = input; return cached; };
    if (!display_window_enabled()) return publish();
    WindowState &state = window_state();
    if (!state.ready.load(std::memory_order_acquire)) return publish();

    // The mouse keeps accumulating while the window is not focused, so the
    // deltas are drained either way. Leaving them to pile up made the camera
    // whip round on the frame focus came back.
    const std::int32_t mouse_dx = state.mouse_dx.exchange(0, std::memory_order_relaxed);
    const std::int32_t mouse_dy = state.mouse_dy.exchange(0, std::memory_order_relaxed);
    const std::int32_t wheel_up = state.wheel_up_events.exchange(0, std::memory_order_relaxed);
    const std::int32_t wheel_down = state.wheel_down_events.exchange(0, std::memory_order_relaxed);
    if (!state.focused.load(std::memory_order_relaxed)) return publish();

    const ControlBindings bindings = control_bindings();
    XInputStatePacket pad{};
    int pad_mask = 0;
    const bool have_pad = read_pad(pad, pad_mask);

    // A wheel notch is instantaneous, and a press that goes down and up inside
    // one poll is an edge the game never sees: a PSP button bound to the wheel
    // is held across a few polls. Weapon commands count the notches instead.
    static int wheel_up_hold = 0;
    static int wheel_down_hold = 0;
    if (wheel_up > 0) wheel_up_hold = 4;
    if (wheel_down > 0) wheel_down_hold = 4;
    const bool wheel_up_held = wheel_up_hold > 0;
    const bool wheel_down_held = wheel_down_hold > 0;
    if (wheel_up_hold > 0) --wheel_up_hold;
    if (wheel_down_hold > 0) --wheel_down_hold;
    // In menu mode the mouse points and clicks; its buttons and wheel are not
    // game bindings there (a click must not also fire / confirm).
    const bool menu_mode = state.menu_mode.load(std::memory_order_relaxed);
    const auto is_mouse_code = [](int code) {
        return code == kKeyWheelUp || code == kKeyWheelDown || code == VK_LBUTTON || code == VK_RBUTTON ||
               code == VK_MBUTTON || code == VK_XBUTTON1 || code == VK_XBUTTON2;
    };
    const auto code_down = [&](int code) {
        if (menu_mode && is_mouse_code(code)) return false;
        if (code == kKeyWheelUp) return wheel_up_held;
        if (code == kKeyWheelDown) return wheel_down_held;
        return key_down(code);
    };
    const auto binding_of = [&](InputAction action) -> const ActionBinding & {
        return bindings.actions[static_cast<std::size_t>(action)];
    };
    const auto pad_bound_down = [&](const ActionBinding &binding) {
        return (binding.pads[0] != kPadNone && (pad_mask & binding.pads[0]) != 0) ||
               (binding.pads[1] != kPadNone && (pad_mask & binding.pads[1]) != 0);
    };
    const auto action_down = [&](InputAction action) {
        const ActionBinding &binding = binding_of(action);
        return code_down(binding.keys[0]) || code_down(binding.keys[1]) || pad_bound_down(binding);
    };

    for (int index = 0; index < kInputActionCount; ++index) {
        const auto action = static_cast<InputAction>(index);
        const std::uint32_t psp = input_action_info(action).psp_buttons;
        if (psp != 0u && action_down(action)) input.buttons |= psp;
    }
    for (const KeyBinding &binding : kMenuKeys)
        if (key_down(binding.virtual_key)) input.buttons |= binding.psp_button;
    // In menus (front end, pause) the pad also drives the game's own menus with
    // a fixed layout -- A confirms, B backs out, D-pad / left stick move, Start
    // -- whatever the gameplay bindings say.
    if (menu_mode) input.buttons |= display_window_menu_buttons() & 0x00FFFFFFu;

    // Weapon commands: one request per press (key or pad edge) or wheel notch.
    static std::array<bool, kInputActionCount> was_down{};
    const auto presses = [&](InputAction action) {
        const ActionBinding &binding = binding_of(action);
        int count = 0;
        bool down = pad_bound_down(binding);
        for (const int code : binding.keys) {
            if (menu_mode && is_mouse_code(code)) continue;
            if (code == kKeyWheelUp) count += wheel_up;
            else if (code == kKeyWheelDown) count += wheel_down;
            else if (code != kKeyNone && key_down(code)) down = true;
        }
        bool &previous = was_down[static_cast<std::size_t>(action)];
        if (down && !previous) ++count;
        previous = down;
        return count;
    };
    const int step = presses(InputAction::NextWeapon) - presses(InputAction::PreviousWeapon);
    if (step != 0) state.weapon_step.fetch_add(step, std::memory_order_relaxed);
    constexpr InputAction kSlots[] = {InputAction::Weapon1, InputAction::Weapon2, InputAction::Weapon3,
                                      InputAction::Weapon4, InputAction::Weapon5};
    for (int slot = 0; slot < 5; ++slot)
        if (presses(kSlots[slot]) > 0) state.weapon_slot.store(slot + 1, std::memory_order_relaxed);
    if (presses(InputAction::Camera) > 0) state.weapon_slot.store(kWeaponSlotDigitalCamera, std::memory_order_relaxed);

    input.aim_down_sights = action_down(InputAction::AimDownSights);

    int move_x = 0;
    int move_y = 0;
    if (action_down(InputAction::MoveLeft)) move_x -= 1;
    if (action_down(InputAction::MoveRight)) move_x += 1;
    if (action_down(InputAction::MoveForward)) move_y -= 1;
    if (action_down(InputAction::MoveBack)) move_y += 1;
    // Full deflection already runs (Shift, CoD's sprint key, has nothing left
    // to add); the walk key walks at half deflection.
    const int reach = action_down(InputAction::Walk) ? 60 : 127;
    const bool strafing = move_x != 0;
    // SOCOM reads L as "hold: strafe, tap: cycle targets". A quick A/D press
    // is a short L press, which the game would take as a tap and switch
    // targets. Keep L down a little after the strafe ends (stick centred, so
    // nothing moves) so a strafe is always a hold, whatever the game's tap
    // threshold is. The cycle-targets binding still sends a clean tap.
    static std::chrono::steady_clock::time_point strafe_l_until{};
    const auto poll_time = std::chrono::steady_clock::now();
    if (strafing) strafe_l_until = poll_time + std::chrono::milliseconds(400);
    if (strafing || poll_time < strafe_l_until) input.buttons |= kPspLTrigger;
    input.analog_x = static_cast<std::uint8_t>(std::clamp(128 + move_x * reach, 0, 255));
    input.analog_y = static_cast<std::uint8_t>(std::clamp(128 + move_y * reach, 0, 255));

    // Mouse X is turned into the heading directly (display_window_take_look_
    // delta and the profile's direct-look hook). This stick-style reading is
    // kept for diagnostics only.
    const ControlsConfiguration &controls = socom_configuration().controls;
    const double sensitivity = static_cast<double>(controls.mouse_sensitivity);
    const auto turn_response = [sensitivity](std::int32_t delta) {
        if (delta == 0) return 0;
        const double scaled = std::abs(delta) * (sensitivity / 12.0);
        const double magnitude = 30.0 + 97.0 * scaled / (scaled + 12.0);
        return static_cast<int>(std::lround(delta < 0 ? -magnitude : magnitude));
    };
    input.camera_x = turn_response(mouse_dx);
    input.camera_y = turn_response(-mouse_dy);
    if (controls.invert_camera_y) input.camera_y = -input.camera_y;

    if (have_pad) {
        // Left stick: Y moves; X strafes (L + stick X), the twin-stick
        // convention. Right stick X turns. The PSP has one X axis, so a turn
        // wins over a strafe while both are deflected. Buttons and triggers
        // come from the bindings above.
        const std::uint8_t pad_x = stick_to_psp(pad.gamepad.lx, false);
        // PSP Y grows downwards, the stick's grows upwards.
        const std::uint8_t pad_y = stick_to_psp(pad.gamepad.ly, true);
        const std::uint8_t turn_x = stick_to_psp(pad.gamepad.rx, false);
        if (pad_y != 128u) input.analog_y = pad_y;
        if (turn_x != 128u) {
            input.analog_x = turn_x;
        } else if (pad_x != 128u) {
            input.analog_x = pad_x;
            input.buttons |= kPspLTrigger;
            strafe_l_until = poll_time + std::chrono::milliseconds(400);
        }
        int camera_y = stick_to_psp(pad.gamepad.ry, false) - 128;
        if (controls.invert_camera_y) camera_y = -camera_y;
        if (camera_y != 0) input.camera_y = std::clamp(camera_y, -127, 127);
        input.pad_look_y = std::clamp(camera_y, -127, 127);
    }
    return publish();
}

void display_window_take_look_delta(std::int32_t &dx, std::int32_t &dy) {
    dx = dy = 0;
    if (!display_window_enabled()) return;
    WindowState &state = window_state();
    // Always drained, so motion made while unfocused cannot whip the camera
    // round when focus returns.
    const std::int32_t x = state.look_dx.exchange(0, std::memory_order_relaxed);
    const std::int32_t y = state.look_dy.exchange(0, std::memory_order_relaxed);
    if (!state.focused.load(std::memory_order_relaxed)) return;
    dx = x;
    dy = y;
}

void display_window_inject_look_delta(std::int32_t dx, std::int32_t dy) {
    WindowState &state = window_state();
    state.look_dx.fetch_add(dx, std::memory_order_relaxed);
    state.look_dy.fetch_add(dy, std::memory_order_relaxed);
    // Automated runs have no real focus (locked session); treat injected
    // motion as focused input.
    state.focused.store(true, std::memory_order_relaxed);
}

void display_window_inject_key(int code, int milliseconds) {
    WindowState &state = window_state();
    state.focused.store(true, std::memory_order_relaxed);
    if (code == kKeyWheelUp || code == kKeyWheelDown) {
        auto &events = code == kKeyWheelUp ? state.wheel_up_events : state.wheel_down_events;
        auto &capture = code == kKeyWheelUp ? state.capture_wheel_up : state.capture_wheel_down;
        events.fetch_add(1, std::memory_order_relaxed);
        capture.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const std::lock_guard<std::mutex> guard(injected_mutex);
    injected_keys.push_back({code, std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds)});
}

std::uint32_t display_window_menu_buttons() {
    if (!display_window_enabled()) return 0u;
    WindowState &state = window_state();
    if (!state.ready.load(std::memory_order_acquire) || !state.focused.load(std::memory_order_relaxed)) return 0u;
    std::uint32_t buttons = 0u;
    for (const KeyBinding &binding : kMenuKeys)
        if (key_down(binding.virtual_key)) buttons |= binding.psp_button;
    if (key_down(VK_DELETE)) buttons |= kHostMenuClear;
    XInputStatePacket pad{};
    int mask = 0;
    if (read_pad(pad, mask)) {
        // Fixed pad layout for the host panels, by face-button position.
        if (mask & kPadA) buttons |= kPspCross;
        if (mask & kPadB) buttons |= kPspCircle;
        if (mask & kPadX) buttons |= kPspSquare;
        if (mask & kPadY) buttons |= kPspTriangle;
        if (mask & kPadDpadUp) buttons |= kPspUp;
        if (mask & kPadDpadDown) buttons |= kPspDown;
        if (mask & kPadDpadLeft) buttons |= kPspLeft;
        if (mask & kPadDpadRight) buttons |= kPspRight;
        if (mask & kPadStart) buttons |= kPspStart;
        if (mask & kPadBack) buttons |= kPspSelect;
        const std::uint8_t stick_y = stick_to_psp(pad.gamepad.ly, true);
        if (stick_y < 64u) buttons |= kPspUp;
        if (stick_y > 192u) buttons |= kPspDown;
        // Stick X adjusts values (MODS sliders, toggles) like the D-pad.
        const std::uint8_t stick_x = stick_to_psp(pad.gamepad.lx, false);
        if (stick_x < 64u) buttons |= kPspLeft;
        if (stick_x > 192u) buttons |= kPspRight;
    }
    return buttons;
}

void display_window_take_weapon_request(int &step, int &slot) {
    WindowState &state = window_state();
    step = state.weapon_step.exchange(0, std::memory_order_relaxed);
    slot = state.weapon_slot.exchange(0, std::memory_order_relaxed);
}

void display_window_take_performance_hotkeys(bool &cycle_overlay, bool &toggle_benchmark) {
    cycle_overlay = toggle_benchmark = false;
    static bool was_down = false;
    const WindowState &state = window_state();
    const bool active = test_input_only() || state.focused.load(std::memory_order_relaxed);
    const bool down = active && key_down(VK_F9);
    if (down && !was_down) {
        const bool shift = key_down(VK_SHIFT) || key_down(VK_LSHIFT) || key_down(VK_RSHIFT);
        (shift ? toggle_benchmark : cycle_overlay) = true;
    }
    was_down = down;
}

void display_window_set_menu_mode(bool enabled) {
    WindowState &state = window_state();
    if (state.menu_mode.exchange(enabled, std::memory_order_relaxed) == enabled) return;
    state.menu_left_clicks.store(0, std::memory_order_relaxed);
    state.menu_right_clicks.store(0, std::memory_order_relaxed);
    state.menu_wheel.store(0, std::memory_order_relaxed);
    if (HWND window = state.window.load(std::memory_order_acquire))
        PostMessageW(window, kMessageCursorMode, enabled ? 1u : 0u, 0);
}

MousePointer display_window_pointer() {
    MousePointer pointer{};
    WindowState &state = window_state();
    HWND window = state.window.load(std::memory_order_acquire);
    if (window == nullptr || !state.focused.load(std::memory_order_relaxed)) return pointer;
    RECT client{};
    GetClientRect(window, &client);
    POINT cursor{};
    if (!GetCursorPos(&cursor) || !ScreenToClient(window, &cursor)) return pointer;
    pointer.width = client.right - client.left;
    pointer.height = client.bottom - client.top;
    pointer.x = cursor.x;
    pointer.y = cursor.y;
    pointer.inside = cursor.x >= 0 && cursor.y >= 0 && cursor.x < pointer.width && cursor.y < pointer.height;
    return pointer;
}

void display_window_inject_click(bool right) {
    WindowState &state = window_state();
    state.focused.store(true, std::memory_order_relaxed);
    (right ? state.menu_right_clicks : state.menu_left_clicks).fetch_add(1, std::memory_order_relaxed);
}

void display_window_take_menu_clicks(int &left, int &right, int &wheel) {
    WindowState &state = window_state();
    left = state.menu_left_clicks.exchange(0, std::memory_order_relaxed);
    right = state.menu_right_clicks.exchange(0, std::memory_order_relaxed);
    wheel = state.menu_wheel.exchange(0, std::memory_order_relaxed);
}

void display_window_begin_capture() {
    WindowState &state = window_state();
    capture_state.active = true;
    for (int code = 1; code < 256; ++code) capture_state.keys_down[static_cast<std::size_t>(code)] = key_down(code);
    XInputStatePacket pad{};
    read_pad(pad, capture_state.pad_mask);
    state.capture_wheel_up.store(0, std::memory_order_relaxed);
    state.capture_wheel_down.store(0, std::memory_order_relaxed);
}

void display_window_cancel_capture() { capture_state.active = false; }

bool display_window_poll_capture(int &key, int &pad_code) {
    key = kKeyNone;
    pad_code = kPadNone;
    if (!capture_state.active) return false;
    WindowState &state = window_state();
    if (!state.focused.load(std::memory_order_relaxed)) return false;
    if (state.capture_wheel_up.exchange(0, std::memory_order_relaxed) > 0) key = kKeyWheelUp;
    else if (state.capture_wheel_down.exchange(0, std::memory_order_relaxed) > 0) key = kKeyWheelDown;
    for (int code = 1; code < 256 && key == kKeyNone; ++code) {
        // The generic Shift/Ctrl/Alt codes shadow their left/right ones.
        if (code == VK_SHIFT || code == VK_CONTROL || code == VK_MENU) continue;
        const bool down = key_down(code);
        bool &previous = capture_state.keys_down[static_cast<std::size_t>(code)];
        if (down && !previous) key = code;
        previous = down;
    }
    if (key == kKeyNone) {
        XInputStatePacket pad{};
        int mask = 0;
        read_pad(pad, mask);
        const int pressed = mask & ~capture_state.pad_mask;
        capture_state.pad_mask = mask;
        if (pressed != 0) pad_code = pressed & -pressed;
    }
    if (key == kKeyNone && pad_code == kPadNone) return false;
    capture_state.active = false;
    return true;
}

void display_window_set_fullscreen(bool fullscreen) {
    if (!display_window_enabled()) return;
    const HWND window = window_state().window.load(std::memory_order_acquire);
    if (window != nullptr) PostMessageW(window, kSetFullscreenMessage, fullscreen ? 1u : 0u, 0);
}

void display_window_set_output_size(std::uint32_t width, std::uint32_t height) {
    if (!display_window_enabled()) return;
    const HWND window = window_state().window.load(std::memory_order_acquire);
    if (window != nullptr)
        PostMessageW(window, kSetOutputSizeMessage, static_cast<WPARAM>(width), static_cast<LPARAM>(height));
}

bool display_window_fullscreen() {
    if (!display_window_enabled()) return false;
    WindowState &state = window_state();
    // Before the first toggle the configured start mode is the truth.
    const HWND window = state.window.load(std::memory_order_acquire);
    if (window == nullptr) return state.configuration.fullscreen;
    return (GetWindowLongPtrW(window, GWL_STYLE) & WS_POPUP) != 0;
}

void display_window_inject_pad(std::uint16_t buttons, std::uint8_t left_trigger, std::uint8_t right_trigger,
                               std::int16_t lx, std::int16_t ly, std::int16_t rx, std::int16_t ry, int milliseconds) {
    {
        std::lock_guard lock(injected_pad.mutex);
        injected_pad.gamepad = XInputGamepad{buttons, left_trigger, right_trigger, lx, ly, rx, ry};
        injected_pad.until = std::chrono::steady_clock::now() + std::chrono::milliseconds(std::max(1, milliseconds));
    }
    // Like the injected keys: the input counts as focused input.
    window_state().focused.store(true, std::memory_order_relaxed);
}

bool display_window_in_foreground() {
    // Automated runs never count as backgrounded: their window opens behind
    // whatever the user is doing and is driven by the control channel.
    if (!display_window_enabled() || test_input_only() || std::getenv("PSPRECOMP_CONTROL_FILE") != nullptr)
        return true;
    const HWND window = window_state().window.load(std::memory_order_acquire);
    return window == nullptr || GetForegroundWindow() == window;
}

bool display_window_close_requested() {
    if (!display_window_enabled()) return false;
    return window_state().close_requested.load(std::memory_order_relaxed);
}

// Keeps the last rendered frame on screen after the guest stops so the run can
// be inspected.  PSPRECOMP_WINDOW_HOLD=0 closes immediately instead.
void display_window_shutdown() {
    if (!display_window_enabled()) {
        dx12_presenter_shutdown();
        return;
    }
    WindowState &state = window_state();
    const HWND window = state.window.load(std::memory_order_acquire);
    if (window == nullptr) return;
    const char *hold = std::getenv("PSPRECOMP_WINDOW_HOLD");
    if (hold != nullptr && std::string(hold) == "0") {
        dx12_presenter_shutdown();
        PostMessageW(window, WM_CLOSE, 0, 0);
        return;
    }
    SetWindowTextW(window, L"SOCOM: U.S. Navy SEALs Fireteam Bravo - stopped (close this window)");
    while (!state.close_requested.load(std::memory_order_relaxed) &&
           state.window.load(std::memory_order_acquire) != nullptr) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    dx12_presenter_shutdown();
}

} // namespace socom

#else

namespace socom {

bool display_window_enabled() { return false; }
bool display_window_in_foreground() { return true; }
void display_window_inject_pad(std::uint16_t, std::uint8_t, std::uint8_t, std::int16_t, std::int16_t, std::int16_t,
                               std::int16_t, int) {}
void display_window_set_fullscreen(bool) {}
void display_window_set_output_size(std::uint32_t, std::uint32_t) {}
bool display_window_fullscreen() { return false; }
void display_window_start() {}
void display_window_set_status(const char *) {}
void display_window_set_aspect_lock(bool) noexcept {}
void display_window_present(const psprecomp::GuestMemory &, const FramebufferDescription &) {}
void display_window_present_rgba(std::span<const std::byte>, std::uint32_t, std::uint32_t) {}
DisplayWindowSurface display_window_surface() { return {}; }
std::uint32_t display_window_buttons() { return 0u; }
void display_window_analog(std::uint8_t &x, std::uint8_t &y) { x = 128u; y = 128u; }
HostInputState display_window_input() { return {}; }
void display_window_take_look_delta(std::int32_t &dx, std::int32_t &dy) { dx = dy = 0; }
void display_window_inject_look_delta(std::int32_t, std::int32_t) {}
void display_window_inject_key(int, int) {}
std::uint32_t display_window_menu_buttons() { return 0u; }
void display_window_take_weapon_request(int &step, int &slot) { step = slot = 0; }
void display_window_take_performance_hotkeys(bool &cycle_overlay, bool &toggle_benchmark) {
    cycle_overlay = toggle_benchmark = false;
}
void display_window_begin_capture() {}
void display_window_set_menu_mode(bool) {}
MousePointer display_window_pointer() { return {}; }
void display_window_take_menu_clicks(int &left, int &right, int &wheel) { left = right = wheel = 0; }
void display_window_inject_click(bool) {}
void display_window_cancel_capture() {}
bool display_window_poll_capture(int &key, int &pad) { key = pad = 0; return false; }
bool display_window_close_requested() { return false; }
void display_window_shutdown() {}

} // namespace socom

#endif
