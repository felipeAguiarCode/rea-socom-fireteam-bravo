// Hold-to-aim (CoD style) for SOCOM FTB UCUS-98615 v1.01. Included by
// socom_profile.cpp before install_profile().
//
// SOCOM steps its view with the D-pad: VISION MODE IN (up) goes third person
// -> first person -> scope, VISION MODE OUT (down) steps back (measured
// 2026-10-06: actor+0x2F0 = 0 / 1 / 6 for the M4, magnification at +0x2FC
// 1.0 / 1.01 / 1.5). The AIM binding (right mouse button, LT) is held instead:
// while it is down the profile taps "in" until the view is zoomed (or stops
// changing, for a weapon without a scope); when it is released it taps "out"
// back to the third-person view it started from. Taps go through the game's
// own pad input, so the game runs its usual transitions, sounds and limits.

constexpr std::uint32_t kPspDpadUp = 0x0010u;
constexpr std::uint32_t kPspDpadDown = 0x0040u;
constexpr std::uint32_t kViewModeThirdPerson = 0u;
constexpr std::uint32_t kViewModeFirstPerson = 1u;
constexpr std::uint64_t kAimTapVblanks = 3u;   // button held
constexpr std::uint64_t kAimStepVblanks = 7u;  // tap to tap
constexpr int kAimMaxStalledTaps = 3;          // taps that changed nothing

struct AimDownSightsState {
    bool engaged{};               // this binding zoomed the view in
    std::uint32_t last_mode{0xFFFFFFFFu};
    std::uint64_t next_tap_vblank{};
    int stalled_taps{};
} aim_down_sights;

void update_aim_down_sights(const psprecomp::GuestMemory &memory, bool held) {
    AimDownSightsState &ads = aim_down_sights;
    const std::uint32_t actor = memory.load32(kLocalPlayerActorPointer);
    if (actor == 0u || menu_pointer_active || host_menu_captures_input ||
        !memory.contains(actor + kActorViewModeOffset, 4u)) {
        ads = AimDownSightsState{};
        return;
    }
    const std::uint32_t mode = memory.load32(actor + kActorViewModeOffset);
    if (mode != ads.last_mode) {
        ads.last_mode = mode;
        ads.stalled_taps = 0;
    }
    if (held && !ads.engaged) {
        // Only take over from the plain third-person view; a player who
        // stepped in with the vision keys keeps that view.
        if (mode != kViewModeThirdPerson) return;
        ads.engaged = true;
        ads.stalled_taps = 0;
    }
    if (!ads.engaged || display_vblank_index < ads.next_tap_vblank) return;

    std::uint32_t tap = 0u;
    if (held) {
        if (mode <= kViewModeFirstPerson && ads.stalled_taps < kAimMaxStalledTaps) tap = kPspDpadUp;
    } else if (mode != kViewModeThirdPerson && ads.stalled_taps < kAimMaxStalledTaps + 3) {
        tap = kPspDpadDown;
    } else {
        ads.engaged = false;
    }
    if (tap == 0u) return;
    tap_game_button(tap, kAimTapVblanks);
    ads.next_tap_vblank = display_vblank_index + kAimStepVblanks;
    ++ads.stalled_taps;
    if (std::getenv("PSPRECOMP_ADS_DIAG") != nullptr)
        std::cerr << "[ads] vblank=" << display_vblank_index << " mode=" << mode << " held=" << held
                  << (tap == kPspDpadUp ? " in" : " out") << "\n";
}
