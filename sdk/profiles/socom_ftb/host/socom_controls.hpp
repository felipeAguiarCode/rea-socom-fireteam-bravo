#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>

namespace socom {

// Remappable PC controls (keyboard + mouse and an Xbox 360 / XInput pad).
//
// Every action has two keyboard/mouse slots and two pad slots. An action either
// drives PSP pad buttons (psp_buttons), a movement axis, or a host-side command
// the profile turns into a native call (weapon slots / next / previous).
// Bindings live in <data>/config/controls.ini and are edited from the CONTROLS
// panel (pause menu and main menu > Settings).
enum class InputAction : int {
    MoveForward,
    MoveBack,
    MoveLeft,
    MoveRight,
    Walk,
    Fire,
    AimDownSights,
    TargetLock,
    CycleTargets,
    Reload,
    Interact,
    Stance,
    SquadCommand,
    NextWeapon,
    PreviousWeapon,
    Weapon1,
    Weapon2,
    Weapon3,
    Weapon4,
    Weapon5,
    Camera,
    WeaponMenu,
    VisionIn,
    VisionOut,
    Freelook,
    TacticalMap,
    Pause,
    Count
};
constexpr int kInputActionCount = static_cast<int>(InputAction::Count);

// Keyboard/mouse codes: Windows virtual keys (1..254) plus the wheel.
constexpr int kKeyNone = 0;
// Weapon request slot for the DIGITAL CAMERA action (socom_weapon_select.inc).
constexpr int kWeaponSlotDigitalCamera = 100;
constexpr int kKeyWheelUp = 0x100;
constexpr int kKeyWheelDown = 0x101;

// Pad codes: XInput button bits plus the two triggers.
constexpr int kPadNone = 0;
constexpr int kPadDpadUp = 0x0001;
constexpr int kPadDpadDown = 0x0002;
constexpr int kPadDpadLeft = 0x0004;
constexpr int kPadDpadRight = 0x0008;
constexpr int kPadStart = 0x0010;
constexpr int kPadBack = 0x0020;
constexpr int kPadLeftThumb = 0x0040;
constexpr int kPadRightThumb = 0x0080;
constexpr int kPadLeftShoulder = 0x0100;
constexpr int kPadRightShoulder = 0x0200;
constexpr int kPadA = 0x1000;
constexpr int kPadB = 0x2000;
constexpr int kPadX = 0x4000;
constexpr int kPadY = 0x8000;
constexpr int kPadLeftTrigger = 0x10000;
constexpr int kPadRightTrigger = 0x20000;

struct ActionBinding {
    std::array<int, 2> keys{};  // keyboard / mouse
    std::array<int, 2> pads{};  // XInput buttons or triggers
};

struct ControlBindings {
    std::array<ActionBinding, kInputActionCount> actions{};
};

struct InputActionInfo {
    const char *key;      // controls.ini key
    const char *label;    // panel label (overlay font: A-Z 0-9 and a few marks)
    std::uint32_t psp_buttons;  // PSP buttons held while the action is (0: special)
    bool pad_remappable;  // false: the pad uses its sticks for this one
};
[[nodiscard]] const InputActionInfo &input_action_info(InputAction action) noexcept;

[[nodiscard]] ControlBindings default_control_bindings();

// Current table, safe to read from the input poll while a menu edits it.
[[nodiscard]] ControlBindings control_bindings();
void set_control_bindings(const ControlBindings &bindings);

// <config>/controls.ini. Missing or unparsable entries keep their defaults.
void load_control_bindings(const std::filesystem::path &path);
void save_control_bindings(const std::filesystem::path &path);
[[nodiscard]] const std::filesystem::path &control_bindings_path();

// Short upper-case names for the panel and the ini ("MOUSE1", "WHEEL UP",
// "L-SHIFT", "A", "RT"...). Empty for none.
[[nodiscard]] std::string key_name(int key);
[[nodiscard]] std::string pad_name(int pad);
[[nodiscard]] int key_from_name(const std::string &name);
[[nodiscard]] int pad_from_name(const std::string &name);

} // namespace socom
