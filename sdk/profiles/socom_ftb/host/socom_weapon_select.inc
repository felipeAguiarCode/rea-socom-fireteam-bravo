// Direct weapon switching for the PC controls (mouse wheel, number keys), SOCOM
// FTB UCUS-98615 v1.01. Included by socom_profile.cpp before install_profile().
//
// On the PSP, D-pad left opens the WEAPON SELECT list (HMOD WeaponSelection,
// 0x08D58420) and X equips the highlighted item. A PC shooter switches
// without a menu, so the wheel and the slot keys call the game's own equip
// routine instead. Measured 2026-10-06 (RAM diffs while equipping M4 -> SMG ->
// grenade, write-watch on the current-weapon field):
//   * the local player's actor (global 0x08D1A9B8) holds its weapon component
//     at actor+0x79C; component+0xA0 points back to the actor;
//   * component+0x50/+0x54/+0x58 is a std::vector<Weapon*> (begin, end,
//     capacity) in loadout order -- the order of the WEAPON SELECT list;
//   * component+0x8C is the equipped weapon (actor+0x828);
//   * 0x08A115E8(component, weapon, flag) is the equip entry used throughout
//     the game (it forwards to 0x08A18B8C(component, weapon, 0, flag), which
//     runs the switch and stores component+0x8C); callers pass flag 1;
//   * a weapon's first word is its definition, whose name is inline at +0x8
//     ("M4A1", "HK7", "M67", "MARK 141");
//   * equipment is a second vector at component+0x60/+0x64 (BINOCULARS,
//     DIGITAL CAMERA); an item's definition is at +0x4, name again at +0x8.
//     WEAPON SELECT lists weapons then equipment, and picks an entry with
//     0x08A11A18(component, index), which equips a weapon or, past the
//     weapons, the equipment item through 0x08A18B8C(component, 0, item, 1)
//     -- the camera's viewfinder mode. The DIGITAL CAMERA action (key 0)
//     calls that same routine with the camera's index (captured from a native
//     WEAPON SELECT camera pick, PSPRECOMP_TRACE_EQUIP, mission P334).
// Requests are applied from the pad poll on the game's main thread, only when
// the component validates and no pause/host menu is up.

constexpr std::uint32_t kWeaponComponentOffset = 0x79Cu;
constexpr std::uint32_t kWeaponInventoryBegin = 0x50u;
constexpr std::uint32_t kWeaponInventoryEnd = 0x54u;
constexpr std::uint32_t kWeaponCurrent = 0x8Cu;
constexpr std::uint32_t kWeaponComponentOwner = 0xA0u;
constexpr std::uint32_t kEquipWeapon = 0x08A115E8u;
constexpr std::uint32_t kEquipWeaponCore = 0x08A18B8Cu;
constexpr std::uint32_t kMaxInventory = 16u;
constexpr std::uint32_t kWeaponDefinitionName = 0x8u;
constexpr std::uint32_t kEquipmentBegin = 0x60u;
constexpr std::uint32_t kEquipmentEnd = 0x64u;
constexpr std::uint32_t kEquipmentDefinition = 0x4u;
constexpr std::uint32_t kSelectListEntry = 0x08A11A18u;

// Name of a weapon (definition at +0) or equipment item (definition at +4).
std::string item_definition_name(const psprecomp::GuestMemory &memory, std::uint32_t item, std::uint32_t definition_offset) {
    if (item == 0u || !memory.contains(item + definition_offset, 4u)) return {};
    const std::uint32_t definition = memory.load32(item + definition_offset);
    if (definition == 0u || !memory.contains(definition + kWeaponDefinitionName, 32u)) return {};
    std::string name;
    for (std::uint32_t index = 0; index < 32u; ++index) {
        const std::uint8_t value = memory.load8(definition + kWeaponDefinitionName + index);
        if (value == 0u) break;
        name.push_back(static_cast<char>(value));
    }
    return name;
}

void apply_weapon_requests(psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
    int step = 0;
    int slot = 0;
    display_window_take_weapon_request(step, slot);
    if (step == 0 && slot == 0) return;
    psprecomp::GuestMemory &memory = rt.memory();
    if (host_menu_captures_input || menu_pointer_active || pause_menu_visible(memory)) return;
    const std::uint32_t actor = memory.load32(kLocalPlayerActorPointer);
    if (actor == 0u || !memory.contains(actor + kWeaponComponentOffset, kWeaponComponentOwner + 4u)) return;
    const std::uint32_t component = actor + kWeaponComponentOffset;
    if (memory.load32(component + kWeaponComponentOwner) != actor) return;
    const std::uint32_t begin = memory.load32(component + kWeaponInventoryBegin);
    const std::uint32_t end = memory.load32(component + kWeaponInventoryEnd);
    if (end <= begin || (end - begin) % 4u != 0u || (end - begin) / 4u > kMaxInventory ||
        !memory.contains(begin, end - begin))
        return;
    const int count = static_cast<int>((end - begin) / 4u);
    const std::uint32_t current = memory.load32(component + kWeaponCurrent);
    int index = -1;
    for (int i = 0; i < count; ++i)
        if (memory.load32(begin + 4u * static_cast<std::uint32_t>(i)) == current) index = i;
    int target = -1;
    if (slot == kWeaponSlotDigitalCamera) {
        const std::uint32_t equipment_begin = memory.load32(component + kEquipmentBegin);
        const std::uint32_t equipment_end = memory.load32(component + kEquipmentEnd);
        int camera = -1;
        if (equipment_end > equipment_begin && (equipment_end - equipment_begin) % 4u == 0u &&
            (equipment_end - equipment_begin) / 4u <= kMaxInventory && memory.contains(equipment_begin, equipment_end - equipment_begin)) {
            const int equipment_count = static_cast<int>((equipment_end - equipment_begin) / 4u);
            for (int i = 0; i < equipment_count && camera < 0; ++i) {
                const std::uint32_t item = memory.load32(equipment_begin + 4u * static_cast<std::uint32_t>(i));
                if (item_definition_name(memory, item, kEquipmentDefinition) == "DIGITAL CAMERA") camera = i;
            }
        }
        if (camera < 0) {
            show_toast("NO DIGITAL CAMERA IN THIS LOADOUT", 1800);
            return;
        }
        const bool selected = call_guest_function(
            rt, ctx, kSelectListEntry, {component, static_cast<std::uint32_t>(count + camera)});
        if (std::getenv("PSPRECOMP_WEAPON_DIAG") != nullptr)
            std::cerr << "[weapon] digital camera = equipment " << camera << " (list entry " << count + camera << ") "
                      << (selected ? "selected" : "call failed") << "\n";
        return;
    } else if (slot > 0) {
        if (slot <= count) target = slot - 1;
    } else {
        const int from = index < 0 ? 0 : index;
        target = ((from + step) % count + count) % count;
    }
    if (target < 0) return;
    const std::uint32_t weapon = memory.load32(begin + 4u * static_cast<std::uint32_t>(target));
    if (weapon == 0u || weapon == current) return;
    const bool equipped = call_guest_function(rt, ctx, kEquipWeapon, {component, weapon, 1u});
    if (std::getenv("PSPRECOMP_WEAPON_DIAG") != nullptr)
        std::cerr << "[weapon] step=" << step << " slot=" << slot << " " << index << " -> " << target << " ("
                  << psprecomp::hex32(weapon) << ") " << (equipped ? "equipped" : "call failed") << "\n";
}

void install_weapon_select(psprecomp::Runtime &runtime) {
    // PSPRECOMP_TRACE_EQUIP: log every equip with its caller (diagnostics).
    if (std::getenv("PSPRECOMP_TRACE_EQUIP") != nullptr) {
        hud_original_functions[kEquipWeaponCore] = runtime.registered_function(kEquipWeaponCore);
        runtime.register_function(kEquipWeaponCore, [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            std::cerr << "[equip] component=" << psprecomp::hex32(ctx.gpr[4]) << " weapon=" << psprecomp::hex32(ctx.gpr[5])
                      << " a2=" << ctx.gpr[6] << " a3=" << ctx.gpr[7] << " ra=" << psprecomp::hex32(ctx.gpr[31]) << "\n";
            run_original(rt, ctx, kEquipWeaponCore);
        }, "trace_equip");
    }
}
