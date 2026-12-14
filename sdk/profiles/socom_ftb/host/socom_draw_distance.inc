// ---------------------------------------------------------------------------
// DRAW DISTANCE (MODS > UI / DISPLAY, [Rendering] DrawDistance).
//
// Each mission's environment object holds the level's view settings at
// env+0x1A8: near, far, far2, fog start, fog end (p323: 4, 800, 800, 300, 800,
// measured). The camera reads near and far2 from it every frame (0x08AA1C8C
// writes camera+0x5C8 / +0x5CC), the GE fog follows fog start / fog end, and
// the game's own visibility culling follows the same distance: with the four
// values multiplied, more of the level is drawn, not just a clear sky
// (docs/05 section 13.7).
//
// The values come in with the level data, not through a guest store (a write
// watch on them sees only the allocator), so they are scaled when the mission
// starts: 0x0880A254(env, block) copies them into a view block, and its call
// from 0x08936FD0 (return address 0x08936FDC) runs once per mission start,
// before any per-frame copy. Scaling the environment there, before the
// original copy, gives the level-start block 0x08D09F90 and every later copy
// the same values. They are scaled once: RAM, and a save state taken from it,
// holds the scaled level, and nothing multiplies again per frame (the
// per-frame 0x0880A36C restores only fov and flags, never these four).
// ---------------------------------------------------------------------------
constexpr std::uint32_t kViewSettingsCopy = 0x0880A254u;
constexpr std::uint32_t kLevelStartViewCopyReturn = 0x08936FDCu;
constexpr std::array<std::uint32_t, 4> kEnvironmentViewFields{
    0x1ACu,  // far
    0x1B0u,  // far2 (the camera's far plane)
    0x1B4u,  // fog start
    0x1B8u,  // fog end
};
// Far beyond any level at 8X (p323 is 800); stops a runaway if a level start
// ever ran on values another session had already scaled.
constexpr float kMaximumViewDistance = 50000.0f;

struct DrawDistanceRecord {
    std::uint32_t environment{};
    std::array<float, 4> original{};
    std::array<float, 4> written{};
};
DrawDistanceRecord draw_distance_record;

float draw_distance_factor() {
    const float factor = socom_configuration().rendering.draw_distance;
    return std::isfinite(factor) ? std::clamp(factor, kDrawDistanceMin, kDrawDistanceMax) : 1.0f;
}

void scale_level_view_distance(psprecomp::GuestMemory &memory, std::uint32_t environment) {
    if (!memory.contains(environment + kEnvironmentViewFields.front(), 0x10u)) return;
    std::array<float, 4> current{};
    for (std::size_t i = 0u; i < current.size(); ++i)
        current[i] = std::bit_cast<float>(memory.load32(environment + kEnvironmentViewFields[i]));
    // The same environment still holding what this hook wrote (a level start
    // run again without the level being reloaded): scale from the originals.
    const bool already_scaled = draw_distance_record.environment == environment &&
                                current == draw_distance_record.written;
    const std::array<float, 4> original = already_scaled ? draw_distance_record.original : current;
    const float factor = draw_distance_factor();
    std::array<float, 4> scaled{};
    for (std::size_t i = 0u; i < scaled.size(); ++i) {
        const float value = original[i];
        scaled[i] = std::isfinite(value) && value > 0.0f ? std::min(value * factor, kMaximumViewDistance) : value;
        memory.store32(environment + kEnvironmentViewFields[i], std::bit_cast<std::uint32_t>(scaled[i]));
    }
    draw_distance_record = {environment, original, scaled};
    std::ostringstream line;
    line << "[draw-distance] mission start env=" << psprecomp::hex32(environment) << " factor=" << factor
         << " far=" << original[0] << "->" << scaled[0] << " far2=" << original[1] << "->" << scaled[1]
         << " fog=" << original[2] << ".." << original[3] << "->" << scaled[2] << ".." << scaled[3]
         << (already_scaled ? " (rescaled)" : "");
    std::cerr << line.str() << "\n";
    socom::runtime_log_line(line.str());
}

void install_draw_distance(psprecomp::Runtime &runtime) {
    draw_distance_record = DrawDistanceRecord{};
    const psprecomp::Runtime::RecompiledFunction original = runtime.registered_function(kViewSettingsCopy);
    if (original == nullptr) {
        std::cerr << "[draw-distance] view settings copy 0x0880A254 is not recompiled; draw distance disabled\n";
        return;
    }
    hud_original_functions[kViewSettingsCopy] = original;
    runtime.register_function(kViewSettingsCopy, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
        if (ctx.gpr[31] == kLevelStartViewCopyReturn) scale_level_view_distance(rt.memory(), ctx.gpr[4]);
        run_original(rt, ctx, kViewSettingsCopy);
    }, "socom_draw_distance_level_start");
}
