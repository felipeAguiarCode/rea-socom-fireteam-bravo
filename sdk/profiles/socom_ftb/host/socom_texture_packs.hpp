#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace socom {

// Texture dumping and replacement (docs/08-hud-and-textures.md part A,
// ADR-0006). A texture is identified by its content, not by where the game
// put it: the 64-bit FNV-1a of the decoded RGBA8 base level together with its
// size, written as "<width>x<height>_<16 hex digits>.png". The same picture
// gets the same name in every session and every mission, wherever it is in
// guest memory and whatever palette address it used (TEST-TEX-001).
//
// Replacement PNGs are looked up, later wins, in:
//   1. each enabled mod's textures\ folder, in load order (socom_mods.cpp);
//   2. %LOCALAPPDATA%\SOCOM-FTB\<variant>\textures\replacements\ (any depth).
// A replacement may be any size with the original's aspect ratio (2x, 4x...);
// UVs are normalized, so the game's mapping is unchanged (REQ-TEX-004). A file
// that fails to load, is larger than 8192 px or has another aspect ratio is
// reported once in the log and the original is used (REQ-TEX-005).
//
// Dumping ([Textures] Dump=true or PSPRECOMP_TEXTURE_DUMP=1) writes each new
// texture once to textures\dump\ on a background thread.

struct TextureReplacement {
    std::uint32_t width{};
    std::uint32_t height{};
    std::vector<std::byte> rgba8;  // base level, R8G8B8A8, straight alpha
};

struct TexturePackStatus {
    bool dumping{};
    std::size_t replacement_files{};
    std::size_t replaced_uploads{};
    std::size_t rejected_files{};
    std::size_t dumped_files{};
};

// Scans the replacement folders and starts the dump worker when enabled.
// Called once at start, after the mod loader. Safe mode skips it.
void texture_packs_initialize(const std::vector<std::filesystem::path> &mod_texture_folders);

// True when uploads should compute content ids (a replacement exists or the
// dump is on); otherwise the texture path does no extra work.
[[nodiscard]] bool texture_packs_active() noexcept;

[[nodiscard]] std::uint64_t texture_content_id(std::span<const std::byte> rgba8, std::uint32_t width,
                                               std::uint32_t height) noexcept;
[[nodiscard]] std::string texture_file_name(std::uint64_t id, std::uint32_t width, std::uint32_t height);

// Decoded replacement for this texture, or nullptr. Decoding happens on the
// first request and is cached.
[[nodiscard]] std::shared_ptr<const TextureReplacement> texture_replacement_for(std::uint64_t id, std::uint32_t width,
                                                                                std::uint32_t height);

// Queues a dump of this texture (no-op if the dump is off or it was written).
void texture_dump_submit(std::uint64_t id, std::uint32_t width, std::uint32_t height,
                         std::span<const std::byte> rgba8);

[[nodiscard]] TexturePackStatus texture_pack_status();
void texture_packs_shutdown() noexcept;

// PNG helpers (WIC), exposed for the tests and the dump worker.
[[nodiscard]] bool write_png_rgba8(const std::filesystem::path &path, std::uint32_t width, std::uint32_t height,
                                   std::span<const std::byte> rgba8, std::string &error);
[[nodiscard]] bool read_png_rgba8(const std::filesystem::path &path, TextureReplacement &image, std::string &error);

} // namespace socom

namespace socom {
// The replacement as a packed mip chain (level 0 first) with `mip_levels`
// levels, each a 2x2 box filter of the one before.
[[nodiscard]] std::vector<std::byte> build_replacement_chain(const TextureReplacement &image, std::uint32_t mip_levels);
} // namespace socom
