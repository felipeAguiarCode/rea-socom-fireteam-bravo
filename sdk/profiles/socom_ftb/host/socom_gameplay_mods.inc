// Gameplay modifiers ("MODS", main menu entry that replaces AD HOC) for SOCOM
// FTB UCUS-98615 v1.01: the single source of the player / teammate / enemy
// health and damage percentages, Aim Assist and Second Operator. Included by
// socom_profile.cpp before socom_hud_options.inc (the menu panel); the gameplay
// hooks that read these values live in socom_gameplay_hooks.inc.
//
// Defaults (100%, ON) are the vanilla game: every hook checks is_vanilla_*()
// first and runs the original code untouched, so with the defaults nothing is
// multiplied, masked or replaced. Values live in config\gameplay_mods.ini next
// to hud.ini and controls.ini; the game's own save (SOCOMPSP.BIN) is never
// touched.

struct GameplayMods {
    int player_health{100};
    int player_damage{100};
    bool aim_assist{true};
    int teammate_health{100};
    int teammate_damage{100};
    bool second_operator{true};
    int enemy_health{100};
    int enemy_damage{100};
};

constexpr int kModPercentMin = 1;
constexpr int kModPercentMax = 200;

GameplayMods gameplay_mods;
std::filesystem::path gameplay_mods_file;

bool gameplay_mods_damage_vanilla() {
    const GameplayMods &m = gameplay_mods;
    return m.player_health == 100 && m.player_damage == 100 && m.teammate_health == 100 &&
           m.teammate_damage == 100 && m.enemy_health == 100 && m.enemy_damage == 100 && m.second_operator;
}

bool gameplay_mods_vanilla() {
    return gameplay_mods_damage_vanilla() && gameplay_mods.aim_assist && gameplay_mods.second_operator;
}

int clamp_mod_percent(int value) { return std::clamp(value, kModPercentMin, kModPercentMax); }

void load_gameplay_mods(const std::filesystem::path &path) {
    gameplay_mods_file = path;
    gameplay_mods = GameplayMods{};
    std::ifstream input(path);
    std::string line;
    while (std::getline(input, line)) {
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos || line.empty() || line[0] == ';' || line[0] == '[') continue;
        const std::string key = line.substr(0u, equals);
        const std::string text = line.substr(equals + 1u);
        char *end = nullptr;
        const long number = std::strtol(text.c_str(), &end, 10);
        const bool numeric = end != text.c_str();
        const auto percent = [&](int &field) {
            if (numeric) field = clamp_mod_percent(static_cast<int>(number));
        };
        const auto toggle = [&](bool &field) {
            if (text == "0" || text == "off" || text == "OFF" || text == "false") field = false;
            else if (text == "1" || text == "on" || text == "ON" || text == "true") field = true;
        };
        if (key == "PlayerHealth") percent(gameplay_mods.player_health);
        else if (key == "PlayerDamage") percent(gameplay_mods.player_damage);
        else if (key == "AimAssist") toggle(gameplay_mods.aim_assist);
        else if (key == "TeammateHealth") percent(gameplay_mods.teammate_health);
        else if (key == "TeammateDamage") percent(gameplay_mods.teammate_damage);
        else if (key == "SecondOperator") toggle(gameplay_mods.second_operator);
        else if (key == "EnemyHealth") percent(gameplay_mods.enemy_health);
        else if (key == "EnemyDamage") percent(gameplay_mods.enemy_damage);
    }
}

// Written to a temporary file and renamed, so a crash never leaves it half
// written.
void save_gameplay_mods() {
    if (gameplay_mods_file.empty()) return;
    std::error_code error;
    std::filesystem::create_directories(gameplay_mods_file.parent_path(), error);
    auto temporary = gameplay_mods_file;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::trunc);
        const GameplayMods &m = gameplay_mods;
        output << "; SOCOM FTB gameplay modifiers (main menu > MODS). Percentages 1-200, 100 = original.\n"
               << "Version=1\n"
               << "PlayerHealth=" << m.player_health << "\n"
               << "PlayerDamage=" << m.player_damage << "\n"
               << "AimAssist=" << (m.aim_assist ? 1 : 0) << "\n"
               << "TeammateHealth=" << m.teammate_health << "\n"
               << "TeammateDamage=" << m.teammate_damage << "\n"
               << "SecondOperator=" << (m.second_operator ? 1 : 0) << "\n"
               << "EnemyHealth=" << m.enemy_health << "\n"
               << "EnemyDamage=" << m.enemy_damage << "\n";
        if (!output) return;
    }
    std::filesystem::rename(temporary, gameplay_mods_file, error);
}

// ---------------------------------------------------------------------------
// AD HOC becomes MODS. The main menu is the UI script dialog dlgMenu.rdr in
// RUN\UI\UISP.ZDB (opened through a raw UMD path, then read as a file); AD HOC
// is node BC_Button4, whose label is stored twice at file offsets 0xC310 and
// 0xC390, and the help line it shows in the subtitle buffer ("PLAY AD HOC
// MULTIPLAYER", measured 2026-10-06 with the button focused) appears in four
// copies of the script string table. The bytes are replaced as the file is
// read into guest memory -- same length, NUL padded -- so the game builds the
// button with the new text; the file on disk is untouched.
struct DataPatch {
    std::uint64_t offset;
    std::string_view original;
    std::string_view replacement;  // same length or shorter (NUL padded)
};

constexpr std::array<DataPatch, 6> kUispPatches{{
    {0xC310u, "AD HOC", "MODS"},
    {0xC390u, "AD HOC", "MODS"},
    {0x6B503u, "PLAY AD HOC MULTIPLAYER", "GAMEPLAY MODIFIERS"},
    {0x7B013u, "PLAY AD HOC MULTIPLAYER", "GAMEPLAY MODIFIERS"},
    {0x8DF03u, "PLAY AD HOC MULTIPLAYER", "GAMEPLAY MODIFIERS"},
    {0x9DA53u, "PLAY AD HOC MULTIPLAYER", "GAMEPLAY MODIFIERS"},
}};
constexpr std::string_view kModsHelpText = "GAMEPLAY MODIFIERS";

std::unordered_set<std::int32_t> uisp_fds;  // open handles on UISP.ZDB

void data_overlay_note_open(std::int32_t fd, const std::filesystem::path &native) {
    std::string name = native.filename().string();
    for (char &character : name) character = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
    if (name == "UISP.ZDB") uisp_fds.insert(fd);
    else uisp_fds.erase(fd);
}

void data_overlay_note_close(std::int32_t fd) { uisp_fds.erase(fd); }

bool data_overlay_wants(std::int32_t fd) { return !uisp_fds.empty() && uisp_fds.contains(fd); }

// `bytes` was just read from `fd` starting at file offset `start`. A patch
// whose original text is not exactly where expected (another disc revision)
// is skipped.
void data_overlay_apply(std::int32_t fd, std::int64_t start, std::span<std::uint8_t> bytes) {
    if (!data_overlay_wants(fd) || start < 0) return;
    const auto begin = static_cast<std::uint64_t>(start);
    const std::uint64_t end = begin + bytes.size();
    for (const DataPatch &patch : kUispPatches) {
        const std::uint64_t patch_end = patch.offset + patch.original.size();
        if (patch_end <= begin || patch.offset >= end) continue;
        // Only patch when the whole original string is inside this read, so it
        // can be verified first (the UI loader reads the file in one piece).
        if (patch.offset < begin || patch_end > end) continue;
        std::uint8_t *target = bytes.data() + (patch.offset - begin);
        if (std::memcmp(target, patch.original.data(), patch.original.size()) != 0) continue;
        std::memset(target, 0, patch.original.size());
        std::memcpy(target, patch.replacement.data(), patch.replacement.size());
    }
}

void install_gameplay_mods(const psprecomp::Runtime &runtime) {
    load_gameplay_mods(savedata_root(runtime).parent_path() / "config" / "gameplay_mods.ini");
    const GameplayMods &m = gameplay_mods;
    std::cerr << "[mods] player " << m.player_health << "/" << m.player_damage << " aim_assist=" << m.aim_assist
              << " teammate " << m.teammate_health << "/" << m.teammate_damage
              << " second_operator=" << m.second_operator << " enemy " << m.enemy_health << "/" << m.enemy_damage
              << (gameplay_mods_vanilla() ? " (vanilla)" : "") << " (" << gameplay_mods_file.string() << ")\n";
}
