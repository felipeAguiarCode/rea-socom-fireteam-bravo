#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace socom {

// One game frame as the performance overlay and the benchmark see it,
// measured in wait_vblank (socom_profile.cpp).
struct PerformanceFrame {
    // Wall time since the previous game frame was presented.
    double frame_ms{};
    // Host time spent producing it: the translated game code and its GE lists,
    // from the end of the last frame-limiter wait to the start of presentation.
    double cpu_ms{};
    // Overlay, frame assembly and present.
    double present_ms{};
    std::uint32_t draws{};
    std::uint32_t triangles{};
};

struct PerformanceSummary {
    bool valid{};
    double fps{};
    double frame_ms_avg{};
    double frame_ms_max{};
    // The frame rate of the 99th-percentile frame time over the recent
    // history (kPerformanceHistoryFrames): 1% of the frames were slower.
    double low_1_percent_fps{};
    double cpu_ms_avg{};
    double present_ms_avg{};
    double draws_avg{};
    double triangles_avg{};
};

inline constexpr std::size_t kPerformanceHistoryFrames = 600u;  // 10 s at 60 FPS
inline constexpr double kPerformanceWindowSeconds = 0.5;

// Rolling meter behind the overlay: the readout covers the last ~0.5 s and
// is refreshed when a window closes; the 1% low covers the last 600 frames.
class PerformanceMeter {
public:
    void add(const PerformanceFrame &frame, double now_seconds);
    void reset();
    [[nodiscard]] const PerformanceSummary &summary() const noexcept { return summary_; }

private:
    PerformanceSummary summary_{};
    std::vector<double> history_;
    std::size_t history_next_{};
    bool window_open_{};
    double window_start_{};
    std::size_t window_frames_{};
    double window_frame_ms_{};
    double window_frame_ms_max_{};
    double window_cpu_ms_{};
    double window_present_ms_{};
    double window_draws_{};
    double window_triangles_{};
};

// The given percentile (0..100) of frame times, in ms; 0 for none.
[[nodiscard]] double frame_time_percentile(std::vector<double> frame_ms, double percentile);

struct BenchmarkResult {
    std::size_t frames{};
    double seconds{};
    double fps_avg{};
    double low_1_percent_fps{};
    double frame_ms_avg{};
    double frame_ms_max{};
    double cpu_ms_avg{};
    double present_ms_avg{};
};
[[nodiscard]] BenchmarkResult summarize_benchmark(const std::vector<PerformanceFrame> &frames);
// "AVG 59.9 FPS  1% LOW 58.2  MAX 21.4 MS" (overlay font glyphs only).
[[nodiscard]] std::string format_benchmark_summary(const BenchmarkResult &result);
// One row per frame: frame,time_s,frame_ms,cpu_ms,present_ms,draws,triangles.
bool write_benchmark_csv(const std::filesystem::path &path, const std::vector<PerformanceFrame> &frames,
                         std::string *error = nullptr);

// Process-wide state shared by wait_vblank, the overlay, the F9 hotkeys and
// the control channel (all on the vblank path).
void performance_record_frame(const PerformanceFrame &frame);
[[nodiscard]] PerformanceSummary performance_summary();
// Draw and triangle counts are wanted (FULL overlay or a benchmark running).
[[nodiscard]] bool performance_detail_wanted();
[[nodiscard]] bool performance_benchmark_running();
// Seconds recorded so far (0 when not running).
[[nodiscard]] double performance_benchmark_seconds();
void performance_benchmark_start();
// Stops the benchmark and writes <logs>/benchmark-<date>-<time>.csv.
// Returns false when nothing was recorded; `summary` gets the result line and
// `written` the CSV path (empty when it could not be written).
bool performance_benchmark_stop(std::string *summary, std::filesystem::path *written = nullptr);

} // namespace socom
