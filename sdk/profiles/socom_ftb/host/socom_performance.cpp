#include "socom_performance.hpp"

#include "socom_config.hpp"
#include "socom_player_paths.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <mutex>
#include <system_error>

namespace socom {

void PerformanceMeter::reset() {
    *this = PerformanceMeter{};
}

void PerformanceMeter::add(const PerformanceFrame &frame, double now_seconds) {
    if (history_.size() < kPerformanceHistoryFrames) {
        history_.push_back(frame.frame_ms);
    } else {
        history_[history_next_] = frame.frame_ms;
        history_next_ = (history_next_ + 1u) % kPerformanceHistoryFrames;
    }
    if (!window_open_) {
        window_open_ = true;
        window_start_ = now_seconds - frame.frame_ms / 1000.0;
    }
    ++window_frames_;
    window_frame_ms_ += frame.frame_ms;
    window_frame_ms_max_ = std::max(window_frame_ms_max_, frame.frame_ms);
    window_cpu_ms_ += frame.cpu_ms;
    window_present_ms_ += frame.present_ms;
    window_draws_ += frame.draws;
    window_triangles_ += frame.triangles;
    const double elapsed = now_seconds - window_start_;
    if (elapsed < kPerformanceWindowSeconds) return;

    const double frames = static_cast<double>(window_frames_);
    PerformanceSummary next;
    next.valid = true;
    next.fps = elapsed > 0.0 ? frames / elapsed : 0.0;
    next.frame_ms_avg = window_frame_ms_ / frames;
    next.frame_ms_max = window_frame_ms_max_;
    const double p99 = frame_time_percentile(history_, 99.0);
    next.low_1_percent_fps = p99 > 0.0 ? 1000.0 / p99 : 0.0;
    next.cpu_ms_avg = window_cpu_ms_ / frames;
    next.present_ms_avg = window_present_ms_ / frames;
    next.draws_avg = window_draws_ / frames;
    next.triangles_avg = window_triangles_ / frames;
    summary_ = next;

    window_start_ = now_seconds;
    window_frames_ = 0u;
    window_frame_ms_ = 0.0;
    window_frame_ms_max_ = 0.0;
    window_cpu_ms_ = 0.0;
    window_present_ms_ = 0.0;
    window_draws_ = 0.0;
    window_triangles_ = 0.0;
}

double frame_time_percentile(std::vector<double> frame_ms, double percentile) {
    if (frame_ms.empty()) return 0.0;
    // Nearest rank: the smallest value with at least `percentile` percent of
    // the frames at or below it.
    const double clamped = std::clamp(percentile, 0.0, 100.0);
    const std::size_t count = frame_ms.size();
    std::size_t rank = static_cast<std::size_t>(std::ceil(clamped / 100.0 * static_cast<double>(count)));
    rank = std::clamp<std::size_t>(rank, 1u, count);
    std::nth_element(frame_ms.begin(), frame_ms.begin() + static_cast<std::ptrdiff_t>(rank - 1u), frame_ms.end());
    return frame_ms[rank - 1u];
}

BenchmarkResult summarize_benchmark(const std::vector<PerformanceFrame> &frames) {
    BenchmarkResult result;
    result.frames = frames.size();
    if (frames.empty()) return result;
    std::vector<double> times;
    times.reserve(frames.size());
    double total_ms = 0.0;
    double cpu_ms = 0.0;
    double present_ms = 0.0;
    for (const PerformanceFrame &frame : frames) {
        times.push_back(frame.frame_ms);
        total_ms += frame.frame_ms;
        cpu_ms += frame.cpu_ms;
        present_ms += frame.present_ms;
        result.frame_ms_max = std::max(result.frame_ms_max, frame.frame_ms);
    }
    const double count = static_cast<double>(frames.size());
    result.seconds = total_ms / 1000.0;
    result.fps_avg = total_ms > 0.0 ? count * 1000.0 / total_ms : 0.0;
    result.frame_ms_avg = total_ms / count;
    result.cpu_ms_avg = cpu_ms / count;
    result.present_ms_avg = present_ms / count;
    const double p99 = frame_time_percentile(std::move(times), 99.0);
    result.low_1_percent_fps = p99 > 0.0 ? 1000.0 / p99 : 0.0;
    return result;
}

std::string format_benchmark_summary(const BenchmarkResult &result) {
    char text[96]{};
    std::snprintf(text, sizeof(text), "AVG %.1f FPS  1%% LOW %.1f  MAX %.1f MS", result.fps_avg,
                  result.low_1_percent_fps, result.frame_ms_max);
    return text;
}

bool write_benchmark_csv(const std::filesystem::path &path, const std::vector<PerformanceFrame> &frames,
                         std::string *error) {
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error != nullptr) *error = "cannot write " + path.string();
        return false;
    }
    out << "frame,time_s,frame_ms,cpu_ms,present_ms,draws,triangles\r\n";
    double elapsed_ms = 0.0;
    char row[160]{};
    for (std::size_t i = 0u; i < frames.size(); ++i) {
        const PerformanceFrame &frame = frames[i];
        elapsed_ms += frame.frame_ms;
        std::snprintf(row, sizeof(row), "%zu,%.4f,%.3f,%.3f,%.3f,%u,%u\r\n", i + 1u, elapsed_ms / 1000.0,
                      frame.frame_ms, frame.cpu_ms, frame.present_ms, frame.draws, frame.triangles);
        out << row;
    }
    out.flush();
    if (!out) {
        if (error != nullptr) *error = "write failed: " + path.string();
        return false;
    }
    return true;
}

namespace {

// One hour at 60 FPS; a longer run stops recording, the CSV keeps the hour.
constexpr std::size_t kMaximumBenchmarkFrames = 216000u;

struct PerformanceState {
    std::mutex mutex;
    PerformanceMeter meter;
    std::chrono::steady_clock::time_point origin{std::chrono::steady_clock::now()};
    // Read without the lock: the overlay asks on every observed draw.
    std::atomic<bool> benchmark{};
    std::vector<PerformanceFrame> benchmark_frames;
    double benchmark_ms{};
};

PerformanceState &performance_state() {
    static PerformanceState state;
    return state;
}

std::string benchmark_file_name() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char name[64]{};
    std::strftime(name, sizeof(name), "benchmark-%Y%m%d-%H%M%S.csv", &local);
    return name;
}

} // namespace

void performance_record_frame(const PerformanceFrame &frame) {
    PerformanceState &state = performance_state();
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - state.origin).count();
    const std::lock_guard<std::mutex> guard(state.mutex);
    state.meter.add(frame, now);
    if (state.benchmark && state.benchmark_frames.size() < kMaximumBenchmarkFrames) {
        state.benchmark_frames.push_back(frame);
        state.benchmark_ms += frame.frame_ms;
    }
}

PerformanceSummary performance_summary() {
    PerformanceState &state = performance_state();
    const std::lock_guard<std::mutex> guard(state.mutex);
    return state.meter.summary();
}

bool performance_benchmark_running() {
    return performance_state().benchmark.load(std::memory_order_relaxed);
}

double performance_benchmark_seconds() {
    PerformanceState &state = performance_state();
    const std::lock_guard<std::mutex> guard(state.mutex);
    return state.benchmark ? state.benchmark_ms / 1000.0 : 0.0;
}

void performance_benchmark_start() {
    PerformanceState &state = performance_state();
    const std::lock_guard<std::mutex> guard(state.mutex);
    state.benchmark = true;
    state.benchmark_frames.clear();
    state.benchmark_frames.reserve(60u * 120u);
    state.benchmark_ms = 0.0;
}

bool performance_benchmark_stop(std::string *summary, std::filesystem::path *written) {
    std::vector<PerformanceFrame> frames;
    {
        PerformanceState &state = performance_state();
        const std::lock_guard<std::mutex> guard(state.mutex);
        if (!state.benchmark) return false;
        state.benchmark = false;
        frames.swap(state.benchmark_frames);
        state.benchmark_ms = 0.0;
    }
    if (written != nullptr) written->clear();
    if (frames.empty()) return false;
    const BenchmarkResult result = summarize_benchmark(frames);
    if (summary != nullptr) *summary = format_benchmark_summary(result);
    const std::filesystem::path path = player_data_directory("logs") / benchmark_file_name();
    if (write_benchmark_csv(path, frames) && written != nullptr) *written = path;
    return true;
}

bool performance_detail_wanted() {
    const SocomConfiguration &config = socom_configuration();
    return (config.initialized && config.display.fps_counter == FpsCounterMode::Full) ||
           performance_benchmark_running();
}

} // namespace socom
