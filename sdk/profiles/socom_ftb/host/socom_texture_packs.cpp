#include "socom_texture_packs.hpp"

#include "socom_config.hpp"
#include "socom_player_paths.hpp"
#include "socom_runtime_log.hpp"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#endif

namespace socom {
namespace {

constexpr std::uint32_t kMaxReplacementSide = 8192u;
constexpr std::uintmax_t kMaxReplacementBytes = 64ull << 20u;

struct DumpJob {
    std::uint64_t id{};
    std::uint32_t width{};
    std::uint32_t height{};
    std::vector<std::byte> rgba8;
};

struct TexturePackState {
    std::mutex mutex;
    bool initialized{};
    bool dumping{};
    std::filesystem::path dump_directory;
    // file name (lower case) -> path of the winning replacement
    std::unordered_map<std::string, std::filesystem::path> replacements;
    std::unordered_map<std::uint64_t, std::shared_ptr<const TextureReplacement>> decoded;
    std::unordered_set<std::uint64_t> missing;   // id+size with no replacement
    std::unordered_set<std::string> rejected;    // reported once
    std::unordered_set<std::uint64_t> dumped;
    std::deque<DumpJob> queue;
    std::condition_variable wake;
    std::thread worker;
    bool stopping{};
    TexturePackStatus status{};
};

TexturePackState &state() {
    static TexturePackState s;
    return s;
}

std::atomic<bool> g_active{false};

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return text;
}

std::uint64_t cache_key(std::uint64_t id, std::uint32_t width, std::uint32_t height) {
    return id ^ (static_cast<std::uint64_t>(width) << 48u) ^ (static_cast<std::uint64_t>(height) << 32u);
}

#if defined(_WIN32)
using Microsoft::WRL::ComPtr;

// WIC needs COM on the calling thread; uploads run on the GE worker and dumps
// on their own thread.
bool ensure_com() {
    thread_local bool ready = [] {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        return SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE;
    }();
    return ready;
}

ComPtr<IWICImagingFactory> wic_factory() {
    if (!ensure_com()) return nullptr;
    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
        return nullptr;
    return factory;
}
#endif

void dump_worker() {
    TexturePackState &s = state();
    for (;;) {
        DumpJob job;
        {
            std::unique_lock lock(s.mutex);
            s.wake.wait(lock, [&] { return s.stopping || !s.queue.empty(); });
            if (s.queue.empty()) return;
            job = std::move(s.queue.front());
            s.queue.pop_front();
        }
        const std::filesystem::path path = s.dump_directory / texture_file_name(job.id, job.width, job.height);
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) continue;
        std::string error;
        if (write_png_rgba8(path, job.width, job.height, job.rgba8, error)) {
            std::lock_guard lock(s.mutex);
            ++s.status.dumped_files;
        } else {
            runtime_log_error("texture dump", path.filename().string() + ": " + error);
        }
    }
}

void scan_folder(TexturePackState &s, const std::filesystem::path &folder) {
    std::error_code ec;
    if (!std::filesystem::is_directory(folder, ec)) return;
    for (auto it = std::filesystem::recursive_directory_iterator(
             folder, std::filesystem::directory_options::skip_permission_denied, ec);
         it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        if (!it->is_regular_file(ec)) continue;
        if (lower(it->path().extension().string()) != ".png") continue;
        s.replacements[lower(it->path().filename().string())] = it->path();
    }
}

} // namespace

std::uint64_t texture_content_id(std::span<const std::byte> rgba8, std::uint32_t width, std::uint32_t height) noexcept {
    std::uint64_t hash = 0xCBF29CE484222325ull;
    for (const std::byte value : rgba8) {
        hash ^= static_cast<std::uint8_t>(value);
        hash *= 0x100000001B3ull;
    }
    hash ^= (static_cast<std::uint64_t>(width) << 32u) | height;
    hash *= 0x100000001B3ull;
    return hash;
}

std::string texture_file_name(std::uint64_t id, std::uint32_t width, std::uint32_t height) {
    char name[64]{};
    std::snprintf(name, sizeof(name), "%ux%u_%016llx.png", width, height, static_cast<unsigned long long>(id));
    return name;
}

void texture_packs_initialize(const std::vector<std::filesystem::path> &mod_texture_folders) {
    TexturePackState &s = state();
    std::lock_guard lock(s.mutex);
    if (s.initialized) return;
    s.initialized = true;
    const SocomConfiguration &config = socom_configuration();
    if (config.safe_mode) {
        runtime_log_line("textures: safe mode, no replacements and no dump");
        return;
    }
    for (const std::filesystem::path &folder : mod_texture_folders) scan_folder(s, folder);
    scan_folder(s, player_data_root() / "textures" / "replacements");
    s.status.replacement_files = s.replacements.size();
    const char *dump_env = std::getenv("PSPRECOMP_TEXTURE_DUMP");
    s.dumping = config.textures.dump || (dump_env != nullptr && *dump_env != '\0' && *dump_env != '0');
    s.status.dumping = s.dumping;
    if (s.dumping) {
        s.dump_directory = player_data_directory("textures/dump");
        s.worker = std::thread(dump_worker);
    }
    g_active.store(s.dumping || !s.replacements.empty(), std::memory_order_release);
    runtime_log_line("textures: " + std::to_string(s.replacements.size()) + " replacement file(s), dump " +
                     (s.dumping ? "on -> " + s.dump_directory.string() : std::string("off")));
}

bool texture_packs_active() noexcept { return g_active.load(std::memory_order_acquire); }

std::shared_ptr<const TextureReplacement> texture_replacement_for(std::uint64_t id, std::uint32_t width,
                                                                  std::uint32_t height) {
    TexturePackState &s = state();
    const std::uint64_t key = cache_key(id, width, height);
    std::filesystem::path path;
    {
        std::lock_guard lock(s.mutex);
        if (s.replacements.empty() || s.missing.count(key) != 0u) return nullptr;
        if (const auto found = s.decoded.find(key); found != s.decoded.end()) return found->second;
        const auto file = s.replacements.find(lower(texture_file_name(id, width, height)));
        if (file == s.replacements.end()) {
            s.missing.insert(key);
            return nullptr;
        }
        path = file->second;
    }
    auto image = std::make_shared<TextureReplacement>();
    std::string error;
    std::error_code ec;
    const std::uintmax_t bytes = std::filesystem::file_size(path, ec);
    bool ok = !ec && bytes <= kMaxReplacementBytes;
    if (!ok) error = "file missing or larger than 64 MiB";
    if (ok) ok = read_png_rgba8(path, *image, error);
    if (ok && (image->width > kMaxReplacementSide || image->height > kMaxReplacementSide)) {
        ok = false;
        error = "larger than 8192 px";
    }
    if (ok) {
        // Same shape as the original, within a pixel of rounding.
        const double expected = static_cast<double>(image->width) * height / width;
        if (std::abs(expected - static_cast<double>(image->height)) > 1.0) {
            ok = false;
            error = "aspect ratio differs from the original " + std::to_string(width) + "x" + std::to_string(height);
        }
    }
    std::lock_guard lock(s.mutex);
    if (!ok) {
        s.missing.insert(key);
        if (s.rejected.insert(path.string()).second) {
            ++s.status.rejected_files;
            runtime_log_error("texture replacement rejected", path.string() + ": " + error);
        }
        return nullptr;
    }
    ++s.status.replaced_uploads;
    std::shared_ptr<const TextureReplacement> shared = std::move(image);
    s.decoded.emplace(key, shared);
    return shared;
}

void texture_dump_submit(std::uint64_t id, std::uint32_t width, std::uint32_t height,
                         std::span<const std::byte> rgba8) {
    TexturePackState &s = state();
    std::lock_guard lock(s.mutex);
    if (!s.dumping || s.stopping) return;
    if (!s.dumped.insert(cache_key(id, width, height)).second) return;
    if (s.queue.size() > 512u) return;  // the worker is behind; the next session dumps the rest
    s.queue.push_back({id, width, height, std::vector<std::byte>(rgba8.begin(), rgba8.end())});
    s.wake.notify_one();
}

TexturePackStatus texture_pack_status() {
    TexturePackState &s = state();
    std::lock_guard lock(s.mutex);
    return s.status;
}

void texture_packs_shutdown() noexcept {
    TexturePackState &s = state();
    {
        std::lock_guard lock(s.mutex);
        s.stopping = true;
    }
    s.wake.notify_all();
    if (s.worker.joinable()) s.worker.join();
}

bool write_png_rgba8(const std::filesystem::path &path, std::uint32_t width, std::uint32_t height,
                     std::span<const std::byte> rgba8, std::string &error) {
#if defined(_WIN32)
    if (rgba8.size() < static_cast<std::size_t>(width) * height * 4u) {
        error = "short pixel buffer";
        return false;
    }
    ComPtr<IWICImagingFactory> factory = wic_factory();
    if (!factory) {
        error = "WIC unavailable";
        return false;
    }
    std::filesystem::path temporary = path;
    temporary += ".tmp";
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    HRESULT hr = factory->CreateStream(&stream);
    if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(temporary.c_str(), GENERIC_WRITE);
    if (SUCCEEDED(hr)) hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    if (SUCCEEDED(hr)) hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, nullptr);
    if (SUCCEEDED(hr)) hr = frame->Initialize(nullptr);
    if (SUCCEEDED(hr)) hr = frame->SetSize(width, height);
    // The PNG encoder may only take BGRA; swap channels when it says so.
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppRGBA;
    if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&format);
    const std::size_t bytes = static_cast<std::size_t>(width) * height * 4u;
    std::vector<std::byte> pixels(rgba8.begin(), rgba8.begin() + static_cast<std::ptrdiff_t>(bytes));
    if (SUCCEEDED(hr) && format == GUID_WICPixelFormat32bppBGRA) {
        for (std::size_t i = 0; i < bytes; i += 4u) std::swap(pixels[i], pixels[i + 2u]);
    } else if (SUCCEEDED(hr) && format != GUID_WICPixelFormat32bppRGBA) {
        hr = E_FAIL;
    }
    if (SUCCEEDED(hr))
        hr = frame->WritePixels(height, width * 4u, static_cast<UINT>(bytes), reinterpret_cast<BYTE *>(pixels.data()));
    if (SUCCEEDED(hr)) hr = frame->Commit();
    if (SUCCEEDED(hr)) hr = encoder->Commit();
    frame.Reset();
    encoder.Reset();
    stream.Reset();
    std::error_code ec;
    if (FAILED(hr)) {
        std::filesystem::remove(temporary, ec);
        char text[64]{};
        std::snprintf(text, sizeof(text), "WIC PNG encode failed (0x%08lX)", static_cast<unsigned long>(hr));
        error = text;
        return false;
    }
    std::filesystem::rename(temporary, path, ec);
    if (ec) {
        error = ec.message();
        return false;
    }
    return true;
#else
    (void)path; (void)width; (void)height; (void)rgba8;
    error = "PNG writing needs Windows Imaging Component";
    return false;
#endif
}

bool read_png_rgba8(const std::filesystem::path &path, TextureReplacement &image, std::string &error) {
#if defined(_WIN32)
    ComPtr<IWICImagingFactory> factory = wic_factory();
    if (!factory) {
        error = "WIC unavailable";
        return false;
    }
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    HRESULT hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                    WICDecodeMetadataCacheOnDemand, &decoder);
    if (SUCCEEDED(hr)) hr = decoder->GetFrame(0u, &frame);
    UINT width = 0u, height = 0u;
    if (SUCCEEDED(hr)) hr = frame->GetSize(&width, &height);
    if (SUCCEEDED(hr) && (width == 0u || height == 0u || width > kMaxReplacementSide || height > kMaxReplacementSide))
        hr = E_INVALIDARG;
    if (SUCCEEDED(hr)) hr = factory->CreateFormatConverter(&converter);
    if (SUCCEEDED(hr))
        hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                   WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(hr)) {
        image.width = width;
        image.height = height;
        image.rgba8.resize(static_cast<std::size_t>(width) * height * 4u);
        hr = converter->CopyPixels(nullptr, width * 4u, static_cast<UINT>(image.rgba8.size()),
                                   reinterpret_cast<BYTE *>(image.rgba8.data()));
    }
    if (FAILED(hr)) {
        char text[64]{};
        std::snprintf(text, sizeof(text), "not a readable PNG (0x%08lX)", static_cast<unsigned long>(hr));
        error = text;
        image = TextureReplacement{};
        return false;
    }
    return true;
#else
    (void)path; (void)image;
    error = "PNG reading needs Windows Imaging Component";
    return false;
#endif
}

} // namespace socom

namespace socom {

std::vector<std::byte> build_replacement_chain(const TextureReplacement &image, std::uint32_t mip_levels) {
    // Level 0 is the replacement; each further level is a 2x2 box filter of
    // the previous one, down to the level count the game's texture uses.
    std::vector<std::byte> chain(image.rgba8.begin(), image.rgba8.end());
    std::uint32_t w = image.width;
    std::uint32_t h = image.height;
    std::size_t previous = 0u;
    for (std::uint32_t level = 1u; level < mip_levels; ++level) {
        const std::uint32_t nw = std::max(1u, w >> 1u);
        const std::uint32_t nh = std::max(1u, h >> 1u);
        const std::size_t start = chain.size();
        chain.resize(start + static_cast<std::size_t>(nw) * nh * 4u);
        for (std::uint32_t y = 0u; y < nh; ++y) {
            for (std::uint32_t x = 0u; x < nw; ++x) {
                for (std::uint32_t c = 0u; c < 4u; ++c) {
                    std::uint32_t sum = 0u;
                    for (std::uint32_t dy = 0u; dy < 2u; ++dy)
                        for (std::uint32_t dx = 0u; dx < 2u; ++dx) {
                            const std::uint32_t sx = std::min(w - 1u, x * 2u + dx);
                            const std::uint32_t sy = std::min(h - 1u, y * 2u + dy);
                            sum += static_cast<std::uint8_t>(chain[previous + (static_cast<std::size_t>(sy) * w + sx) * 4u + c]);
                        }
                    chain[start + (static_cast<std::size_t>(y) * nw + x) * 4u + c] = static_cast<std::byte>((sum + 2u) / 4u);
                }
            }
        }
        previous = start;
        w = nw;
        h = nh;
    }
    return chain;
}

} // namespace socom
