// SOCOM FTB HLE for imports that the forked VCS profile did not register.
//
// Included by socom_profile.cpp (same translation unit) so the handlers share
// the profile's thread, file, event-flag and module tables. Every NID below
// was verified against NID = SHA-1(name) (docs/04-runtime-and-hle.md).
//
// Classes (ADR-0012):
//   implemented - real semantics for what the game needs offline
//   offline     - coherent "no adapter / no connection" answers (network, USB,
//                 microphone); counted and logged on first use
//
// Never returns blanket success for an operation that would have produced
// data the game consumes; those return documented error codes instead.

namespace {

#include "socom_nid_names.inc"

constexpr std::int32_t kSocomMainModuleUid = 0x3FF;
constexpr std::uint32_t kKernelErrorUnknownModule = 0x8002012Eu;
constexpr std::uint32_t kKernelErrorIllegalThread = 0x80020197u;
constexpr std::uint32_t kKernelErrorUnknownThread = 0x80020198u;
constexpr std::uint32_t kKernelErrorUnknownEventFlag = 0x800201A1u;
constexpr std::uint32_t kKernelErrorThreadTerminated = 0x800201ACu;
constexpr std::uint32_t kKernelErrorIllegalAddress = 0x800200D3u;
constexpr std::uint32_t kIoErrorBadFile = 0x80010009u;
constexpr std::uint32_t kIoErrorNotFound = 0x80010002u;
constexpr std::uint32_t kIoErrorNoAsync = 0x80010017u;
constexpr std::uint32_t kAtracErrorSecondBufferNotNeeded = 0x80630022u;
constexpr std::uint32_t kAtracErrorBadIdMissing = 0x80630005u;
constexpr std::uint32_t kUtilityErrorBadSystemParamId = 0x80110103u;
constexpr std::uint32_t kNetErrorNotConnected = 0x80410A05u;
constexpr std::uint32_t kNetErrorAdhocNoNetwork = 0x80410709u;
constexpr std::uint32_t kNetErrorResolverNoNetwork = 0x80410408u;
constexpr std::int32_t kInetErrnoNetDown = 50;

std::unordered_map<std::int32_t, std::int64_t> async_io_results;
std::int32_t inet_errno = 0;
std::uint32_t netconf_status = 0u;
std::uint32_t netconf_params = 0u;
std::unordered_map<std::string, std::uint64_t> stub_call_counts;

void note_stub_call(const char *name, const char *hle_class) {
    std::uint64_t &count = stub_call_counts[name];
    if (count++ == 0u)
        std::cerr << "[hle-stub] first call " << name << " class=" << hle_class << "\n";
}

// Synchronous read used by the asynchronous I/O calls. Host reads complete
// immediately; the result is reported by sceIoWaitAsync/sceIoPollAsync.
std::int64_t socom_read_fd_now(psprecomp::Runtime &rt, std::int32_t fd,
                               std::uint32_t destination, std::uint32_t size) {
    if (size == 0u) return 0;
    if (!rt.memory().contains(destination, size)) return static_cast<std::int32_t>(kKernelErrorIllegalAddress);
    std::uint8_t *guest = rt.memory().raw_pointer(destination, size);
    if (guest == nullptr) return static_cast<std::int32_t>(kKernelErrorIllegalAddress);
    if (auto handle = file_table.virtual_disc_handles.find(fd);
        handle != file_table.virtual_disc_handles.end()) {
        return static_cast<std::int64_t>(read_virtual_disc(
            handle->second, std::span<std::uint8_t>(guest, static_cast<std::size_t>(size))));
    }
    if (file_table.synthetic_empty_files.contains(fd)) return 0;
    const auto file = file_table.files.find(fd);
    if (file == file_table.files.end()) return static_cast<std::int32_t>(kIoErrorBadFile);
    const std::int64_t overlay_start = data_overlay_wants(fd) ? static_cast<std::int64_t>(file->second.tellg()) : -1;
    file->second.read(reinterpret_cast<char *>(guest), static_cast<std::streamsize>(size));
    const auto read = file->second.gcount();
    if (overlay_start >= 0)
        data_overlay_apply(fd, overlay_start, std::span<std::uint8_t>(guest, static_cast<std::size_t>(read)));
    if (file->second.eof()) file->second.clear();
    return static_cast<std::int64_t>(read);
}

bool socom_fd_exists(std::int32_t fd) {
    return file_table.files.contains(fd) || file_table.synthetic_empty_files.contains(fd) ||
        file_table.virtual_disc_handles.contains(fd);
}

void store_s64(psprecomp::Runtime &rt, std::uint32_t address, std::int64_t value) {
    if (address == 0u || !rt.memory().contains(address, 8u)) return;
    const auto bits = static_cast<std::uint64_t>(value);
    rt.memory().store32(address, static_cast<std::uint32_t>(bits));
    rt.memory().store32(address + 4u, static_cast<std::uint32_t>(bits >> 32u));
}

void write_guest_c_string(psprecomp::Runtime &rt, std::uint32_t address, std::uint32_t capacity,
                          const std::string &text) {
    if (address == 0u || capacity == 0u || !rt.memory().contains(address, capacity)) return;
    const std::uint32_t length = std::min<std::uint32_t>(capacity - 1u, static_cast<std::uint32_t>(text.size()));
    for (std::uint32_t i = 0u; i < length; ++i) rt.memory().store8(address + i, static_cast<std::uint8_t>(text[i]));
    rt.memory().store8(address + length, 0u);
}

constexpr std::array<std::uint8_t, 6> kOfflineMacAddress{0x02u, 0x50u, 0x53u, 0x50u, 0x00u, 0x01u};

std::uint32_t psp_thread_status_bits(const ThreadRecord &thread, bool current) {
    if (current) return 1u;                      // RUNNING
    switch (thread.state) {
    case ThreadState::Created: return 16u;       // DORMANT
    case ThreadState::Ready: return 2u;          // READY
    case ThreadState::Running: return 2u;        // runnable but not the caller
    case ThreadState::Sleeping:
    case ThreadState::Delayed:
    case ThreadState::IoDeferred: return thread.externally_suspended ? 12u : 4u; // WAIT (+SUSPEND)
    case ThreadState::Completed: return 16u;     // DORMANT after exit
    }
    return 4u;
}

// PSP wait types reported by sceKernelReferThreadStatus: 0 none, 1 sleep,
// 2 delay, 3 semaphore, 4 event flag, 9 thread end. Blocked threads share the
// Sleeping state in this scheduler, so the reason comes from the wait queues.
std::pair<std::uint32_t, std::uint32_t> psp_thread_wait_reason(std::int32_t uid, const ThreadRecord &thread) {
    if (thread.state == ThreadState::Delayed || thread.state == ThreadState::IoDeferred) return {2u, 0u};
    if (thread.state != ThreadState::Sleeping) return {0u, 0u};
    for (const auto &[semaphore_uid, semaphore] : semaphore_table.semaphores)
        for (const SemaphoreWaiter &waiter : semaphore.waiters)
            if (waiter.uid == uid) return {3u, static_cast<std::uint32_t>(semaphore_uid)};
    for (const auto &[flag_uid, flag] : event_flag_table.flags)
        for (const EventFlagWaiter &waiter : flag.waiters)
            if (waiter.uid == uid) return {4u, static_cast<std::uint32_t>(flag_uid)};
    for (const auto &[target_uid, waiters] : thread_table.thread_end_waiters)
        for (const ThreadContinuation &waiter : waiters)
            if (waiter.uid == uid) return {9u, static_cast<std::uint32_t>(target_uid)};
    return {1u, 0u};
}

// Starts one pending callback owned by the current thread. The callback returns
// (through the 0x4 interrupt-return sentinel) to `resume`.
bool begin_pending_callback(psprecomp::AllegrexContext &ctx, const psprecomp::AllegrexContext &resume) {
    const auto pending = std::find_if(callback_table.callbacks.begin(), callback_table.callbacks.end(),
        [](const auto &item) {
            return item.second.owner_uid == thread_table.current_uid &&
                item.second.notify_count != 0u && item.second.function != 0u;
        });
    if (pending == callback_table.callbacks.end()) return false;
    auto &frames = async_return_frames[thread_table.current_uid];
    if (!frames.empty()) return false; // a callback is already running on this thread
    CallbackRecord &callback = pending->second;
    const std::uint32_t count = callback.notify_count;
    const std::uint32_t argument = callback.notify_argument;
    callback.notify_count = 0u;
    frames.push_back(AsyncReturnFrame{AsyncReturnKind::UserCallback, resume, 0u, 0, 0, 0, pending->first});
    ctx.set_gpr(4, count);
    ctx.set_gpr(5, argument);
    ctx.set_gpr(6, callback.common);
    ctx.set_gpr(31, 0x00000004u);
    ctx.pc = callback.function;
    return true;
}

// "CB" waits (sceKernelDelayThreadCB, sceKernelSleepThreadCB, ...) process the
// thread's notified callbacks before waiting. The callback resumes at the import
// stub, so the original wait then runs again with no callback pending.
template <typename Handler>
auto with_guest_callbacks(Handler handler) {
    return [handler](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
        const psprecomp::AllegrexContext resume = ctx;
        if (begin_pending_callback(ctx, resume)) return;
        handler(rt, ctx);
    };
}

bool socom_module_allowed(const std::string &guest_path) {
    std::string lowered = guest_path;
    std::transform(lowered.begin(), lowered.end(), lowered.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    // ADR-0012: only the Sony libraries shipped in USRDIR/RUN/PRX are loaded
    // (their exports are provided by HLE). Anything else stops with a diagnosis.
    constexpr std::array<const char *, 7> allowed{
        "/prx/kmodule/audiocodec.prx", "/prx/kmodule/mpegbase.prx", "/prx/kmodule/sc_sascore.prx",
        "/prx/kmodule/usbpspcm.prx", "/prx/kmodule/videocodec.prx", "/prx/module/libatrac3plus.prx",
        "/prx/module/mpeg.prx"};
    return std::any_of(allowed.begin(), allowed.end(), [&](const char *suffix) {
        const std::string_view tail(suffix);
        return lowered.size() >= tail.size() &&
            std::string_view(lowered).substr(lowered.size() - tail.size()) == tail;
    });
}

void install_socom_missing_hle(psprecomp::Runtime &runtime) {
    cpu_interrupts_enabled = true;
    dispatch_suspend_depth = 0u;
    async_io_results.clear();
    inet_errno = 0;
    netconf_status = 0u;
    netconf_params = 0u;
    stub_call_counts.clear();
    for (const SocomNidName &entry : kSocomNidNames) runtime.nids().add(entry.library, entry.nid, entry.name);

    // ---------------------------------------------------------------- I/O
    runtime.register_hle("IoFileMgrForUser", 0x42EC03ACu, // sceIoWrite
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            const auto fd = static_cast<std::int32_t>(ctx.gpr[4]);
            const std::uint32_t source = ctx.gpr[5];
            const std::uint32_t size = ctx.gpr[6];
            if (size != 0u && !rt.memory().contains(source, size)) { ctx.set_gpr(2, kKernelErrorIllegalAddress); return; }
            if (fd == 1 || fd == 2) {
                std::string text(size, '\0');
                for (std::uint32_t i = 0u; i < size; ++i) text[i] = static_cast<char>(rt.memory().load8(source + i));
                std::cerr << "[guest-" << (fd == 1 ? "stdout" : "stderr") << "] " << text;
                if (!text.empty() && text.back() != '\n') std::cerr << "\n";
                ctx.set_gpr(2, size);
                return;
            }
            const auto file = file_table.files.find(fd);
            if (file == file_table.files.end()) { ctx.set_gpr(2, kIoErrorBadFile); return; }
            std::vector<std::uint8_t> bytes(size);
            if (size != 0u) rt.memory().copy_out(source, bytes);
            file->second.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(size));
            file->second.flush();
            ctx.set_gpr(2, file->second ? size : kIoErrorBadFile);
        });

    runtime.register_hle("IoFileMgrForUser", 0x779103A0u, // sceIoRename
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            const std::string from = rt.memory().read_c_string(ctx.gpr[4]);
            const std::string to = rt.memory().read_c_string(ctx.gpr[5]);
            std::error_code error;
            std::filesystem::rename(rt.translate_path(from), rt.translate_path(to), error);
            ctx.set_gpr(2, error ? kIoErrorNotFound : 0u);
        });

    runtime.register_hle("IoFileMgrForUser", 0xA0B5A7C2u, // sceIoReadAsync
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            const auto fd = static_cast<std::int32_t>(ctx.gpr[4]);
            if (!socom_fd_exists(fd)) { ctx.set_gpr(2, kIoErrorBadFile); return; }
            async_io_results[fd] = socom_read_fd_now(rt, fd, ctx.gpr[5], ctx.gpr[6]);
            ctx.set_gpr(2, 0u);
        });

    const auto finish_async = [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
        const auto fd = static_cast<std::int32_t>(ctx.gpr[4]);
        const auto found = async_io_results.find(fd);
        if (found == async_io_results.end()) {
            ctx.set_gpr(2, socom_fd_exists(fd) ? kIoErrorNoAsync : kIoErrorBadFile);
            return;
        }
        store_s64(rt, ctx.gpr[5], found->second);
        async_io_results.erase(found);
        ctx.set_gpr(2, 0u);
    };
    runtime.register_hle("IoFileMgrForUser", 0xE23EEC33u, finish_async); // sceIoWaitAsync
    runtime.register_hle("IoFileMgrForUser", 0x35DBD746u, with_guest_callbacks(finish_async)); // sceIoWaitAsyncCB
    runtime.register_hle("IoFileMgrForUser", 0x3251EA56u, finish_async); // sceIoPollAsync (always complete)

    // ---------------------------------------------------------------- stdio / printf
    runtime.register_hle("StdioForUser", 0x172D316Eu, // sceKernelStdin
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) { ctx.set_gpr(2, 0u); });
    runtime.register_hle("StdioForUser", 0xA6BAB2E9u, // sceKernelStdout
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) { ctx.set_gpr(2, 1u); });
    runtime.register_hle("StdioForUser", 0xF78BA90Au, // sceKernelStderr
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) { ctx.set_gpr(2, 2u); });
    runtime.register_hle("SysMemUserForUser", 0x13A5ABEFu, // sceKernelPrintf
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            std::cerr << "[guest-printf] " << rt.memory().read_c_string(ctx.gpr[4], 1024u) << "\n";
            ctx.set_gpr(2, 0u);
        });

    // ---------------------------------------------------------------- interrupts / dispatch
    runtime.register_hle("Kernel_Library", 0x092968F4u, // sceKernelCpuSuspendIntr
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            ctx.set_gpr(2, cpu_interrupts_enabled ? 1u : 0u);
            cpu_interrupts_enabled = false;
        });
    runtime.register_hle("Kernel_Library", 0x5F10D406u, // sceKernelCpuResumeIntr
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            cpu_interrupts_enabled = ctx.gpr[4] != 0u;
            ctx.set_gpr(2, 0u);
            if (cpu_interrupts_enabled) (void)preempt_if_higher_priority(ctx, "intr-resume");
        });
    runtime.register_hle("Kernel_Library", 0xB55249D2u, // sceKernelIsCpuIntrEnable
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            ctx.set_gpr(2, cpu_interrupts_enabled ? 1u : 0u);
        });
    runtime.register_hle("ThreadManForUser", 0x3AD58B8Cu, // sceKernelSuspendDispatchThread
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            ctx.set_gpr(2, dispatch_suspend_depth == 0u ? 1u : 0u);
            ++dispatch_suspend_depth;
        });
    runtime.register_hle("ThreadManForUser", 0x27E22EC2u, // sceKernelResumeDispatchThread
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            if (ctx.gpr[4] != 0u) dispatch_suspend_depth = 0u;
            else if (dispatch_suspend_depth != 0u) --dispatch_suspend_depth;
            ctx.set_gpr(2, 0u);
            if (dispatch_suspend_depth == 0u) (void)preempt_if_higher_priority(ctx, "dispatch-resume");
        });

    // ---------------------------------------------------------------- threads
    runtime.register_hle("ThreadManForUser", 0x616403BAu, // sceKernelTerminateThread
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            const auto uid = static_cast<std::int32_t>(ctx.gpr[4]);
            if (uid == 0 || uid == thread_table.current_uid) { ctx.set_gpr(2, kKernelErrorIllegalThread); return; }
            const auto found = thread_table.threads.find(uid);
            if (found == thread_table.threads.end()) { ctx.set_gpr(2, kKernelErrorUnknownThread); return; }
            thread_table.continuations.erase(
                std::remove_if(thread_table.continuations.begin(), thread_table.continuations.end(),
                    [uid](const ThreadContinuation &item) { return item.uid == uid; }),
                thread_table.continuations.end());
            pending_guest_callbacks.erase(uid);
            async_return_frames.erase(uid);
            deferred_io_resumes.erase(uid);
            refresh_socom_post_dispatch_hook();
            remove_thread_from_wait_queues(uid);
            wake_thread_end_waiters(uid, kKernelErrorThreadTerminated);
            found->second.state = ThreadState::Created; // DORMANT: may be started again
            found->second.exit_status = kKernelErrorThreadTerminated;
            ctx.set_gpr(2, 0u);
        });

    runtime.register_hle("ThreadManForUser", 0x17C1684Eu, // sceKernelReferThreadStatus
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            std::int32_t uid = static_cast<std::int32_t>(ctx.gpr[4]);
            if (uid == 0) uid = thread_table.current_uid;
            const auto found = thread_table.threads.find(uid);
            if (found == thread_table.threads.end()) { ctx.set_gpr(2, kKernelErrorUnknownThread); return; }
            const std::uint32_t info = ctx.gpr[5];
            if (info == 0u || !rt.memory().contains(info, 4u)) { ctx.set_gpr(2, kKernelErrorIllegalAddress); return; }
            const std::uint32_t size = std::min<std::uint32_t>(rt.memory().load32(info), 0x68u);
            if (size < 4u || !rt.memory().contains(info, size)) { ctx.set_gpr(2, kKernelErrorIllegalAddress); return; }
            std::array<std::uint8_t, 0x68> record{};
            const auto put = [&](std::uint32_t offset, std::uint32_t value) {
                for (std::uint32_t i = 0u; i < 4u; ++i) record[offset + i] = static_cast<std::uint8_t>(value >> (i * 8u));
            };
            const ThreadRecord &thread = found->second;
            put(0x00u, size);
            for (std::size_t i = 0u; i < std::min<std::size_t>(31u, thread.name.size()); ++i)
                record[0x04u + i] = static_cast<std::uint8_t>(thread.name[i]);
            put(0x24u, thread.attributes);
            put(0x28u, psp_thread_status_bits(thread, uid == thread_table.current_uid));
            put(0x2Cu, thread.entry);
            put(0x30u, thread.stack_bottom);
            put(0x34u, thread.stack_size);
            put(0x38u, ctx.gpr[28]);
            put(0x3Cu, thread.priority);
            put(0x40u, thread.priority);
            const auto [wait_type, wait_id] = psp_thread_wait_reason(uid, thread);
            put(0x44u, wait_type);
            put(0x48u, wait_id);
            put(0x4Cu, thread.wakeup_count);
            put(0x50u, thread.exit_status);
            for (std::uint32_t i = 0u; i < size; ++i) rt.memory().store8(info + i, record[i]);
            ctx.set_gpr(2, 0u);
        });

    runtime.register_hle("ThreadManForUser", 0x94416130u, // sceKernelGetThreadmanIdList
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            const std::uint32_t type = ctx.gpr[4];
            const std::uint32_t buffer = ctx.gpr[5];
            const std::uint32_t capacity = ctx.gpr[6];
            const std::uint32_t count_out = ctx.gpr[7];
            std::vector<std::int32_t> ids;
            const auto threads_where = [&](auto predicate) {
                for (const auto &[uid, thread] : thread_table.threads)
                    if (uid != 0 && predicate(thread)) ids.push_back(uid);
            };
            switch (type) {
            case 1u: threads_where([](const ThreadRecord &) { return true; }); break;
            case 2u: for (const auto &[uid, item] : semaphore_table.semaphores) { (void)item; ids.push_back(uid); } break;
            case 3u: for (const auto &[uid, item] : event_flag_table.flags) { (void)item; ids.push_back(uid); } break;
            case 6u: for (const auto &[uid, item] : fixed_pool_table.pools) { (void)item; ids.push_back(uid); } break;
            case 8u: for (const auto &[uid, item] : callback_table.callbacks) { (void)item; ids.push_back(uid); } break;
            case 64u: threads_where([](const ThreadRecord &t) { return t.state == ThreadState::Sleeping; }); break;
            case 65u: threads_where([](const ThreadRecord &t) { return t.state == ThreadState::Delayed; }); break;
            case 66u: threads_where([](const ThreadRecord &t) { return t.externally_suspended; }); break;
            case 67u: threads_where([](const ThreadRecord &t) {
                return t.state == ThreadState::Created || t.state == ThreadState::Completed; }); break;
            default: ctx.set_gpr(2, 0x800200CEu); return; // SCE_KERNEL_ERROR_ILLEGAL_TYPE
            }
            std::sort(ids.begin(), ids.end());
            const std::uint32_t writable = std::min<std::uint32_t>(capacity, static_cast<std::uint32_t>(ids.size()));
            if (writable != 0u && !rt.memory().contains(buffer, writable * 4u)) { ctx.set_gpr(2, kKernelErrorIllegalAddress); return; }
            for (std::uint32_t i = 0u; i < writable; ++i) rt.memory().store32(buffer + i * 4u, static_cast<std::uint32_t>(ids[i]));
            if (count_out != 0u && rt.memory().contains(count_out, 4u))
                rt.memory().store32(count_out, static_cast<std::uint32_t>(ids.size()));
            ctx.set_gpr(2, writable);
        });

    runtime.register_hle("ThreadManForUser", 0xA66B0120u, // sceKernelReferEventFlagStatus
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            const auto uid = static_cast<std::int32_t>(ctx.gpr[4]);
            const auto found = event_flag_table.flags.find(uid);
            if (found == event_flag_table.flags.end()) { ctx.set_gpr(2, kKernelErrorUnknownEventFlag); return; }
            const std::uint32_t info = ctx.gpr[5];
            if (info == 0u || !rt.memory().contains(info, 4u)) { ctx.set_gpr(2, kKernelErrorIllegalAddress); return; }
            const std::uint32_t size = std::min<std::uint32_t>(rt.memory().load32(info), 52u);
            if (size < 4u || !rt.memory().contains(info, size)) { ctx.set_gpr(2, kKernelErrorIllegalAddress); return; }
            std::array<std::uint8_t, 52> record{};
            const auto put = [&](std::uint32_t offset, std::uint32_t value) {
                for (std::uint32_t i = 0u; i < 4u; ++i) record[offset + i] = static_cast<std::uint8_t>(value >> (i * 8u));
            };
            const EventFlagRecord &flag = found->second;
            put(0u, size);
            for (std::size_t i = 0u; i < std::min<std::size_t>(31u, flag.name.size()); ++i)
                record[4u + i] = static_cast<std::uint8_t>(flag.name[i]);
            put(36u, flag.attributes);
            put(40u, flag.initial_pattern);
            put(44u, flag.current_pattern);
            put(48u, static_cast<std::uint32_t>(flag.waiters.size()));
            for (std::uint32_t i = 0u; i < size; ++i) rt.memory().store8(info + i, record[i]);
            ctx.set_gpr(2, 0u);
        });

    // ---------------------------------------------------------------- libc time
    runtime.register_hle("UtilsForUser", 0x91E4F6A7u, // sceKernelLibcClock
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            ctx.set_gpr(2, static_cast<std::uint32_t>(virtual_time_us));
        });
    runtime.register_hle("UtilsForUser", 0x27CC57F0u, // sceKernelLibcTime
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            const auto now = static_cast<std::uint32_t>(std::time(nullptr));
            if (ctx.gpr[4] != 0u && rt.memory().contains(ctx.gpr[4], 4u)) rt.memory().store32(ctx.gpr[4], now);
            ctx.set_gpr(2, now);
        });
    runtime.register_hle("UtilsForUser", 0x71EC4271u, // sceKernelLibcGettimeofday
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            const auto now = std::chrono::system_clock::now().time_since_epoch();
            const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(now).count();
            if (ctx.gpr[4] != 0u && rt.memory().contains(ctx.gpr[4], 8u)) {
                rt.memory().store32(ctx.gpr[4], static_cast<std::uint32_t>(micros / 1000000));
                rt.memory().store32(ctx.gpr[4] + 4u, static_cast<std::uint32_t>(micros % 1000000));
            }
            if (ctx.gpr[5] != 0u && rt.memory().contains(ctx.gpr[5], 8u)) {
                rt.memory().store32(ctx.gpr[5], 0u);
                rt.memory().store32(ctx.gpr[5] + 4u, 0u);
            }
            ctx.set_gpr(2, 0u);
        });

    // ---------------------------------------------------------------- modules / exit
    runtime.register_hle("ModuleMgrForUser", 0x977DE386u, // sceKernelLoadModule
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            const std::string path = rt.memory().read_c_string(ctx.gpr[4], 512u);
            if (!socom_module_allowed(path)) {
                rt.stop("ADR-0012: refusing to load unexpected PSP module \"" + path +
                        "\" (only the shipped Sony libraries are provided by HLE)");
                return;
            }
            const std::int32_t uid = next_module_uid++;
            loaded_modules.emplace(uid, false);
            std::cerr << "[module] sceKernelLoadModule \"" << path << "\" -> HLE uid=" << uid << "\n";
            ctx.set_gpr(2, static_cast<std::uint32_t>(uid));
        });
    runtime.register_hle("ModuleMgrForUser", 0xF0A26395u, // sceKernelGetModuleId
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            ctx.set_gpr(2, static_cast<std::uint32_t>(kSocomMainModuleUid));
        });
    runtime.register_hle("ModuleMgrForUser", 0xD8B73127u, // sceKernelGetModuleIdByAddress
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            const std::uint32_t address = ctx.gpr[4] & 0x1FFFFFFFu;
            const bool in_main = address >= 0x08804000u && address < 0x08804000u + 0x0057CA64u;
            ctx.set_gpr(2, in_main ? static_cast<std::uint32_t>(kSocomMainModuleUid) : kKernelErrorUnknownModule);
        });
    runtime.register_hle("ModuleMgrForUser", 0xD675EBB8u, // sceKernelSelfStopUnloadModule
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            rt.stop("Guest requested sceKernelSelfStopUnloadModule (exit status " +
                    psprecomp::hex32(ctx.gpr[4]) + ")");
        });
    runtime.register_hle("LoadExecForUser", 0x05572A5Fu, // sceKernelExitGame
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &) {
            rt.stop("Guest called sceKernelExitGame");
        });
    runtime.register_hle("LoadExecForUser", 0xBD2F1094u, // sceKernelLoadExec
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            rt.stop("Guest called sceKernelLoadExec \"" + rt.memory().read_c_string(ctx.gpr[4], 256u) +
                    "\" (not supported)");
        });

    // ---------------------------------------------------------------- audio / media
    runtime.register_hle("sceAudio", 0xE926D3FBu, // sceAudioInputInitEx
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            note_stub_call("sceAudioInputInitEx", "offline");
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceAudio", 0x6D4BEC68u, // sceAudioInput: no microphone, silence
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            note_stub_call("sceAudioInput", "offline");
            const std::uint32_t samples = ctx.gpr[4];
            const std::uint32_t buffer = ctx.gpr[6];
            if (samples != 0u && rt.memory().contains(buffer, samples * 2u)) rt.memory().zero(buffer, samples * 2u);
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceAudio", 0x87B2E651u, // sceAudioWaitInputEnd
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            note_stub_call("sceAudioWaitInputEnd", "offline");
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceAudioRouting", 0x36FD8AA9u, // sceAudioRoutingSetMode
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) { ctx.set_gpr(2, 0u); });

    runtime.register_hle("sceAtrac3plus", 0x83E85EA0u, // sceAtracGetSecondBufferInfo
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            const std::uint32_t id = ctx.gpr[4];
            if (id >= atrac_contexts.size() || !atrac_contexts[id].allocated) {
                ctx.set_gpr(2, kAtracErrorBadIdMissing);
                return;
            }
            for (const std::uint32_t address : {ctx.gpr[5], ctx.gpr[6]})
                if (address != 0u && rt.memory().contains(address, 4u)) rt.memory().store32(address, 0u);
            ctx.set_gpr(2, kAtracErrorSecondBufferNotNeeded);
        });
    runtime.register_hle("sceAtrac3plus", 0x36FAABFBu, // sceAtracGetNextSample
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            const std::uint32_t id = ctx.gpr[4];
            if (id >= atrac_contexts.size() || !atrac_contexts[id].allocated) {
                ctx.set_gpr(2, kAtracErrorBadIdMissing);
                return;
            }
            const AtracContextState &state = atrac_contexts[id];
            const std::uint32_t frame = state.header.atrac3plus ? 2048u : 1024u;
            const std::uint64_t remaining = state.header.total_samples > state.sample_position
                ? state.header.total_samples - state.sample_position : 0u;
            const auto next = static_cast<std::uint32_t>(std::min<std::uint64_t>(frame, remaining));
            if (ctx.gpr[5] != 0u && rt.memory().contains(ctx.gpr[5], 4u)) rt.memory().store32(ctx.gpr[5], next);
            ctx.set_gpr(2, 0u);
        });

    runtime.register_hle("sceMpeg", 0xA11C7026u, // sceMpegAvcDecodeMode(mpeg, &{mode, pixelFormat})
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            const auto state = mpeg_contexts.find(ctx.gpr[4]);
            if (state == mpeg_contexts.end()) { ctx.set_gpr(2, 0x806101FEu); return; }
            if (ctx.gpr[5] == 0u || !rt.memory().contains(ctx.gpr[5], 8u)) { ctx.set_gpr(2, 0x80610103u); return; }
            // The pixel format selects the GE color layout AvcDecode writes:
            // 0 = 5650, 1 = 5551, 2 = 4444, 3 = 8888. Other values keep the
            // current format, matching the firmware.
            const std::uint32_t pixel_format = rt.memory().load32(ctx.gpr[5] + 4u);
            if (pixel_format <= 3u) state->second.video_pixel_mode = pixel_format;
            if (std::getenv("PSPRECOMP_MPEG_DIAG") != nullptr)
                std::cerr << "[mpeg] AVC decode mode=" << static_cast<std::int32_t>(rt.memory().load32(ctx.gpr[5]))
                          << " pixel_format=" << pixel_format << "\n";
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceMpeg", 0x4571CC64u, // sceMpegAvcDecodeFlush
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) { ctx.set_gpr(2, 0u); });

    // ---------------------------------------------------------------- display / GE / misc
    runtime.register_hle("sceDisplay", 0x7ED59BC4u, // sceDisplaySetHoldMode
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) { ctx.set_gpr(2, 0u); });
    runtime.register_hle("sceGe_user", 0xB448EC0Du, // sceGeBreak
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            note_stub_call("sceGeBreak", "research");
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceGe_user", 0x4C06E472u, // sceGeContinue
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            note_stub_call("sceGeContinue", "research");
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceDmac", 0x617F3FE6u, // sceDmacMemcpy
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            const std::uint32_t destination = ctx.gpr[4];
            const std::uint32_t source = ctx.gpr[5];
            const std::uint32_t size = ctx.gpr[6];
            if (size == 0u) { ctx.set_gpr(2, 0u); return; }
            if (!rt.memory().contains(destination, size) || !rt.memory().contains(source, size)) {
                ctx.set_gpr(2, kKernelErrorIllegalAddress);
                return;
            }
            std::vector<std::uint8_t> bytes(size);
            rt.memory().copy_out(source, bytes);
            rt.memory().copy_in(destination, bytes);
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceImpose", 0x8C943191u, // sceImposeGetBatteryIconStatus
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            if (ctx.gpr[4] != 0u && rt.memory().contains(ctx.gpr[4], 4u)) rt.memory().store32(ctx.gpr[4], 0u); // not charging
            if (ctx.gpr[5] != 0u && rt.memory().contains(ctx.gpr[5], 4u)) rt.memory().store32(ctx.gpr[5], 3u); // full
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceOpenPSID", 0xC69BEBCEu, // sceOpenPSIDGetOpenPSID
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            if (ctx.gpr[4] != 0u && rt.memory().contains(ctx.gpr[4], 16u)) {
                for (std::uint32_t i = 0u; i < 16u; ++i)
                    rt.memory().store8(ctx.gpr[4] + i, static_cast<std::uint8_t>(0x50u + i));
            }
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceUmdUser", 0xE83742BAu, // sceUmdDeactivate
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) { ctx.set_gpr(2, 0u); });
    runtime.register_hle("sceUmdUser", 0x6AF9B50Au, // sceUmdCancelWaitDriveStat
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) { ctx.set_gpr(2, 0u); });

    // ---------------------------------------------------------------- USB (no peripherals)
    for (const auto &[nid, name] : std::array<std::pair<std::uint32_t, const char *>, 4>{{
             {0xAE5DE6AFu, "sceUsbStart"}, {0xC2464FA0u, "sceUsbStop"},
             {0x586DB82Cu, "sceUsbActivate"}, {0xC572A9C8u, "sceUsbDeactivate"}}}) {
        runtime.register_hle("sceUsb", nid,
            [name](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
                note_stub_call(name, "offline");
                ctx.set_gpr(2, 0u);
            });
    }

    // ---------------------------------------------------------------- system params / netconf
    runtime.register_hle("sceUtility", 0xA5DA2406u, // sceUtilityGetSystemParamInt
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            std::uint32_t value = 0u;
            switch (ctx.gpr[4]) {
            case 2u: value = 0u; break;  // ad hoc channel: automatic
            case 3u: value = 0u; break;  // WLAN power save off
            case 4u: value = 1u; break;  // date format MM/DD/YYYY
            case 5u: value = 1u; break;  // 12-hour clock
            case 6u: value = 0u; break;  // time zone offset (minutes)
            case 7u: value = 0u; break;  // daylight saving off
            case 8u: value = 1u; break;  // language: English
            case 9u: value = 1u; break;  // confirm button: Cross
            default: ctx.set_gpr(2, kUtilityErrorBadSystemParamId); return;
            }
            if (ctx.gpr[5] != 0u && rt.memory().contains(ctx.gpr[5], 4u)) rt.memory().store32(ctx.gpr[5], value);
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceUtility", 0x34B78343u, // sceUtilityGetSystemParamString
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            if (ctx.gpr[4] != 1u) { ctx.set_gpr(2, kUtilityErrorBadSystemParamId); return; }
            write_guest_c_string(rt, ctx.gpr[5], ctx.gpr[6], "SOCOM");
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceUtility", 0x1579A159u, // sceUtilityLoadNetModule
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            note_stub_call("sceUtilityLoadNetModule", "offline");
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceUtility", 0x64D50C56u, // sceUtilityUnloadNetModule
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) { ctx.set_gpr(2, 0u); });
    runtime.register_hle("sceUtility", 0x4DB1E739u, // sceUtilityNetconfInitStart
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            note_stub_call("sceUtilityNetconfInitStart", "offline");
            netconf_params = ctx.gpr[4];
            netconf_status = 1u; // INIT
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceUtility", 0x91E70E35u, // sceUtilityNetconfUpdate
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            if (netconf_status == 1u || netconf_status == 2u) {
                // No network adapter: the dialog finishes as cancelled by the user.
                if (netconf_params != 0u && rt.memory().contains(netconf_params + 0x1Cu, 4u))
                    rt.memory().store32(netconf_params + 0x1Cu, 1u);
                netconf_status = 3u; // FINISHED
            }
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceUtility", 0x6332AA39u, // sceUtilityNetconfGetStatus
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            const std::uint32_t status = netconf_status;
            if (netconf_status == 4u) netconf_status = 0u; // SHUTDOWN -> NONE after one report
            ctx.set_gpr(2, status);
        });
    runtime.register_hle("sceUtility", 0xF88155F6u, // sceUtilityNetconfShutdownStart
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            netconf_status = 4u; // SHUTDOWN
            ctx.set_gpr(2, 0u);
        });

    // ---------------------------------------------------------------- network (offline)
    runtime.register_hle("sceWlanDrv", 0x0C622081u, // sceWlanGetEtherAddr
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            if (ctx.gpr[4] != 0u && rt.memory().contains(ctx.gpr[4], 6u))
                for (std::uint32_t i = 0u; i < 6u; ++i) rt.memory().store8(ctx.gpr[4] + i, kOfflineMacAddress[i]);
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceNet", 0x0BF0A3AEu, // sceNetGetLocalEtherAddr
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            if (ctx.gpr[4] != 0u && rt.memory().contains(ctx.gpr[4], 6u))
                for (std::uint32_t i = 0u; i < 6u; ++i) rt.memory().store8(ctx.gpr[4] + i, kOfflineMacAddress[i]);
            ctx.set_gpr(2, 0u);
        });
    runtime.register_hle("sceNet", 0x89360950u, // sceNetEtherNtostr
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            if (ctx.gpr[4] == 0u || !rt.memory().contains(ctx.gpr[4], 6u)) { ctx.set_gpr(2, kKernelErrorIllegalAddress); return; }
            char text[18]{};
            std::snprintf(text, sizeof(text), "%02x:%02x:%02x:%02x:%02x:%02x",
                          rt.memory().load8(ctx.gpr[4]), rt.memory().load8(ctx.gpr[4] + 1u),
                          rt.memory().load8(ctx.gpr[4] + 2u), rt.memory().load8(ctx.gpr[4] + 3u),
                          rt.memory().load8(ctx.gpr[4] + 4u), rt.memory().load8(ctx.gpr[4] + 5u));
            write_guest_c_string(rt, ctx.gpr[5], 18u, text);
            ctx.set_gpr(2, 0u);
        });

    // Library initialization succeeds (the libraries exist); every operation that
    // needs a link reports that no network is available.
    struct NetEntry { const char *library; std::uint32_t nid; const char *name; std::uint32_t result; bool inet_error; };
    constexpr std::array<NetEntry, 47> kOfflineNet{{
        {"sceNet", 0x39AF39A6u, "sceNetInit", 0u, false},
        {"sceNet", 0x281928A9u, "sceNetTerm", 0u, false},
        {"sceNetInet", 0x17943399u, "sceNetInetInit", 0u, false},
        {"sceNetInet", 0xA9ED66B9u, "sceNetInetTerm", 0u, false},
        {"sceNetInet", 0x8B7B220Fu, "sceNetInetSocket", 0xFFFFFFFFu, true},
        {"sceNetInet", 0xDB094E1Bu, "sceNetInetAccept", 0xFFFFFFFFu, true},
        {"sceNetInet", 0x1A33F9AEu, "sceNetInetBind", 0xFFFFFFFFu, true},
        {"sceNetInet", 0x8D7284EAu, "sceNetInetClose", 0xFFFFFFFFu, true},
        {"sceNetInet", 0x410B34AAu, "sceNetInetConnect", 0xFFFFFFFFu, true},
        {"sceNetInet", 0x162E6FD5u, "sceNetInetGetsockname", 0xFFFFFFFFu, true},
        {"sceNetInet", 0x4A114C7Cu, "sceNetInetGetsockopt", 0xFFFFFFFFu, true},
        {"sceNetInet", 0xD10A1A7Au, "sceNetInetListen", 0xFFFFFFFFu, true},
        {"sceNetInet", 0xFAABB1DDu, "sceNetInetPoll", 0xFFFFFFFFu, true},
        {"sceNetInet", 0xCDA85C99u, "sceNetInetRecv", 0xFFFFFFFFu, true},
        {"sceNetInet", 0xC91142E4u, "sceNetInetRecvfrom", 0xFFFFFFFFu, true},
        {"sceNetInet", 0x5BE8D595u, "sceNetInetSelect", 0xFFFFFFFFu, true},
        {"sceNetInet", 0x7AA671BCu, "sceNetInetSend", 0xFFFFFFFFu, true},
        {"sceNetInet", 0x05038FC7u, "sceNetInetSendto", 0xFFFFFFFFu, true},
        {"sceNetInet", 0x774E36F4u, "sceNetInetSendmsg", 0xFFFFFFFFu, true},
        {"sceNetInet", 0x2FE71FE7u, "sceNetInetSetsockopt", 0xFFFFFFFFu, true},
        {"sceNetInet", 0x4CFE4E56u, "sceNetInetShutdown", 0xFFFFFFFFu, true},
        {"sceNetInet", 0xB75D5B0Au, "sceNetInetInetAddr", 0xFFFFFFFFu, false},
        {"sceNetInet", 0x1BDF5D13u, "sceNetInetInetAton", 0u, false},
        {"sceNetApctl", 0xE2F91F9Bu, "sceNetApctlInit", 0u, false},
        {"sceNetApctl", 0xB3EDD0ECu, "sceNetApctlTerm", 0u, false},
        {"sceNetApctl", 0x2BEFDF23u, "sceNetApctlGetInfo", kNetErrorNotConnected, false},
        {"sceNetApctl", 0x8ABADD51u, "sceNetApctlAddHandler", 0u, false},
        {"sceNetApctl", 0x5963991Bu, "sceNetApctlDelHandler", 0u, false},
        {"sceNetApctl", 0x24FE91A1u, "sceNetApctlDisconnect", 0u, false},
        {"sceNetAdhoc", 0xE1D621D7u, "sceNetAdhocInit", 0u, false},
        {"sceNetAdhoc", 0xA62C6F57u, "sceNetAdhocTerm", 0u, false},
        {"sceNetAdhoc", 0x6F92741Bu, "sceNetAdhocPdpCreate", kNetErrorAdhocNoNetwork, false},
        {"sceNetAdhoc", 0xABED3790u, "sceNetAdhocPdpSend", kNetErrorAdhocNoNetwork, false},
        {"sceNetAdhoc", 0xDFE53E03u, "sceNetAdhocPdpRecv", kNetErrorAdhocNoNetwork, false},
        {"sceNetAdhoc", 0x7F27BB5Eu, "sceNetAdhocPdpDelete", 0u, false},
        {"sceNetAdhoc", 0xC7C1FC57u, "sceNetAdhocGetPdpStat", kNetErrorAdhocNoNetwork, false},
        {"sceNetAdhocctl", 0xE26F226Eu, "sceNetAdhocctlInit", 0u, false},
        {"sceNetAdhocctl", 0x9D689E13u, "sceNetAdhocctlTerm", 0u, false},
        {"sceNetAdhocctl", 0x0AD043EDu, "sceNetAdhocctlConnect", kNetErrorAdhocNoNetwork, false},
        {"sceNetAdhocctl", 0x34401D65u, "sceNetAdhocctlDisconnect", 0u, false},
        {"sceNetAdhocctl", 0x20B317A0u, "sceNetAdhocctlAddHandler", 0u, false},
        {"sceNetAdhocctl", 0x6402490Bu, "sceNetAdhocctlDelHandler", 0u, false},
        {"sceNetResolver", 0xF3370E61u, "sceNetResolverInit", 0u, false},
        {"sceNetResolver", 0x6138194Au, "sceNetResolverTerm", 0u, false},
        {"sceNetResolver", 0x244172AFu, "sceNetResolverCreate", kNetErrorResolverNoNetwork, false},
        {"sceNetResolver", 0x94523E09u, "sceNetResolverDelete", 0u, false},
        {"sceNetResolver", 0x224C5F44u, "sceNetResolverStartNtoA", kNetErrorResolverNoNetwork, false},
    }};
    for (const NetEntry &entry : kOfflineNet) {
        runtime.register_hle(entry.library, entry.nid,
            [entry](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
                note_stub_call(entry.name, "offline");
                if (entry.inet_error) inet_errno = kInetErrnoNetDown;
                ctx.set_gpr(2, entry.result);
            });
    }
    runtime.register_hle("sceNetInet", 0xFBABE411u, // sceNetInetGetErrno
        [](psprecomp::Runtime &, psprecomp::AllegrexContext &ctx) {
            ctx.set_gpr(2, static_cast<std::uint32_t>(inet_errno));
        });
    runtime.register_hle("sceNetApctl", 0x5DEAC81Bu, // sceNetApctlGetState
        [](psprecomp::Runtime &rt, psprecomp::AllegrexContext &ctx) {
            if (ctx.gpr[4] != 0u && rt.memory().contains(ctx.gpr[4], 4u)) rt.memory().store32(ctx.gpr[4], 0u); // disconnected
            ctx.set_gpr(2, 0u);
        });
}

} // namespace
