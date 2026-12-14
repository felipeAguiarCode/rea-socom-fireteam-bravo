// Gameplay hooks for the MODS settings (socom_gameplay_mods.inc), SOCOM FTB
// UCUS-98615 v1.01. Included by socom_profile.cpp after socom_aim_down_sights.inc.
// Every hook leaves the game untouched while the setting it serves is at its
// default (docs/09 "Modificadores de gameplay").
//
// Measured 2026-10-06 (static RE + PSPRECOMP_MODS_DIAG runs in mission 1):
//   0x089FCDAC  receive-hit routine: resolves the attacker from the hit info
//               (a2+60 -> actor registry 0x08D29E50, kept if it is a character)
//               and calls ApplyDamage at 0x089FD088 with s0 = hit info,
//               s1 = victim, s2 = attacker actor (0 when there is none).
//   0x08A0831C  ApplyDamage(a0 victim, a1 region 0..5, f12 damage, f13 armour
//               term) -> v0 applied. Health per region at actor+0x978..,
//               normalised health at +0x9C0.
//   actor+0xD8  side mask copied from the mission record (+0x154):
//               0x8xxxxxxx SEAL (player 0x84000006, LONESTAR 0x84000006),
//               0x4xxxxxxx enemy (CLL Soldier 0x40000020), 0xDxxxxxxx civilian.
//   0x08C42210  AutoAim byte (StoreOptions copies the AutoAim valve); 0 in the
//               campaign. Target lock is the PSP R button.
//   0x08D58584  HMOD TeamInfoBox (0x08D584D0) +0xB4: slot 1 actor (LONESTAR);
//               its per-frame update hides the slot's bar and icons while this
//               is null. +0xB0 is the slot's name label, a static object
//               (0x08C371A0) whose colour is RGBA floats at +0x60; alpha 0
//               hides the name (setting its text length does not).
//   actor+0x2C  root scene node of the character model; scene nodes (vtable
//               0x08C59B7C, the same class as the HUD widgets) are shown or
//               hidden by SetVisible 0x088A9288, which only sets / clears
//               bit 0 of node+0x98 (the HUD modules' Hide calls it with 0).
//   0x089510E0 / 0x089510F0  the squad command menu's callbacks: set the
//               addressee (1 = FIRETEAM) and issue the selected order to it
//               (5 = HOLD POSITION; the menu argument is only used by orders
//               that take a target). Captured from a real HOLD POSITION order.

constexpr std::uint32_t kApplyDamage = 0x08A0831Cu;
constexpr std::uint32_t kApplyDamageFromHit = 0x089FD090u;  // return address inside 0x089FCDAC
constexpr std::uint32_t kHitHandler = 0x08A0BAC0u;
constexpr std::uint32_t kActorSideOffset = 0xD8u;
constexpr std::uint32_t kAutoAimSetting = 0x08C42210u;
constexpr std::uint32_t kTeamInfoSlot1Label = 0x08D58580u;
constexpr std::uint32_t kTeamInfoSlot1Actor = 0x08D58584u;
constexpr std::uint32_t kPspTargetLock = 0x0200u;
// TCM (squad command menu) entry points, diagnostics only for now.
constexpr std::uint32_t kTcmSetAddressee = 0x089510E0u;
constexpr std::uint32_t kTcmSelect = 0x089510F0u;
constexpr std::uint32_t kTcmIssue = 0x089513C0u;
constexpr std::uint32_t kTcmIssueTarget = 0x08951484u;
constexpr std::uint32_t kTeamCommand = 0x08A3A244u;

bool mods_diag_enabled() {
    static const bool enabled = std::getenv("PSPRECOMP_MODS_DIAG") != nullptr;
    return enabled;
}

enum class ActorSide { None, Player, Teammate, Enemy, Other };

const char *side_name(ActorSide side) {
    switch (side) {
    case ActorSide::Player: return "player";
    case ActorSide::Teammate: return "teammate";
    case ActorSide::Enemy: return "enemy";
    case ActorSide::Other: return "other";
    case ActorSide::None: break;
    }
    return "none";
}

ActorSide actor_side(const psprecomp::GuestMemory &memory, std::uint32_t actor) {
    if (actor == 0u || !memory.contains(actor + kActorSideOffset, 4u)) return ActorSide::None;
    if (actor == memory.load32(kLocalPlayerActorPointer)) return ActorSide::Player;
    if (memory.load32(actor + 0xCu) != 3u) return ActorSide::Other;  // not a character
    switch (memory.load32(actor + kActorSideOffset) >> 28u) {
    case 0x8u: return ActorSide::Teammate;
    case 0x4u: return ActorSide::Enemy;
    default: return ActorSide::Other;  // civilians, hostages
    }
}

int side_health_percent(ActorSide side) {
    switch (side) {
    case ActorSide::Player: return gameplay_mods.player_health;
    case ActorSide::Teammate: return gameplay_mods.teammate_health;
    case ActorSide::Enemy: return gameplay_mods.enemy_health;
    default: return 100;
    }
}

int side_damage_percent(ActorSide side) {
    switch (side) {
    case ActorSide::Player: return gameplay_mods.player_damage;
    case ActorSide::Teammate: return gameplay_mods.teammate_damage;
    case ActorSide::Enemy: return gameplay_mods.enemy_damage;
    default: return 100;
    }
}

std::string actor_display_name(const psprecomp::GuestMemory &memory, std::uint32_t actor) {
    if (actor == 0u || !memory.contains(actor + 0x10u, 4u)) return "-";
    const std::uint32_t name = memory.load32(actor + 0x10u);
    if (name == 0u || !memory.contains(name, 1u)) return "?";
    std::string text;
    for (std::uint32_t index = 0; index < 24u; ++index) {
        const std::uint8_t value = memory.load8(name + index);
        if (value == 0u) break;
        text.push_back(value >= 0x20u && value < 0x7Fu ? static_cast<char>(value) : '.');
    }
    return text;
}

float actor_float(const psprecomp::GuestMemory &memory, std::uint32_t actor, std::uint32_t offset) {
    if (actor == 0u || !memory.contains(actor + offset, 4u)) return -1.0f;
    return std::bit_cast<float>(memory.load32(actor + offset));
}

// Second Operator off: the teammate (LONESTAR) stays in the mission for its
// scripts and objectives but cannot be hurt and hurts no one.
bool solo_ghost(ActorSide side) { return !gameplay_mods.second_operator && side == ActorSide::Teammate; }

void apply_damage_hook(psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
    if (gameplay_mods_damage_vanilla() && !mods_diag_enabled()) {
        run_original(rt, ctx, kApplyDamage);
        return;
    }
    const psprecomp::GuestMemory &memory = rt.memory();
    const std::uint32_t victim = ctx.gpr[4];
    const std::uint32_t return_address = ctx.gpr[31];
    // The attacker is only known on the hit path, where the caller already
    // resolved it into s2; explosions and other sources apply health only.
    const std::uint32_t attacker = return_address == kApplyDamageFromHit ? ctx.gpr[18] : 0u;
    const ActorSide victim_side = actor_side(memory, victim);
    const ActorSide attacker_side = actor_side(memory, attacker);
    const bool skip = solo_ghost(victim_side) || solo_ghost(attacker_side);
    double factor = 1.0;
    if (!gameplay_mods_damage_vanilla())
        factor = static_cast<double>(side_damage_percent(attacker_side)) / static_cast<double>(side_health_percent(victim_side));
    if (mods_diag_enabled()) {
        std::cerr << "[mods-dmg] victim=" << psprecomp::hex32(victim) << "(" << actor_display_name(memory, victim) << ","
                  << side_name(victim_side) << ") attacker=" << psprecomp::hex32(attacker) << "("
                  << actor_display_name(memory, attacker) << "," << side_name(attacker_side) << ") region=" << ctx.gpr[5]
                  << " dmg=" << ctx.fpr[12] << " f13=" << ctx.fpr[13] << " x" << factor << (skip ? " SKIP" : "")
                  << " ra=" << psprecomp::hex32(return_address) << " core=" << actor_float(memory, victim, 0x984u)
                  << "\n";
    }
    if (skip) {
        ctx.set_gpr(2, 0u);
        ctx.pc = return_address;
        return;
    }
    if (factor != 1.0) {
        // Damage and the armour term together, so the hit scales linearly.
        ctx.fpr[12] = static_cast<float>(ctx.fpr[12] * factor);
        ctx.fpr[13] = static_cast<float>(ctx.fpr[13] * factor);
    }
    run_original(rt, ctx, kApplyDamage);
    if (mods_diag_enabled() && ctx.pc == return_address)
        std::cerr << "[mods-dmg]   -> v0=" << ctx.gpr[2] << " core=" << actor_float(memory, victim, 0x984u)
                  << " norm=" << actor_float(memory, victim, 0x9C0u) << "\n";
}

void log_guest_call(const char *what, const psprecomp::AllegrexContext &ctx) {
    std::cerr << "[mods-tcm] " << what << " a0=" << psprecomp::hex32(ctx.gpr[4]) << " a1=" << psprecomp::hex32(ctx.gpr[5])
              << " a2=" << psprecomp::hex32(ctx.gpr[6]) << " a3=" << psprecomp::hex32(ctx.gpr[7])
              << " ra=" << psprecomp::hex32(ctx.gpr[31]) << "\n";
}

void install_gameplay_hooks(psprecomp::Runtime &runtime) {
    const auto keep_original = [&](std::uint32_t address) {
        const psprecomp::Runtime::RecompiledFunction original = runtime.registered_function(address);
        if (original == nullptr) throw psprecomp::Error("MODS hook target is not recompiled: " + psprecomp::hex32(address));
        hud_original_functions[address] = original;
    };
    keep_original(kApplyDamage);
    runtime.register_function(kApplyDamage, &apply_damage_hook, "mods_apply_damage");

    if (!mods_diag_enabled()) return;
    for (const std::uint32_t address : {kHitHandler, kTcmSetAddressee, kTcmSelect, kTcmIssue, kTcmIssueTarget, kTeamCommand}) {
        keep_original(address);
        runtime.register_function(address, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            const std::uint32_t self = ctx.pc;
            log_guest_call(self == kHitHandler ? "hit" : self == kTcmIssue ? "tcm_issue"
                           : self == kTcmIssueTarget ? "tcm_issue_target" : self == kTcmSetAddressee ? "tcm_addressee"
                           : self == kTcmSelect ? "tcm_select" : "team_command", ctx);
            if (self == kTcmIssue || self == kTcmIssueTarget)
                std::cerr << "[mods-tcm]   addressee=" << rt.memory().load32(0x08C409A8u)
                          << " sel=" << rt.memory().load32(0x08C409ACu) << "\n";
            run_original(rt, ctx, self);
        }, "mods_diag_hook");
    }
}

struct GameplayHookState {
    std::uint32_t last_actor{};
    bool autoaim_forced{};
    std::uint8_t autoaim_original{};
    std::uint64_t solo_order_due{};  // 0 = nothing pending
    std::uint32_t hidden_label{};    // name label whose alpha we zeroed
    std::uint32_t hidden_label_alpha{};
    std::uint32_t ghost_actor{};     // LONESTAR while Second Operator is off
} gameplay_hook_state;
constexpr std::uint32_t kActorRootNode = 0x2Cu;
constexpr std::uint32_t kSceneNodeFlags = 0x98u;
constexpr std::uint32_t kSceneNodeVisible = 0x1u;

// Clears (or restores) the visible bit of a character's root scene node, as
// the game's own SetVisible does.
void set_actor_model_visible(psprecomp::GuestMemory &memory, std::uint32_t actor, bool visible) {
    if (actor == 0u || !memory.contains(actor + kActorRootNode, 4u)) return;
    const std::uint32_t node = memory.load32(actor + kActorRootNode);
    if (node == 0u || !memory.contains(node + kSceneNodeFlags, 4u)) return;
    const std::uint32_t flags = memory.load32(node + kSceneNodeFlags);
    const std::uint32_t wanted = visible ? flags | kSceneNodeVisible : flags & ~kSceneNodeVisible;
    if (wanted != flags) memory.store32(node + kSceneNodeFlags, wanted);
}
constexpr std::uint32_t kTcmAddresseeFireteam = 1u;
constexpr std::uint32_t kTcmHoldPosition = 5u;
constexpr std::uint64_t kSoloOrderDelayVblanks = 90u;

// Second Operator off: once the mission is playable, the game's own HOLD
// POSITION order keeps LONESTAR at the insertion point, out of the fight. He
// still answers the orders the player gives (objectives that need him), but
// he takes and deals no damage (apply_damage_hook) and leaves the HUD.
void issue_solo_hold_order(psprecomp::Runtime &rt, const psprecomp::AllegrexContext &ctx, std::uint32_t player) {
    const bool addressed = call_guest_function(rt, ctx, kTcmSetAddressee, {0x08C40900u, player, kTcmAddresseeFireteam});
    const bool ordered = addressed && call_guest_function(rt, ctx, kTcmSelect, {0u, player, kTcmHoldPosition});
    std::cerr << "[mods] second operator off: HOLD POSITION " << (ordered ? "issued" : "failed") << "\n";
}

// Once per pad read on the game's main thread, before the samples are written.
void update_gameplay_hooks(psprecomp::Runtime &rt, const psprecomp::AllegrexContext &ctx) {
    psprecomp::GuestMemory &memory = rt.memory();
    GameplayHookState &state = gameplay_hook_state;
    const std::uint32_t actor = memory.load32(kLocalPlayerActorPointer);
    const bool in_mission = actor != 0u;
    // The player actor reuses the same address mission after mission, so a
    // mission start is the 0 -> actor edge.
    const bool mission_started = in_mission && state.last_actor == 0u;
    if (mods_diag_enabled() && mission_started)
        std::cerr << "[mods] mission actor=" << psprecomp::hex32(actor) << " autoaim_byte="
                  << static_cast<int>(memory.load8(kAutoAimSetting)) << " difficulty=" << memory.load32(0x08C40DE0u) << "\n";
    state.last_actor = actor;
    // A load can leave a stale pointer: keep it only while it is still a SEAL.
    if (!in_mission || mission_started ||
        (state.ghost_actor != 0u && actor_side(memory, state.ghost_actor) != ActorSide::Teammate))
        state.ghost_actor = 0u;
    if (!in_mission) state.solo_order_due = 0u;
    if (mission_started && !gameplay_mods.second_operator)
        state.solo_order_due = display_vblank_index + kSoloOrderDelayVblanks;
    if (state.solo_order_due != 0u && display_vblank_index >= state.solo_order_due && dispatch_suspend_depth == 0u) {
        const bool alive = (memory.load16(actor + 0xF0u) & 0x1000u) != 0u;
        if (memory.load32(kHudScreenState) == 1u && !mission_dialog_up(memory) && !pause_menu_visible(memory) && alive) {
            state.solo_order_due = 0u;
            issue_solo_hold_order(rt, ctx, actor);
        } else {
            state.solo_order_due = display_vblank_index + 30u;  // briefing line, help tips: retry shortly
        }
    }

    // Aim Assist off: no target lock (the game never sees its button), no
    // AutoAim bullet bending, and the pad's right stick aims vertically.
    const bool assist_off = !gameplay_mods.aim_assist && in_mission;
    gameplay_masked_buttons = assist_off ? kPspTargetLock : 0u;
    if (assist_off) {
        const std::uint8_t autoaim = memory.load8(kAutoAimSetting);
        if (autoaim != 0u) {
            if (!state.autoaim_forced) state.autoaim_original = autoaim;
            state.autoaim_forced = true;
            memory.store8(kAutoAimSetting, 0u);
        }
        if (!host_menu_captures_input && !menu_pointer_active) apply_pad_pitch(memory, display_window_input().pad_look_y);
    } else if (state.autoaim_forced) {
        memory.store8(kAutoAimSetting, state.autoaim_original);
        state.autoaim_forced = false;
    }

    // Second Operator off: LONESTAR's health bar leaves the HUD (the box's
    // own update hides a slot without an actor).
    if (!gameplay_mods.second_operator && in_mission) {
        const std::uint32_t teammate = memory.load32(kTeamInfoSlot1Actor);
        if (teammate != 0u && actor_side(memory, teammate) == ActorSide::Teammate) {
            state.ghost_actor = teammate;
            memory.store32(kTeamInfoSlot1Actor, 0u);
        }
        // ...his model with it (kept hidden: the game may show it again)...
        set_actor_model_visible(memory, state.ghost_actor, false);
        // ...and the name label with it (transparent; restored when the
        // second operator is back).
        const std::uint32_t label = memory.load32(kTeamInfoSlot1Label);
        if (label != 0u && memory.contains(label + 0x6Cu, 4u) && memory.load32(label + 0x6Cu) != 0u) {
            state.hidden_label = label;
            state.hidden_label_alpha = memory.load32(label + 0x6Cu);
            memory.store32(label + 0x6Cu, 0u);
        }
    } else if (gameplay_mods.second_operator) {
        if (state.hidden_label != 0u) {
            memory.store32(state.hidden_label + 0x6Cu, state.hidden_label_alpha);
            state.hidden_label = 0u;
        }
        if (state.ghost_actor != 0u && in_mission) set_actor_model_visible(memory, state.ghost_actor, true);
        state.ghost_actor = 0u;
    }
}
