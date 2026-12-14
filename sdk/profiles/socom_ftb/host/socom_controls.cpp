#include "socom_controls.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string_view>
#include <system_error>

namespace socom {
namespace {

constexpr std::uint32_t kPspSelect = 0x0001u;
constexpr std::uint32_t kPspStart = 0x0008u;
constexpr std::uint32_t kPspUp = 0x0010u;
constexpr std::uint32_t kPspRight = 0x0020u;
constexpr std::uint32_t kPspDown = 0x0040u;
constexpr std::uint32_t kPspLeft = 0x0080u;
constexpr std::uint32_t kPspLTrigger = 0x0100u;
constexpr std::uint32_t kPspRTrigger = 0x0200u;
constexpr std::uint32_t kPspTriangle = 0x1000u;
constexpr std::uint32_t kPspCircle = 0x2000u;
constexpr std::uint32_t kPspCross = 0x4000u;
constexpr std::uint32_t kPspSquare = 0x8000u;

// Same order as InputAction. PSP buttons follow the game's own CONTROLLER
// LAYOUT screen: X fires, R holds the target lock, L taps cycle targets,
// Square interacts/reloads, Triangle changes stance, Circle opens the TCM,
// D-pad left opens WEAPON SELECT, up/down step the vision mode, right toggles
// freelook, SELECT is the tactical map and START pauses. Actions with no PSP
// button are host-driven: AIM (hold) steps the view into the scope with the
// game's own vision-mode buttons and back out on release
// (socom_aim_down_sights.inc); the weapon actions call the native equip.
constexpr std::array<InputActionInfo, kInputActionCount> kActionInfo{{
    {"MoveForward", "MOVE FORWARD", 0u, false},
    {"MoveBack", "MOVE BACK", 0u, false},
    {"MoveLeft", "STRAFE LEFT", 0u, false},
    {"MoveRight", "STRAFE RIGHT", 0u, false},
    {"Walk", "WALK", 0u, false},
    {"Fire", "FIRE", kPspCross, true},
    {"AimDownSights", "AIM (HOLD)", 0u, true},
    {"TargetLock", "TARGET LOCK", kPspRTrigger, true},
    {"CycleTargets", "CYCLE TARGETS", kPspLTrigger, true},
    {"Reload", "RELOAD", kPspSquare, true},
    {"Interact", "INTERACT", kPspSquare, true},
    {"Stance", "STANCE", kPspTriangle, true},
    {"SquadCommand", "SQUAD COMMANDS", kPspCircle, true},
    {"NextWeapon", "NEXT WEAPON", 0u, true},
    {"PreviousWeapon", "PREVIOUS WEAPON", 0u, true},
    {"Weapon1", "WEAPON SLOT 1", 0u, true},
    {"Weapon2", "WEAPON SLOT 2", 0u, true},
    {"Weapon3", "WEAPON SLOT 3", 0u, true},
    {"Weapon4", "WEAPON SLOT 4", 0u, true},
    {"Weapon5", "WEAPON SLOT 5", 0u, true},
    {"Camera", "DIGITAL CAMERA", 0u, true},
    {"WeaponMenu", "WEAPON MENU", kPspLeft, true},
    {"VisionIn", "VISION MODE +", kPspUp, true},
    {"VisionOut", "VISION MODE -", kPspDown, true},
    {"Freelook", "FREELOOK", kPspRight, true},
    {"TacticalMap", "TACTICAL MAP", kPspSelect, true},
    {"Pause", "PAUSE", kPspStart, true},
}};

// Windows virtual-key codes used by the defaults (kept numeric so this file
// does not need <windows.h>).
constexpr int kVkLButton = 0x01, kVkRButton = 0x02, kVkMButton = 0x04;
constexpr int kVkTab = 0x09, kVkEscape = 0x1B, kVkLControl = 0xA2, kVkLMenu = 0xA4;

ControlBindings make_defaults() {
    ControlBindings b{};
    const auto set = [&b](InputAction action, int key0, int key1, int pad0, int pad1) {
        ActionBinding &binding = b.actions[static_cast<std::size_t>(action)];
        binding.keys = {key0, key1};
        binding.pads = {pad0, pad1};
    };
    set(InputAction::MoveForward, 'W', kKeyNone, kPadNone, kPadNone);
    set(InputAction::MoveBack, 'S', kKeyNone, kPadNone, kPadNone);
    set(InputAction::MoveLeft, 'A', kKeyNone, kPadNone, kPadNone);
    set(InputAction::MoveRight, 'D', kKeyNone, kPadNone, kPadNone);
    set(InputAction::Walk, kVkLMenu, kKeyNone, kPadNone, kPadNone);
    set(InputAction::Fire, kVkLButton, kKeyNone, kPadRightTrigger, kPadA);
    set(InputAction::AimDownSights, kVkRButton, kKeyNone, kPadLeftTrigger, kPadNone);
    set(InputAction::TargetLock, 'Q', kKeyNone, kPadLeftShoulder, kPadNone);
    set(InputAction::CycleTargets, kVkMButton, 'T', kPadRightThumb, kPadNone);
    set(InputAction::Reload, 'R', kKeyNone, kPadX, kPadNone);
    set(InputAction::Interact, 'F', kKeyNone, kPadNone, kPadNone);
    set(InputAction::Stance, 'C', kVkLControl, kPadY, kPadNone);
    set(InputAction::SquadCommand, 'E', kKeyNone, kPadB, kPadNone);
    set(InputAction::NextWeapon, kKeyWheelDown, kKeyNone, kPadRightShoulder, kPadNone);
    set(InputAction::PreviousWeapon, kKeyWheelUp, kKeyNone, kPadNone, kPadNone);
    set(InputAction::Weapon1, '1', kKeyNone, kPadNone, kPadNone);
    set(InputAction::Weapon2, '2', kKeyNone, kPadNone, kPadNone);
    set(InputAction::Weapon3, '3', kKeyNone, kPadNone, kPadNone);
    set(InputAction::Weapon4, '4', kKeyNone, kPadNone, kPadNone);
    set(InputAction::Weapon5, '5', kKeyNone, kPadNone, kPadNone);
    set(InputAction::Camera, '0', kKeyNone, kPadNone, kPadNone);
    set(InputAction::WeaponMenu, 'X', kKeyNone, kPadDpadLeft, kPadNone);
    set(InputAction::VisionIn, 'N', kKeyNone, kPadDpadUp, kPadNone);
    set(InputAction::VisionOut, 'B', kKeyNone, kPadDpadDown, kPadNone);
    set(InputAction::Freelook, 'Z', kKeyNone, kPadDpadRight, kPadNone);
    set(InputAction::TacticalMap, kVkTab, 'M', kPadBack, kPadNone);
    set(InputAction::Pause, kVkEscape, kKeyNone, kPadStart, kPadNone);
    return b;
}

std::mutex g_mutex;
ControlBindings g_bindings = make_defaults();
std::filesystem::path g_path;

struct NamedCode {
    int code;
    const char *name;
};

constexpr NamedCode kKeyNames[] = {
    {0x01, "MOUSE1"}, {0x02, "MOUSE2"}, {0x04, "MOUSE3"}, {0x05, "MOUSE4"}, {0x06, "MOUSE5"},
    {kKeyWheelUp, "WHEEL UP"}, {kKeyWheelDown, "WHEEL DOWN"},
    {0x08, "BACKSPACE"}, {0x09, "TAB"}, {0x0D, "ENTER"}, {0x13, "PAUSE KEY"}, {0x14, "CAPS LOCK"},
    {0x1B, "ESC"}, {0x20, "SPACE"}, {0x21, "PAGE UP"}, {0x22, "PAGE DOWN"}, {0x23, "END"},
    {0x24, "HOME"}, {0x25, "LEFT"}, {0x26, "UP"}, {0x27, "RIGHT"}, {0x28, "DOWN"},
    {0x2D, "INSERT"}, {0x2E, "DELETE"},
    {0x6A, "NUM MUL"}, {0x6B, "NUM +"}, {0x6D, "NUM -"}, {0x6E, "NUM ."}, {0x6F, "NUM /"},
    {0xA0, "L-SHIFT"}, {0xA1, "R-SHIFT"}, {0xA2, "L-CTRL"}, {0xA3, "R-CTRL"}, {0xA4, "L-ALT"}, {0xA5, "R-ALT"},
    {0xBA, "SEMICOLON"}, {0xBB, "="}, {0xBC, ","}, {0xBD, "-"}, {0xBE, "."}, {0xBF, "/"}, {0xC0, "TILDE"},
    {0xDB, "L-BRACKET"}, {0xDC, "BACKSLASH"}, {0xDD, "R-BRACKET"}, {0xDE, "'"},
};

constexpr NamedCode kPadNames[] = {
    {kPadA, "A"}, {kPadB, "B"}, {kPadX, "X"}, {kPadY, "Y"},
    {kPadLeftShoulder, "LB"}, {kPadRightShoulder, "RB"}, {kPadLeftTrigger, "LT"}, {kPadRightTrigger, "RT"},
    {kPadBack, "BACK"}, {kPadStart, "START"}, {kPadLeftThumb, "LS"}, {kPadRightThumb, "RS"},
    {kPadDpadUp, "DPAD UP"}, {kPadDpadDown, "DPAD DOWN"}, {kPadDpadLeft, "DPAD LEFT"}, {kPadDpadRight, "DPAD RIGHT"},
};

std::string trim_upper(std::string text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    text = text.substr(first, last - first + 1u);
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

} // namespace

const InputActionInfo &input_action_info(InputAction action) noexcept {
    return kActionInfo[static_cast<std::size_t>(action)];
}

ControlBindings default_control_bindings() { return make_defaults(); }

ControlBindings control_bindings() {
    std::lock_guard<std::mutex> guard(g_mutex);
    return g_bindings;
}

void set_control_bindings(const ControlBindings &bindings) {
    std::lock_guard<std::mutex> guard(g_mutex);
    g_bindings = bindings;
}

std::string key_name(int key) {
    if (key == kKeyNone) return {};
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) return std::string(1, static_cast<char>(key));
    if (key >= 0x70 && key <= 0x87) return "F" + std::to_string(key - 0x70 + 1);
    if (key >= 0x60 && key <= 0x69) return "NUM " + std::to_string(key - 0x60);
    for (const NamedCode &entry : kKeyNames)
        if (entry.code == key) return entry.name;
    static const char *hex = "0123456789ABCDEF";
    return std::string("KEY ") + hex[(key >> 4) & 0xF] + hex[key & 0xF];
}

std::string pad_name(int pad) {
    if (pad == kPadNone) return {};
    for (const NamedCode &entry : kPadNames)
        if (entry.code == pad) return entry.name;
    return {};
}

int key_from_name(const std::string &raw) {
    const std::string name = trim_upper(raw);
    if (name.empty() || name == "NONE") return kKeyNone;
    if (name.size() == 1u && ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= '0' && name[0] <= '9')))
        return name[0];
    for (int code = 1; code <= 0xFF; ++code)
        if (key_name(code) == name) return code;
    if (name == "WHEEL UP") return kKeyWheelUp;
    if (name == "WHEEL DOWN") return kKeyWheelDown;
    return kKeyNone;
}

int pad_from_name(const std::string &raw) {
    const std::string name = trim_upper(raw);
    for (const NamedCode &entry : kPadNames)
        if (name == entry.name) return entry.code;
    return kPadNone;
}

const std::filesystem::path &control_bindings_path() { return g_path; }

void load_control_bindings(const std::filesystem::path &path) {
    g_path = path;
    ControlBindings bindings = make_defaults();
    // Which (action, keys/pad) came from the file: defaults filled in for
    // actions a file predates must not steal a code the player bound.
    std::array<std::array<bool, 2>, kInputActionCount> from_file{};
    std::ifstream input(path);
    std::string line;
    int version = 1;
    while (std::getline(input, line)) {
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.rfind("Version=", 0) == 0) {
            version = std::atoi(line.c_str() + 8);
            continue;
        }
        const auto equals = line.find('=');
        const auto dot = line.find('.');
        if (equals == std::string::npos || dot == std::string::npos || dot > equals) continue;
        const std::string action_key = line.substr(0u, dot);
        const std::string kind = trim_upper(line.substr(dot + 1u, equals - dot - 1u));
        std::array<std::string, 2> values{};
        std::istringstream list(line.substr(equals + 1u));
        std::getline(list, values[0], ',');
        std::getline(list, values[1], ',');
        for (int index = 0; index < kInputActionCount; ++index) {
            if (action_key != kActionInfo[static_cast<std::size_t>(index)].key) continue;
            ActionBinding &binding = bindings.actions[static_cast<std::size_t>(index)];
            if (kind == "KEYS") {
                binding.keys = {key_from_name(values[0]), key_from_name(values[1])};
                from_file[static_cast<std::size_t>(index)][0] = true;
            } else if (kind == "PAD" && kActionInfo[static_cast<std::size_t>(index)].pad_remappable) {
                binding.pads = {pad_from_name(values[0]), pad_from_name(values[1])};
                from_file[static_cast<std::size_t>(index)][1] = true;
            }
        }
    }
    if (version < 2) {
        // Version 1 files (before AIM (HOLD) and TARGET LOCK were split) saved
        // the old defaults CYCLE TARGETS = MOUSE3, Q / LB and FREELOOK pad =
        // DPAD RIGHT, RS; untouched ones move to the new defaults, which free
        // Q / LB for TARGET LOCK and RS for CYCLE TARGETS.
        const ControlBindings defaults = make_defaults();
        const auto migrate = [&](InputAction action, int kind, std::array<int, 2> old_codes) {
            const auto index = static_cast<std::size_t>(action);
            auto &slots = kind == 0 ? bindings.actions[index].keys : bindings.actions[index].pads;
            if (slots == old_codes) slots = kind == 0 ? defaults.actions[index].keys : defaults.actions[index].pads;
        };
        migrate(InputAction::CycleTargets, 0, {kVkMButton, 'Q'});
        migrate(InputAction::CycleTargets, 1, {kPadLeftShoulder, kPadNone});
        migrate(InputAction::Freelook, 1, {kPadDpadRight, kPadRightThumb});
    }
    for (int kind = 0; kind < 2; ++kind) {
        for (int index = 0; index < kInputActionCount; ++index) {
            if (from_file[static_cast<std::size_t>(index)][static_cast<std::size_t>(kind)]) continue;
            auto &slots = kind == 0 ? bindings.actions[static_cast<std::size_t>(index)].keys
                                    : bindings.actions[static_cast<std::size_t>(index)].pads;
            for (int &code : slots) {
                if (code == 0) continue;
                for (int other = 0; other < kInputActionCount; ++other) {
                    if (other == index || !from_file[static_cast<std::size_t>(other)][static_cast<std::size_t>(kind)])
                        continue;
                    const auto &taken = kind == 0 ? bindings.actions[static_cast<std::size_t>(other)].keys
                                                  : bindings.actions[static_cast<std::size_t>(other)].pads;
                    if (taken[0] == code || taken[1] == code) code = 0;
                }
            }
        }
    }
    set_control_bindings(bindings);
}

void save_control_bindings(const std::filesystem::path &path) {
    if (path.empty()) return;
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    const ControlBindings bindings = control_bindings();
    std::ofstream output(path, std::ios::trunc);
    output << "; SOCOM FTB PC controls. Edited from the pause menu > CONTROLS or Settings > CONTROLLER LAYOUT.\n"
              "; <Action>.Keys = keyboard/mouse (two slots), <Action>.Pad = Xbox 360 controller (two slots).\n"
              "Version=2\n";
    for (int index = 0; index < kInputActionCount; ++index) {
        const InputActionInfo &info = kActionInfo[static_cast<std::size_t>(index)];
        const ActionBinding &binding = bindings.actions[static_cast<std::size_t>(index)];
        output << info.key << ".Keys=" << key_name(binding.keys[0]) << ',' << key_name(binding.keys[1]) << '\n';
        if (info.pad_remappable)
            output << info.key << ".Pad=" << pad_name(binding.pads[0]) << ',' << pad_name(binding.pads[1]) << '\n';
    }
}

} // namespace socom
