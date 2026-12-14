#include "socom_game_import.hpp"

#include "socom_player_paths.hpp"
#include "socom_runtime_log.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <commdlg.h>
#endif

namespace socom {
namespace {

constexpr std::uint64_t kSector = 2048u;
constexpr std::array<const char *, 3> kRequiredFiles{
    "PSP_GAME/PARAM.SFO",
    "PSP_GAME/USRDIR/RUN/GLOBAL.ZDB",
    "PSP_GAME/USRDIR/RUN/UI/UI.ZDB",
};
constexpr const char *kBootRelative = "PSP_GAME/SYSDIR/BOOT.BIN";
constexpr const char *kSkippedPrefix = "PSP_GAME/SYSDIR/UPDATE/";

#if defined(_WIN32)
// SHA-256 through CNG, incremental so large reads can report progress.
class Sha256 {
public:
    Sha256() {
        if (BCryptOpenAlgorithmProvider(&algorithm_, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return;
        if (BCryptCreateHash(algorithm_, &hash_, nullptr, 0, nullptr, 0, 0) != 0) hash_ = nullptr;
    }
    ~Sha256() {
        if (hash_ != nullptr) BCryptDestroyHash(hash_);
        if (algorithm_ != nullptr) BCryptCloseAlgorithmProvider(algorithm_, 0);
    }
    Sha256(const Sha256 &) = delete;
    Sha256 &operator=(const Sha256 &) = delete;

    [[nodiscard]] bool valid() const noexcept { return hash_ != nullptr; }
    void update(const void *data, std::size_t size) {
        if (hash_ != nullptr && size != 0u)
            BCryptHashData(hash_, static_cast<PUCHAR>(const_cast<void *>(data)), static_cast<ULONG>(size), 0);
    }
    [[nodiscard]] std::string hex() {
        std::array<unsigned char, 32> digest{};
        if (hash_ == nullptr || BCryptFinishHash(hash_, digest.data(), static_cast<ULONG>(digest.size()), 0) != 0)
            return {};
        static constexpr char kDigits[] = "0123456789abcdef";
        std::string text;
        for (const unsigned char byte : digest) {
            text.push_back(kDigits[byte >> 4u]);
            text.push_back(kDigits[byte & 15u]);
        }
        return text;
    }

private:
    BCRYPT_ALG_HANDLE algorithm_{};
    BCRYPT_HASH_HANDLE hash_{};
};

// Read-only, shared-read handle on the image. FILE_SHARE_READ only: nobody
// may write the ISO while it is being imported.
class ImageFile {
public:
    explicit ImageFile(const std::filesystem::path &path) {
        handle_ = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) return;
        LARGE_INTEGER size{};
        if (GetFileSizeEx(handle_, &size)) size_ = static_cast<std::uint64_t>(size.QuadPart);
        FILETIME written{};
        if (GetFileTime(handle_, nullptr, nullptr, &written))
            write_time_ = (static_cast<std::uint64_t>(written.dwHighDateTime) << 32u) | written.dwLowDateTime;
    }
    ~ImageFile() {
        if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_);
    }
    ImageFile(const ImageFile &) = delete;
    ImageFile &operator=(const ImageFile &) = delete;

    [[nodiscard]] bool open() const noexcept { return handle_ != INVALID_HANDLE_VALUE; }
    [[nodiscard]] std::uint64_t size() const noexcept { return size_; }
    [[nodiscard]] std::uint64_t write_time() const noexcept { return write_time_; }

    bool read(std::uint64_t offset, void *buffer, std::size_t length) const {
        auto *out = static_cast<std::uint8_t *>(buffer);
        while (length != 0u) {
            OVERLAPPED at{};
            at.Offset = static_cast<DWORD>(offset);
            at.OffsetHigh = static_cast<DWORD>(offset >> 32u);
            const DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(length, 1u << 24u));
            DWORD got = 0;
            if (!ReadFile(handle_, out, chunk, &got, &at) || got == 0u) return false;
            out += got;
            offset += got;
            length -= got;
        }
        return true;
    }

private:
    HANDLE handle_{INVALID_HANDLE_VALUE};
    std::uint64_t size_{};
    std::uint64_t write_time_{};
};

std::uint32_t le32(const std::uint8_t *bytes) {
    return static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8u) |
           (static_cast<std::uint32_t>(bytes[2]) << 16u) | (static_cast<std::uint32_t>(bytes[3]) << 24u);
}

struct IsoEntry {
    std::string path;  // "PSP_GAME/SYSDIR/BOOT.BIN"
    std::uint32_t lba{};
    std::uint32_t size{};
};

// ISO9660 directory walk, as in tools/prepare_game.py, with the defensive
// checks a file chosen by the player needs: bounded depth and entry count,
// extents inside the image, no names that could escape the destination.
bool walk_iso(const ImageFile &image, std::vector<IsoEntry> &entries, std::string &error) {
    std::array<std::uint8_t, kSector> descriptor{};
    std::uint32_t root_lba = 0u;
    std::uint32_t root_size = 0u;
    for (std::uint64_t sector = 16u; sector < 64u; ++sector) {
        if (!image.read(sector * kSector, descriptor.data(), descriptor.size())) break;
        if (std::memcmp(descriptor.data() + 1, "CD001", 5) != 0) break;
        if (descriptor[0] == 1u) {
            root_lba = le32(descriptor.data() + 156u + 2u);
            root_size = le32(descriptor.data() + 156u + 10u);
            break;
        }
        if (descriptor[0] == 255u) break;
    }
    if (root_size == 0u) {
        error = "The file is not an ISO9660 disc image (no primary volume descriptor).";
        return false;
    }

    struct Pending {
        std::uint32_t lba;
        std::uint32_t size;
        std::string prefix;
        int depth;
    };
    std::vector<Pending> stack{{root_lba, root_size, "", 0}};
    std::vector<std::uint8_t> data;
    while (!stack.empty()) {
        const Pending directory = stack.back();
        stack.pop_back();
        if (directory.depth > 16 || directory.size > (16u << 20u) ||
            (static_cast<std::uint64_t>(directory.lba) * kSector + directory.size) > image.size()) {
            error = "The disc image has an invalid directory structure.";
            return false;
        }
        data.assign(directory.size, 0u);
        if (!image.read(static_cast<std::uint64_t>(directory.lba) * kSector, data.data(), data.size())) {
            error = "Could not read the disc image (read error).";
            return false;
        }
        std::size_t offset = 0u;
        while (offset < data.size()) {
            const std::uint8_t length = data[offset];
            if (length == 0u) {
                offset = (offset / kSector + 1u) * kSector;
                continue;
            }
            if (length < 34u || offset + length > data.size()) {
                error = "The disc image has a damaged directory record.";
                return false;
            }
            const std::uint8_t *record = data.data() + offset;
            offset += length;
            const std::uint32_t extent = le32(record + 2u);
            const std::uint32_t extent_size = le32(record + 10u);
            const std::uint8_t flags = record[25];
            const std::uint8_t name_length = record[32];
            if (33u + name_length > length) continue;
            if (name_length == 1u && (record[33] == 0u || record[33] == 1u)) continue;  // . and ..
            std::string name(reinterpret_cast<const char *>(record + 33), name_length);
            if (const std::size_t version = name.find(';'); version != std::string::npos) name.resize(version);
            while (!name.empty() && name.back() == '.') name.pop_back();
            const bool safe = !name.empty() && name != ".." &&
                              name.find_first_of("/\\:*?\"<>|") == std::string::npos &&
                              std::all_of(name.begin(), name.end(), [](unsigned char ch) { return ch >= 0x20u && ch < 0x7Fu; });
            if (!safe) {
                error = "The disc image contains an invalid file name.";
                return false;
            }
            const std::string path = directory.prefix + name;
            if ((flags & 2u) != 0u) {
                stack.push_back({extent, extent_size, path + "/", directory.depth + 1});
            } else {
                if ((static_cast<std::uint64_t>(extent) * kSector + extent_size) > image.size()) {
                    error = "The disc image is truncated (" + path + " lies past its end).";
                    return false;
                }
                entries.push_back({path, extent, extent_size});
                if (entries.size() > 200000u) {
                    error = "The disc image has too many files.";
                    return false;
                }
            }
        }
    }
    std::sort(entries.begin(), entries.end(), [](const IsoEntry &a, const IsoEntry &b) { return a.lba < b.lba; });
    return true;
}

std::string hash_file(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return {};
    Sha256 sha;
    std::vector<char> buffer(1u << 20u);
    while (input) {
        input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        sha.update(buffer.data(), static_cast<std::size_t>(input.gcount()));
    }
    return sha.hex();
}
#endif

} // namespace

bool validate_game_root(const std::filesystem::path &root, std::string &error, std::string *boot_sha256) {
    std::error_code ec;
    if (root.empty() || !std::filesystem::is_directory(root, ec)) {
        error = "Game folder not found: " + root.string();
        return false;
    }
    std::ostringstream missing;
    for (const char *relative : kRequiredFiles)
        if (!std::filesystem::is_regular_file(root / relative, ec)) missing << "\n  " << relative;
    if (!std::filesystem::is_regular_file(root / kBootRelative, ec)) missing << "\n  " << kBootRelative;
    if (!missing.str().empty()) {
        error = "The game folder " + root.string() + " is incomplete. Missing:" + missing.str();
        return false;
    }
#if defined(_WIN32)
    const std::string boot = hash_file(root / kBootRelative);
#else
    const std::string boot;
#endif
    if (boot_sha256 != nullptr) *boot_sha256 = boot;
    if (boot != kVariantBootSha256) {
        error = "This game folder is not SOCOM: U.S. Navy SEALs Fireteam Bravo (USA, UCUS-98615) version 1.01.\n"
                "BOOT.BIN SHA-256 " + boot + " does not match the supported " + kVariantBootSha256 + ".";
        return false;
    }
    return true;
}

GameImportResult import_game_from_iso(const std::filesystem::path &iso, const std::filesystem::path &destination,
                                      const std::function<bool(const GameImportProgress &)> &progress) {
    GameImportResult result;
#if !defined(_WIN32)
    (void)iso;
    (void)destination;
    (void)progress;
    result.error = "ISO import is only implemented on Windows.";
    return result;
#else
    const ImageFile image(iso);
    if (!image.open()) {
        result.error = "Could not open " + iso.string() + " for reading.";
        return result;
    }
    const std::uint64_t size_before = image.size();
    const std::uint64_t time_before = image.write_time();

    std::vector<IsoEntry> entries;
    if (!walk_iso(image, entries, result.error)) return result;
    std::erase_if(entries, [](const IsoEntry &entry) {
        return entry.path.rfind("PSP_GAME/", 0u) != 0u || entry.path.rfind(kSkippedPrefix, 0u) == 0u;
    });
    const bool has_boot = std::any_of(entries.begin(), entries.end(),
                                      [](const IsoEntry &entry) { return entry.path == kBootRelative; });
    if (!has_boot) {
        result.error = "This disc image has no PSP_GAME/SYSDIR/BOOT.BIN. Is it a PSP UMD game?";
        return result;
    }

    std::uint64_t copy_total = 0u;
    for (const IsoEntry &entry : entries) copy_total += entry.size;
    // The whole image is hashed once (identifies the dump), then the game
    // files are copied: progress covers both passes.
    const std::uint64_t grand_total = image.size() + copy_total;
    std::uint64_t done = 0u;
    auto report = [&](const char *phase) {
        return !progress || progress(GameImportProgress{done, grand_total, phase});
    };

    std::vector<std::uint8_t> buffer(4u << 20u);
    {
        Sha256 sha;
        if (!sha.valid()) {
            result.error = "SHA-256 is unavailable on this system (CNG).";
            return result;
        }
        for (std::uint64_t offset = 0u; offset < image.size();) {
            const std::size_t chunk = static_cast<std::size_t>(std::min<std::uint64_t>(buffer.size(), image.size() - offset));
            if (!image.read(offset, buffer.data(), chunk)) {
                result.error = "Read error while checking the disc image.";
                return result;
            }
            sha.update(buffer.data(), chunk);
            offset += chunk;
            done += chunk;
            if (!report("Checking disc image")) {
                result.cancelled = true;
                return result;
            }
        }
        result.iso_sha256 = sha.hex();
        result.iso_known = result.iso_sha256 == kVariantIsoSha256;
    }

    std::filesystem::path staging = destination;
    staging += ".partial";
    std::error_code ec;
    std::filesystem::remove_all(staging, ec);
    auto fail = [&](std::string message) {
        std::error_code ignored;
        std::filesystem::remove_all(staging, ignored);
        result.error = std::move(message);
        return result;
    };

    for (const IsoEntry &entry : entries) {
        const std::filesystem::path target = staging / std::filesystem::path(entry.path);
        std::filesystem::create_directories(target.parent_path(), ec);
        std::ofstream output(target, std::ios::binary | std::ios::trunc);
        if (!output) return fail("Could not create " + target.string() + ". Is the disk full or write-protected?");
        const bool is_boot = entry.path == kBootRelative;
        Sha256 boot_sha;
        std::uint64_t remaining = entry.size;
        std::uint64_t offset = static_cast<std::uint64_t>(entry.lba) * kSector;
        while (remaining != 0u) {
            const std::size_t chunk = static_cast<std::size_t>(std::min<std::uint64_t>(buffer.size(), remaining));
            if (!image.read(offset, buffer.data(), chunk)) return fail("Read error in " + entry.path + ".");
            output.write(reinterpret_cast<const char *>(buffer.data()), static_cast<std::streamsize>(chunk));
            if (!output) return fail("Write error in " + target.string() + ". Is the disk full?");
            if (is_boot) boot_sha.update(buffer.data(), chunk);
            offset += chunk;
            remaining -= chunk;
            done += chunk;
            if (!report("Copying game files")) {
                result.cancelled = true;
                output.close();
                return fail("Import cancelled.");
            }
        }
        output.close();
        if (!output) return fail("Write error in " + target.string() + ". Is the disk full?");
        if (is_boot) result.boot_sha256 = boot_sha.hex();
        ++result.files;
        result.bytes += entry.size;
    }

    const ImageFile after(iso);
    if (!after.open() || after.size() != size_before || after.write_time() != time_before)
        return fail("The disc image changed while it was being imported.");
    if (result.boot_sha256 != kVariantBootSha256) {
        return fail("This is not SOCOM: U.S. Navy SEALs Fireteam Bravo (USA, UCUS-98615) version 1.01.\n"
                    "Its BOOT.BIN SHA-256 is " + result.boot_sha256 + ".\nOnly that exact version is supported.");
    }
    std::string invalid;
    if (!validate_game_root(staging, invalid)) return fail(invalid);

    // Swap the finished import into place; an older import is moved aside
    // first and only deleted after the rename succeeded.
    std::filesystem::path previous = destination;
    previous += ".previous";
    std::filesystem::remove_all(previous, ec);
    if (std::filesystem::exists(destination, ec)) {
        std::filesystem::rename(destination, previous, ec);
        if (ec) return fail("Could not replace the previous game folder " + destination.string() + ": " + ec.message());
    }
    std::filesystem::rename(staging, destination, ec);
    if (ec) {
        std::error_code ignored;
        if (std::filesystem::exists(previous, ignored)) std::filesystem::rename(previous, destination, ignored);
        return fail("Could not finish the import into " + destination.string() + ": " + ec.message());
    }
    std::filesystem::remove_all(previous, ec);
    result.ok = true;
    return result;
#endif
}

#if defined(_WIN32)
namespace {

std::wstring widen(const std::string &text) {
    if (text.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(std::max(length, 0)), L'\0');
    if (length > 0)
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), length);
    return wide;
}

constexpr wchar_t kAppTitle[] = L"SOCOM: U.S. Navy SEALs Fireteam Bravo (PC)";

std::filesystem::path ask_for_iso(const std::filesystem::path &suggested) {
    std::wstring buffer(32768u, L'\0');
    if (!suggested.empty()) {
        const std::wstring text = suggested.wstring();
        std::copy_n(text.begin(), std::min(text.size(), buffer.size() - 1u), buffer.begin());
    }
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.lpstrFilter = L"PSP disc image (*.iso)\0*.iso\0All files (*.*)\0*.*\0";
    dialog.lpstrFile = buffer.data();
    dialog.nMaxFile = static_cast<DWORD>(buffer.size());
    dialog.lpstrTitle = L"Select your SOCOM: U.S. Navy SEALs Fireteam Bravo ISO (UCUS-98615)";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_DONTADDTORECENT;
    if (!GetOpenFileNameW(&dialog)) return {};
    return std::filesystem::path(buffer.c_str());
}

// Small progress window: one line of text, a bar drawn in WM_PAINT and a
// Cancel button. The copy runs on a worker; the UI thread only reads atomics.
struct ProgressShared {
    std::atomic<std::uint64_t> done{};
    std::atomic<std::uint64_t> total{1u};
    std::atomic<const char *> phase{"Starting"};
    std::atomic<bool> cancel{};
    std::atomic<bool> finished{};
};

constexpr UINT_PTR kTimerId = 1u;
constexpr int kCancelId = 100;

LRESULT CALLBACK progress_window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    auto *shared = reinterpret_cast<ProgressShared *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_CREATE: {
        const auto *create = reinterpret_cast<CREATESTRUCTW *>(lparam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        SetTimer(window, kTimerId, 100u, nullptr);
        return 0;
    }
    case WM_TIMER:
        InvalidateRect(window, nullptr, TRUE);
        if (shared != nullptr && shared->finished.load()) DestroyWindow(window);
        return 0;
    case WM_COMMAND:
        if (LOWORD(wparam) == kCancelId && shared != nullptr) shared->cancel = true;
        return 0;
    case WM_CLOSE:
        if (shared != nullptr) shared->cancel = true;
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        RECT client{};
        GetClientRect(window, &client);
        const int dpi = static_cast<int>(GetDpiForWindow(window));
        const int margin = MulDiv(16, dpi, 96);
        const std::uint64_t total = shared != nullptr ? std::max<std::uint64_t>(1u, shared->total.load()) : 1u;
        const std::uint64_t done = shared != nullptr ? std::min(shared->done.load(), total) : 0u;
        const int percent = static_cast<int>(done * 100u / total);
        std::wstring text = widen(shared != nullptr ? shared->phase.load() : "");
        text += L"... " + std::to_wstring(percent) + L"%";
        SetBkMode(dc, TRANSPARENT);
        HFONT font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        HGDIOBJ old_font = SelectObject(dc, font);
        RECT text_rect{margin, margin, client.right - margin, margin + MulDiv(20, dpi, 96)};
        DrawTextW(dc, text.c_str(), -1, &text_rect, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        SelectObject(dc, old_font);
        RECT bar{margin, margin + MulDiv(28, dpi, 96), client.right - margin, margin + MulDiv(46, dpi, 96)};
        FrameRect(dc, &bar, static_cast<HBRUSH>(GetStockObject(GRAY_BRUSH)));
        RECT fill = bar;
        InflateRect(&fill, -2, -2);
        fill.right = fill.left + static_cast<LONG>((fill.right - fill.left) * static_cast<double>(done) /
                                                   static_cast<double>(total));
        HBRUSH brush = CreateSolidBrush(RGB(46, 125, 50));
        FillRect(dc, &fill, brush);
        DeleteObject(brush);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(window, kTimerId);
        return 0;
    default:
        return DefWindowProcW(window, message, wparam, lparam);
    }
}

GameImportResult import_with_progress_window(const std::filesystem::path &iso, const std::filesystem::path &destination) {
    ProgressShared shared;
    GameImportResult result;
    std::thread worker([&] {
        result = import_game_from_iso(iso, destination, [&](const GameImportProgress &progress) {
            shared.done = progress.done_bytes;
            shared.total = progress.total_bytes;
            shared.phase = progress.phase;
            return !shared.cancel.load();
        });
        shared.finished = true;
    });

    static const ATOM window_class = [] {
        WNDCLASSEXW definition{};
        definition.cbSize = sizeof(definition);
        definition.lpfnWndProc = progress_window_proc;
        definition.hInstance = GetModuleHandleW(nullptr);
        definition.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // IDC_ARROW (no UNICODE build)
        definition.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        definition.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
        definition.lpszClassName = L"SocomFtbImportProgress";
        return RegisterClassExW(&definition);
    }();
    const int dpi = static_cast<int>(GetDpiForSystem());
    RECT bounds{0, 0, MulDiv(460, dpi, 96), MulDiv(120, dpi, 96)};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRectExForDpi(&bounds, style, FALSE, 0, static_cast<UINT>(dpi));
    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    HWND window = window_class != 0
        ? CreateWindowExW(0, L"SocomFtbImportProgress", L"Importing your SOCOM FTB disc image", style,
                          (GetSystemMetrics(SM_CXSCREEN) - width) / 2, (GetSystemMetrics(SM_CYSCREEN) - height) / 2,
                          width, height, nullptr, nullptr, GetModuleHandleW(nullptr), &shared)
        : nullptr;
    if (window != nullptr) {
        RECT client{};
        GetClientRect(window, &client);
        const int button_w = MulDiv(90, dpi, 96);
        const int button_h = MulDiv(26, dpi, 96);
        const int margin = MulDiv(16, dpi, 96);
        HWND cancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                      client.right - margin - button_w, client.bottom - margin / 2 - button_h,
                                      button_w, button_h, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kCancelId)),
                                      GetModuleHandleW(nullptr), nullptr);
        SendMessageW(cancel, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
        ShowWindow(window, SW_SHOWNORMAL);
        MSG message{};
        while (IsWindow(window) && GetMessageW(&message, nullptr, 0, 0) > 0) {
            if (!IsDialogMessageW(window, &message)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
    }
    worker.join();
    return result;
}

} // namespace

void show_error_dialog(const std::string &title, const std::string &message) {
    std::string text = message;
    const std::filesystem::path log = runtime_log_path();
    if (!log.empty()) text += "\n\nLog: " + log.string();
    MessageBoxW(nullptr, widen(text).c_str(), widen(title).c_str(), MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}

std::filesystem::path run_game_setup_dialog(const std::filesystem::path &destination,
                                            const std::filesystem::path &suggested_iso) {
    std::filesystem::path iso = suggested_iso;
    if (iso.empty()) {
        const int answer = MessageBoxW(
            nullptr,
            L"This PC port runs your own copy of SOCOM: U.S. Navy SEALs Fireteam Bravo.\n\n"
            L"Select your disc image (ISO) of the USA release, UCUS-98615 version 1.01. "
            L"Its game files are copied once to your user folder; the ISO itself is only read, never changed.\n\n"
            L"No game data is included with this program.",
            kAppTitle, MB_OKCANCEL | MB_ICONINFORMATION | MB_SETFOREGROUND);
        if (answer != IDOK) return {};
    }
    for (;;) {
        if (iso.empty()) iso = ask_for_iso({});
        if (iso.empty()) return {};
        runtime_log_line("game import: source=" + iso.string() + " destination=" + destination.string());
        const auto begin = std::chrono::steady_clock::now();
        const GameImportResult result = import_with_progress_window(iso, destination);
        const auto seconds =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count() / 1000.0;
        if (result.ok) {
            std::ostringstream line;
            line << "game import: ok files=" << result.files << " bytes=" << result.bytes << " seconds=" << seconds
                 << " iso_sha256=" << result.iso_sha256 << (result.iso_known ? " (validated dump)" : " (other dump)")
                 << " boot_sha256=" << result.boot_sha256;
            runtime_log_line(line.str());
            return destination;
        }
        if (result.cancelled) {
            runtime_log_line("game import: cancelled");
            return {};
        }
        runtime_log_line("game import: failed: " + result.error);
        // Automated runs never wait on a dialog.
        if (std::getenv("PSPRECOMP_TEST_INPUT_ONLY") != nullptr) return {};
        const int answer = MessageBoxW(nullptr, (widen(result.error) + L"\n\nChoose another file?").c_str(), kAppTitle,
                                       MB_RETRYCANCEL | MB_ICONWARNING | MB_SETFOREGROUND);
        if (answer != IDRETRY) return {};
        iso.clear();
    }
}
#endif

} // namespace socom
