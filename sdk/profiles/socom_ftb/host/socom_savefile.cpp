#include "socom_savefile.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <system_error>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <compressapi.h>
#endif

namespace socom {
namespace {

constexpr char kMagic[8] = {'S', 'O', 'C', 'O', 'M', 'S', 'S', '1'};
constexpr std::uint32_t kFormatVersion = 1u;

struct SlotHeader {
    char magic[8];
    std::uint32_t version;
    std::uint32_t reserved;
    std::int64_t saved_unix_time;
    char mission_file[16];
    char mission_name[48];
    std::uint64_t raw_size;
    std::uint64_t compressed_size;
};

void copy_text(char *destination, std::size_t capacity, const std::string &text) {
    std::memset(destination, 0, capacity);
    std::memcpy(destination, text.data(), std::min(text.size(), capacity - 1u));
}

std::string text_of(const char *source, std::size_t capacity) {
    return std::string(source, strnlen(source, capacity));
}

bool compress(std::span<const std::uint8_t> input, std::vector<std::uint8_t> &output) {
#if defined(_WIN32)
    COMPRESSOR_HANDLE compressor = nullptr;
    if (!CreateCompressor(COMPRESS_ALGORITHM_XPRESS_HUFF, nullptr, &compressor)) return false;
    SIZE_T needed = 0;
    Compress(compressor, input.data(), input.size(), nullptr, 0, &needed);
    output.resize(needed);
    SIZE_T written = 0;
    const bool ok = Compress(compressor, input.data(), input.size(), output.data(), output.size(), &written) != FALSE;
    CloseCompressor(compressor);
    if (!ok) return false;
    output.resize(written);
    return true;
#else
    output.assign(input.begin(), input.end());
    return true;
#endif
}

bool decompress(std::span<const std::uint8_t> input, std::size_t raw_size, std::vector<std::uint8_t> &output) {
#if defined(_WIN32)
    DECOMPRESSOR_HANDLE decompressor = nullptr;
    if (!CreateDecompressor(COMPRESS_ALGORITHM_XPRESS_HUFF, nullptr, &decompressor)) return false;
    output.resize(raw_size);
    SIZE_T written = 0;
    const bool ok = Decompress(decompressor, input.data(), input.size(), output.data(), output.size(), &written) != FALSE;
    CloseDecompressor(decompressor);
    return ok && written == raw_size;
#else
    if (input.size() != raw_size) return false;
    output.assign(input.begin(), input.end());
    return true;
#endif
}

bool read_header(std::ifstream &input, SlotHeader &header) {
    input.read(reinterpret_cast<char *>(&header), sizeof(header));
    return input.gcount() == static_cast<std::streamsize>(sizeof(header)) &&
           std::memcmp(header.magic, kMagic, sizeof(kMagic)) == 0 && header.version == kFormatVersion;
}

} // namespace

std::filesystem::path save_slot_path(const std::filesystem::path &directory, int slot) {
    return directory / ("slot" + std::to_string(slot) + ".sst");
}

SaveSlotInfo read_save_slot_info(const std::filesystem::path &directory, int slot) {
    SaveSlotInfo info;
    info.slot = slot;
    std::ifstream input(save_slot_path(directory, slot), std::ios::binary);
    SlotHeader header{};
    if (!input || !read_header(input, header)) return info;
    info.present = true;
    info.saved_unix_time = header.saved_unix_time;
    info.mission_file = text_of(header.mission_file, sizeof(header.mission_file));
    info.mission_name = text_of(header.mission_name, sizeof(header.mission_name));
    return info;
}

bool write_save_slot(const std::filesystem::path &directory, const SaveSlotInfo &info,
                     std::span<const std::uint8_t> payload, std::string &error) {
    std::error_code ec;
    std::filesystem::create_directories(directory, ec);
    std::vector<std::uint8_t> packed;
    if (!compress(payload, packed)) {
        error = "compression failed";
        return false;
    }
    SlotHeader header{};
    std::memcpy(header.magic, kMagic, sizeof(kMagic));
    header.version = kFormatVersion;
    header.saved_unix_time = info.saved_unix_time;
    copy_text(header.mission_file, sizeof(header.mission_file), info.mission_file);
    copy_text(header.mission_name, sizeof(header.mission_name), info.mission_name);
    header.raw_size = payload.size();
    header.compressed_size = packed.size();
    // Write next to the slot and rename over it, so a crash mid-write never
    // leaves a half-written slot behind.
    const auto target = save_slot_path(directory, info.slot);
    auto temporary = target;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char *>(&header), sizeof(header));
        output.write(reinterpret_cast<const char *>(packed.data()), static_cast<std::streamsize>(packed.size()));
        if (!output) {
            error = "write failed: " + temporary.string();
            return false;
        }
    }
    std::filesystem::rename(temporary, target, ec);
    if (ec) {
        error = "rename failed: " + ec.message();
        return false;
    }
    return true;
}

std::optional<std::vector<std::uint8_t>> read_save_slot_payload(const std::filesystem::path &directory, int slot,
                                                                std::string &error) {
    std::ifstream input(save_slot_path(directory, slot), std::ios::binary);
    SlotHeader header{};
    if (!input || !read_header(input, header)) {
        error = "slot is empty or not a save state";
        return std::nullopt;
    }
    std::vector<std::uint8_t> packed(static_cast<std::size_t>(header.compressed_size));
    input.read(reinterpret_cast<char *>(packed.data()), static_cast<std::streamsize>(packed.size()));
    if (input.gcount() != static_cast<std::streamsize>(packed.size())) {
        error = "slot file is truncated";
        return std::nullopt;
    }
    std::vector<std::uint8_t> payload;
    if (!decompress(packed, static_cast<std::size_t>(header.raw_size), payload)) {
        error = "decompression failed";
        return std::nullopt;
    }
    return payload;
}

} // namespace socom
