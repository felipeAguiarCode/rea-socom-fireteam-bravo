// Test aid for SOCOM FTB (UCUS-98615 v1.01): start any campaign mission.
//
// Included by socom_profile.cpp before install_profile(). Inactive unless
// PSPRECOMP_TEST_MISSION names a mission file stem (p311 ... p343, p331_HE,
// see docs/03-reverse-engineering.md section 6.6); it exists so every mission
// can be loaded by the regression runs without a save that has the campaign
// unlocked.
//
// Measured 2026-10-06. The front end's "start mission" app command looks the
// mission up in GLOBAL.ZDB's mission table and calls
//   0x0888B0B4(mission_manager = 0x08D1AD60, entry):  manager+8 = entry->hash
// before 0x0888F180 resolves that hash into the map directory and mission
// files ("RUN\CHILE_VILLAGE\p331.zdb"). The table is contiguous, one entry
// per 0x58 bytes: hash, name[64], file[16] ("p331.zdb"), {u16 index, u16 map}.
// Its 144 entries are the 14 campaign missions, 70 Instant Action variants
// (p331_HE ...) and 60 online modes (pm11ffa ...). Swapping the entry here
// therefore loads the requested mission through the game's own path.

constexpr std::uint32_t kMissionSetHash = 0x0888B0B4u;
constexpr std::uint32_t kMissionEntryStride = 0x58u;
constexpr std::uint32_t kMissionEntryFileOffset = 0x44u;
constexpr int kMissionTableSearchEntries = 160;  // whole table from any entry

std::string test_mission_file;  // "p341.zdb" when the override is active

std::string mission_entry_file(const psprecomp::GuestMemory &memory, std::uint32_t entry) {
    constexpr std::uint32_t kMaxLength = 16u;
    const std::uint32_t address = entry + kMissionEntryFileOffset;
    if (!memory.contains(address, kMaxLength)) return {};
    std::string text;
    for (std::uint32_t index = 0; index < kMaxLength; ++index) {
        const std::uint8_t value = memory.load8(address + index);
        if (value == 0u) return text;
        text.push_back(static_cast<char>(std::tolower(value)));
    }
    return {};
}

void install_test_mission_override(psprecomp::Runtime &runtime) {
    const char *requested = std::getenv("PSPRECOMP_TEST_MISSION");
    if (requested == nullptr || *requested == '\0') return;
    test_mission_file = requested;
    std::transform(test_mission_file.begin(), test_mission_file.end(), test_mission_file.begin(),
                   [](unsigned char value) { return static_cast<char>(std::tolower(value)); });
    if (test_mission_file.find('.') == std::string::npos) test_mission_file += ".zdb";
    std::cerr << "[test-mission] next mission start will load " << test_mission_file << "\n";

    runtime.register_function(kMissionSetHash, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
        psprecomp::GuestMemory &memory = rt.memory();
        const std::uint32_t manager = ctx.gpr[4];
        const std::uint32_t entry = ctx.gpr[5];
        // The same setter also selects the front end's own "missions"
        // (default.zdb, primary.zdb, postmiss.zdb ...); only a real mission
        // request (p311.zdb, p331_he.zdb, pm32dem.zdb) is redirected.
        const std::string requested_file = mission_entry_file(memory, entry);
        const bool mission_request = requested_file.size() > 2u && requested_file[0] == 'p' &&
            (std::isdigit(static_cast<unsigned char>(requested_file[1])) != 0 ||
             (requested_file[1] == 'm' && std::isdigit(static_cast<unsigned char>(requested_file[2])) != 0));
        std::uint32_t chosen = entry;
        bool found = false;
        for (int step = -kMissionTableSearchEntries; step <= kMissionTableSearchEntries && mission_request && !found;
             ++step) {
            const std::uint32_t candidate = entry + static_cast<std::uint32_t>(step) * kMissionEntryStride;
            if (mission_entry_file(memory, candidate) == test_mission_file) {
                chosen = candidate;
                found = true;
            }
        }
        std::cerr << "[test-mission] requested " << requested_file << " -> "
                  << (found ? test_mission_file
                            : std::string(mission_request ? "unchanged (not in this table)" : "unchanged (front end)"))
                  << "\n";
        memory.store32(manager + 8u, memory.load32(chosen));
        ctx.pc = ctx.gpr[31];
    }, "test_mission_set_hash");
}

// Control channel MISSIONEND <code>: ends the running mission the way the
// game's own end-of-mission evaluation does. Measured 2026-10-07 (static RE):
//   * the mission manager 0x08D1AD60 keeps a result object at +0x3A0 whose
//     u16 at +4 is the result code; the evaluation (0x088C5040...) writes it
//     -- 1 objectives complete, 2 player dead (also 0x08A0F28C), 5 ... -- and
//     announces it with 0x08A4D910(result_object);
//   * 0x088A0C14 maps the code to the game state (SetGameState 0x0888C620:
//     1 -> 2 "successful", which UI command IsMissionSuccessful 0x0891A32C
//     tests as state == 2; 2 -> 3; 4 -> 4).
// Test runs use code 1 to exercise the success path -- debriefing, campaign
// progress saved, the next mission unlocked -- without playing every
// objective. Never reachable without the control channel.
constexpr std::uint32_t kMissionManager = 0x08D1AD60u;
constexpr std::uint32_t kMissionResultPointer = kMissionManager + 0x3A0u;
constexpr std::uint32_t kAnnounceMissionResult = 0x08A4D910u;

void serve_test_mission_end(psprecomp::Runtime &rt, const psprecomp::AllegrexContext &ctx) {
    if (control_mission_end_request == 0 || dispatch_suspend_depth != 0u) return;
    const int code = control_mission_end_request;
    control_mission_end_request = 0;
    psprecomp::GuestMemory &memory = rt.memory();
    const std::uint32_t result = memory.load32(kMissionResultPointer);
    if (result == 0u || !memory.contains(result + 4u, 2u)) {
        std::cerr << "[test-mission] MISSIONEND ignored: no mission result object\n";
        return;
    }
    const std::uint16_t previous = memory.load16(result + 4u);
    memory.store16(result + 4u, static_cast<std::uint16_t>(code));
    const bool called = call_guest_function(rt, ctx, kAnnounceMissionResult, {result});
    std::cerr << "[test-mission] MISSIONEND code " << code << " (was " << previous << ") result="
              << psprecomp::hex32(result) << (called ? " announced" : " announce FAILED") << "\n";
}
