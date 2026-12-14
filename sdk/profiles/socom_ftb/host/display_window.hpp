#pragma once

#include "framebuffer_capture.hpp"
#include "psprecomp/guest_memory.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace socom {

// Optional native presentation window.  The emulation thread only decodes the
// PSP display framebuffer and hands the pixels over; a dedicated UI thread owns
// the HWND so the window keeps repainting and stays draggable even while the
// guest is inside a long synchronous loading phase.
//
// Enabled with PSPRECOMP_WINDOW=1.  PSPRECOMP_WINDOW_SCALE selects the integer
// scale factor (default 2).  Without the variable the host behaves exactly as
// before and stays completely headless.
[[nodiscard]] bool display_window_enabled();

// Opens the window before the guest produces its first framebuffer so the boot
// is visible from the start.  No-op when the window is disabled.
void display_window_start();

// Replaces the status text shown in the title bar and over an empty frame.
void display_window_set_status(const char *status);

// Publishes one PSP display frame.  Safe to call when the window is disabled.
void display_window_present(const psprecomp::GuestMemory &memory,
                            const FramebufferDescription &description);

// Publishes a tightly packed RGBA8 host frame. Used by the experimental true
// internal-resolution Vulkan preview; unlike StretchDIBits this frame was
// rasterized at the supplied dimensions.
void display_window_present_rgba(std::span<const std::byte> rgba,
                                 std::uint32_t width,
                                 std::uint32_t height);

// Pins the next frames to the source aspect, black-barred, whatever
// Display.AspectRatio says.
//
// For full-motion video. The widescreen fix widens the world by widening the
// frustum, which is right for a scene the game renders and wrong for a picture
// that already exists: a 480x272 movie frame has no more image at the sides to
// reveal, so filling a 21:9 panel with it can only stretch it. Pillarboxing
// shows it at the shape it was authored in.
void display_window_set_aspect_lock(bool locked) noexcept;

// Live PSP button mask sampled from the host keyboard, or 0 when the window is
// disabled or unfocused.  This is ORed with the deterministic vblank pulses so
// scripted validation runs keep behaving identically.
[[nodiscard]] std::uint32_t display_window_buttons();

// Analog stick sample derived from the host keyboard (128,128 when centered).
void display_window_analog(std::uint8_t &x, std::uint8_t &y);

// One poll of the host's keyboard, mouse and pad, already reduced to what the
// PSP pad can express -- plus the one thing it cannot.
//
// The PSP has a single stick, so the game has no register to read a camera
// from. camera_x/camera_y carry the mouse motion and the pad's right stick for
// the guest-side hook that gives the camera a second axis; nothing in the
// stock sceCtrl path looks at them.
struct HostInputState {
    std::uint32_t buttons{};
    std::uint8_t analog_x{128u};
    std::uint8_t analog_y{128u};
    // -127..127, zero at rest.
    int camera_x{};
    int camera_y{};
    // Throttle and brake, kept apart from the button mask on purpose. They
    // reach the guest through the vehicle's own accessors rather than through
    // Cross and Square, so that W and S drive a car without sprinting and
    // jumping on foot. See socom_vehicle_input.hpp.
    bool accelerate{};
    bool brake{};
    // The AIM (hold) binding is down; the profile steps the view into the
    // scope while it is held (socom_aim_down_sights.inc).
    bool aim_down_sights{};
    // Right stick Y of the Xbox pad alone (-127..127, up positive, invert
    // applied), for the manual pitch used when Aim Assist is off.
    int pad_look_y{};
};
[[nodiscard]] HostInputState display_window_input();

// Raw mouse counts since the previous call (zero while unfocused), for the
// direct PC-shooter camera: the profile applies them to the player's heading
// as an angle rather than as a stick deflection.
void display_window_take_look_delta(std::int32_t &dx, std::int32_t &dy);
// Test hook for automated runs (control channel MOUSE command).
void display_window_inject_look_delta(std::int32_t dx, std::int32_t dy);
// Test hook (control channel KEY / WHEEL): holds a virtual key (or sends one
// wheel notch, socom_controls kKeyWheelUp/Down) as if typed in the window.
void display_window_inject_key(int code, int milliseconds);

// PSP-style buttons from the fixed menu keys (arrows, Enter, Backspace, Esc)
// and the pad by face-button position, for host-drawn panels. Independent of
// the player's bindings so a panel can always be driven. Delete adds
// kHostMenuClear, a bit outside the PSP pad mask.
constexpr std::uint32_t kHostMenuClear = 0x01000000u;
[[nodiscard]] std::uint32_t display_window_menu_buttons();

// Weapon commands from the bindings since the previous call: step is next
// minus previous presses (wheel notches included), slot is 1..5 for the last
// slot key pressed, 0 for none.
void display_window_take_weapon_request(int &step, int &slot);

// F9 (cycle the performance overlay) and Shift+F9 (start / stop a benchmark)
// pressed since the last call: edge-detected from the keyboard state, so the
// test channel's KEY F9 works too; only while the window has the focus.
void display_window_take_performance_hotkeys(bool &cycle_overlay, bool &toggle_benchmark);

// Menu pointer. While menu mode is on the OS cursor is shown and free, the
// mouse buttons and wheel stop acting as game bindings, and clicks / wheel
// notches are queued for the profile, which hit-tests them against the menu
// on screen. Off (gameplay), the cursor is hidden and confined to the window.
void display_window_set_menu_mode(bool enabled);
struct MousePointer {
    bool inside{};          // over the client area of a focused window
    int x{}, y{};           // client pixels
    int width{}, height{};  // client size
};
[[nodiscard]] MousePointer display_window_pointer();
// Clicks and wheel notches since the previous call, menu mode only.
void display_window_take_menu_clicks(int &left, int &right, int &wheel);
// Test hook (control channel CLICK): one menu click, as if the window got it.
void display_window_inject_click(bool right);

// Key capture for remapping: after begin, poll returns true once with the
// first key / mouse button / wheel notch (key) or pad button (pad) pressed.
void display_window_begin_capture();
void display_window_cancel_capture();
[[nodiscard]] bool display_window_poll_capture(int &key, int &pad);

// True once the user closed the window or pressed Escape.
[[nodiscard]] bool display_window_close_requested();

// The game window is the active one (always true for automated runs).
[[nodiscard]] bool display_window_in_foreground();

// Control channel XPAD: an Xbox controller state (XInput layout) held for
// `milliseconds`, read exactly like a physical first controller.
void display_window_inject_pad(std::uint16_t buttons, std::uint8_t left_trigger, std::uint8_t right_trigger,
                               std::int16_t lx, std::int16_t ly, std::int16_t rx, std::int16_t ry, int milliseconds);

// Borderless fullscreen on the window's monitor, or back to a window (the
// same switch as Alt+Enter / F11).
void display_window_set_fullscreen(bool fullscreen);
[[nodiscard]] bool display_window_fullscreen();

// MODS > UI / DISPLAY > RESOLUTION: in a window the client becomes
// `width` x `height` (shrunk to the monitor keeping its shape); 0 x 0 is Auto.
// Borderless fullscreen keeps the monitor size and applies it when left.
void display_window_set_output_size(std::uint32_t width, std::uint32_t height);

void display_window_shutdown();

// Native window handle (HWND on Windows, nullptr elsewhere or before the window
// exists) plus its client size. The Vulkan backend needs these to create a
// surface and size its swapchain; it presents directly instead of reading the
// rendered image back to system memory.
struct DisplayWindowSurface {
    void *window{nullptr};
    void *instance{nullptr};
    std::uint32_t width{};
    std::uint32_t height{};
};
[[nodiscard]] DisplayWindowSurface display_window_surface();

} // namespace socom
