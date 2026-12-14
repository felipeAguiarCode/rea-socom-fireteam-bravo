// Free vertical aim from the mouse (PC-shooter pitch), SOCOM FTB UCUS-98615
// v1.01. Included by socom_profile.cpp before install_profile().
//
// Measured 2026-10-06: the player's aim pitch is a quaternion about the
// local X axis at actor+0xBF0 (x = sin(p/2), y = z = 0, w = cos(p/2); looking
// up makes x positive). Every frame the soldier logic recomputes the angle --
// automatically from the target / terrain outside freelook, from the stick in
// freelook -- and stores it through
//   0x089FFD04 SetAimPitch(actor = $a0, angle = $f12 radians)
// (angle 0 stores the identity, otherwise 0x088B95C4 builds the rotation).
// The camera, the reticle and the weapon all follow that quaternion, so
// replacing the angle the game passes for the local player gives a native,
// unlocked vertical aim: mouse Y sets the pitch, one count = one fixed angle.
// While the aim / target-lock button is held the game's own angle is kept (the
// lock decides where the gun points) and the mouse pitch is synced to it, so
// letting go never jumps.

constexpr std::uint32_t kSetAimPitch = 0x089FFD04u;
constexpr float kMaxMousePitch = 1.30f;  // ~75 degrees up or down

struct MousePitchState {
    float pitch{};             // radians, positive = up
    std::uint32_t actor{};     // actor the pitch belongs to (reset on change)
    bool game_controls{true};  // until the mouse moves vertically
    std::uint64_t calls{};
} mouse_pitch;

// Vertical mouse counts gathered by apply_direct_mouse_look, at the same angle
// per count as the horizontal turn.
// Xbox right stick Y while Aim Assist is off (MODS): with the target lock
// gone the pad needs a manual pitch as well. Applied once per pad read
// (socom_gameplay_hooks.inc); radians per second at full deflection.
constexpr float kPadPitchRadiansPerSecond = 1.6f;

void apply_pad_pitch(const psprecomp::GuestMemory &memory, int stick) {
    if (stick == 0) return;
    const float rate = kPadPitchRadiansPerSecond / static_cast<float>(virtual_display_refresh_hz());
    mouse_pitch.pitch = std::clamp(mouse_pitch.pitch + rate * static_cast<float>(stick) / 127.0f *
                                                           view_zoom_sensitivity_scale(memory),
                                   -kMaxMousePitch, kMaxMousePitch);
    mouse_pitch.game_controls = false;
}

void consume_mouse_pitch(const psprecomp::GuestMemory &memory) {
    const std::int32_t dy = mouse_look_dy_pending;
    mouse_look_dy_pending = 0;
    if (dy == 0) return;
    const float radians_per_count = static_cast<float>(socom_configuration().controls.mouse_sensitivity) *
                                    0.00016f * view_zoom_sensitivity_scale(memory);
    float delta = -static_cast<float>(dy) * radians_per_count;
    if (socom_configuration().controls.invert_camera_y) delta = -delta;
    mouse_pitch.pitch = std::clamp(mouse_pitch.pitch + delta, -kMaxMousePitch, kMaxMousePitch);
    mouse_pitch.game_controls = false;
}

void install_mouse_pitch(psprecomp::Runtime &runtime) {
    const psprecomp::Runtime::RecompiledFunction original = runtime.registered_function(kSetAimPitch);
    if (original == nullptr) throw psprecomp::Error("SetAimPitch is not recompiled");
    hud_original_functions[kSetAimPitch] = original;
    runtime.register_function(kSetAimPitch, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
        const std::uint32_t actor = rt.memory().load32(kLocalPlayerActorPointer);
        if (actor != 0u && ctx.gpr[4] == actor) {
            if (actor != mouse_pitch.actor) {
                mouse_pitch.actor = actor;
                mouse_pitch.pitch = ctx.fpr[12];
                mouse_pitch.game_controls = true;
            }
            consume_mouse_pitch(rt.memory());
            // R: target lock (not with Aim Assist off: the game never sees it).
            const bool aim_held = gameplay_mods.aim_assist && (raw_controller_buttons() & 0x0200u) != 0u;
            static const bool diag = std::getenv("PSPRECOMP_PITCH_DIAG") != nullptr;
            if (diag && (mouse_pitch.calls++ % 30u) == 0u)
                std::cerr << "[pitch] game=" << ctx.fpr[12] << " mouse=" << mouse_pitch.pitch
                          << (aim_held ? " (lock)" : "") << (mouse_pitch.game_controls ? " (game)" : "") << "\n";
            if (aim_held || mouse_pitch.game_controls || host_menu_captures_input || pause_menu_visible(rt.memory())) {
                mouse_pitch.pitch = std::clamp(ctx.fpr[12], -kMaxMousePitch, kMaxMousePitch);
            } else {
                ctx.fpr[12] = mouse_pitch.pitch;
            }
        }
        run_original(rt, ctx, kSetAimPitch);
    }, "mouse_pitch_set_aim");
}
