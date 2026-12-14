// PC options for SOCOM FTB (UCUS-98615 v1.01): HUD element toggles and
// remappable controls, reachable from the game's in-mission pause menu and
// from the main menu's Settings screen; the pause menu's SAVE GAME / LOAD
// GAME slot lists and the MISSION FAILED choices (save states,
// socom_savestate.inc).
//
// Included by socom_profile.cpp before install_profile(); everything below is
// measured from this executable (2026-10-06), see docs/08-hud-and-textures.md
// and docs/07-input.md.
//
// The HUD is a set of static CHUD modules ("HMOD <name>", .bss objects owned by
// "CHUD Root"). Every frame the HUD state logic (unit 0x0893xxxx) asks whether
// each element should be up and calls the module's Show (vtable slot 3) or
// Hide (slot 4); both just call SetVisible(1/0) on the module's UI widget. A
// disabled element is therefore implemented by running that module's Hide
// whenever the game asks for its Show -- nothing is skipped mid-draw and the
// game's own visibility rules stay in charge of everything else.
//
// The pause menu ("HMOD Pause Menu", object 0x08D58D00) is a list of 7 records
// (id, label, widget, flags) at this+16+16*i, selection at this+128. Labels
// come from GetLabel(id) 0x089436D4; Select 0x08943B04 acts on the record's
// id; Up/Down (0x089439B0 / 0x08943A58) skip records without a label. The
// layout has widgets for six rows. Ids 1, 5 and 6 are unused by the game; id 2
// is its look-invert toggle (GetValue 0x08943778 shows NORMAL / INVERTED from
// the float at 0x08C2DFD4, 1.0 = NORMAL; Select negates it and stores it in
// the profile). The PC build uses the six rows as
//   RESUME | SAVE GAME (id 1) | LOAD GAME (id 2) | RESTART | ABORT | OPTIONS (id 5)
// and moves the invert toggle into OPTIONS, which runs the game's own Select
// for id 2. Each new row opens a host-drawn panel over the paused game.

struct HudOption {
    const char *key;      // hud.ini key
    const char *label;    // menu label
    std::uint32_t module; // static module object (.bss)
    std::uint32_t show;   // module Show (vtable slot 3)
    std::uint32_t hide;   // module Hide (vtable slot 4)
    bool enabled{true};
};

// Module                object       vtable       Show        Hide
// HMOD Compass          0x08D5867C   0x08C5AB74   0x0893F7CC  0x0893F808   (radar / minimap)
// HMOD Reticule         0x08D588A0   0x08C5ACF4   0x0894578C  0x089457C8   (crosshair)
// HMOD TeamInfoBox      0x08D584D0   0x08C5AED4   0x08958638  0x089586BC   (team health bars)
// HMOD HaloNames        0x08D59D10   0x08C5AC04   0x08941564  0x089415C4   (names over heads)
// HMOD 3DIndicator      0x08D58A00   0x08C5AAA4   0x08938D0C  0x08938D14   (objective markers)
// HMOD WeaponInfoBox    0x08D58634   0x08C5AFC4   0x0895AAF8  0x0895AB88   (weapon, ammo, magazines)
// HMOD Actions          0x08D58980   0x08C5AADC   0x0893B8F8  0x0893B9AC   (interaction pop-ups: doors, pick-ups)
// Hiding a module is visual only: its Show / Hide just call the widgets'
// SetVisible, so with the pop-ups off doors still open and items are still
// picked up with the interact button.
std::array<HudOption, 7> hud_options{{
    {"Minimap", "MINIMAP", 0x08D5867Cu, 0x0893F7CCu, 0x0893F808u},
    {"Crosshair", "CROSSHAIR", 0x08D588A0u, 0x0894578Cu, 0x089457C8u},
    {"HealthBars", "HP BARS", 0x08D584D0u, 0x08958638u, 0x089586BCu},
    {"Names", "NAMES", 0x08D59D10u, 0x08941564u, 0x089415C4u},
    {"Objectives", "OBJECTIVES", 0x08D58A00u, 0x08938D0Cu, 0x08938D14u},
    {"Weapon", "WEAPON", 0x08D58634u, 0x0895AAF8u, 0x0895AB88u},
    {"Interactions", "INTERACT POPUPS", 0x08D58980u, 0x0893B8F8u, 0x0893B9ACu},
}};

constexpr std::uint32_t kPauseGetLabel = 0x089436D4u;
constexpr std::uint32_t kPauseGetValue = 0x08943778u;
constexpr std::uint32_t kPauseSelect = 0x08943B04u;
constexpr std::uint32_t kPauseHide = 0x08943974u;
constexpr std::uint32_t kPauseSaveItemId = 1u;
constexpr std::uint32_t kPauseLoadItemId = 2u;     // the game's invert row
constexpr std::uint32_t kPauseOptionsItemId = 5u;
constexpr std::uint32_t kLookInvertValue = 0x08C2DFD4u;  // float, 1.0 = NORMAL
constexpr std::uint32_t kLookNormalText = 0x08C02174u;   // "NORMAL"
constexpr std::uint32_t kLookInvertedText = 0x08C0217Cu; // "INVERTED"

// Private guest block (reserved from the HLE arena before the game runs) for
// the pause menu labels.
struct HudGuestStrings {
    std::uint32_t base{};
    std::uint32_t save_item{};
    std::uint32_t load_item{};
    std::uint32_t options_item{};
} hud_strings;
constexpr std::uint32_t kHudGuestBlockSize = 0x400u;

std::unordered_map<std::uint32_t, psprecomp::Runtime::RecompiledFunction> hud_original_functions;

// The pause list is up: "HMOD Pause Menu" (0x08D58D00) +12, written 1 by its
// Show (0x08943968) and 0 by its Hide.
constexpr std::uint32_t kPauseMenuObject = 0x08D58D00u;
bool pause_menu_visible(const psprecomp::GuestMemory &memory) { return memory.load8(kPauseMenuObject + 12u) != 0u; }

std::filesystem::path hud_options_file;

std::filesystem::path hud_options_path(const psprecomp::Runtime &runtime) {
    if (hud_options_file.empty()) hud_options_file = savedata_root(runtime).parent_path() / "config" / "hud.ini";
    return hud_options_file;
}

void apply_hud_options_file(const std::filesystem::path &path) {
    std::ifstream input(path);
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        const std::string key = line.substr(0u, equals);
        const std::string value = line.substr(equals + 1u);
        for (HudOption &option : hud_options)
            if (key == option.key) option.enabled = !(value == "0" || value == "false" || value == "off");
    }
}

// Layers, later wins: every element on (the original HUD), HUD presets of
// active mods in load order, then the player's own hud.ini. Safe mode keeps
// the original HUD and never reads the files (TEST-CFG-006).
void load_hud_options(const psprecomp::Runtime &runtime) {
    for (HudOption &option : hud_options) option.enabled = true;
    if (socom_configuration().safe_mode) {
        (void)hud_options_path(runtime);
        return;
    }
    for (const std::filesystem::path &preset : mod_hud_presets()) apply_hud_options_file(preset);
    apply_hud_options_file(hud_options_path(runtime));
}

// Both menus write through here; the path is resolved once at install time.
// Written to a temporary file and moved into place, so a crash mid-write
// leaves the previous choices intact.
void write_hud_options_file() {
    if (hud_options_file.empty() || socom_configuration().safe_mode) return;
    std::error_code error;
    std::filesystem::create_directories(hud_options_file.parent_path(), error);
    std::filesystem::path temporary = hud_options_file;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::trunc);
        output << "; SOCOM FTB HUD elements (1 = shown). Edited from Settings or the pause menu.\n";
        for (const HudOption &option : hud_options) output << option.key << '=' << (option.enabled ? 1 : 0) << '\n';
        if (!output) return;
    }
    std::filesystem::rename(temporary, hud_options_file, error);
}

// HUD presets (docs/08 REQ-HUD-008): rows after the elements in the panel.
enum class HudPreset { Original, Minimal, None };
constexpr std::array<const char *, 3> kHudPresetLabels{"PRESET: ORIGINAL", "PRESET: MINIMAL", "PRESET: NO HUD"};

void apply_hud_preset(HudPreset preset) {
    for (HudOption &option : hud_options) {
        const std::string key = option.key;
        switch (preset) {
        case HudPreset::Original: option.enabled = true; break;
        // Minimal keeps what aiming and acting need: crosshair, weapon and
        // ammo, and the interaction prompts.
        case HudPreset::Minimal: option.enabled = key == "Crosshair" || key == "Weapon" || key == "Interactions"; break;
        case HudPreset::None: option.enabled = false; break;
        }
    }
    write_hud_options_file();
}

void write_guest_string(psprecomp::GuestMemory &memory, std::uint32_t address, std::string_view text) {
    for (std::size_t index = 0; index < text.size(); ++index)
        memory.store8(address + static_cast<std::uint32_t>(index), static_cast<std::uint8_t>(text[index]));
    memory.store8(address + static_cast<std::uint32_t>(text.size()), 0u);
}

// Runs one guest function to completion from host code, returning $v0. The
// call gets its own stack frame below the caller's and returns to a sentinel
// PC no code is registered at. Dispatch is suspended for the duration so the
// timer stand-in cannot switch PSP threads under the nested call.
bool call_guest_function(psprecomp::Runtime &rt, const psprecomp::AllegrexContext &caller, std::uint32_t target,
                         std::initializer_list<std::uint32_t> arguments, std::uint32_t *result = nullptr) {
    constexpr std::uint32_t kReturnSentinel = 0x00000010u;
    psprecomp::AllegrexContext call = caller;
    call.set_gpr(29, (caller.gpr[29] - 0x200u) & ~0xFu);
    std::uint32_t slot = 4u;
    for (const std::uint32_t argument : arguments) call.set_gpr(slot++, argument);
    call.set_gpr(31, kReturnSentinel);
    call.pc = target;
    ++dispatch_suspend_depth;
    bool completed = false;
    for (std::uint32_t steps = 0u; steps < 200000u && !rt.stopped(); ++steps) {
        if (call.pc == kReturnSentinel) { completed = true; break; }
        const psprecomp::Runtime::RecompiledFunction function = rt.registered_function(call.pc);
        if (function == nullptr) break;
        function(rt, call);
        call.gpr[0] = 0u;
    }
    --dispatch_suspend_depth;
    if (!completed) {
        std::cerr << "[host-call] nested guest call to " << psprecomp::hex32(target) << " did not return (pc="
                  << psprecomp::hex32(call.pc) << ")\n";
        return false;
    }
    if (result != nullptr) *result = call.gpr[2];
    return true;
}

void run_original(psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx, std::uint32_t address) {
    ctx.pc = address;
    hud_original_functions.at(address)(rt, ctx);
}

// ---------------------------------------------------------------------------
// Host-drawn panels. The front end's Settings option list is UI-script data
// (UISP.ZDB "dlgUI_Options.rdr": OptionsButton1..8 instancing data-defined
// HelpToggleButton / SensetivitySliderButton templates), not code, so it cannot
// grow a native row; the pause menu has native rows but too few widgets. Both
// open the same panels, drawn in the game's dialog style by the overlay.
// While a panel is open the game sees a neutral pad.
//   Hud, Controls        element toggles / remapping (Settings or OPTIONS)
//   Options              pause OPTIONS: HUD, CONTROLS, look invert
//   SaveGame, LoadGame   save-state slots (socom_savestate.inc)
//   MissionFailed        choices after the MISSION FAILURE report
//   Mods                 main menu MODS: GAMEPLAY, UI / DISPLAY, INSTALLED MODS
//   ModsGameplay         MODS > GAMEPLAY (modifiers, socom_gameplay_mods.inc)
//   ModsDisplay          MODS > UI / DISPLAY (output and internal resolution,
//                        anti-aliasing, HUD style, crosshair; settings.ini)
//   Video                OPTIONS > VIDEO / AUDIO (settings.ini, socom_config.hpp)
//   ModList              MODS > INSTALLED MODS (socom_mods.hpp)
enum class HostPanel {
    None, Hud, Controls, Options, SaveGame, LoadGame, MissionFailed, Mods, Video, ModList, ModsGameplay, ModsDisplay
};

struct HostPanelState {
    HostPanel panel{HostPanel::None};
    HostPanel parent{HostPanel::None};  // BACK returns here (OPTIONS > HUD)
    int parent_selected{};
    bool from_pause{};          // opened from the pause menu (else Settings)
    bool embedded{};            // CONTROLS laid over Settings > CONTROLLER LAYOUT
    bool hold_until_release{};  // ignore input until every button is released
    int selected{};
    int column{};               // CONTROLS: 0,1 keyboard/mouse, 2,3 pad
    bool capturing{};
    std::chrono::steady_clock::time_point capture_deadline{};
    std::uint32_t previous_buttons{};
    std::string notice;         // one-line message under the list
    int confirm_row{-1};        // row waiting for a second X (overwrite / load)
    int last_slot{-1};          // MissionFailed: newest slot, read on open
    bool waiting{};             // a save or load request is in flight
    // Bar rows (GAMEPLAY values, VOLUME): a click on the bar sets the value
    // only on the row clicked before; hovering alone never changes a value.
    int slider_armed_row{-1};
    std::vector<SaveSlotInfo> slots;
} host_panel;

void refresh_slot_list() {
    host_panel.slots = list_save_slots(host_panel.panel == HostPanel::LoadGame);
}

void open_host_panel(HostPanel panel, bool from_pause, bool embedded = false) {
    host_panel.panel = panel;
    host_panel.parent = HostPanel::None;
    host_panel.from_pause = from_pause;
    host_panel.embedded = embedded;
    host_panel.selected = 0;
    host_panel.column = 0;
    host_panel.capturing = false;
    host_panel.notice.clear();
    host_panel.confirm_row = -1;
    host_panel.waiting = false;
    host_panel.slider_armed_row = -1;
    host_panel.hold_until_release = true;  // the press that opened it is still down
    display_window_cancel_capture();
    if (panel == HostPanel::SaveGame || panel == HostPanel::LoadGame) refresh_slot_list();
    if (panel == HostPanel::MissionFailed) host_panel.last_slot = most_recent_save_slot();
}

void open_child_panel(HostPanel child) {
    const HostPanel parent = host_panel.panel;
    const int parent_selected = host_panel.selected;
    open_host_panel(child, host_panel.from_pause);
    host_panel.parent = parent;
    host_panel.parent_selected = parent_selected;
}

// BACK: to the parent panel if there is one, else out of the PC menus.
void close_host_panel() {
    if (host_panel.panel == HostPanel::None) return;
    if (host_panel.parent != HostPanel::None) {
        const HostPanel parent = host_panel.parent;
        const int selected = host_panel.parent_selected;
        open_host_panel(parent, host_panel.from_pause);
        host_panel.selected = selected;
        return;
    }
    host_panel.panel = HostPanel::None;
    host_panel.capturing = false;
    host_panel.waiting = false;
    host_panel.hold_until_release = true;  // the closing press must not reach the game
    display_window_cancel_capture();
}

void close_all_host_panels() {
    host_panel.parent = HostPanel::None;
    close_host_panel();
}

// One press the game receives while the host still holds the pad.
void force_game_button(std::uint32_t button, std::uint64_t delay, std::uint64_t vblanks = 4u) {
    ControllerPulseConfig pulse;
    pulse.buttons = button;
    pulse.start_vblank = display_vblank_index + delay;
    pulse.end_vblank = pulse.start_vblank + vblanks - 1u;
    host_forced_pulses.push_back(pulse);
}

// Short message drawn at the top of the screen (LOADED SLOT 2, AUTOSAVE).
struct HostToast {
    std::string text;
    std::chrono::steady_clock::time_point until{};
    std::string next_text;  // queue_toast: shown once this one ends
    int next_milliseconds{};
} host_toast;

void show_toast(std::string text, int milliseconds = 2200) {
    host_toast.text = std::move(text);
    host_toast.until = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
}

// Like show_toast, but after the message on screen (MISSION START LOADED)
// instead of over it.
void queue_toast(std::string text, int milliseconds) {
    if (!host_toast.text.empty() && std::chrono::steady_clock::now() < host_toast.until) {
        host_toast.next_text = std::move(text);
        host_toast.next_milliseconds = milliseconds;
    } else {
        show_toast(std::move(text), milliseconds);
    }
}

bool toast_visible() {
    const auto now = std::chrono::steady_clock::now();
    if (now >= host_toast.until && !host_toast.next_text.empty()) {
        show_toast(std::move(host_toast.next_text), host_toast.next_milliseconds);
        host_toast.next_text.clear();
    }
    return !host_toast.text.empty() && now < host_toast.until;
}

// The front end's subtitle line (the text under the dialog title) lives in a
// fixed buffer: "OPTIONS LIST" while the Settings options tab is highlighted,
// then the help text of the focused row once the cursor is inside the list.
// Measured on the main menu (RAM dumps 2026-10-06): other screens show
// "CONTROLLER LAYOUT", "PROFILE SETTINGS", "CHANGE GAME SETTINGS", ... and a
// mission leaves "SHIFT" there. TRIANGLE has no native action on this screen
// (its legend is SQUARE DEFAULTS / CIRCLE BACK / CROSS SELECT).
constexpr std::uint32_t kFrontEndSubtitle = 0x08D88CD8u;
constexpr std::array<std::string_view, 9> kOptionsScreenSubtitles{{
    "OPTIONS LIST",
    "ADJUST THE MUSIC VOLUME",
    "ADJUST THE DIALOG VOLUME",
    "ADJUST THE EFFECTS VOLUME",
    "TOGGLE HELP POPUPS ON/OFF",
    "TOGGLE Y-AXIS INVERT ON/OFF",
    "ADJUST THE ANALOG STICK SENSITIVITY",
    "ADJUST THE ANALOG STICK DEADZONE",
    "SAVE SETTINGS CHANGES",
}};

// Settings > CONTROLLER LAYOUT (subtitle "CONTROLLER LAYOUT") shows a picture
// of the PSP's buttons; the PC build lays its CONTROLS table over it instead.
// The main menu with MODS (formerly AD HOC) focused: its help line, which the
// UISP.ZDB overlay sets, is in the same subtitle buffer.
enum class SettingsScreen { None, Options, ControllerLayout, MainMenuMods };

SettingsScreen settings_screen(const psprecomp::GuestMemory &memory) {
    static const bool forced = std::getenv("PSPRECOMP_FORCE_SETTINGS_OVERLAY") != nullptr;
    if (forced) return SettingsScreen::Options;
    constexpr std::size_t kMaxLength = 48u;
    if (!memory.contains(kFrontEndSubtitle, kMaxLength)) return SettingsScreen::None;
    char text[kMaxLength + 1u]{};
    for (std::size_t index = 0; index < kMaxLength; ++index) {
        const std::uint8_t value = memory.load8(kFrontEndSubtitle + static_cast<std::uint32_t>(index));
        if (value == 0u) break;
        text[index] = static_cast<char>(value);
    }
    const std::string_view subtitle(text);
    if (subtitle == "CONTROLLER LAYOUT") return SettingsScreen::ControllerLayout;
    if (subtitle == kModsHelpText) return SettingsScreen::MainMenuMods;
    for (const std::string_view candidate : kOptionsScreenSubtitles)
        if (subtitle == candidate) return SettingsScreen::Options;
    return SettingsScreen::None;
}

// Rows of the CONTROLS panel: every action, then RESET and BACK.
constexpr int kControlsResetRow = kInputActionCount;
constexpr int kControlsBackRow = kInputActionCount + 1;
constexpr int kControlsRowCount = kInputActionCount + 2;

bool controls_cell_editable(int row, int column) {
    if (row >= kInputActionCount) return false;
    return column < 2 || input_action_info(static_cast<InputAction>(row)).pad_remappable;
}

// A code can drive one action only; binding it elsewhere frees it here.
void assign_binding(ControlBindings &bindings, int row, int column, int code) {
    if (code != 0) {
        for (ActionBinding &other : bindings.actions) {
            auto &slots = column < 2 ? other.keys : other.pads;
            for (int &slot : slots)
                if (slot == code) slot = 0;
        }
    }
    ActionBinding &binding = bindings.actions[static_cast<std::size_t>(row)];
    (column < 2 ? binding.keys : binding.pads)[static_cast<std::size_t>(column % 2)] = code;
}

void update_controls_panel(std::uint32_t pressed) {
    constexpr std::uint32_t kUp = 0x0010u, kDown = 0x0040u, kLeft = 0x0080u, kRight = 0x0020u,
                            kCircle = 0x2000u, kCross = 0x4000u, kSquare = 0x8000u;
    constexpr int kVkEscape = 0x1B, kVkDelete = 0x2E;
    if (host_panel.capturing) {
        int key = 0;
        int pad = 0;
        if (display_window_poll_capture(key, pad)) {
            const bool keyboard_column = host_panel.column < 2;
            ControlBindings bindings = control_bindings();
            const char *action = input_action_info(static_cast<InputAction>(host_panel.selected)).label;
            if (key == kVkEscape) {
                host_panel.notice = "CANCELLED";
            } else if (key == kVkDelete) {
                assign_binding(bindings, host_panel.selected, host_panel.column, 0);
                host_panel.notice = std::string(action) + ": CLEARED";
            } else if (keyboard_column && key != 0) {
                assign_binding(bindings, host_panel.selected, host_panel.column, key);
                host_panel.notice = std::string(action) + " = " + key_name(key);
            } else if (!keyboard_column && pad != 0) {
                assign_binding(bindings, host_panel.selected, host_panel.column, pad);
                host_panel.notice = std::string(action) + " = " + pad_name(pad);
            } else {
                // A pad button for a keyboard column or the other way round:
                // keep listening for the right kind.
                display_window_begin_capture();
                return;
            }
            set_control_bindings(bindings);
            save_control_bindings(control_bindings_path());
            host_panel.capturing = false;
            host_panel.hold_until_release = true;
        } else if (std::chrono::steady_clock::now() > host_panel.capture_deadline) {
            display_window_cancel_capture();
            host_panel.capturing = false;
            host_panel.notice = "NO INPUT - CANCELLED";
        }
        return;
    }
    if ((pressed & kUp) != 0u) host_panel.selected = (host_panel.selected + kControlsRowCount - 1) % kControlsRowCount;
    if ((pressed & kDown) != 0u) host_panel.selected = (host_panel.selected + 1) % kControlsRowCount;
    if ((pressed & kLeft) != 0u) host_panel.column = (host_panel.column + 3) % 4;
    if ((pressed & kRight) != 0u) host_panel.column = (host_panel.column + 1) % 4;
    if ((pressed & (kSquare | kHostMenuClear)) != 0u && controls_cell_editable(host_panel.selected, host_panel.column)) {
        ControlBindings bindings = control_bindings();
        assign_binding(bindings, host_panel.selected, host_panel.column, 0);
        set_control_bindings(bindings);
        save_control_bindings(control_bindings_path());
        host_panel.notice = "CLEARED";
    }
    if ((pressed & kCross) != 0u) {
        if (host_panel.selected == kControlsBackRow) {
            close_host_panel();
            return;
        }
        if (host_panel.selected == kControlsResetRow) {
            set_control_bindings(default_control_bindings());
            save_control_bindings(control_bindings_path());
            host_panel.notice = "DEFAULTS RESTORED";
            return;
        }
        if (controls_cell_editable(host_panel.selected, host_panel.column)) {
            display_window_begin_capture();
            host_panel.capturing = true;
            host_panel.capture_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(8);
            host_panel.notice.clear();
        } else {
            host_panel.notice = "MOVEMENT USES THE LEFT STICK";
        }
        return;
    }
    if ((pressed & kCircle) != 0u) close_host_panel();
}

void update_hud_panel(std::uint32_t pressed) {
    constexpr std::uint32_t kUp = 0x0010u, kDown = 0x0040u, kCircle = 0x2000u, kCross = 0x4000u;
    const int elements = static_cast<int>(hud_options.size());
    const int presets = static_cast<int>(kHudPresetLabels.size());
    const int row_count = elements + presets + 1;  // + BACK
    if ((pressed & kUp) != 0u) host_panel.selected = (host_panel.selected + row_count - 1) % row_count;
    if ((pressed & kDown) != 0u) host_panel.selected = (host_panel.selected + 1) % row_count;
    const bool back = (pressed & kCircle) != 0u ||
        ((pressed & kCross) != 0u && host_panel.selected == row_count - 1);
    if ((pressed & kCross) != 0u && !back && host_panel.selected >= elements) {
        apply_hud_preset(static_cast<HudPreset>(host_panel.selected - elements));
    } else if ((pressed & kCross) != 0u && !back) {
        // Turning an element off takes effect on the HUD logic's next Show
        // call (every gameplay frame); turning it on lets Show through again.
        HudOption &option = hud_options[static_cast<std::size_t>(host_panel.selected)];
        option.enabled = !option.enabled;
        write_hud_options_file();
    }
    if (back) close_host_panel();
}

// PC OPTIONS, from the pause menu (OPTIONS) or from Settings (triangle). The
// look-invert row runs the game's own Select for id 2 at the next pad read (it
// needs a guest call, and only exists in a mission), so it is pause-only;
// CONTROLS from Settings lives on the CONTROLLER LAYOUT tab instead.
bool pending_look_invert_toggle = false;
enum class OptionsRow { Hud, Controls, Video, LookInvert, Back };

std::vector<OptionsRow> options_rows() {
    if (host_panel.from_pause)
        return {OptionsRow::Hud, OptionsRow::Controls, OptionsRow::Video, OptionsRow::LookInvert, OptionsRow::Back};
    return {OptionsRow::Hud, OptionsRow::Video, OptionsRow::Back};
}

// ---------------------------------------------------------------------------
// OPTIONS > VIDEO / AUDIO. Every row is a settings.ini key written through
// update_player_settings(). Widescreen and texture filtering size the Hor+
// projection and the samplers once at start, so they apply after a restart;
// the rest apply at once. Resolution, render scale and anti-aliasing live in
// MODS > UI / DISPLAY.
enum class VideoRow {
    Fullscreen, VSync, Widescreen, Anisotropy, ShowFps, Background, Volume, Sensitivity, Defaults, Back, Count
};

// FPS COUNTER (the row and F9): OFF -> FPS -> FULL.
const char *fps_counter_label(FpsCounterMode mode) {
    switch (mode) {
    case FpsCounterMode::Fps: return "FPS";
    case FpsCounterMode::Full: return "FULL";
    default: return "OFF";
    }
}

FpsCounterMode next_fps_counter_mode(FpsCounterMode mode, int direction) {
    constexpr int kCount = 3;
    return static_cast<FpsCounterMode>((static_cast<int>(mode) + kCount + (direction < 0 ? -1 : 1)) % kCount);
}
constexpr int kVideoRowCount = static_cast<int>(VideoRow::Count);
struct {
    std::uint32_t direction{};
    std::chrono::steady_clock::time_point next{};
} video_repeat;
bool video_restart_pending = false;

std::string widescreen_setting_text(const SocomConfiguration &config) {
    if (!config.widescreen.enabled) return "OFF";
    if (config.widescreen.aspect_x == 0u) return "AUTO";
    return std::to_string(config.widescreen.aspect_x) + ":" + std::to_string(config.widescreen.aspect_y);
}

void save_video_settings(std::initializer_list<SettingUpdate> updates, bool needs_restart) {
    std::string error;
    if (!update_player_settings(updates, &error)) {
        std::transform(error.begin(), error.end(), error.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
        host_panel.notice = "NOT SAVED: " + error;
        return;
    }
    if (needs_restart) video_restart_pending = true;
    host_panel.notice = video_restart_pending ? "SAVED - RESTART THE GAME TO APPLY" : "SAVED";
}

template <std::size_t N>
std::uint32_t cycle_value(const std::uint32_t (&values)[N], std::uint32_t current, int direction) {
    std::size_t index = 0u;
    for (std::size_t i = 0u; i < N; ++i)
        if (values[i] == current) index = i;
    return values[(index + N + static_cast<std::size_t>(direction < 0 ? N - 1u : 1u)) % N];
}

void step_video_row(int direction) {
    const SocomConfiguration &config = socom_configuration();
    const auto text = [](bool value) { return std::string(value ? "true" : "false"); };
    switch (static_cast<VideoRow>(host_panel.selected)) {
    case VideoRow::Fullscreen: {
        const bool fullscreen = !display_window_fullscreen();
        display_window_set_fullscreen(fullscreen);
        save_video_settings({{"Display", "Fullscreen", text(fullscreen)}}, false);
        break;
    }
    case VideoRow::VSync: save_video_settings({{"Display", "VSync", text(!config.display.vsync)}}, false); break;
    case VideoRow::Widescreen: {
        static constexpr const char *kModes[] = {"OFF", "AUTO", "21:9", "32:9"};
        const std::string current = widescreen_setting_text(config);
        int index = 0;
        for (int i = 0; i < 4; ++i)
            if (current == kModes[i]) index = i;
        index = (index + 4 + (direction < 0 ? -1 : 1)) % 4;
        if (index == 0)
            save_video_settings({{"Widescreen", "Enabled", "false"}}, true);
        else
            save_video_settings({{"Widescreen", "Enabled", "true"},
                                 {"Widescreen", "AspectRatio", index == 1 ? "auto" : kModes[index]}}, true);
        break;
    }
    case VideoRow::Anisotropy: {
        static constexpr std::uint32_t kLevels[] = {1u, 2u, 4u, 8u, 16u};
        save_video_settings({{"Rendering", "AnisotropicFiltering",
                              std::to_string(cycle_value(kLevels, config.rendering.anisotropic_filtering, direction))}},
                            true);
        break;
    }
    case VideoRow::ShowFps:
        save_video_settings({{"Display", "ShowFPS",
                              fps_counter_mode_name(next_fps_counter_mode(config.display.fps_counter, direction))}},
                            false);
        break;
    case VideoRow::Background:
        save_video_settings({{"Display", "RunInBackground", text(!config.display.run_in_background)}}, false);
        break;
    case VideoRow::Volume: {
        const int volume = std::clamp(static_cast<int>(config.audio.volume) + 5 * direction, 0, 200);
        save_video_settings({{"Audio", "Volume", std::to_string(volume)}}, false);
        break;
    }
    case VideoRow::Sensitivity: {
        const int value = std::clamp(static_cast<int>(config.controls.mouse_sensitivity) + direction, 1, 100);
        save_video_settings({{"Controls", "MouseSensitivity", std::to_string(value)}}, false);
        break;
    }
    default: break;
    }
}

void reset_video_defaults() {
    const SocomConfiguration defaults;
    const auto text = [](bool value) { return std::string(value ? "true" : "false"); };
    if (display_window_fullscreen() != defaults.display.fullscreen)
        display_window_set_fullscreen(defaults.display.fullscreen);
    save_video_settings({{"Display", "Fullscreen", text(defaults.display.fullscreen)},
                         {"Display", "VSync", text(defaults.display.vsync)},
                         {"Display", "ShowFPS", fps_counter_mode_name(defaults.display.fps_counter)},
                         {"Display", "RunInBackground", text(defaults.display.run_in_background)},
                         {"Rendering", "AnisotropicFiltering", std::to_string(defaults.rendering.anisotropic_filtering)},
                         {"Widescreen", "Enabled", text(defaults.widescreen.enabled)},
                         {"Widescreen", "AspectRatio", "auto"},
                         {"Audio", "Volume", std::to_string(defaults.audio.volume)},
                         {"Controls", "MouseSensitivity", std::to_string(defaults.controls.mouse_sensitivity)}},
                        true);
    if (host_panel.notice.rfind("SAVED", 0u) == 0u) host_panel.notice = "DEFAULTS RESTORED - RESTART TO APPLY ALL";
}

bool video_row_repeats(int row) {
    const VideoRow kind = static_cast<VideoRow>(row);
    return kind == VideoRow::Volume || kind == VideoRow::Sensitivity;
}

void update_video_panel(std::uint32_t pressed) {
    constexpr std::uint32_t kUp = 0x0010u, kDown = 0x0040u, kLeft = 0x0080u, kRight = 0x0020u, kCircle = 0x2000u,
                            kCross = 0x4000u;
    if ((pressed & kUp) != 0u) host_panel.selected = (host_panel.selected + kVideoRowCount - 1) % kVideoRowCount;
    if ((pressed & kDown) != 0u) host_panel.selected = (host_panel.selected + 1) % kVideoRowCount;
    const VideoRow row = static_cast<VideoRow>(host_panel.selected);
    const bool adjustable = row != VideoRow::Defaults && row != VideoRow::Back;
    if (adjustable && (pressed & kLeft) != 0u) step_video_row(-1);
    if (adjustable && (pressed & kRight) != 0u) step_video_row(1);
    if ((pressed & kCross) != 0u) {
        if (row == VideoRow::Back) {
            close_host_panel();
            return;
        }
        if (row == VideoRow::Defaults) reset_video_defaults();
        else step_video_row(1);
    }
    if ((pressed & kCircle) != 0u) close_host_panel();
}

// LEFT / RIGHT held on a stepped row repeat after 400 ms, every 70 ms.
void repeat_video_panel(std::uint32_t held) {
    constexpr std::uint32_t kLeft = 0x0080u, kRight = 0x0020u;
    const std::uint32_t direction = held & (kLeft | kRight);
    const auto now = std::chrono::steady_clock::now();
    if (direction == 0u || direction == (kLeft | kRight) || !video_row_repeats(host_panel.selected)) {
        video_repeat.direction = 0u;
        return;
    }
    if (direction != video_repeat.direction) {
        video_repeat.direction = direction;
        video_repeat.next = now + std::chrono::milliseconds(400);
        return;
    }
    if (now < video_repeat.next) return;
    video_repeat.next = now + std::chrono::milliseconds(70);
    step_video_row(direction == kRight ? 1 : -1);
}

void fill_video_panel(OverlayPanel &panel) {
    const SocomConfiguration &config = socom_configuration();
    panel.visible = true;
    panel.compact = true;
    panel.keep_status_room = true;
    panel.width = 340.0f;
    panel.title = "VIDEO / AUDIO";
    const auto on_off = [](bool value) { return std::string(value ? "ON" : "OFF"); };
    const auto times = [](std::uint32_t value) { return value <= 1u ? std::string("OFF") : std::to_string(value) + "X"; };
    panel.rows = {
        {"DISPLAY MODE", {display_window_fullscreen() ? "FULLSCREEN" : "WINDOW"}},
        {"VSYNC", {on_off(config.display.vsync)}},
        {"WIDESCREEN (HOR+)", {widescreen_setting_text(config)}},
        {"TEXTURE FILTERING", {times(config.rendering.anisotropic_filtering)}},
        {"FPS COUNTER", {fps_counter_label(config.display.fps_counter)}},
        {"PAUSE IN BACKGROUND", {on_off(!config.display.run_in_background)}},
        {"MASTER VOLUME", {std::to_string(config.audio.volume) + "%"}},
        {"MOUSE SENSITIVITY", {std::to_string(config.controls.mouse_sensitivity)}},
        {"RESTORE DEFAULTS", {}},
        {"BACK", {}},
    };
    panel.rows[static_cast<std::size_t>(VideoRow::Volume)].slider = static_cast<int>(config.audio.volume);
    panel.selected = host_panel.selected;
    // The overlay font has no '*': a restart-only row says so when selected.
    const VideoRow selected = static_cast<VideoRow>(host_panel.selected);
    const bool restart_row = selected == VideoRow::Widescreen || selected == VideoRow::Anisotropy;
    if (!host_panel.notice.empty()) panel.status = host_panel.notice;
    else if (config.safe_mode) panel.status = "SAFE MODE: CHANGES ARE NOT SAVED";
    else if (restart_row) panel.status = "APPLIES AFTER A RESTART";
    else if (selected == VideoRow::ShowFps) panel.status = "F9 CYCLES IT - SHIFT+F9 RECORDS A BENCHMARK";
    panel.footer = "< > CHANGE   X SELECT   O BACK";
}

void update_options_panel(std::uint32_t pressed) {
    constexpr std::uint32_t kUp = 0x0010u, kDown = 0x0040u, kCircle = 0x2000u, kCross = 0x4000u;
    const std::vector<OptionsRow> rows = options_rows();
    const int row_count = static_cast<int>(rows.size());
    host_panel.selected = std::clamp(host_panel.selected, 0, row_count - 1);
    if ((pressed & kUp) != 0u) host_panel.selected = (host_panel.selected + row_count - 1) % row_count;
    if ((pressed & kDown) != 0u) host_panel.selected = (host_panel.selected + 1) % row_count;
    if ((pressed & kCross) != 0u) {
        switch (rows[static_cast<std::size_t>(host_panel.selected)]) {
        case OptionsRow::Hud: open_child_panel(HostPanel::Hud); return;
        case OptionsRow::Controls: open_child_panel(HostPanel::Controls); return;
        case OptionsRow::Video: open_child_panel(HostPanel::Video); return;
        case OptionsRow::LookInvert: pending_look_invert_toggle = true; return;
        case OptionsRow::Back: close_host_panel(); return;
        }
    }
    if ((pressed & kCircle) != 0u) close_host_panel();
}

// SAVE GAME / LOAD GAME: one row per slot, then BACK. Overwriting a slot and
// loading (which drops unsaved progress) take a second X.
void update_slot_panel(std::uint32_t pressed) {
    constexpr std::uint32_t kUp = 0x0010u, kDown = 0x0040u, kCircle = 0x2000u, kCross = 0x4000u;
    if (host_panel.waiting) return;
    const bool saving = host_panel.panel == HostPanel::SaveGame;
    const int slot_rows = static_cast<int>(host_panel.slots.size());
    const int row_count = slot_rows + 1;
    const int before = host_panel.selected;
    if ((pressed & kUp) != 0u) host_panel.selected = (host_panel.selected + row_count - 1) % row_count;
    if ((pressed & kDown) != 0u) host_panel.selected = (host_panel.selected + 1) % row_count;
    if (host_panel.selected != before && host_panel.confirm_row >= 0) {
        host_panel.confirm_row = -1;
        host_panel.notice.clear();
    }
    if ((pressed & kCircle) != 0u) {
        if (host_panel.confirm_row >= 0) {
            host_panel.confirm_row = -1;
            host_panel.notice.clear();
        } else {
            close_host_panel();
        }
        return;
    }
    if ((pressed & kCross) == 0u) return;
    if (host_panel.selected >= slot_rows) {
        close_host_panel();
        return;
    }
    const SaveSlotInfo &info = host_panel.slots[static_cast<std::size_t>(host_panel.selected)];
    const std::string name = save_slot_name(info.slot);
    if (!saving && !info.present) {
        host_panel.notice = name + " IS EMPTY";
        return;
    }
    if (info.present && host_panel.confirm_row != host_panel.selected) {
        host_panel.confirm_row = host_panel.selected;
        host_panel.notice = saving ? "OVERWRITE " + name + "?  X YES   O NO"
                                   : "LOAD " + name + "? UNSAVED PROGRESS IS LOST.  X YES   O NO";
        return;
    }
    host_panel.confirm_row = -1;
    host_panel.waiting = true;
    host_panel.notice = saving ? "SAVING..." : "LOADING...";
    request_save_state(saving ? SaveStateAction::Save : SaveStateAction::Load, info.slot);
}

// After the MISSION FAILURE report: X opens these choices, O returns to the
// report (whose own O MAIN MENU / triangle REPLAY MISSION still work).
constexpr int kFailedLoadRow = 0, kFailedRestartRow = 1, kFailedMainMenuRow = 2;
bool mission_failure_handled = false;  // a choice was made; ignore the stale screen
// The mission last played ("p331"), noted when its player actor appears: the
// report itself runs on the front end, whose path reads RUN\UI\default.zdb.
std::string played_mission_file;
std::uint32_t played_mission_actor = 0u;

void update_mission_failed_panel(std::uint32_t pressed) {
    constexpr std::uint32_t kUp = 0x0010u, kDown = 0x0040u, kCircle = 0x2000u, kCross = 0x4000u,
                            kTriangle = 0x1000u;
    constexpr int row_count = kFailedMainMenuRow + 1;
    if (host_panel.waiting) return;
    if ((pressed & kUp) != 0u) host_panel.selected = (host_panel.selected + row_count - 1) % row_count;
    if ((pressed & kDown) != 0u) host_panel.selected = (host_panel.selected + 1) % row_count;
    if ((pressed & kCircle) != 0u) {
        close_host_panel();
        return;
    }
    if ((pressed & kCross) == 0u) return;
    switch (host_panel.selected) {
    case kFailedLoadRow: {
        const int slot = host_panel.last_slot;
        if (slot < 0) {
            host_panel.notice = "NO SAVES YET";
            return;
        }
        host_panel.waiting = true;
        host_panel.notice = "LOADING " + save_slot_name(slot) + "...";
        request_save_state(SaveStateAction::Load, slot);
        return;
    }
    case kFailedRestartRow: {
        // The mission-start snapshot of this mission restarts it in place; the
        // report's own triangle (REPLAY MISSION) goes back to the briefing.
        const SaveSlotInfo start = read_save_slot_info(save_states_path, kAutoSaveSlot);
        if (start.present && !played_mission_file.empty() && start.mission_file == played_mission_file) {
            host_panel.waiting = true;
            host_panel.notice = "RESTARTING...";
            request_save_state(SaveStateAction::Load, kAutoSaveSlot);
            return;
        }
        close_all_host_panels();
        mission_failure_handled = true;
        force_game_button(kTriangle, 6u);
        return;
    }
    default:
        // The report's own circle: MAIN MENU.
        close_all_host_panels();
        mission_failure_handled = true;
        force_game_button(kCircle, 6u);
        return;
    }
}

// ---------------------------------------------------------------------------
// MODS > GAMEPLAY: gameplay modifiers. Rows follow the requested layout
// (PLAYER / TEAMMATE / ENEMIES sections, then RESET GAMEPLAY and BACK). LEFT /
// RIGHT (D-pad, arrows, left stick) step a slider by 5% -- held, they repeat --
// and flip a toggle; X flips toggles and runs RESET / BACK; DEL resets the row;
// O backs out. A click on a bar sets that value. Every change is saved at once.
enum class ModRowKind { Header, Slider, Toggle, Reset, Back };
struct ModRow {
    ModRowKind kind;
    const char *label;
    int GameplayMods::*percent;
    bool GameplayMods::*toggle;
};
constexpr std::array<ModRow, 13> kModRows{{
    {ModRowKind::Header, "PLAYER", nullptr, nullptr},
    {ModRowKind::Slider, "PLAYER HEALTH", &GameplayMods::player_health, nullptr},
    {ModRowKind::Slider, "PLAYER DAMAGE", &GameplayMods::player_damage, nullptr},
    {ModRowKind::Toggle, "AIM ASSIST", nullptr, &GameplayMods::aim_assist},
    {ModRowKind::Header, "TEAMMATE", nullptr, nullptr},
    {ModRowKind::Slider, "TEAMMATE HEALTH", &GameplayMods::teammate_health, nullptr},
    {ModRowKind::Slider, "TEAMMATE DAMAGE", &GameplayMods::teammate_damage, nullptr},
    {ModRowKind::Toggle, "SECOND OPERATOR", nullptr, &GameplayMods::second_operator},
    {ModRowKind::Header, "ENEMIES", nullptr, nullptr},
    {ModRowKind::Slider, "ENEMY HEALTH", &GameplayMods::enemy_health, nullptr},
    {ModRowKind::Slider, "ENEMY DAMAGE", &GameplayMods::enemy_damage, nullptr},
    {ModRowKind::Reset, "RESET GAMEPLAY", nullptr, nullptr},
    {ModRowKind::Back, "BACK", nullptr, nullptr},
}};
constexpr int kModRowCount = static_cast<int>(kModRows.size());

int next_mod_row(int row, int step) {
    for (int count = 0; count < kModRowCount; ++count) {
        row = (row + step + kModRowCount) % kModRowCount;
        if (kModRows[static_cast<std::size_t>(row)].kind != ModRowKind::Header) return row;
    }
    return row;
}

struct ModsRepeat {
    std::uint32_t direction{};  // LEFT / RIGHT held
    std::chrono::steady_clock::time_point next{};
} mods_repeat;

void mods_changed(const char *notice = "") {
    save_gameplay_mods();
    host_panel.notice = notice;
}

void step_mod_row(int direction) {
    const ModRow &row = kModRows[static_cast<std::size_t>(host_panel.selected)];
    if (row.kind == ModRowKind::Slider) {
        int &value = gameplay_mods.*row.percent;
        const int before = value;
        if (direction > 0) value = value < 5 ? 5 : value + 5;
        else value = value <= 5 ? 1 : value - 5;
        value = clamp_mod_percent(value);
        if (value != before) mods_changed();
    } else if (row.kind == ModRowKind::Toggle) {
        bool &value = gameplay_mods.*row.toggle;
        value = !value;
        mods_changed(row.toggle == &GameplayMods::second_operator ? "SECOND OPERATOR APPLIES FROM THE NEXT MISSION" : "");
    }
}

void reset_mod_row(int index) {
    const ModRow &row = kModRows[static_cast<std::size_t>(index)];
    const GameplayMods defaults;
    if (row.kind == ModRowKind::Slider) gameplay_mods.*row.percent = defaults.*row.percent;
    else if (row.kind == ModRowKind::Toggle) gameplay_mods.*row.toggle = defaults.*row.toggle;
    else return;
    mods_changed();
}

void update_gameplay_panel(std::uint32_t pressed) {
    constexpr std::uint32_t kUp = 0x0010u, kDown = 0x0040u, kLeft = 0x0080u, kRight = 0x0020u, kCircle = 0x2000u,
                            kCross = 0x4000u, kSquare = 0x8000u;
    if (kModRows[static_cast<std::size_t>(host_panel.selected)].kind == ModRowKind::Header)
        host_panel.selected = next_mod_row(host_panel.selected, 1);
    if ((pressed & kUp) != 0u) host_panel.selected = next_mod_row(host_panel.selected, -1);
    if ((pressed & kDown) != 0u) host_panel.selected = next_mod_row(host_panel.selected, 1);
    if ((pressed & kLeft) != 0u) step_mod_row(-1);
    if ((pressed & kRight) != 0u) step_mod_row(1);
    if ((pressed & (kSquare | kHostMenuClear)) != 0u) reset_mod_row(host_panel.selected);
    if ((pressed & kCross) != 0u) {
        const ModRow &row = kModRows[static_cast<std::size_t>(host_panel.selected)];
        if (row.kind == ModRowKind::Toggle) step_mod_row(1);
        else if (row.kind == ModRowKind::Reset) {
            gameplay_mods = GameplayMods{};
            mods_changed("GAMEPLAY RESTORED: ORIGINAL GAME");
        } else if (row.kind == ModRowKind::Back) {
            close_host_panel();
            return;
        }
    }
    if ((pressed & kCircle) != 0u) close_host_panel();
}

// LEFT / RIGHT held on a slider repeat after 400 ms, every 60 ms.
void repeat_mods_panel(std::uint32_t held) {
    constexpr std::uint32_t kLeft = 0x0080u, kRight = 0x0020u;
    const std::uint32_t direction = held & (kLeft | kRight);
    const auto now = std::chrono::steady_clock::now();
    if (direction == 0u || direction == (kLeft | kRight) ||
        kModRows[static_cast<std::size_t>(host_panel.selected)].kind != ModRowKind::Slider) {
        mods_repeat.direction = 0u;
        return;
    }
    if (direction != mods_repeat.direction) {
        mods_repeat.direction = direction;
        mods_repeat.next = now + std::chrono::milliseconds(400);
        return;
    }
    if (now < mods_repeat.next) return;
    mods_repeat.next = now + std::chrono::milliseconds(60);
    step_mod_row(direction == kRight ? 1 : -1);
}

// "MODS: PLAYER DMG 1%  ENEMY HP 150%" -- the GAMEPLAY values that are not
// the original game's, short enough for a toast.
std::string gameplay_mods_summary() {
    const GameplayMods &m = gameplay_mods;
    std::string text = "MODS:";
    const auto add = [&](const char *label, int value) {
        if (value != 100) text += std::string(" ") + label + " " + std::to_string(value) + "%";
    };
    add("PLAYER HP", m.player_health);
    add("PLAYER DMG", m.player_damage);
    add("TEAM HP", m.teammate_health);
    add("TEAM DMG", m.teammate_damage);
    add("ENEMY HP", m.enemy_health);
    add("ENEMY DMG", m.enemy_damage);
    if (!m.aim_assist) text += " NO AIM ASSIST";
    if (!m.second_operator) text += " SOLO";
    if (text.size() > 56u) text = text.substr(0u, 54u) + "..";
    return text;
}

// MODS > INSTALLED MODS: the mods\ folder as the next start will load it.
// X turns the selected mod on or off, LEFT / RIGHT move it earlier / later in
// the load order (later wins), UNDO restores the list before the last change
// (config\mods.ini.bak). Everything applies at the next start.
// Upper case, limited to the overlay font (socom_fps_overlay.cpp): '_' reads
// as '-', other missing glyphs as a space.
std::string upper_text(std::string text) {
    static constexpr std::string_view kGlyphs = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ :-/.><^()!+=\\,?%";
    for (char &ch : text) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        if (ch == '_') ch = '-';
        else if (kGlyphs.find(ch) == std::string_view::npos) ch = ' ';
    }
    return text;
}

void update_mod_list_panel(std::uint32_t pressed) {
    constexpr std::uint32_t kUp = 0x0010u, kDown = 0x0040u, kLeft = 0x0080u, kRight = 0x0020u, kCircle = 0x2000u,
                            kCross = 0x4000u;
    const std::vector<ModInfo> mods = mods_pending_list();
    const int count = static_cast<int>(mods.size());
    const int undo_row = count;
    const int back_row = count + 1;
    const int row_count = count + 2;
    if ((pressed & kUp) != 0u) host_panel.selected = (host_panel.selected + row_count - 1) % row_count;
    if ((pressed & kDown) != 0u) host_panel.selected = (host_panel.selected + 1) % row_count;
    std::string error;
    const auto saved = [&](bool ok) {
        host_panel.notice = ok ? "SAVED - RESTART THE GAME TO APPLY" : "NOT SAVED: " + upper_text(error);
    };
    if (host_panel.selected < count && (pressed & (kLeft | kRight)) != 0u) {
        const int delta = (pressed & kLeft) != 0u ? -1 : 1;
        const std::string id = mods[static_cast<std::size_t>(host_panel.selected)].id;
        saved(mods_move(id, delta, &error));
        host_panel.selected = std::clamp(host_panel.selected + delta, 0, count - 1);
    }
    if ((pressed & kCross) != 0u) {
        if (host_panel.selected == back_row) {
            close_host_panel();
            return;
        }
        if (host_panel.selected == undo_row) {
            saved(mods_rollback(&error));
        } else if (host_panel.selected < count) {
            const ModInfo &mod = mods[static_cast<std::size_t>(host_panel.selected)];
            saved(mods_set_enabled(mod.id, !mod.enabled, &error));
        }
    }
    if ((pressed & kCircle) != 0u) close_host_panel();
}

void fill_mod_list_panel(OverlayPanel &panel) {
    panel.visible = true;
    panel.compact = true;
    panel.width = 400.0f;
    panel.title = "INSTALLED MODS";
    const ModLoadReport &report = mods_report();
    const std::vector<ModInfo> mods = mods_pending_list();
    for (const ModInfo &mod : mods) {
        std::string state = mod.enabled ? "ON" : "OFF";
        if (mod.enabled && !mod.problem.empty()) state = "ERROR";
        std::string label = upper_text(mod.name);
        if (label.size() > 30u) label = label.substr(0u, 28u) + "..";
        panel.rows.push_back({label, {state}});
    }
    panel.rows.push_back({"UNDO LAST CHANGE", {}});
    panel.rows.push_back({"BACK", {}});
    panel.selected = host_panel.selected;
    if (!host_panel.notice.empty()) {
        panel.status = host_panel.notice;
    } else if (report.safe_mode) {
        panel.status = "SAFE MODE: MODS ARE NOT LOADED";
    } else if (mods.empty()) {
        panel.status = "NO MODS INSTALLED (SEE README.MD)";
    } else if (host_panel.selected < static_cast<int>(mods.size())) {
        const ModInfo &mod = mods[static_cast<std::size_t>(host_panel.selected)];
        std::string detail = upper_text(mod.id + " " + mod.version + " - " + mod.license);
        if (!mod.problem.empty()) detail = upper_text(mod.problem);
        if (detail.size() > 60u) detail = detail.substr(0u, 58u) + "..";
        panel.status = detail;
    }
    panel.footer = "X ON/OFF   < > LOAD ORDER   O BACK";
}

void fill_gameplay_panel(OverlayPanel &panel) {
    panel.visible = true;
    panel.compact = true;
    panel.keep_status_room = true;
    panel.width = 340.0f;
    panel.title = "GAMEPLAY";
    for (const ModRow &row : kModRows) {
        OverlayRow line{row.label, {}};
        switch (row.kind) {
        case ModRowKind::Header: line.header = true; break;
        case ModRowKind::Slider: {
            const int value = gameplay_mods.*row.percent;
            line.slider = value;
            line.values = {std::to_string(value) + "%"};
            break;
        }
        case ModRowKind::Toggle: line.values = {gameplay_mods.*row.toggle ? "ON" : "OFF"}; break;
        default: break;
        }
        panel.rows.push_back(std::move(line));
    }
    panel.selected = host_panel.selected;
    panel.status = host_panel.notice.empty() && gameplay_mods_vanilla() ? "ALL ORIGINAL (VANILLA)" : host_panel.notice;
    panel.footer = "< > ADJUST   X SELECT   DEL DEFAULT   O BACK";
}

// ---------------------------------------------------------------------------
// MODS > UI / DISPLAY. RESOLUTION (the final image), INTERNAL RESOLUTION SCALE
// (the 3D render size, 1x = the game's own 480x272) and ANTI-ALIASING are
// staged and take effect on APPLY: the window takes the output size at once,
// the render targets are rebuilt between two frames by
// serve_display_reconfigure() (or after a restart when that is refused).
// FULLSCREEN, HUD STYLE and the CROSSHAIR rows are saved and shown at once;
// DRAW DISTANCE is saved at once and used from the next mission start
// (socom_draw_distance.inc).
enum class DisplayRow {
    Resolution, Fullscreen, Scale, AntiAliasing, DrawDistance, HudStyle,
    Crosshair, CrosshairColor, CrosshairSize, CrosshairOpacity, CrosshairSpread, CrosshairOutline,
    Apply, Reset, Back, Count
};
constexpr int kDisplayRowCount = static_cast<int>(DisplayRow::Count);

struct DisplayChoice {
    std::uint32_t output_width{};   // 0 x 0: Auto
    std::uint32_t output_height{};
    std::uint32_t scale{3u};
    bool anti_aliasing{};
    bool operator==(const DisplayChoice &) const = default;
};

// The defaults RESET UI / DISPLAY restores (socom_config.hpp's).
DisplayChoice default_display_choice() {
    const SocomConfiguration defaults;
    return {defaults.display.output_width, defaults.display.output_height, defaults.rendering.internal_scale,
            defaults.rendering.msaa > 1u};
}

DisplayChoice current_display_choice() {
    const SocomConfiguration &config = socom_configuration();
    return {config.display.output_width, config.display.output_height, config.rendering.internal_scale,
            config.rendering.msaa > 1u};
}

DisplayChoice display_pending;
constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 5> kOutputResolutions{{
    {0u, 0u}, {854u, 480u}, {1280u, 720u}, {1920u, 1080u}, {2560u, 1440u}}};

std::string output_resolution_label(std::uint32_t width, std::uint32_t height) {
    if (width == 0u || height == 0u) return "AUTO";
    return std::to_string(width) + "X" + std::to_string(height);
}

InternalResolutionDimensions display_internal_size(std::uint32_t scale) {
    RenderingConfiguration next = socom_configuration().rendering;
    next.internal_resolution_mode = InternalResolutionMode::Scale;
    next.internal_scale = scale;
    return resolve_internal_resolution(next);
}

void set_display_notice(std::string text) {
    if (host_panel.panel == HostPanel::ModsDisplay || host_panel.panel == HostPanel::Mods) host_panel.notice = std::move(text);
}

// APPLY (also DISPLAYCFG and the resets): saved, then the window resized and
// the render targets rebuilt at the next frame boundary outside a mission.
void apply_display_choice(const DisplayChoice &choice) {
    std::string error;
    const std::string samples = std::to_string(choice.anti_aliasing ? kAntiAliasingOnSamples : 1u);
    if (!update_player_settings({{"Display", "OutputResolution", output_resolution_text(choice.output_width,
                                                                                      choice.output_height)},
                                 {"Rendering", "InternalResolutionMode", "Scale"},
                                 {"Rendering", "InternalScale", std::to_string(choice.scale)},
                                 {"Rendering", "MSAA", samples}},
                                &error)) {
        std::transform(error.begin(), error.end(), error.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
        set_display_notice("NOT SAVED: " + error);
        return;
    }
    display_window_set_output_size(choice.output_width, choice.output_height);
    const SocomConfiguration &config = socom_configuration();
    const InternalResolutionDimensions target = resolve_internal_resolution(config.rendering);
    ge_gpu_backend_request_reconfigure(target.width, target.height, config.rendering.msaa);
    std::cerr << "[display] apply output=" << output_resolution_text(choice.output_width, choice.output_height)
              << " internal=" << target.width << "x" << target.height << " msaa=" << config.rendering.msaa << "\n";
    set_display_notice("APPLYING...");
}

void save_display_settings(std::initializer_list<SettingUpdate> updates) {
    std::string error;
    if (!update_player_settings(updates, &error)) {
        std::transform(error.begin(), error.end(), error.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
        set_display_notice("NOT SAVED: " + error);
        return;
    }
    set_display_notice("SAVED");
}

void save_interface_setting(const char *key, const std::string &value) { save_display_settings({{"Interface", key, value}}); }

// DRAW DISTANCE steps; a value typed in settings.ini between two steps moves
// to the neighbouring step.
constexpr std::array<float, 6> kDrawDistanceSteps{1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f};

float step_draw_distance(float current, int direction) {
    constexpr float kTolerance = 0.01f;
    const std::size_t count = kDrawDistanceSteps.size();
    if (direction > 0) {
        for (const float step : kDrawDistanceSteps)
            if (step > current + kTolerance) return step;
        return kDrawDistanceSteps.front();
    }
    for (std::size_t i = count; i-- > 0u;)
        if (kDrawDistanceSteps[i] < current - kTolerance) return kDrawDistanceSteps[i];
    return kDrawDistanceSteps.back();
}

std::string draw_distance_label(float factor) {
    return factor <= kDrawDistanceMin + 0.001f ? std::string("ORIGINAL") : draw_distance_text(factor) + "X";
}

void save_draw_distance(float factor) { save_display_settings({{"Rendering", "DrawDistance", draw_distance_text(factor)}}); }

const char *crosshair_style_label(CrosshairStyle style) {
    switch (style) {
    case CrosshairStyle::Dot: return "DOT";
    case CrosshairStyle::Cross: return "CROSS";
    case CrosshairStyle::CrossDot: return "CROSS + DOT";
    case CrosshairStyle::Circle: return "CIRCLE";
    case CrosshairStyle::CircleDot: return "CIRCLE + DOT";
    case CrosshairStyle::TShape: return "T";
    case CrosshairStyle::Chevron: return "CHEVRON";
    default: return "ORIGINAL";
    }
}

// The game's reticle orange (255,170,0, measured) is ORIGINAL.
void crosshair_rgb(CrosshairColor color, std::uint8_t &r, std::uint8_t &g, std::uint8_t &b) {
    static constexpr std::uint8_t kColors[][3] = {{0xFF, 0xAA, 0x00}, {0xFF, 0xFF, 0xFF}, {0x50, 0xFF, 0x50},
                                                  {0xFF, 0x40, 0x40}, {0x00, 0xE6, 0xFF}, {0xFF, 0xF0, 0x00},
                                                  {0xFF, 0x40, 0xFF}};
    const std::size_t index = std::min<std::size_t>(static_cast<std::size_t>(color), std::size(kColors) - 1u);
    r = kColors[index][0];
    g = kColors[index][1];
    b = kColors[index][2];
}

template <typename Enum>
Enum cycle_enum(Enum value, int direction) {
    const int count = static_cast<int>(Enum::Count);
    return static_cast<Enum>((static_cast<int>(value) + count + (direction < 0 ? -1 : 1)) % count);
}

void reset_display_settings() {
    const SocomConfiguration defaults;
    if (display_window_fullscreen() != defaults.display.fullscreen) display_window_set_fullscreen(defaults.display.fullscreen);
    save_display_settings({{"Display", "Fullscreen", defaults.display.fullscreen ? "true" : "false"},
                           {"Rendering", "DrawDistance", draw_distance_text(defaults.rendering.draw_distance)},
                           {"Interface", "HudStyle", hud_style_name(defaults.ui.hud_style)},
                           {"Interface", "Crosshair", crosshair_style_name(defaults.ui.crosshair)},
                           {"Interface", "CrosshairColor", crosshair_color_name(defaults.ui.crosshair_color)},
                           {"Interface", "CrosshairSize", std::to_string(defaults.ui.crosshair_size)},
                           {"Interface", "CrosshairOpacity", std::to_string(defaults.ui.crosshair_opacity)},
                           {"Interface", "CrosshairSpread", defaults.ui.crosshair_dynamic ? "Dynamic" : "Static"},
                           {"Interface", "CrosshairOutline", defaults.ui.crosshair_outline ? "true" : "false"}});
    display_pending = default_display_choice();
    apply_display_choice(display_pending);
}

// At the end of the vblank, after the present: a staged internal resolution /
// MSAA change is carried out, never during a mission (the menu is on the main
// menu; DISPLAYCFG may come at any time).
void serve_display_reconfigure(const psprecomp::GuestMemory &memory) {
    if (!ge_gpu_backend_reconfigure_pending() || memory.load32(kLocalPlayerActorPointer) != 0u) return;
    std::string detail;
    switch (ge_gpu_backend_apply_pending_reconfigure(detail)) {
    case GeGpuReconfigureResult::Applied:
    case GeGpuReconfigureResult::Unchanged:
        set_display_notice("APPLIED");
        std::cerr << "[display] applied " << detail << "\n";
        break;
    case GeGpuReconfigureResult::Failed:
        set_display_notice("SAVED - RESTART THE GAME TO APPLY");
        std::cerr << "[display] reconfigure refused: " << detail << "\n";
        break;
    case GeGpuReconfigureResult::None: break;
    }
}

// Control channel DISPLAYCFG: output=Auto|WxH scale=N aa=on|off fullscreen=on|off
// drawdistance=1..8 fpscounter=off|fps|full and the [Interface] keys crosshair=
// crosshaircolor= crosshairsize= crosshairopacity= crosshairspread=
// crosshairoutline= (values as in settings.ini).
void serve_display_config_request() {
    if (control_display_config_request.empty()) return;
    std::istringstream tokens(control_display_config_request);
    control_display_config_request.clear();
    DisplayChoice choice = current_display_choice();
    std::string token;
    while (tokens >> token) {
        const std::size_t equals = token.find('=');
        if (equals == std::string::npos) continue;
        std::string key = token.substr(0u, equals);
        std::string value = token.substr(equals + 1u);
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (key == "output") {
            const std::size_t x = value.find('x');
            if (value == "auto") choice.output_width = choice.output_height = 0u;
            else if (x != std::string::npos) {
                choice.output_width = static_cast<std::uint32_t>(std::strtoul(value.substr(0u, x).c_str(), nullptr, 10));
                choice.output_height = static_cast<std::uint32_t>(std::strtoul(value.substr(x + 1u).c_str(), nullptr, 10));
            }
        } else if (key == "scale") {
            choice.scale = std::clamp(static_cast<std::uint32_t>(std::strtoul(value.c_str(), nullptr, 10)), 1u, 8u);
        } else if (key == "aa") {
            choice.anti_aliasing = value == "on" || value == "1" || value == "true";
        } else if (key == "fullscreen") {
            const bool fullscreen = value == "on" || value == "1" || value == "true";
            display_window_set_fullscreen(fullscreen);
            save_display_settings({{"Display", "Fullscreen", fullscreen ? "true" : "false"}});
        } else if (key == "drawdistance") {
            save_display_settings({{"Rendering", "DrawDistance", value}});
        } else if (key == "fpscounter" || key == "showfps") {
            save_display_settings({{"Display", "ShowFPS", value}});
        } else if (key.rfind("crosshair", 0u) == 0u) {
            static constexpr std::pair<std::string_view, const char *> kKeys[] = {
                {"crosshair", "Crosshair"}, {"crosshaircolor", "CrosshairColor"}, {"crosshairsize", "CrosshairSize"},
                {"crosshairopacity", "CrosshairOpacity"}, {"crosshairspread", "CrosshairSpread"},
                {"crosshairoutline", "CrosshairOutline"}};
            for (const auto &[name, ini_key] : kKeys)
                if (key == name) save_interface_setting(ini_key, value);
        }
    }
    display_pending = choice;
    apply_display_choice(choice);
}

void step_display_row(int direction) {
    const SocomConfiguration &config = socom_configuration();
    switch (static_cast<DisplayRow>(host_panel.selected)) {
    case DisplayRow::Resolution: {
        int index = -1;
        for (std::size_t i = 0u; i < kOutputResolutions.size(); ++i)
            if (kOutputResolutions[i].first == display_pending.output_width &&
                kOutputResolutions[i].second == display_pending.output_height)
                index = static_cast<int>(i);
        const int count = static_cast<int>(kOutputResolutions.size());
        index = index < 0 ? 0 : (index + count + (direction < 0 ? -1 : 1)) % count;
        display_pending.output_width = kOutputResolutions[static_cast<std::size_t>(index)].first;
        display_pending.output_height = kOutputResolutions[static_cast<std::size_t>(index)].second;
        break;
    }
    case DisplayRow::Scale: {
        const std::uint32_t scale = std::clamp(display_pending.scale, 1u, kMenuInternalScaleMax);
        display_pending.scale = direction < 0 ? (scale == 1u ? kMenuInternalScaleMax : scale - 1u)
                                              : (scale == kMenuInternalScaleMax ? 1u : scale + 1u);
        break;
    }
    case DisplayRow::AntiAliasing: display_pending.anti_aliasing = !display_pending.anti_aliasing; break;
    case DisplayRow::DrawDistance: save_draw_distance(step_draw_distance(config.rendering.draw_distance, direction)); return;
    case DisplayRow::Fullscreen: {
        const bool fullscreen = !display_window_fullscreen();
        display_window_set_fullscreen(fullscreen);
        save_display_settings({{"Display", "Fullscreen", fullscreen ? "true" : "false"}});
        return;
    }
    case DisplayRow::HudStyle: set_display_notice("MORE HUD STYLES COME IN A LATER UPDATE"); return;
    case DisplayRow::Crosshair:
        save_interface_setting("Crosshair", crosshair_style_name(cycle_enum(config.ui.crosshair, direction)));
        return;
    case DisplayRow::CrosshairColor:
        save_interface_setting("CrosshairColor", crosshair_color_name(cycle_enum(config.ui.crosshair_color, direction)));
        return;
    case DisplayRow::CrosshairSize:
        save_interface_setting("CrosshairSize", std::to_string(std::clamp(
            static_cast<int>(config.ui.crosshair_size) + 25 * (direction < 0 ? -1 : 1), 50, 200)));
        return;
    case DisplayRow::CrosshairOpacity:
        save_interface_setting("CrosshairOpacity", std::to_string(std::clamp(
            static_cast<int>(config.ui.crosshair_opacity) + 10 * (direction < 0 ? -1 : 1), 20, 100)));
        return;
    case DisplayRow::CrosshairSpread:
        save_interface_setting("CrosshairSpread", config.ui.crosshair_dynamic ? "Static" : "Dynamic");
        return;
    case DisplayRow::CrosshairOutline:
        save_interface_setting("CrosshairOutline", config.ui.crosshair_outline ? "false" : "true");
        return;
    default: return;
    }
    host_panel.notice.clear();
}

void update_display_panel(std::uint32_t pressed) {
    constexpr std::uint32_t kUp = 0x0010u, kDown = 0x0040u, kLeft = 0x0080u, kRight = 0x0020u, kCircle = 0x2000u,
                            kCross = 0x4000u, kSquare = 0x8000u;
    if ((pressed & kUp) != 0u) host_panel.selected = (host_panel.selected + kDisplayRowCount - 1) % kDisplayRowCount;
    if ((pressed & kDown) != 0u) host_panel.selected = (host_panel.selected + 1) % kDisplayRowCount;
    const DisplayRow row = static_cast<DisplayRow>(host_panel.selected);
    const bool setting = row < DisplayRow::Apply;
    if (setting && (pressed & kLeft) != 0u) step_display_row(-1);
    if (setting && (pressed & kRight) != 0u) step_display_row(1);
    if (setting && (pressed & (kSquare | kHostMenuClear)) != 0u) {
        const DisplayChoice defaults = default_display_choice();
        if (row == DisplayRow::Resolution) {
            display_pending.output_width = defaults.output_width;
            display_pending.output_height = defaults.output_height;
        } else if (row == DisplayRow::Scale) {
            display_pending.scale = defaults.scale;
        } else if (row == DisplayRow::AntiAliasing) {
            display_pending.anti_aliasing = defaults.anti_aliasing;
        } else {
            const InterfaceConfiguration ui;
            switch (row) {
            case DisplayRow::DrawDistance: save_draw_distance(RenderingConfiguration{}.draw_distance); break;
            case DisplayRow::Crosshair: save_interface_setting("Crosshair", crosshair_style_name(ui.crosshair)); break;
            case DisplayRow::CrosshairColor:
                save_interface_setting("CrosshairColor", crosshair_color_name(ui.crosshair_color));
                break;
            case DisplayRow::CrosshairSize: save_interface_setting("CrosshairSize", std::to_string(ui.crosshair_size)); break;
            case DisplayRow::CrosshairOpacity:
                save_interface_setting("CrosshairOpacity", std::to_string(ui.crosshair_opacity));
                break;
            case DisplayRow::CrosshairSpread:
                save_interface_setting("CrosshairSpread", ui.crosshair_dynamic ? "Dynamic" : "Static");
                break;
            case DisplayRow::CrosshairOutline:
                save_interface_setting("CrosshairOutline", ui.crosshair_outline ? "true" : "false");
                break;
            default: break;
            }
        }
    }
    if ((pressed & kCross) != 0u) {
        if (setting) step_display_row(1);
        else if (row == DisplayRow::Apply) apply_display_choice(display_pending);
        else if (row == DisplayRow::Reset) reset_display_settings();
        else {
            close_host_panel();
            return;
        }
    }
    if ((pressed & kCircle) != 0u) close_host_panel();
}

void fill_display_panel(OverlayPanel &panel) {
    const SocomConfiguration &config = socom_configuration();
    const DisplayChoice current = current_display_choice();
    panel.visible = true;
    panel.compact = true;
    panel.keep_status_room = true;
    panel.width = 360.0f;
    panel.title = "UI / DISPLAY";
    // A staged value not applied yet ends with '<'.
    const auto staged = [](bool changed) { return std::string(changed ? " <" : ""); };
    const InternalResolutionDimensions internal = display_internal_size(display_pending.scale);
    const bool resolution_changed = display_pending.output_width != current.output_width ||
                                    display_pending.output_height != current.output_height;
    panel.rows = {
        {"RESOLUTION", {output_resolution_label(display_pending.output_width, display_pending.output_height) +
                        staged(resolution_changed)}},
        {"FULLSCREEN", {display_window_fullscreen() ? "ON" : "OFF"}},
        {"INTERNAL RESOLUTION SCALE", {std::to_string(display_pending.scale) + "X  " + std::to_string(internal.width) +
                                       "X" + std::to_string(internal.height) +
                                       staged(display_pending.scale != current.scale)}},
        {"ANTI-ALIASING", {std::string(display_pending.anti_aliasing ? "ON" : "OFF") +
                           staged(display_pending.anti_aliasing != current.anti_aliasing)}},
        {"DRAW DISTANCE", {draw_distance_label(config.rendering.draw_distance)}},
        {"HUD STYLE", {"ORIGINAL"}},
        {"CROSSHAIR", {crosshair_style_label(config.ui.crosshair)}},
        {"CROSSHAIR COLOR", {upper_text(crosshair_color_name(config.ui.crosshair_color))}},
        {"CROSSHAIR SIZE", {std::to_string(config.ui.crosshair_size) + "%"}},
        {"CROSSHAIR OPACITY", {std::to_string(config.ui.crosshair_opacity) + "%"}},
        {"CROSSHAIR SPREAD", {config.ui.crosshair_dynamic ? "DYNAMIC" : "STATIC"}},
        {"CROSSHAIR OUTLINE", {config.ui.crosshair_outline ? "ON" : "OFF"}},
        {"APPLY", {display_pending == current ? "" : "CHANGES PENDING"}},
        {"RESET UI / DISPLAY", {}},
        {"BACK", {}},
    };
    panel.selected = host_panel.selected;
    if (!host_panel.notice.empty()) {
        panel.status = host_panel.notice;
    } else if (config.safe_mode) {
        panel.status = "SAFE MODE: CHANGES ARE NOT SAVED";
    } else {
        switch (static_cast<DisplayRow>(host_panel.selected)) {
        case DisplayRow::Resolution: panel.status = "SIZE OF THE FINAL IMAGE - AUTO FOLLOWS THE WINDOW"; break;
        case DisplayRow::Scale: panel.status = "3D RENDER SIZE - 1X IS THE ORIGINAL 480X272"; break;
        case DisplayRow::AntiAliasing: panel.status = "SMOOTHER EDGES (MSAA 4X)"; break;
        case DisplayRow::DrawDistance: panel.status = "HOW FAR MISSIONS ARE DRAWN - FROM THE NEXT MISSION START"; break;
        case DisplayRow::Fullscreen: panel.status = "BORDERLESS FULLSCREEN - ALT+ENTER OR F11 ALSO TOGGLE IT"; break;
        case DisplayRow::HudStyle: panel.status = "MORE HUD STYLES COME IN A LATER UPDATE"; break;
        case DisplayRow::Crosshair: panel.status = "ORIGINAL KEEPS THE GAME'S RETICLE"; break;
        case DisplayRow::CrosshairColor:
        case DisplayRow::CrosshairSize:
        case DisplayRow::CrosshairOpacity:
        case DisplayRow::CrosshairOutline:
            panel.status = config.ui.crosshair == CrosshairStyle::Original ? "SHAPES THE PC CROSSHAIRS (NOT ORIGINAL)" : "";
            break;
        case DisplayRow::CrosshairSpread:
            panel.status = "DYNAMIC OPENS LIKE THE GAME'S RETICLE WHEN MOVING OR FIRING";
            break;
        default: break;
        }
    }
    panel.footer = "< > CHANGE   X SELECT   DEL DEFAULT   O BACK";
}

// MODS: GAMEPLAY >, UI / DISPLAY >, INSTALLED MODS >, RESET ALL MODS, BACK.
enum class ModsRootRow { Gameplay, Display, Installed, ResetAll, Back, Count };
constexpr int kModsRootRowCount = static_cast<int>(ModsRootRow::Count);

void open_display_panel() {
    display_pending = current_display_choice();
    open_child_panel(HostPanel::ModsDisplay);
}

void update_mods_root_panel(std::uint32_t pressed) {
    constexpr std::uint32_t kUp = 0x0010u, kDown = 0x0040u, kCircle = 0x2000u, kCross = 0x4000u;
    const int before = host_panel.selected;
    if ((pressed & kUp) != 0u) host_panel.selected = (host_panel.selected + kModsRootRowCount - 1) % kModsRootRowCount;
    if ((pressed & kDown) != 0u) host_panel.selected = (host_panel.selected + 1) % kModsRootRowCount;
    if (host_panel.selected != before && host_panel.confirm_row >= 0) {
        host_panel.confirm_row = -1;
        host_panel.notice.clear();
    }
    if ((pressed & kCircle) != 0u) {
        if (host_panel.confirm_row >= 0) {
            host_panel.confirm_row = -1;
            host_panel.notice.clear();
        } else {
            close_host_panel();
        }
        return;
    }
    if ((pressed & kCross) == 0u) return;
    switch (static_cast<ModsRootRow>(host_panel.selected)) {
    case ModsRootRow::Gameplay:
        open_child_panel(HostPanel::ModsGameplay);
        host_panel.selected = next_mod_row(0, 1);
        return;
    case ModsRootRow::Display: open_display_panel(); return;
    case ModsRootRow::Installed: open_child_panel(HostPanel::ModList); return;
    case ModsRootRow::ResetAll:
        if (host_panel.confirm_row != host_panel.selected) {
            host_panel.confirm_row = host_panel.selected;
            host_panel.notice = "RESET GAMEPLAY AND UI / DISPLAY?  X YES   O NO";
            return;
        }
        host_panel.confirm_row = -1;
        gameplay_mods = GameplayMods{};
        save_gameplay_mods();
        reset_display_settings();
        host_panel.notice = "ALL MODS RESET TO THE ORIGINAL GAME";
        return;
    default: close_host_panel(); return;
    }
}

void fill_mods_root_panel(OverlayPanel &panel) {
    panel.visible = true;
    panel.compact = true;
    panel.width = 340.0f;
    panel.title = "MODS";
    const ModLoadReport &report = mods_report();
    const auto active =
        std::count_if(report.mods.begin(), report.mods.end(), [](const ModInfo &mod) { return mod.active; });
    const DisplayChoice current = current_display_choice();
    panel.rows = {
        {"GAMEPLAY", {gameplay_mods_vanilla() ? "ORIGINAL >" : "MODIFIED >"}},
        {"UI / DISPLAY", {output_resolution_label(current.output_width, current.output_height) + "  " +
                          std::to_string(current.scale) + "X >"}},
        {"INSTALLED MODS", {std::to_string(active) + "/" + std::to_string(report.mods.size()) + " ACTIVE >"}},
        {"RESET ALL MODS", {}},
        {"BACK", {}},
    };
    panel.selected = host_panel.selected;
    panel.status = host_panel.notice;
    panel.footer = "X SELECT   O BACK";
}

// Where the CONTROLS table sits over Settings > CONTROLLER LAYOUT: the area of
// the PSP picture and its COMMON / ONLINE CONTROLS labels (PSP pixels).
void place_over_controller_layout(OverlayPanel &panel) {
    panel.has_rect = true;
    panel.rect_x0 = 60.0f;
    panel.rect_y0 = 47.0f;
    panel.rect_x1 = 474.0f;
    panel.rect_y1 = 245.0f;
}

void fill_controls_table(OverlayPanel &panel) {
    panel.visible = true;
    panel.column_titles = {"KEY 1", "KEY 2", "PAD 1", "PAD 2"};
    const ControlBindings bindings = control_bindings();
    for (int row = 0; row < kInputActionCount; ++row) {
        const InputActionInfo &info = input_action_info(static_cast<InputAction>(row));
        const ActionBinding &binding = bindings.actions[static_cast<std::size_t>(row)];
        OverlayRow line{info.label, {key_name(binding.keys[0]), key_name(binding.keys[1])}};
        if (info.pad_remappable) {
            line.values.push_back(pad_name(binding.pads[0]));
            line.values.push_back(pad_name(binding.pads[1]));
        } else {
            line.values.push_back("L STICK");
            line.values.push_back("");
        }
        panel.rows.push_back(std::move(line));
    }
    panel.rows.push_back({"RESET TO DEFAULTS", {}});
    panel.rows.push_back({"BACK", {}});
}

std::string format_save_time(std::int64_t unix_time) {
    const std::time_t time = static_cast<std::time_t>(unix_time);
    std::tm local{};
#if defined(_WIN32)
    if (localtime_s(&local, &time) != 0) return "";
#else
    if (localtime_r(&time, &local) == nullptr) return "";
#endif
    char text[32]{};
    std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &local);
    return text;
}

std::string guest_c_string(const psprecomp::GuestMemory &memory, std::uint32_t address, std::size_t limit = 32u) {
    std::string text;
    for (std::size_t index = 0; index < limit; ++index) {
        const std::uint8_t value = memory.load8(address + static_cast<std::uint32_t>(index));
        if (value == 0u) break;
        text.push_back(static_cast<char>(value));
    }
    return text;
}

OverlayPanel build_overlay_panel(SettingsScreen screen, const psprecomp::GuestMemory &memory) {
    OverlayPanel panel;
    switch (host_panel.panel) {
    case HostPanel::None:
        if (toast_visible()) {
            panel.visible = true;
            panel.title = host_toast.text;
            panel.selected = -1;
            panel.has_rect = true;
            // Title glyphs are 6 px wide at scale 1.3 (overlay font), plus margins.
            const float width = std::max(120.0f, 7.8f * static_cast<float>(host_toast.text.size()) + 28.0f);
            panel.rect_x0 = 240.0f - width * 0.5f;
            panel.rect_x1 = 240.0f + width * 0.5f;
            panel.rect_y0 = 8.0f;
            panel.rect_y1 = 34.0f;
        }
        if (screen == SettingsScreen::Options) panel.hint = "^ PC OPTIONS";
        if (screen == SettingsScreen::ControllerLayout) {
            // Shown, not yet entered: the tab column still has the pad.
            fill_controls_table(panel);
            place_over_controller_layout(panel);
            panel.title = "CONTROLS - KEYBOARD / MOUSE AND XBOX 360";
            panel.selected = -1;
            panel.selected_column = -1;
            panel.footer = "X OR CLICK TO EDIT";
        }
        break;
    case HostPanel::Hud:
        panel.visible = true;
        panel.title = "HUD ELEMENTS";
        for (const HudOption &option : hud_options)
            panel.rows.push_back({option.label, {option.enabled ? "ON" : "OFF"}});
        for (const char *label : kHudPresetLabels) panel.rows.push_back({label, {}});
        panel.rows.push_back({"BACK", {}});
        panel.compact = true;
        panel.selected = host_panel.selected;
        panel.footer = "X TOGGLE   O BACK";
        break;
    case HostPanel::Controls: {
        fill_controls_table(panel);
        panel.title = "CONTROLS";
        if (host_panel.embedded) {
            place_over_controller_layout(panel);
            panel.title = "CONTROLS - KEYBOARD / MOUSE AND XBOX 360";
        }
        panel.selected = host_panel.selected;
        panel.selected_column = host_panel.selected < kInputActionCount ? host_panel.column : -1;
        if (host_panel.capturing) {
            const char *action = input_action_info(static_cast<InputAction>(host_panel.selected)).label;
            panel.status = std::string(host_panel.column < 2 ? "PRESS A KEY FOR " : "PRESS A PAD BUTTON FOR ") +
                           action + "  (ESC CANCEL, DEL CLEAR)";
        } else {
            panel.status = host_panel.notice;
        }
        panel.footer = "X CHANGE   < > COLUMN   DEL CLEAR   O BACK";
        break;
    }
    case HostPanel::Options: {
        panel.visible = true;
        panel.title = host_panel.from_pause ? "OPTIONS" : "PC OPTIONS";
        for (const OptionsRow row : options_rows()) {
            switch (row) {
            case OptionsRow::Hud: panel.rows.push_back({"HUD ELEMENTS", {">"}}); break;
            case OptionsRow::Controls: panel.rows.push_back({"CONTROLS", {">"}}); break;
            case OptionsRow::Video: panel.rows.push_back({"VIDEO / AUDIO", {">"}}); break;
            case OptionsRow::LookInvert: {
                const float invert = std::bit_cast<float>(memory.load32(kLookInvertValue));
                panel.rows.push_back({"LOOK (PAD)", {guest_c_string(memory, invert == 1.0f ? kLookNormalText
                                                                                            : kLookInvertedText)}});
                break;
            }
            case OptionsRow::Back: panel.rows.push_back({"BACK", {}}); break;
            }
        }
        panel.selected = host_panel.selected;
        panel.footer = "X SELECT   O BACK";
        break;
    }
    case HostPanel::Video: fill_video_panel(panel); break;
    case HostPanel::ModList: fill_mod_list_panel(panel); break;
    case HostPanel::SaveGame:
    case HostPanel::LoadGame: {
        const bool saving = host_panel.panel == HostPanel::SaveGame;
        panel.visible = true;
        panel.title = saving ? "SAVE GAME" : "LOAD GAME";
        panel.column_titles = {"MISSION", "SAVED"};
        panel.label_column = 70.0f;
        for (const SaveSlotInfo &info : host_panel.slots) {
            OverlayRow row{save_slot_name(info.slot), {}};
            if (info.present) row.values = {info.mission_name, format_save_time(info.saved_unix_time)};
            else row.values = {"EMPTY", ""};
            panel.rows.push_back(std::move(row));
        }
        panel.rows.push_back({"BACK", {}});
        panel.selected = host_panel.selected;
        panel.selected_column = -1;
        panel.status = host_panel.notice;
        panel.footer = saving ? "X SAVE   O BACK" : "X LOAD   O BACK";
        break;
    }
    case HostPanel::Mods: fill_mods_root_panel(panel); break;
    case HostPanel::ModsGameplay: fill_gameplay_panel(panel); break;
    case HostPanel::ModsDisplay: fill_display_panel(panel); break;
    case HostPanel::MissionFailed: {
        panel.visible = true;
        panel.title = "MISSION FAILED";
        const int last = host_panel.last_slot;
        panel.rows = {{"LOAD LAST SAVE", {last < 0 ? "NONE" : save_slot_name(last)}},
                      {"RESTART MISSION", {}},
                      {"RETURN TO MAIN MENU", {}}};
        panel.selected = host_panel.selected;
        panel.status = host_panel.notice;
        panel.footer = "X SELECT   O REPORT";
        break;
    }
    }
    return panel;
}

// Once per vblank: Settings detection, panel input, overlay contents.
// ---------------------------------------------------------------------------
// Mouse pointer in menus. While a menu is up (host panel, the pause list, the
// front end) the window shows the OS cursor; its position is mapped into the
// PSP's 480x272 picture through the same presentation rectangle the renderer
// uses, then hit-tested against what is on screen:
//   * host panels: rows and table cells as drawn by the overlay;
//   * pause list: the rows' own text widgets (HMOD Pause Menu record+8;
//     widget+0xAC centre x, +0xB0 baseline y -- 240 / 116.3, 128.4, 140.5 ...
//     measured 2026-10-06), selection written to this+128 as the game's own
//     Up/Down (0x089439B0 / 0x08943A58) do;
//   * front end: no hover yet (pending); left click is X, right click is O,
//     the wheel steps up / down.
// Hovering moves the highlight; a left click selects (X), a right click backs
// out; the wheel scrolls lists.

// Presses one PSP button through the game's pad input for a few vblanks,
// optionally after a delay (so a selection tap lands before a confirm).
void tap_game_button(std::uint32_t button, std::uint64_t vblanks = 3u, std::uint64_t delay = 0u) {
    ControllerPulseConfig pulse;
    pulse.buttons = button;
    pulse.start_vblank = display_vblank_index + delay;
    pulse.end_vblank = pulse.start_vblank + vblanks - 1u;
    live_input_pulses.push_back(pulse);
}

// In-mission modal dialogs (help tips, "Are you sure you want to RESTART?"
// YES / NO) belong to the HUD root ("CHUD Root", 0x08D58290). Its show-dialog
// routine 0x08935DE0 stores the result callback at dialog+0x338 and sets bit
// 0x10 of root+0x1B98 while the dialog is up; root+0x1BA0 points at the
// dialog, whose highlighted button is dialog+0x33C (0 = left / YES, 1 = right
// / NO; LEFT and RIGHT wrap). root+0x1B94 is the HUD screen state: 1 playing,
// 5 paused or dialog, 6 tactical map, 8 weapon select. Measured 2026-10-06
// from RAM dumps across two sessions.
constexpr std::uint32_t kHudRoot = 0x08D58290u;
constexpr std::uint32_t kHudRootFlags = kHudRoot + 0x1B98u;
constexpr std::uint32_t kHudRootDialog = kHudRoot + 0x1BA0u;
constexpr std::uint32_t kDialogSelection = 0x33Cu;
bool mission_dialog_up(const psprecomp::GuestMemory &memory) {
    return (memory.load32(kHudRootFlags) & 0x10u) != 0u;
}
// The pause list's own confirmations (RESTART / ABORT MISSION) pass the pause
// module's result handler 0x08944060; mission help tips use 0x0890F6D0.
constexpr std::uint32_t kDialogCallback = 0x338u;
constexpr std::uint32_t kPauseConfirmCallback = 0x08944060u;
bool pause_confirm_dialog_up(const psprecomp::GuestMemory &memory) {
    if (!mission_dialog_up(memory)) return false;
    const std::uint32_t dialog = memory.load32(kHudRootDialog);
    return dialog != 0u && memory.contains(dialog + kDialogCallback, 4u) &&
           memory.load32(dialog + kDialogCallback) == kPauseConfirmCallback;
}
int mission_dialog_selection(const psprecomp::GuestMemory &memory) {
    const std::uint32_t dialog = memory.load32(kHudRootDialog);
    if (dialog == 0u || !memory.contains(dialog + kDialogSelection, 4u)) return -1;
    return static_cast<int>(memory.load32(dialog + kDialogSelection));
}

PspPoint pointer_in_psp_space() {
    static const bool test_input_only = std::getenv("PSPRECOMP_TEST_INPUT_ONLY") != nullptr;
    if (test_input_only) return injected_pointer;
    PspPoint point;
    const MousePointer pointer = display_window_pointer();
    if (!pointer.inside || pointer.width <= 0 || pointer.height <= 0) return point;
    const DisplayConfiguration &display = socom_configuration().display;
    const GeGpuBackendReport report = ge_gpu_backend_report();
    const std::uint32_t source_width = report.offscreen_width != 0u ? report.offscreen_width : 480u;
    const std::uint32_t source_height = report.offscreen_height != 0u ? report.offscreen_height : 272u;
    // The same rectangle the renderer draws the picture into (through the
    // output image when RESOLUTION is not Auto).
    const PresentationRectangle rect =
        calculate_output_image_layout(static_cast<std::uint32_t>(pointer.width),
                                      static_cast<std::uint32_t>(pointer.height), source_width, source_height, display)
            .target_in_client;
    if (rect.width <= 0 || rect.height <= 0) return point;
    point.x = static_cast<float>(pointer.x - rect.x) * 480.0f / static_cast<float>(rect.width);
    point.y = static_cast<float>(pointer.y - rect.y) * 272.0f / static_cast<float>(rect.height);
    // Hor+ widescreen: menus and panels are drawn pulled into the central
    // box, so the pointer maps back through the same factor.
    if (const float k = active_widescreen_factor(); k > 1.0001f) point.x = 240.0f + (point.x - 240.0f) * k;
    point.valid = point.x >= 0.0f && point.x < 480.0f && point.y >= 0.0f && point.y < 272.0f;
    return point;
}

// Pause list row under the pointer (slot 0..5), or -1.
int pause_row_at(const psprecomp::GuestMemory &memory, const PspPoint &point) {
    if (!point.valid) return -1;
    constexpr int kSlots = 6;
    for (int slot = 0; slot < kSlots; ++slot) {
        const std::uint32_t record = kPauseMenuObject + 16u + 16u * static_cast<std::uint32_t>(slot);
        if (memory.load32(record + 4u) == 0u) continue;  // no label: not shown
        const std::uint32_t widget = memory.load32(record + 8u);
        if (widget == 0u || !memory.contains(widget + 0xACu, 8u)) continue;
        const float centre_x = std::bit_cast<float>(memory.load32(widget + 0xACu));
        const float baseline = std::bit_cast<float>(memory.load32(widget + 0xB0u));
        if (!std::isfinite(centre_x) || !std::isfinite(baseline)) continue;
        if (point.y >= baseline - 11.0f && point.y < baseline + 1.1f && std::fabs(point.x - centre_x) <= 80.0f)
            return slot;
    }
    return -1;
}

struct MenuPointerState {
    PspPoint last;
} menu_pointer;

#include "socom_frontend_pointer.inc"

std::uint64_t menu_pointer_next_tap = 0u;  // spaces out synthetic dialog taps

// Applies one synthetic press to the open host panel.
void press_host_panel(std::uint32_t pressed) {
    switch (host_panel.panel) {
    case HostPanel::Hud: update_hud_panel(pressed); break;
    case HostPanel::Controls: update_controls_panel(pressed); break;
    case HostPanel::Options: update_options_panel(pressed); break;
    case HostPanel::SaveGame:
    case HostPanel::LoadGame: update_slot_panel(pressed); break;
    case HostPanel::MissionFailed: update_mission_failed_panel(pressed); break;
    case HostPanel::Mods: update_mods_root_panel(pressed); break;
    case HostPanel::ModsGameplay: update_gameplay_panel(pressed); break;
    case HostPanel::ModsDisplay: update_display_panel(pressed); break;
    case HostPanel::Video: update_video_panel(pressed); break;
    case HostPanel::ModList: update_mod_list_panel(pressed); break;
    case HostPanel::None: break;
    }
}

void update_menu_pointer(psprecomp::GuestMemory &memory, SettingsScreen screen, bool pause_up) {
    constexpr std::uint32_t kUp = 0x0010u, kDown = 0x0040u, kStart = 0x0008u, kCircle = 0x2000u,
                            kCross = 0x4000u;
    int left = 0;
    int right = 0;
    int wheel = 0;
    display_window_take_menu_clicks(left, right, wheel);
    const PspPoint point = pointer_in_psp_space();
    const bool moved = point.valid && (!menu_pointer.last.valid || std::fabs(point.x - menu_pointer.last.x) > 0.4f ||
                                       std::fabs(point.y - menu_pointer.last.y) > 0.4f);
    menu_pointer.last = point;

    if (host_panel.panel != HostPanel::None) {
        // While a key is being captured every click is the key being bound.
        if (host_panel.capturing || host_panel.hold_until_release) return;
        const OverlayHit hit = point.valid ? overlay_hit_test(point.x, point.y) : OverlayHit{};
        const auto hover = [&] {
            if (hit.row < 0) return;
            if (host_panel.panel == HostPanel::ModsGameplay &&
                (hit.row >= kModRowCount || kModRows[static_cast<std::size_t>(hit.row)].kind == ModRowKind::Header))
                return;
            if (host_panel.selected != hit.row) host_panel.slider_armed_row = -1;
            host_panel.selected = hit.row;
            if (host_panel.panel == HostPanel::Controls && hit.column >= 0) host_panel.column = hit.column;
        };
        if (moved) hover();
        for (; wheel > 0; --wheel) press_host_panel(kUp);
        for (; wheel < 0; ++wheel) press_host_panel(kDown);
        if (left > 0 && hit.row >= 0) {
            hover();
            const bool volume_bar = host_panel.panel == HostPanel::Video && host_panel.selected == hit.row &&
                                    static_cast<VideoRow>(hit.row) == VideoRow::Volume;
            const bool mod_bar = host_panel.panel == HostPanel::ModsGameplay && host_panel.selected == hit.row &&
                                 kModRows[static_cast<std::size_t>(hit.row)].kind == ModRowKind::Slider;
            // A row is armed by a click on it; hovering only selects it.
            const bool armed = host_panel.slider_armed_row == hit.row;
            if (volume_bar || mod_bar) host_panel.slider_armed_row = hit.row;
            if ((volume_bar || mod_bar) && hit.slider >= 0.0f && !armed) {
                // First click on a bar: arms the row only (a click meant to
                // pick the row must not drop a value to the bar's end).
                host_panel.notice = "CLICK THE BAR AGAIN TO SET IT  < > ADJUST";
            } else if (volume_bar && hit.slider >= 0.0f) {
                // The bar spans 0..200%; a click sets that volume.
                const int volume = std::clamp(static_cast<int>(std::lround(hit.slider * 40.0f)) * 5, 0, 200);
                save_video_settings({{"Audio", "Volume", std::to_string(volume)}}, false);
            } else if (mod_bar && hit.slider >= 0.0f) {
                // The bar spans 0..200%; a click sets that value.
                gameplay_mods.*kModRows[static_cast<std::size_t>(hit.row)].percent =
                    clamp_mod_percent(static_cast<int>(std::lround(hit.slider * 200.0f)));
                mods_changed();
            } else if (host_panel.panel != HostPanel::ModsGameplay ||
                       kModRows[static_cast<std::size_t>(host_panel.selected)].kind != ModRowKind::Header) {
                press_host_panel(kCross);
            }
        }
        if (right > 0 && host_panel.panel != HostPanel::None && !host_panel.capturing) press_host_panel(kCircle);
        return;
    }

    if (pause_confirm_dialog_up(memory) && !pause_up) {
        // The buttons sit side by side around the screen centre (YES x~225,
        // NO x~258): the pointer's half picks one. Moving the highlight uses
        // the game's own LEFT / RIGHT so it plays its usual feedback.
        constexpr std::uint32_t kLeft = 0x0080u, kRight = 0x0020u;
        const int want = point.valid ? (point.x < 240.0f ? 0 : 1) : -1;
        const int current = mission_dialog_selection(memory);
        std::uint64_t delay = 0u;
        if (want >= 0 && current >= 0 && want != current && (moved || left > 0) &&
            display_vblank_index >= menu_pointer_next_tap) {
            tap_game_button(want < current ? kLeft : kRight);
            menu_pointer_next_tap = display_vblank_index + 6u;
            delay = 6u;
        }
        if (left > 0) tap_game_button(kCross, 3u, delay);
        return;
    }

    if (pause_up) {
        const int row = pause_row_at(memory, point);
        if (row >= 0 && (moved || left > 0) && memory.load32(kPauseMenuObject + 128u) != static_cast<std::uint32_t>(row))
            memory.store32(kPauseMenuObject + 128u, static_cast<std::uint32_t>(row));
        if (left > 0 && row >= 0) tap_game_button(kCross);
        else if (right > 0) tap_game_button(kStart);
        else if (wheel != 0) tap_game_button(wheel > 0 ? kUp : kDown);
        return;
    }

    // Front end.
    if (left > 0 && point.valid && screen == SettingsScreen::Options && overlay_hit_test(point.x, point.y).hint) {
        open_host_panel(HostPanel::Options, false);
        return;
    }
    if (screen == SettingsScreen::ControllerLayout && point.valid) {
        // Over the CONTROLS table: a click enters it at the clicked cell.
        const OverlayHit hit = overlay_hit_test(point.x, point.y);
        if (hit.inside) {
            if (left > 0) {
                open_host_panel(HostPanel::Controls, false, true);
                host_panel.hold_until_release = false;
                if (hit.row >= 0) host_panel.selected = hit.row;
                if (hit.column >= 0) host_panel.column = hit.column;
            }
            return;
        }
    }
    const bool list_up = update_front_end_pointer(memory, point, moved, left > 0);
    if (left > 0 && !list_up) tap_game_button(kCross);
    else if (right > 0) tap_game_button(kCircle);
    else if (wheel != 0) tap_game_button(wheel > 0 ? kUp : kDown);
}

// The MISSION FAILURE report (reached by dying, failing an objective or
// ABORT MISSION): the front end's title buffer reads "MISSION FAILURE" and
// there is no local player. Its own legend is O MAIN MENU / triangle REPLAY
// MISSION; X does nothing there, so the PC build uses it to open the
// MISSION FAILED choices. Measured 2026-10-06 (RAM dumps of the report and of
// the main menu, where the buffer reads "MAIN MENU").
constexpr std::uint32_t kFrontEndTitle = 0x08D8A72Cu;
bool mission_failure_screen(const psprecomp::GuestMemory &memory) {
    if (memory.load32(kLocalPlayerActorPointer) != 0u) return false;
    static constexpr std::string_view kTitle = "MISSION FAILURE";
    for (std::size_t index = 0; index <= kTitle.size(); ++index) {
        const std::uint8_t value = memory.load8(kFrontEndTitle + static_cast<std::uint32_t>(index));
        if (value != (index < kTitle.size() ? static_cast<std::uint8_t>(kTitle[index]) : 0u)) return false;
    }
    return true;
}

// The main menu's MODS button (the only list button labelled MODS, set by the
// UISP.ZDB overlay) as found by the WLAN-command hook below; the MODS panels
// stay up while it keeps the focus.
std::uint32_t main_menu_mods_widget = 0u;

// MODS is the focused main-menu button: the focused list button reads MODS
// (the help line under the title can lag a move of the focus), or, when no
// list button is found, MODS's help line is up.
bool main_menu_mods_focused(const psprecomp::GuestMemory &memory) {
    if (memory.load32(kLocalPlayerActorPointer) != 0u) return false;
    const std::uint32_t widget = focused_front_end_button(memory);
    if (widget == 0u) return settings_screen(memory) == SettingsScreen::MainMenuMods;
    if (!front_end_button_focused(memory, widget, "MODS")) return false;
    main_menu_mods_widget = widget;
    return true;
}

// The MODS panel and its INSTALLED MODS list belong to the main menu while
// MODS keeps the focus (the game holds still while a panel has the pad).
bool main_menu_mods_up(const psprecomp::GuestMemory &memory, SettingsScreen screen) {
    return screen == SettingsScreen::MainMenuMods ||
           (memory.load32(kLocalPlayerActorPointer) == 0u &&
            front_end_button_focused(memory, main_menu_mods_widget, "MODS"));
}

void open_mods_panel() { open_host_panel(HostPanel::Mods, false); }

// MODS (formerly AD HOC) on the main menu. The front end's UI scripts call
// native commands from the table at 0x08C315DC (24-byte entries: function at
// +12, key of the command name at +20, keys hashed from the names at start
// up; the dispatcher 0x08919D3C calls the function with the instruction in
// $a0 and the script context in $a1; it returns 1 when done and 0 to be
// called again on the next tick). Measured 2026-10-07 by letting X reach the
// game on MODS: the button's script calls PSPGetWLANState (0x08918C0C: the
// switch through 0x08961520 / sceWlanGetSwitchState, kept in the script
// variable 0x08919FEC returns) and, with the switch off, PopUpDialog
// (0x0890F7B4, the next instruction, 0x40 bytes on) for "Your WLAN switch
// has been turned off ... RETRY / BACK". PopUpDialog keeps its state at
// 0x08C315C0 (0 opens the popup, 1 up, 2 answered: returns 1 and resets);
// a button's callback 0x0890F6D0 stores the button (0 RETRY, 1 BACK) in the
// UI variable keyed 0xA4C84F34 (looked up by 0x08A4DB44, change announced
// by 0x08A4D910) and sets the state to 2. RETRY checks the switch again.
// The pad mask normally keeps X from the game there; whatever gets through
// (the help line one frame late, any other input route) ends up here: the
// WLAN check opens the MODS panel instead, the popup is never raised, and
// the script gets BACK as its answer, so its handler ends with the main menu
// as it was.
constexpr std::uint32_t kUiGetWlanState = 0x08918C0Cu;
constexpr std::uint32_t kUiPopUpDialog = 0x0890F7B4u;
constexpr std::uint32_t kUiFindVariable = 0x08A4DB44u;
constexpr std::uint32_t kUiAnnounceVariable = 0x08A4D910u;
constexpr std::uint32_t kUiPopUpResultKey = 0xA4C84F34u;
constexpr std::uint16_t kPopUpBackButton = 1u;
constexpr std::uint32_t kHudGuestPopUpKeyOffset = 0x100u;  // in the private guest block

struct ModsWlanPopUp {
    std::uint32_t check_instruction{};  // the script's PSPGetWLANState
    std::uint32_t script{};
    bool held{};                        // the script waits on PopUpDialog
    bool answer_due{};                  // BACK still to be stored (at the pad read)
    bool answered{};
} mods_wlan_popup;

// The PopUpDialog that follows the held WLAN check in the same script.
bool is_mods_wlan_popup(const psprecomp::AllegrexContext &ctx) {
    return mods_wlan_popup.check_instruction != 0u && ctx.gpr[5] == mods_wlan_popup.script &&
           ctx.gpr[4] > mods_wlan_popup.check_instruction && ctx.gpr[4] <= mods_wlan_popup.check_instruction + 0x80u;
}

// At the pad read (dispatch suspended, nested guest calls are safe): BACK as
// the held popup's answer, stored and announced as the button callback does.
void serve_mods_popup_answer(psprecomp::Runtime &rt, const psprecomp::AllegrexContext &ctx) {
    if (!mods_wlan_popup.answer_due || dispatch_suspend_depth != 0u) return;
    mods_wlan_popup.answer_due = false;
    psprecomp::GuestMemory &memory = rt.memory();
    const std::uint32_t key = hud_strings.base + kHudGuestPopUpKeyOffset;
    memory.store32(key, kUiPopUpResultKey);
    std::uint32_t variable = 0u;
    if (!call_guest_function(rt, ctx, kUiFindVariable, {key, 1u}, &variable) || variable == 0u ||
        !memory.contains(variable + 4u, 2u)) {
        std::cerr << "[mods] WLAN popup: no result variable, the game shows it\n";
        mods_wlan_popup = ModsWlanPopUp{};
        return;
    }
    const std::uint16_t previous = memory.load16(variable + 4u);
    memory.store16(variable + 4u, kPopUpBackButton);
    if (previous != kPopUpBackButton) (void)call_guest_function(rt, ctx, kUiAnnounceVariable, {variable, 1u});
    mods_wlan_popup.answered = true;
    if (std::getenv("PSPRECOMP_MODS_DIAG") != nullptr)
        std::cerr << "[mods] WLAN popup answered BACK (variable " << psprecomp::hex32(variable) << ", was " << previous
                  << ")\n";
}

// Results of save / load requests (served at the pad read, written by the
// save worker).
void show_save_state_results() {
    const std::optional<SaveStateResult> result = take_save_state_result();
    if (!result) return;
    const bool slot_panel = host_panel.panel == HostPanel::SaveGame || host_panel.panel == HostPanel::LoadGame;
    if (result->action == SaveStateAction::Load && result->ok) {
        show_toast(result->message);
        return;
    }
    if (host_panel.waiting || slot_panel || host_panel.panel == HostPanel::MissionFailed) {
        host_panel.waiting = false;
        host_panel.notice = result->message;
        if (slot_panel) refresh_slot_list();
        if (host_panel.panel == HostPanel::MissionFailed) host_panel.last_slot = most_recent_save_slot();
        return;
    }
    show_toast(result->message, result->ok ? 1500 : 4000);
}

// Pause OPTIONS > LOOK: the game's Select for id 2 (negates the invert float,
// stores it in the profile, refreshes the row), run as a nested guest call at
// the pad read with the selection pointed at that record for the duration.
bool pause_select_passthrough = false;

void serve_pause_option_actions(psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
    if (!pending_look_invert_toggle || dispatch_suspend_depth != 0u) return;
    pending_look_invert_toggle = false;
    psprecomp::GuestMemory &memory = rt.memory();
    if (!pause_menu_visible(memory)) return;
    int slot = -1;
    for (std::uint32_t index = 0u; index < 7u; ++index)
        if (memory.load32(kPauseMenuObject + 16u + 16u * index) == kPauseLoadItemId) slot = static_cast<int>(index);
    if (slot < 0) return;
    const std::uint32_t selection = memory.load32(kPauseMenuObject + 128u);
    memory.store32(kPauseMenuObject + 128u, static_cast<std::uint32_t>(slot));
    pause_select_passthrough = true;
    (void)call_guest_function(rt, ctx, kPauseSelect, {kPauseMenuObject});
    pause_select_passthrough = false;
    memory.store32(kPauseMenuObject + 128u, selection);
}

// PC CROSSHAIRS: whether the game wants its reticle up (HMOD Reticule
// Show / Hide, called by the HUD logic every gameplay frame).
constexpr std::uint32_t kReticuleShow = 0x0894578Cu;
constexpr std::uint32_t kReticuleHide = 0x089457C8u;
bool reticle_wanted = false;
std::uint64_t reticle_wanted_vblank = 0u;

// The game's reticle spread. HMOD Reticule (0x08D588A0) keeps its four tick
// nodes at +0x2C..+0x38 (top tick first, scene-node vtable 0x08C59B7C); each
// sits at +-0.5 local units from the centre at rest and moves out to about
// 7.9 while running and firing (node+0x44 for the vertical ticks, +0x40 for
// the horizontal ones). On screen one unit is 1.21 PSP pixels: the ticks'
// inner edge is 7.17 px from the centre at rest and 16.17 px at 7.93
// (measured 2026-10-07 from RAM dumps and captures, mission 1).
constexpr std::uint32_t kReticuleObject = 0x08D588A0u;
constexpr std::uint32_t kSceneNodeVtable = 0x08C59B7Cu;
constexpr float kReticleSpreadPixelsPerUnit = 1.212f;

float reticle_spread_pixels(const psprecomp::GuestMemory &memory) {
    const std::uint32_t node = memory.load32(kReticuleObject + 0x2Cu);
    if (!memory.contains(node, 0x50u) || memory.load32(node) != kSceneNodeVtable) return 0.0f;
    const float offset = std::fabs(std::bit_cast<float>(memory.load32(node + 0x44u)));
    if (!std::isfinite(offset)) return 0.0f;
    return std::clamp(kReticleSpreadPixelsPerUnit * (offset - 0.5f), 0.0f, 40.0f);
}

void update_crosshair(const psprecomp::GuestMemory &memory, bool pause_up) {
    const InterfaceConfiguration &ui = socom_configuration().ui;
    OverlayCrosshair crosshair;
    crosshair.style = ui.crosshair;
    crosshair_rgb(ui.crosshair_color, crosshair.r, crosshair.g, crosshair.b);
    crosshair.opacity = static_cast<float>(ui.crosshair_opacity) / 100.0f;
    crosshair.scale = static_cast<float>(ui.crosshair_size) / 100.0f;
    crosshair.outline = ui.crosshair_outline;
    const bool reticle = reticle_wanted && display_vblank_index <= reticle_wanted_vblank + 3u &&
                         memory.load32(kLocalPlayerActorPointer) != 0u;
    if (ui.crosshair_dynamic && reticle) crosshair.spread = reticle_spread_pixels(memory);
    const bool in_game = reticle && !pause_up && host_panel.panel == HostPanel::None;
    const DisplayRow row = static_cast<DisplayRow>(host_panel.selected);
    const bool preview = host_panel.panel == HostPanel::ModsDisplay && row >= DisplayRow::Crosshair &&
                         row <= DisplayRow::CrosshairOutline;
    overlay_set_crosshair(crosshair, in_game, preview);
}

// Shift+F9 / BENCH: a benchmark records every game frame until stopped and
// writes logs\benchmark-<date>-<time>.csv (socom_performance.hpp); the
// result is a toast and a log line.
void toggle_benchmark() {
    if (!performance_benchmark_running()) {
        performance_benchmark_start();
        std::cerr << "[bench] start vblank=" << display_vblank_index << "\n";
        show_toast("BENCHMARK STARTED - SHIFT+F9 STOPS IT", 2500);
        return;
    }
    std::string summary;
    std::filesystem::path written;
    if (!performance_benchmark_stop(&summary, &written)) {
        std::cerr << "[bench] stop vblank=" << display_vblank_index << ": no frames recorded\n";
        show_toast("BENCHMARK STOPPED - NO FRAMES RECORDED", 3000);
        return;
    }
    const std::string where = written.empty() ? std::string("(CSV not written)") : written.string();
    std::cerr << "[bench] stop vblank=" << display_vblank_index << " " << summary << " csv=" << where << "\n";
    socom::runtime_log_line("benchmark: " + summary + " csv=" + where);
    show_toast("BENCHMARK: " + summary, 6000);
}

// F9 cycles the FPS counter (OFF, FPS, FULL) and saves it like the VIDEO /
// AUDIO row; Shift+F9 and the control channel's BENCH start / stop a benchmark.
void update_performance_hotkeys() {
    bool cycle = false;
    bool benchmark = false;
    display_window_take_performance_hotkeys(cycle, benchmark);
    if (control_benchmark_request != 0) {
        const bool start = control_benchmark_request == 1;
        control_benchmark_request = 0;
        if (start != performance_benchmark_running()) benchmark = true;
    }
    if (cycle) {
        const FpsCounterMode next = next_fps_counter_mode(socom_configuration().display.fps_counter, 1);
        std::string error;
        if (update_player_settings({{"Display", "ShowFPS", fps_counter_mode_name(next)}}, &error))
            show_toast(std::string("FPS COUNTER: ") + fps_counter_label(next), 1500);
        else
            show_toast("FPS COUNTER NOT SAVED", 2500);
    }
    if (benchmark) toggle_benchmark();
}

// Once per vblank: Settings detection, panel input, overlay contents, and
// whether the mouse is a menu pointer or the player's aim.
void update_host_panels(psprecomp::GuestMemory &memory, bool movie_on_screen) {
    constexpr std::uint32_t kTriangle = 0x1000u, kCross = 0x4000u, kCircle = 0x2000u;
    const std::uint32_t buttons = host_menu_buttons();
    const std::uint32_t pressed = buttons & ~host_panel.previous_buttons;
    host_panel.previous_buttons = buttons;
    const SettingsScreen screen = settings_screen(memory);
    std::erase_if(host_forced_pulses, [](const ControllerPulseConfig &pulse) {
        return display_vblank_index > pulse.end_vblank;
    });
    show_save_state_results();
    serve_display_config_request();
    update_performance_hotkeys();

    // The report is up until a choice is made; the title buffer keeps saying
    // MISSION FAILURE while the next screen loads, so a choice (here or the
    // report's own O / triangle) latches it off until the title changes.
    const bool failure_report = mission_failure_screen(memory);
    if (!failure_report) mission_failure_handled = false;
    const std::uint32_t actor = memory.load32(kLocalPlayerActorPointer);
    if (actor != 0u && actor != played_mission_actor) {
        played_mission_file = current_mission_label(memory).file;
        // Modified GAMEPLAY values say so when a mission starts, so a value
        // set by accident (1% damage) is not taken for a game problem.
        if (!gameplay_mods_vanilla()) queue_toast(gameplay_mods_summary(), 6000);
    }
    played_mission_actor = actor;
    if (failure_report && host_panel.panel == HostPanel::None && !host_panel.hold_until_release &&
        (pressed & (kTriangle | kCircle)) != 0u)
        mission_failure_handled = true;
    const bool failure_choices = failure_report && !mission_failure_handled;

    // A front-end panel belongs to its screen; leaving the screen closes it.
    // MODS and its INSTALLED MODS list belong to the main menu's MODS button.
    const bool main_menu_panel = host_panel.panel == HostPanel::Mods || host_panel.parent == HostPanel::Mods;
    const bool on_home_screen =
        main_menu_panel ? main_menu_mods_up(memory, screen)
                        : screen == (host_panel.embedded ? SettingsScreen::ControllerLayout : SettingsScreen::Options);
    if (host_panel.panel != HostPanel::None && host_panel.panel != HostPanel::MissionFailed &&
        !host_panel.from_pause && !on_home_screen)
        close_all_host_panels();
    if (host_panel.panel == HostPanel::MissionFailed && !failure_choices && !host_panel.waiting)
        close_all_host_panels();

    if (host_panel.hold_until_release) {
        if (buttons == 0u) host_panel.hold_until_release = false;
    } else if (host_panel.panel == HostPanel::None) {
        if (screen == SettingsScreen::Options && (pressed & kTriangle) != 0u) open_host_panel(HostPanel::Options, false);
        if (screen == SettingsScreen::ControllerLayout && (pressed & kCross) != 0u)
            open_host_panel(HostPanel::Controls, false, true);
        if (failure_choices && (pressed & kCross) != 0u) open_host_panel(HostPanel::MissionFailed, false);
        if (screen == SettingsScreen::MainMenuMods && (pressed & kCross) != 0u) open_mods_panel();
    } else {
        press_host_panel(pressed);
        if (host_panel.panel == HostPanel::ModsGameplay) repeat_mods_panel(buttons);
        if (host_panel.panel == HostPanel::Video) repeat_video_panel(buttons);
    }

    const bool pause_up = pause_menu_visible(memory);
    update_crosshair(memory, pause_up);
    const bool in_mission = memory.load32(kLocalPlayerActorPointer) != 0u;
    // The pointer belongs to the main menu (front end) and the pause menu
    // only: the pause list, its RESTART / ABORT confirmations and the host
    // panels. Mission dialogs such as help tips, the tactical map and the
    // weapon list keep the keyboard / pad.
    menu_pointer_active = host_panel.panel != HostPanel::None || pause_up || pause_confirm_dialog_up(memory) ||
                          (!in_mission && !movie_on_screen);
    display_window_set_menu_mode(menu_pointer_active);
    static const bool diag = std::getenv("PSPRECOMP_POINTER_DIAG") != nullptr;
    static std::uint64_t diag_frames = 0u;
    if (diag && (diag_frames++ % 30u) == 0u) {
        const PspPoint point = pointer_in_psp_space();
        std::cerr << "[pointer] active=" << menu_pointer_active << " panel=" << static_cast<int>(host_panel.panel)
                  << " pause=" << pause_up << " dialog=" << mission_dialog_up(memory)
                  << " sel=" << mission_dialog_selection(memory) << " flags=" << psprecomp::hex32(memory.load32(kHudRootFlags))
                  << " point=" << point.valid << "," << point.x << "," << point.y << "\n";
    }
    if (menu_pointer_active) update_menu_pointer(memory, screen, pause_up);

    host_menu_captures_input = host_panel.panel != HostPanel::None || host_panel.hold_until_release;
    // Over CONTROLLER LAYOUT, X belongs to the CONTROLS table (the game's own
    // X there only flips the PSP picture between COMMON / ONLINE CONTROLS);
    // on the MISSION FAILURE report it opens the PC choices.
    // On the main menu with MODS focused it opens the MODS panel instead of
    // the game's AD HOC (WLAN) flow.
    host_menu_masked_buttons = host_panel.panel == HostPanel::None &&
                                       (screen == SettingsScreen::ControllerLayout ||
                                        screen == SettingsScreen::MainMenuMods || failure_choices)
                                   ? kCross
                                   : 0u;
    overlay_set_panel(build_overlay_panel(screen, memory));
}

void install_hud_options(psprecomp::Runtime &runtime) {
    // Guest strings in the reserved block.
    psprecomp::GuestMemory &memory = runtime.memory();
    std::uint32_t cursor = hud_strings.base;
    const auto place = [&](std::string_view text) {
        const std::uint32_t address = cursor;
        write_guest_string(memory, address, text);
        cursor += 32u;
        return address;
    };
    hud_strings.save_item = place("SAVE GAME");
    hud_strings.load_item = place("LOAD GAME");
    hud_strings.options_item = place("OPTIONS");
    load_hud_options(runtime);
    (void)save_state_directory(runtime);
    load_control_bindings(savedata_root(runtime).parent_path() / "config" / "controls.ini");

    const auto keep_original = [&](std::uint32_t address) {
        const psprecomp::Runtime::RecompiledFunction original = runtime.registered_function(address);
        if (original == nullptr) throw psprecomp::Error("HUD hook target is not recompiled: " + psprecomp::hex32(address));
        hud_original_functions[address] = original;
    };

    // Element toggles: Show becomes Hide while the element is turned off.
    // PC CROSSHAIRS: the reticle's Show also becomes Hide, and notes that the
    // game wants it up this frame (the overlay draws the crosshair then); the
    // game's own Hide notes that it does not.
    for (const HudOption &option : hud_options) {
        keep_original(option.show);
        keep_original(option.hide);
        runtime.register_function(option.show, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            for (const HudOption &candidate : hud_options) {
                if (candidate.show != ctx.pc) continue;
                const bool dot = candidate.show == kReticuleShow && candidate.enabled &&
                                 socom_configuration().ui.crosshair != CrosshairStyle::Original;
                if (candidate.show == kReticuleShow) {
                    reticle_wanted = candidate.enabled;
                    reticle_wanted_vblank = display_vblank_index;
                }
                run_original(rt, ctx, candidate.enabled && !dot ? candidate.show : candidate.hide);
                return;
            }
        }, std::string("hud_show_") + option.key);
    }
    runtime.register_function(kReticuleHide, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
        reticle_wanted = false;
        run_original(rt, ctx, kReticuleHide);
    }, "hud_hide_Crosshair");

    // Pause menu rows: SAVE GAME (id 1), LOAD GAME (id 2, the game's invert
    // row) and OPTIONS (id 5) open host panels.
    keep_original(kPauseGetLabel);
    keep_original(kPauseGetValue);
    keep_original(kPauseSelect);
    keep_original(kPauseHide);
    runtime.register_function(kPauseGetLabel, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
        const std::uint32_t id = ctx.gpr[4];
        const std::uint32_t label = id == kPauseSaveItemId ? hud_strings.save_item
            : id == kPauseLoadItemId ? hud_strings.load_item
            : id == kPauseOptionsItemId ? hud_strings.options_item : 0u;
        if (label != 0u) {
            ctx.set_gpr(2, label);
            ctx.pc = ctx.gpr[31];
            return;
        }
        run_original(rt, ctx, kPauseGetLabel);
    }, "hud_pause_get_label");

    // Id 2's value (NORMAL / INVERTED) now belongs to OPTIONS; the row is
    // just LOAD GAME.
    runtime.register_function(kPauseGetValue, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
        if (ctx.gpr[4] == kPauseLoadItemId) {
            ctx.set_gpr(2, 0u);
            ctx.pc = ctx.gpr[31];
            return;
        }
        run_original(rt, ctx, kPauseGetValue);
    }, "hud_pause_get_value");

    runtime.register_function(kPauseSelect, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
        psprecomp::GuestMemory &memory = rt.memory();
        const std::uint32_t menu = ctx.gpr[4];
        const std::uint32_t selected = memory.load32(menu + 128u);
        const std::uint32_t id = selected < 7u ? memory.load32(menu + 16u + 16u * selected) : 0xFFFFFFFFu;
        // The same object also drives the in-mission YES / NO dialogs, whose
        // second button is id 1; this+12 (set by Show, cleared by Hide) is 1
        // only while the pause list itself is up.
        const HostPanel panel = id == kPauseSaveItemId ? HostPanel::SaveGame
            : id == kPauseLoadItemId ? HostPanel::LoadGame
            : id == kPauseOptionsItemId ? HostPanel::Options : HostPanel::None;
        if (panel != HostPanel::None && !pause_select_passthrough && memory.load8(menu + 12u) != 0u) {
            open_host_panel(panel, true);
            ctx.set_gpr(2, 0u);
            ctx.pc = ctx.gpr[31];
            return;
        }
        run_original(rt, ctx, kPauseSelect);
    }, "hud_pause_select");

    runtime.register_function(kPauseHide, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
        // Leaving the pause screen closes a panel opened from it.
        if (host_panel.from_pause) close_all_host_panels();
        run_original(rt, ctx, kPauseHide);
    }, "hud_pause_hide");

    keep_original(kUiGetWlanState);
    runtime.register_function(kUiGetWlanState, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
        const psprecomp::GuestMemory &memory = rt.memory();
        const bool mods = main_menu_mods_focused(memory);
        if (std::getenv("PSPRECOMP_MODS_DIAG") != nullptr)
            std::cerr << "[mods] WLAN state asked: focused=\""
                      << front_end_button_text(memory, focused_front_end_button(memory)) << "\" -> "
                      << (mods ? "MODS panel" : "game WLAN check") << " ra=" << psprecomp::hex32(ctx.gpr[31])
                      << " a0=" << psprecomp::hex32(ctx.gpr[4]) << " a1=" << psprecomp::hex32(ctx.gpr[5]) << "\n";
        if (!mods) {
            run_original(rt, ctx, kUiGetWlanState);
            return;
        }
        if (host_panel.panel == HostPanel::None) open_mods_panel();
        mods_wlan_popup = ModsWlanPopUp{ctx.gpr[4], ctx.gpr[5]};
        ctx.set_gpr(2, 1u);
        ctx.pc = ctx.gpr[31];
    }, "mods_menu_wlan_check");

    keep_original(kUiPopUpDialog);
    runtime.register_function(kUiPopUpDialog, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
        if (!is_mods_wlan_popup(ctx)) {
            if (!mods_wlan_popup.held) mods_wlan_popup = ModsWlanPopUp{};  // the script went elsewhere
            run_original(rt, ctx, kUiPopUpDialog);
            return;
        }
        // Never raised: "still up" until BACK is stored, then "answered".
        if (!mods_wlan_popup.held) {
            mods_wlan_popup.held = true;
            mods_wlan_popup.answer_due = true;
        }
        const bool done = mods_wlan_popup.answered;
        if (done) mods_wlan_popup = ModsWlanPopUp{};
        ctx.set_gpr(2, done ? 1u : 0u);
        ctx.pc = ctx.gpr[31];
    }, "mods_menu_wlan_popup");

    std::cerr << "[hud] options:";
    for (const HudOption &option : hud_options) std::cerr << ' ' << option.key << '=' << option.enabled;
    std::cerr << " (" << hud_options_path(runtime).string() << ")\n";
    std::cerr << "[controls] bindings: " << control_bindings_path().string() << "\n";
    std::cerr << "[savestate] slots: " << save_states_path.string() << "\n";
}
