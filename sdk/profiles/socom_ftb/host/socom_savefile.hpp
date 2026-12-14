#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace socom {

// Save-state slot files (pause menu SAVE GAME / LOAD GAME). A slot is a small
// header plus the machine snapshot compressed with the Windows Compression API
// (XPRESS + Huffman): PSP RAM is mostly zeros and repeated tables, so a
// 34 MiB snapshot lands at a few MiB and saves in well under a second.
struct SaveSlotInfo {
    int slot{};
    bool present{};
    std::int64_t saved_unix_time{};
    std::string mission_file;  // "p331"
    std::string mission_name;  // "VILLAGE RECON"
};

[[nodiscard]] std::filesystem::path save_slot_path(const std::filesystem::path &directory, int slot);
[[nodiscard]] SaveSlotInfo read_save_slot_info(const std::filesystem::path &directory, int slot);
[[nodiscard]] bool write_save_slot(const std::filesystem::path &directory, const SaveSlotInfo &info,
                                   std::span<const std::uint8_t> payload, std::string &error);
[[nodiscard]] std::optional<std::vector<std::uint8_t>> read_save_slot_payload(
    const std::filesystem::path &directory, int slot, std::string &error);

} // namespace socom
