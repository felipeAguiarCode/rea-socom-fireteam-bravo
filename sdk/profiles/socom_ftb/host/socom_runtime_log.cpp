#include "socom_runtime_log.hpp"
#include "socom_config.hpp"
#include "socom_build_info.hpp"
#include "socom_player_paths.hpp"

#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <sstream>

namespace socom {
namespace {

struct RuntimeLogState {
    std::mutex mutex;
    std::ofstream file;
    std::filesystem::path path;
    bool enabled{};
    bool flush_every_line{true};
};

RuntimeLogState &state() {
    static RuntimeLogState s;
    return s;
}

std::string timestamp_now() {
    using clock = std::chrono::system_clock;
    const auto now = clock::now();
    const std::time_t t = clock::to_time_t(now);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;
    std::ostringstream out;
    out << std::put_time(&tm, "%Y-%m-%d %H:%M:%S")
        << '.' << std::setw(3) << std::setfill('0') << ms.count();
    return out.str();
}

}

void runtime_log_initialize(const SocomConfiguration &configuration) {
    RuntimeLogState &s = state();
    std::lock_guard<std::mutex> guard(s.mutex);
    s.enabled = configuration.diagnostics.log_to_file;
    s.flush_every_line = configuration.diagnostics.flush_every_line;
    s.path.clear();
    if (s.file.is_open()) s.file.close();
    if (!s.enabled) return;
    // %LOCALAPPDATA%\SOCOM-FTB\<variant>\logs, never the package folder. The
    // previous runs are kept as <name>-<n>.log, newest first, up to kKeep.
    std::filesystem::path file_name = std::filesystem::path(configuration.diagnostics.log_file).filename();
    if (file_name.empty()) file_name = "socom-ftb.log";
    const std::filesystem::path directory = player_data_directory("logs");
    s.path = directory / file_name;
    constexpr int kKeep = 5;
    const std::string stem = file_name.stem().string();
    const std::string extension = file_name.extension().string();
    auto numbered = [&](int index) { return directory / (stem + "-" + std::to_string(index) + extension); };
    std::error_code ec;
    std::filesystem::remove(numbered(kKeep), ec);
    for (int index = kKeep - 1; index >= 1; --index)
        if (std::filesystem::exists(numbered(index), ec)) std::filesystem::rename(numbered(index), numbered(index + 1), ec);
    if (std::filesystem::exists(s.path, ec)) std::filesystem::rename(s.path, numbered(1), ec);
    s.file.open(s.path, std::ios::out | std::ios::trunc);
    if (!s.file) {
        s.enabled = false;
        s.path.clear();
        return;
    }
    s.file << "SOCOM FTB PC runtime log\n";
    s.file << "version=" << kBuildVersion << " commit=" << kBuildCommit << (kBuildDirty ? "+local-changes" : "")
           << " built=" << kBuildDate << "\n";
    s.file << "variant=" << kVariantId << "\n";
    s.file << "safe_mode=" << (configuration.safe_mode ? "yes" : "no") << "\n";
    for (const std::filesystem::path &layer : configuration.loaded_files) s.file << "config=" << layer.string() << '\n';
    s.file << "started=" << timestamp_now() << "\n\n";
    for (const std::string &warning : configuration.warnings) s.file << "config warning: " << warning << '\n';
    if (s.flush_every_line) s.file.flush();
}

void runtime_log_shutdown() noexcept {
    RuntimeLogState &s = state();
    std::lock_guard<std::mutex> guard(s.mutex);
    if (s.file.is_open()) {
        s.file << '\n' << '[' << timestamp_now() << "] shutdown\n";
        s.file.flush();
        s.file.close();
    }
    s.path.clear();
    s.enabled = false;
}

bool runtime_log_enabled() noexcept {
    RuntimeLogState &s = state();
    std::lock_guard<std::mutex> guard(s.mutex);
    return s.enabled && s.file.is_open();
}

std::filesystem::path runtime_log_path() {
    RuntimeLogState &s = state();
    std::lock_guard<std::mutex> guard(s.mutex);
    return s.path;
}

void runtime_log_line(std::string_view line) {
    RuntimeLogState &s = state();
    std::lock_guard<std::mutex> guard(s.mutex);
    if (!s.enabled || !s.file.is_open()) return;
    s.file << '[' << timestamp_now() << "] " << line << '\n';
    if (s.flush_every_line) s.file.flush();
}

void runtime_log_error(std::string_view category, std::string_view message) {
    std::ostringstream out;
    out << category << ": " << message;
    runtime_log_line(out.str());
}

} // namespace socom
