#pragma once

namespace socom {

// Statistical profiler for the guest-executing host thread.
//
// PSPRECOMP_HOST_PROFILE=<path> starts a sampler that suspends the calling
// thread about once per millisecond, records its instruction pointer as an
// offset from the executable's base, and rewrites <path> every few seconds
// with "rva count" lines (hex RVA, decimal count). tools/host_profile.py maps
// the RVAs onto the linker map (socom-ftb.map) produced next to the exe.
//
// Diagnostic only; does nothing unless the variable is set. Call it from the
// thread that will run the guest.
void start_host_sampling_profiler_if_requested();

}  // namespace socom
