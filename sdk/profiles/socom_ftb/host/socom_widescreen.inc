// Hor+ widescreen for SOCOM FTB (UCUS-98615 v1.01), docs/05 section 5.6
// strategies (A) + (C). Included by socom_profile.cpp before install_profile().
//
// Measured 2026-10-06 (static RE of BOOT.BIN, SPIKE-GFX-002):
//   * every 3D view is built by 0x088BAAB8 BuildPerspective(out = $a0,
//     offset = $a1, fov = $f12, aspect = $f13, near = $f14, far = $f15);
//   * it writes M00 = cot(fov/2) and M11 = aspect * cot(fov/2): the FOV is
//     HORIZONTAL and the vertical one follows from the aspect;
//   * the camera objects pass fov 70 degrees (0x3F9C61AB) and aspect
//     480/272 = 1.7647 (0x3FE1E1E2, written at camera+0x5C0/+0x5C4 by the two
//     camera constructors at 0x08AA9ED0 and 0x08AB1360).
//
// Hor+ keeps the vertical FOV and widens the horizontal one by k, the ratio
// between the presented aspect and the PSP's 480:272:
//   fov' = 2 atan(k tan(fov/2)),  aspect' = k aspect
// so M00' = M00 / k and M11' = M11. The guest still renders into its 480x272
// framebuffer; the internal render target is k times wider (anamorphic,
// strategy C) and is presented at the wide aspect, which undoes the
// horizontal squeeze. 2D interface draws are pulled back into the central
// 480:272 box by the HUD correction in ge_renderer.cpp, so the HUD keeps its
// shape and the pointer maps through the same factor.
//
// Only projections built with the PSP aspect are touched: a pass with another
// aspect (render-to-texture) keeps its own. The zoom of scopes and the digital
// camera changes fov, not aspect, so they widen consistently too.

constexpr std::uint32_t kBuildPerspective = 0x088BAAB8u;

struct WidescreenState {
    float factor{1.0f};
    std::uint64_t widened{};
    std::uint64_t kept{};
} widescreen;

// Horizontal pointer correction for 2D UI drawn through the HUD shrink: a
// point on the presented 480-wide image maps back to the coordinate the game
// laid the element out at.
float widescreen_ui_x(float presented_x) {
    if (widescreen.factor <= 1.0001f) return presented_x;
    return 240.0f + (presented_x - 240.0f) * widescreen.factor;
}

void install_widescreen(psprecomp::Runtime &runtime) {
    widescreen = WidescreenState{};
    widescreen.factor = active_widescreen_factor();
    if (widescreen.factor <= 1.0001f) return;
    const psprecomp::Runtime::RecompiledFunction original = runtime.registered_function(kBuildPerspective);
    if (original == nullptr) {
        // The feature reports itself as unavailable instead of crashing
        // (docs/03 section 8: a hook whose target is missing is not installed).
        std::cerr << "[widescreen] BuildPerspective 0x088BAAB8 is not recompiled; widescreen disabled\n";
        widescreen.factor = 1.0f;
        return;
    }
    hud_original_functions[kBuildPerspective] = original;
    std::cerr << "[widescreen] Hor+ factor " << widescreen.factor << "\n";
    runtime.register_function(kBuildPerspective, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
        constexpr float kPspAspect = 480.0f / 272.0f;
        const float fov = ctx.fpr[12];
        const float aspect = ctx.fpr[13];
        if (std::abs(aspect - kPspAspect) < 1.0e-3f && fov > 0.0f && fov < 3.0f) {
            const float k = widescreen.factor;
            ctx.fpr[12] = 2.0f * std::atan(k * std::tan(0.5f * fov));
            ctx.fpr[13] = aspect * k;
            ++widescreen.widened;
        } else {
            ++widescreen.kept;
        }
        static const bool diag = std::getenv("PSPRECOMP_WIDESCREEN_DIAG") != nullptr;
        if (diag && ((widescreen.widened + widescreen.kept) % 600u) == 1u)
            std::cerr << "[widescreen] fov=" << fov << " aspect=" << aspect << " widened=" << widescreen.widened
                      << " kept=" << widescreen.kept << "\n";
        run_original(rt, ctx, kBuildPerspective);
    }, "widescreen_build_perspective");
}
