#include "host_sampling_profiler.hpp"

#include <cstdlib>
#include <iostream>

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

#include <chrono>
#include <cstdint>
#include <fstream>
#include <string>
#include <thread>
#include <unordered_map>

namespace socom {
namespace {

std::uintptr_t image_size(std::uintptr_t base) {
    const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + static_cast<std::uintptr_t>(dos->e_lfanew));
    return nt->OptionalHeader.SizeOfImage;
}

// Samples outside the executable are attributed to the DLL that contains them
// (ntdll/KernelBase mostly mean waiting; d3d12/driver DLLs mean real work).
std::string module_name_for(std::uintptr_t address) {
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(address), &module))
        return "<unknown>";
    char name[MAX_PATH]{};
    const DWORD length = GetModuleFileNameA(module, name, MAX_PATH);
    std::string full(name, length);
    const std::size_t slash = full.find_last_of("\\/");
    return slash == std::string::npos ? full : full.substr(slash + 1u);
}

void sampler_loop(HANDLE target, std::uintptr_t module_base, std::string path) {
    // 1 ms timer resolution so the sampling interval is close to its nominal value.
    timeBeginPeriod(1u);
    const std::uintptr_t module_end = module_base + image_size(module_base);
    std::unordered_map<std::uintptr_t, std::uint64_t> counts;
    std::unordered_map<std::string, std::uint64_t> outside;
    std::uint64_t samples = 0u;
    auto last_flush = std::chrono::steady_clock::now();
    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (SuspendThread(target) == static_cast<DWORD>(-1)) break;
        CONTEXT context{};
        context.ContextFlags = CONTEXT_CONTROL;
        const BOOL ok = GetThreadContext(target, &context);
        ResumeThread(target);
        if (!ok) continue;
        const std::uintptr_t rip = static_cast<std::uintptr_t>(context.Rip);
        if (rip >= module_base && rip < module_end) ++counts[rip - module_base];
        else ++outside[module_name_for(rip)];
        ++samples;
        const auto now = std::chrono::steady_clock::now();
        if (now - last_flush >= std::chrono::seconds(3)) {
            last_flush = now;
            std::ofstream output(path, std::ios::trunc);
            output << "# samples " << samples << " base 0x" << std::hex << module_base << std::dec << "\n";
            for (const auto &[rva, count] : counts)
                output << std::hex << rva << std::dec << ' ' << count << '\n';
            for (const auto &[name, count] : outside)
                output << "mod:" << name << ' ' << count << '\n';
        }
    }
}

}  // namespace

void start_host_sampling_profiler_if_requested() {
    const char *path = std::getenv("PSPRECOMP_HOST_PROFILE");
    if (path == nullptr || *path == '\0') return;
    HANDLE target = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &target,
                         THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION,
                         FALSE, 0u)) {
        std::cerr << "[host-profile] cannot open the guest thread\n";
        return;
    }
    const auto module_base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    std::thread(sampler_loop, target, module_base, std::string(path)).detach();
    std::cerr << "[host-profile] sampling guest thread into " << path << "\n";
}

}  // namespace socom

#else

namespace socom {
void start_host_sampling_profiler_if_requested() {
    if (std::getenv("PSPRECOMP_HOST_PROFILE") != nullptr)
        std::cerr << "[host-profile] only implemented on Windows\n";
}
}  // namespace socom

#endif
