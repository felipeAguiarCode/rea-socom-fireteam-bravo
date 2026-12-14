// Save states for SOCOM FTB (UCUS-98615 v1.01): save anywhere, load anywhere,
// in numbered slots (pause menu SAVE GAME / LOAD GAME, mission failure LOAD
// LAST SAVE) plus an automatic slot written when a mission becomes playable.
// Included by socom_profile.cpp before socom_hud_options.inc.
//
// The game itself only saves between missions, so a mid-mission save is a
// snapshot of the whole emulated machine: main RAM, VRAM, the registers of
// every PSP thread and all HLE kernel state (threads, semaphores, event flags,
// callbacks, pools, GE lists, SAS voices, audio channels, open files, the
// virtual clock). None of this is bound by the PSP's limits: a slot is the
// full machine image, compressed off the game thread to a few MiB.
//
// Snapshots are taken and restored only inside the pad-read HLE call
// (sceCtrlReadBuffer*), on whichever PSP thread polls the pad. Generated code
// reaches an import by storing the return address in $ra, setting pc to the
// stub and returning to the outer dispatcher, so no translated frame is on the
// native stack during an HLE call: restoring is a context switch. The CPU
// context becomes the saved one, which resumes right after its own pad read.
// Host-only resources are not serialized: FFmpeg decoders reopen lazily (Atrac
// seeks to the saved sample position), host files are reopened at the saved
// offset, the audio device restarts on its next buffer.

constexpr std::uint32_t kSaveStateMagic = 0x53534D53u;  // "SMSS"
constexpr std::uint32_t kSaveStateVersion = 1u;
constexpr int kAutoSaveSlot = 0;   // written by the game flow, listed as AUTO
constexpr int kSaveSlotCount = 12; // player slots 1..12

// Layout fingerprint: the snapshot stores plain records byte for byte, so a
// build whose HLE structs changed size must refuse old slots instead of
// misreading them.
constexpr std::uint64_t save_state_layout_fingerprint() {
    std::uint64_t hash = 0xCBF29CE484222325ull;
    for (const std::uint64_t size : {sizeof(psprecomp::AllegrexContext), sizeof(ThreadContinuation),
                                     sizeof(SemaphoreWaiter), sizeof(EventFlagWaiter), sizeof(DeferredIoResume),
                                     sizeof(GeState), sizeof(GeStackEntry), sizeof(GeCallbackRecord),
                                     sizeof(GuestCallbackInvocation), sizeof(AsyncReturnFrame), sizeof(DisplayState),
                                     sizeof(SubInterruptRecord), sizeof(SasVoiceState), sizeof(AudioChannelState),
                                     sizeof(ParsedAtracHeader), sizeof(ParsedPsmfHeader), sizeof(MpegStreamState),
                                     sizeof(SavedataUtilityState), sizeof(VirtualDiscHandle), sizeof(FreeThreadStack)}) {
        hash ^= size;
        hash *= 0x100000001B3ull;
    }
    return hash;
}

// ---------------------------------------------------------------------------
// Binary archive: one io() per type, used for both directions.
struct StateWriter {
    static constexpr bool kLoading = false;
    std::vector<std::uint8_t> &out;
    bool ok{true};
    void bytes(void *data, std::size_t size) {
        const auto *source = static_cast<const std::uint8_t *>(data);
        out.insert(out.end(), source, source + size);
    }
};

struct StateReader {
    static constexpr bool kLoading = true;
    const std::uint8_t *cursor{};
    const std::uint8_t *end{};
    bool ok{true};
    void bytes(void *data, std::size_t size) {
        if (!ok || static_cast<std::size_t>(end - cursor) < size) {
            ok = false;
            std::memset(data, 0, size);
            return;
        }
        std::memcpy(data, cursor, size);
        cursor += size;
    }
};

template <typename T>
concept PlainState = std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>;

template <typename Ar, PlainState T>
void io(Ar &ar, T &value) { ar.bytes(&value, sizeof(T)); }

template <typename Ar>
std::uint64_t io_size(Ar &ar, std::uint64_t size) {
    ar.bytes(&size, sizeof(size));
    if (Ar::kLoading && size > (1ull << 31)) {
        ar.ok = false;
        return 0u;
    }
    return size;
}

template <typename Ar>
void io(Ar &ar, std::string &text) {
    const std::uint64_t size = io_size(ar, text.size());
    if constexpr (Ar::kLoading) text.assign(static_cast<std::size_t>(size), '\0');
    if (!text.empty()) ar.bytes(text.data(), text.size());
}

// Host paths inside a slot (open files, movie and ATRAC sources, the UMD
// sector map) are stored relative to the game folder or to the player data
// folder when they live there, as "<GAME>/..." and "<PLAYER>/...". A slot then
// survives re-importing the game or running another package version; slots
// written with absolute paths by older builds still load as before.
struct SaveStatePathRoots {
    std::filesystem::path game;
    std::filesystem::path player;
} save_state_roots;

std::string encode_state_path(const std::filesystem::path &path) {
    const auto relative_to = [&](const std::filesystem::path &root, const char *tag) -> std::string {
        if (root.empty() || path.empty()) return {};
        const std::filesystem::path relative = path.lexically_normal().lexically_relative(root.lexically_normal());
        if (relative.empty() || relative.native().starts_with(L"..")) return {};
        const std::u8string text = relative.generic_u8string();
        return std::string(tag) + "/" + std::string(text.begin(), text.end());
    };
    if (std::string encoded = relative_to(save_state_roots.game, "<GAME>"); !encoded.empty()) return encoded;
    if (std::string encoded = relative_to(save_state_roots.player, "<PLAYER>"); !encoded.empty()) return encoded;
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

std::filesystem::path decode_state_path(const std::string &bytes) {
    const auto rebase = [&](std::string_view tag, const std::filesystem::path &root) -> std::filesystem::path {
        const std::string rest = bytes.substr(tag.size() + 1u);
        return root / std::filesystem::path(std::u8string(rest.begin(), rest.end()));
    };
    if (bytes.starts_with("<GAME>/")) return rebase("<GAME>", save_state_roots.game);
    if (bytes.starts_with("<PLAYER>/")) return rebase("<PLAYER>", save_state_roots.player);
    return std::filesystem::path(std::u8string(bytes.begin(), bytes.end()));
}

template <typename Ar>
void io(Ar &ar, std::filesystem::path &path) {
    std::string bytes = Ar::kLoading ? std::string{} : encode_state_path(path);
    io(ar, bytes);
    if constexpr (Ar::kLoading) path = decode_state_path(bytes);
}

template <typename Ar>
void io(Ar &ar, std::vector<bool> &bits) {
    const std::uint64_t size = io_size(ar, bits.size());
    if constexpr (Ar::kLoading) bits.assign(static_cast<std::size_t>(size), false);
    for (std::size_t index = 0; index < bits.size(); ++index) {
        bool value = bits[index];
        io(ar, value);
        bits[index] = value;
    }
}

template <typename Ar, typename T>
void io(Ar &ar, std::vector<T> &items) {
    const std::uint64_t size = io_size(ar, items.size());
    if constexpr (Ar::kLoading) {
        items.clear();
        items.resize(static_cast<std::size_t>(size));
    }
    if constexpr (PlainState<T>) {
        if (!items.empty()) ar.bytes(items.data(), items.size() * sizeof(T));
    } else {
        for (T &item : items) io(ar, item);
    }
}

template <typename Ar, typename T, std::size_t N>
    requires(!PlainState<std::array<T, N>>)
void io(Ar &ar, std::array<T, N> &items) {
    for (T &item : items) io(ar, item);
}

template <typename Ar, typename Map>
void io_map(Ar &ar, Map &map) {
    const std::uint64_t size = io_size(ar, map.size());
    if constexpr (Ar::kLoading) {
        map.clear();
        for (std::uint64_t index = 0; index < size && ar.ok; ++index) {
            typename Map::key_type key{};
            typename Map::mapped_type value{};
            io(ar, key);
            io(ar, value);
            map.emplace(std::move(key), std::move(value));
        }
    } else {
        for (auto &[key, value] : map) {
            auto key_copy = key;
            io(ar, key_copy);
            io(ar, value);
        }
    }
}

template <typename Ar, typename K, typename V>
void io(Ar &ar, std::unordered_map<K, V> &map) { io_map(ar, map); }
template <typename Ar, typename K, typename V>
void io(Ar &ar, std::map<K, V> &map) { io_map(ar, map); }

template <typename Ar, typename K>
void io(Ar &ar, std::unordered_set<K> &set) {
    const std::uint64_t size = io_size(ar, set.size());
    if constexpr (Ar::kLoading) {
        set.clear();
        for (std::uint64_t index = 0; index < size && ar.ok; ++index) {
            K key{};
            io(ar, key);
            set.insert(key);
        }
    } else {
        for (const K &key : set) {
            K copy = key;
            io(ar, copy);
        }
    }
}

template <typename Ar, typename... Fields>
void io_fields(Ar &ar, Fields &...fields) { (io(ar, fields), ...); }

// Kernel / HLE records with containers. Plain records go through PlainState.
template <typename Ar> void io(Ar &ar, ThreadRecord &v) {
    io_fields(ar, v.name, v.entry, v.priority, v.stack_size, v.attributes, v.stack_top, v.stack_bottom,
              v.kernel_context, v.state, v.exit_status, v.externally_suspended, v.suspended_context,
              v.wakeup_count, v.delay_until_us, v.delay_sequence);
}
template <typename Ar> void io(Ar &ar, ThreadTable &v) {
    io_fields(ar, v.next_uid, v.current_uid, v.next_stack_top, v.next_ready_sequence, v.next_delay_sequence,
              v.threads, v.continuations, v.thread_end_waiters, v.free_stacks);
}
template <typename Ar> void io(Ar &ar, PartitionBlock &v) { io_fields(ar, v.name, v.address, v.size); }
template <typename Ar> void io(Ar &ar, PartitionTable &v) { io_fields(ar, v.next_uid, v.next_address, v.blocks); }
template <typename Ar> void io(Ar &ar, CallbackRecord &v) {
    io_fields(ar, v.name, v.function, v.common, v.owner_uid, v.notify_count, v.notify_argument);
}
template <typename Ar> void io(Ar &ar, CallbackTable &v) { io_fields(ar, v.next_uid, v.callbacks); }
template <typename Ar> void io(Ar &ar, SemaphoreRecord &v) { io_fields(ar, v.name, v.count, v.maximum, v.waiters); }
template <typename Ar> void io(Ar &ar, SemaphoreTable &v) { io_fields(ar, v.next_uid, v.semaphores); }
template <typename Ar> void io(Ar &ar, EventFlagRecord &v) {
    io_fields(ar, v.name, v.attributes, v.initial_pattern, v.current_pattern, v.waiters);
}
template <typename Ar> void io(Ar &ar, EventFlagTable &v) { io_fields(ar, v.next_uid, v.flags); }
template <typename Ar> void io(Ar &ar, FixedPoolRecord &v) {
    io_fields(ar, v.name, v.address, v.block_size, v.block_count, v.allocated);
}
template <typename Ar> void io(Ar &ar, FixedPoolTable &v) { io_fields(ar, v.next_uid, v.pools); }
template <typename Ar> void io(Ar &ar, GeCallbackTable &v) { io_fields(ar, v.next_uid, v.callbacks); }
template <typename Ar> void io(Ar &ar, GeListRecord &v) {
    io_fields(ar, v.guest_id, v.start_pc, v.pc, v.stall, v.callback_id, v.context_address, v.stack_address,
              v.stack_capacity, v.state, v.signal_behavior, v.callback_token, v.stack, v.histogram,
              v.executed_commands, v.primitive_commands, v.has_saved_context, v.saved_commands,
              v.saved_transform, v.saved_offset_address, v.saved_vertex_address, v.saved_index_address,
              v.saved_bounding_box_result);
}
template <typename Ar> void io(Ar &ar, GeListTable &v) { io_fields(ar, v.next_raw_id, v.lists, v.queue); }
template <typename Ar> void io(Ar &ar, SasReverbState &v) {
    io_fields(ar, v.type, v.delay, v.feedback, v.left_volume, v.right_volume, v.dry, v.wet, v.history_left,
              v.history_right, v.history_cursor);
}
template <typename Ar> void io(Ar &ar, SasState &v) {
    io_fields(ar, v.initialized, v.core_address, v.grain_size, v.max_voices, v.output_mode, v.sample_rate,
              v.voices, v.reverb);
}
template <typename Ar> void io(Ar &ar, MpegContextState &v) {
    // Saves come from gameplay or the pause menu, never from inside a movie;
    // the decoders reopen from source_path if a context is used again.
    io_fields(ar, v.handle_address, v.ring_address, v.header, v.streams, v.avc_es_buffers, v.video_pixel_mode,
              v.video_au_count, v.audio_au_count, v.decoded_video_frames, v.consumed_video_packets,
              v.source_path, v.audio_source, v.video_eof, v.analyzed);
}
template <typename Ar> void io(Ar &ar, AtracContextState &v) {
    // The FFmpeg decoders reopen on the next decode; open_atrac_decoder seeks
    // to sample_position, so music and radio resume where they were.
    io_fields(ar, v.allocated, v.header, v.buffer_address, v.initial_read_size, v.buffer_size,
              v.buffered_encoded_bytes, v.next_file_offset, v.write_offset, v.last_writable_bytes,
              v.sample_position, v.loop_num, v.internal_error, v.source_path, v.decoder_eof, v.frame_pcm);
    if constexpr (Ar::kLoading) v.decoder_eof = false;
}
template <typename Ar> void io(Ar &ar, VirtualDiscFile &v) { io_fields(ar, v.native_path, v.start_sector, v.size); }

// Open files: fd, origin and offset, reopened on load. The virtual UMD sector
// map is kept too: the game may hold sector numbers it was given.
template <typename Ar> void io_file_table(Ar &ar) {
    io_fields(ar, file_table.next_fd, file_table.next_virtual_sector, file_table.synthetic_empty_files,
              file_table.virtual_disc_handles, file_table.virtual_files_by_path, file_table.virtual_path_by_sector);
    std::uint64_t count = file_table.files.size();
    io(ar, count);
    if constexpr (!Ar::kLoading) {
        for (auto &[fd, stream] : file_table.files) {
            std::int32_t id = fd;
            const auto origin = file_table.file_origins.find(fd);
            std::filesystem::path native =
                origin != file_table.file_origins.end() ? origin->second.native : std::filesystem::path{};
            std::int32_t mode =
                origin != file_table.file_origins.end() ? static_cast<std::int32_t>(origin->second.mode) : 0;
            stream.clear();
            std::int64_t position = static_cast<std::int64_t>(stream.tellg());
            io_fields(ar, id, native, mode, position);
        }
    } else {
        file_table.files.clear();
        file_table.file_origins.clear();
        uisp_fds.clear();
        file_table.virtual_disc_streams.clear();
        file_table.directories.clear();
        for (std::uint64_t index = 0; index < count && ar.ok; ++index) {
            std::int32_t id{};
            std::filesystem::path native;
            std::int32_t mode{};
            std::int64_t position{};
            io_fields(ar, id, native, mode, position);
            if (native.empty()) continue;
            const auto open_mode = static_cast<std::ios::openmode>(mode) & ~std::ios::trunc;
            std::fstream stream(native, open_mode);
            if (!stream) {
                std::cerr << "[savestate] could not reopen fd " << id << " " << native.string() << "\n";
                continue;
            }
            if (position > 0) {
                stream.seekg(position);
                stream.seekp(position);
            }
            file_table.files.emplace(id, std::move(stream));
            file_table.file_origins[id] = {native, static_cast<std::ios::openmode>(mode)};
            data_overlay_note_open(id, native);
        }
    }
}

template <typename Ar>
void io_header(Ar &ar, const psprecomp::GuestMemory &memory) {
    std::uint32_t magic = kSaveStateMagic;
    std::uint32_t version = kSaveStateVersion;
    std::uint64_t layout = save_state_layout_fingerprint();
    std::uint64_t ram_size = memory.bytes().size();
    std::uint64_t vram_size = memory.vram_bytes().size();
    io_fields(ar, magic, version, layout, ram_size, vram_size);
    if (magic != kSaveStateMagic || version != kSaveStateVersion || layout != save_state_layout_fingerprint() ||
        ram_size != memory.bytes().size() || vram_size != memory.vram_bytes().size())
        ar.ok = false;
}

template <typename Ar>
void io_machine(Ar &ar, psprecomp::Runtime &runtime, psprecomp::AllegrexContext &ctx) {
    psprecomp::GuestMemory &memory = runtime.memory();
    save_state_roots = {runtime.game_root(), savedata_root(runtime).parent_path()};
    io_header(ar, memory);
    if (!ar.ok) return;
    if constexpr (Ar::kLoading) {
        std::vector<std::uint8_t> buffer(memory.bytes().size());
        ar.bytes(buffer.data(), buffer.size());
        if (!ar.ok) return;
        memory.copy_in(psprecomp::GuestMemory::kPhysicalBase, buffer);
        buffer.assign(memory.vram_bytes().size(), 0u);
        ar.bytes(buffer.data(), buffer.size());
        if (!ar.ok) return;
        memory.copy_in(psprecomp::GuestMemory::kVramPhysicalBase, buffer);
    } else {
        ar.bytes(const_cast<std::uint8_t *>(memory.bytes().data()), memory.bytes().size());
        ar.bytes(const_cast<std::uint8_t *>(memory.vram_bytes().data()), memory.vram_bytes().size());
    }
    // CPU context of the running thread and the kernel.
    io_fields(ar, ctx, virtual_time_us, display_vblank_index, thread_table, partition_table, callback_table,
              semaphore_table, event_flag_table, fixed_pool_table, deferred_io_resumes, compiled_sdk_version,
              compiler_version, next_module_uid, loaded_modules, cpu_interrupts_enabled, sub_interrupts,
              memory_stick_fat_state, volatile_memory_locked, general_purpose_io, ge_edram_translation);
    // GE, display, input sampling configuration.
    io_fields(ar, ge_callback_table, ge_state, ge_list_table, pending_guest_callbacks, async_return_frames,
              display_state, controller_state.sampling_cycle, controller_state.sampling_mode);
    // Audio and media.
    io_fields(ar, sas_state, audio_channels, atrac_contexts, mpeg_contexts, next_mpeg_stream_id,
              movie_output_buffers, savedata_utility);
    // Misc HLE (socom_hle_missing.inc).
    io_fields(ar, async_io_results, inet_errno, netconf_status, netconf_params);
    io_file_table(ar);
}

// Name of the mission being played, for the slot lists ("VILLAGE RECON").
struct MissionLabel {
    std::string file;
    std::string name;
};

MissionLabel current_mission_label(const psprecomp::GuestMemory &memory) {
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 14> kNames{{
        {"p311", "ISOLATED AGENT"}, {"p312", "SHORT FUSE"}, {"p313", "LETHAL CROSSING"},
        {"p314", "DESERT SIEGE"}, {"p321", "SONGBIRD"}, {"p322", "BIOHAZARD"}, {"p323", "UNDER FIRE"},
        {"p331", "VILLAGE RECON"}, {"p332", "POWDERKEG"}, {"p333", "UNDERTOW"}, {"p334", "CLEAN SWEEP"},
        {"p341", "SUPPLY AND DEMAND"}, {"p342", "UNDERMINING AUTHORITY"}, {"p343", "CHEMICAL REACTION"},
    }};
    // Mission manager path string, e.g. "RUN\CHILE_VILLAGE\p331.zdb"
    // (socom_test_mission.inc).
    constexpr std::uint32_t kMissionPath = 0x08D1AD78u;
    std::string path;
    for (std::uint32_t index = 0; index < 64u; ++index) {
        const std::uint8_t value = memory.load8(kMissionPath + index);
        if (value == 0u) break;
        path.push_back(static_cast<char>(std::tolower(value)));
    }
    MissionLabel label;
    const auto slash = path.find_last_of("\\/");
    std::string stem = path.substr(slash == std::string::npos ? 0u : slash + 1u);
    if (const auto dot = stem.find('.'); dot != std::string::npos) stem.resize(dot);
    label.file = stem;
    label.name = stem.empty() ? "UNKNOWN" : stem;
    for (char &character : label.name) character = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
    const std::string base = stem.substr(0u, std::min<std::size_t>(4u, stem.size()));
    for (const auto &[file, name] : kNames)
        if (base == file) label.name = std::string(name) + (stem.size() > 4u ? " IA" : "");
    return label;
}

// %LOCALAPPDATA%\SOCOM-FTB\<variant>\savestates, next to saves and config.
std::filesystem::path save_states_path;

std::filesystem::path save_state_directory(const psprecomp::Runtime &runtime) {
    if (save_states_path.empty()) save_states_path = savedata_root(runtime).parent_path() / "savestates";
    return save_states_path;
}

// Pending request, served by the next pad read.
enum class SaveStateAction { None, Save, Load };
struct SaveStateRequest {
    SaveStateAction action{SaveStateAction::None};
    int slot{};
} save_state_request;

struct SaveStateResult {
    bool ok{};
    SaveStateAction action{};
    int slot{};
    std::string message;
};

// Compression and the file write run on a worker so a save costs the game
// thread one memory copy, not a compressor pass over the whole image.
struct SaveStateWorker {
    std::mutex mutex;
    std::thread thread;
    bool busy{};
    std::optional<SaveStateResult> result;  // finished, not yet shown
    ~SaveStateWorker() {
        if (thread.joinable()) thread.join();
    }
} save_worker;

void wait_save_worker() {
    if (save_worker.thread.joinable()) save_worker.thread.join();
}

void post_save_state_result(SaveStateResult result) {
    std::lock_guard lock(save_worker.mutex);
    save_worker.result = std::move(result);
}

std::optional<SaveStateResult> take_save_state_result() {
    std::lock_guard lock(save_worker.mutex);
    std::optional<SaveStateResult> result = std::move(save_worker.result);
    save_worker.result.reset();
    return result;
}

bool save_state_busy() {
    std::lock_guard lock(save_worker.mutex);
    return save_worker.busy || save_state_request.action != SaveStateAction::None;
}

void request_save_state(SaveStateAction action, int slot) { save_state_request = {action, slot}; }

// Slot headers only (a few hundred bytes each); read when a list opens.
std::vector<SaveSlotInfo> list_save_slots(bool include_auto) {
    std::vector<SaveSlotInfo> slots;
    for (int slot = include_auto ? kAutoSaveSlot : 1; slot <= kSaveSlotCount; ++slot)
        slots.push_back(read_save_slot_info(save_states_path, slot));
    return slots;
}

int most_recent_save_slot() {
    int best = -1;
    std::int64_t newest = 0;
    for (const SaveSlotInfo &info : list_save_slots(true))
        if (info.present && (best < 0 || info.saved_unix_time > newest)) {
            best = info.slot;
            newest = info.saved_unix_time;
        }
    return best;
}

std::string save_slot_name(int slot) { return slot == kAutoSaveSlot ? "START" : "SLOT " + std::to_string(slot); }

// Host state that must not survive a load: panels, aim helpers, pending
// input. Defined after the modules that own it are included.
void reset_host_state_after_load(psprecomp::GuestMemory &memory);

// Mission-start snapshot ("START"): taken two seconds after each mission
// becomes playable (the local player actor appears and the HUD reports normal
// play). RESTART MISSION on the failure report loads it -- an instant restart
// in place, where the game's own REPLAY MISSION goes back to the briefing --
// and LOAD LAST SAVE falls back to it when the player never saved.
struct AutoSaveTracker {
    std::uint32_t last_actor{};
    std::uint64_t due_vblank{};  // 0 = nothing pending
} auto_save;
constexpr std::uint64_t kAutoSaveDelayVblanks = 120u;
constexpr std::uint32_t kHudScreenState = 0x08D58290u + 0x1B94u;  // CHUD Root: 1 = playing
constexpr std::uint32_t kPauseListVisible = 0x08D58D00u + 12u;    // HMOD Pause Menu shown

// Called by the pad-read HLE before it fills the samples. Returns true when a
// load replaced the machine (the caller must return without touching ctx).
bool serve_load_request(psprecomp::Runtime &runtime, psprecomp::AllegrexContext &ctx) {
    if (control_state_request.kind != 0 && dispatch_suspend_depth == 0u) {
        // Test runs (control channel): same path as the pause menu's choice.
        request_save_state(control_state_request.kind == 1 ? SaveStateAction::Save : SaveStateAction::Load,
                           control_state_request.slot);
        control_state_request = {};
    }
    if (save_state_request.action != SaveStateAction::Load || dispatch_suspend_depth != 0u) return false;
    const int slot = save_state_request.slot;
    save_state_request = {};
    wait_save_worker();
    std::string error;
    const auto payload = read_save_slot_payload(save_state_directory(runtime), slot, error);
    if (!payload) {
        post_save_state_result({false, SaveStateAction::Load, slot, "LOAD FAILED: " + error});
        std::cerr << "[savestate] load " << save_slot_name(slot) << " failed: " << error << "\n";
        return false;
    }
    {
        // Check the header before anything is overwritten.
        StateReader probe{payload->data(), payload->data() + payload->size()};
        io_header(probe, runtime.memory());
        if (!probe.ok) {
            post_save_state_result({false, SaveStateAction::Load, slot, "SAVE IS FROM ANOTHER BUILD"});
            std::cerr << "[savestate] load " << save_slot_name(slot) << " refused: incompatible layout\n";
            return false;
        }
    }
    (void)ge_async_wait_idle(runtime);
    for (auto &[address, state] : mpeg_contexts) close_video_decoder(state);
    for (AtracContextState &state : atrac_contexts) {
        close_atrac_decoder(state);
        state.frame_decoder.close();
    }
    psprecomp::AllegrexContext restored = ctx;
    StateReader reader{payload->data(), payload->data() + payload->size()};
    io_machine(reader, runtime, restored);
    if (!reader.ok) {
        // The header matched, so this is a damaged file; the machine is half
        // restored and cannot continue.
        std::cerr << "[savestate] load " << save_slot_name(slot) << " failed: truncated or corrupt\n";
        runtime.stop("Save state " + save_slot_name(slot) + " is corrupt");
        return true;
    }
    ctx = restored;
    {
        std::lock_guard lock(ge_async.mutex);
        ge_async.live_stalls.clear();
    }
    // Same effect as a thread switch: pending native frames see a new context.
    const auto current = thread_table.threads.find(thread_table.current_uid);
    psprecomp::set_runtime_thread_identity(-1, "savestate");
    psprecomp::set_runtime_thread_identity(thread_table.current_uid,
                                           current != thread_table.threads.end() ? current->second.name : "");
    ++ge_draw_state_revision;
    ++ge_lighting_state_revision;
    ++ge_camera_state_revision;
    // The virtual clock jumped: restart the audio timeline and the pacer.
    socom::audio_output_shutdown();
    frame_limiter_reanchor = true;
    live_input_pulses.clear();
    auto_save.last_actor = runtime.memory().load32(kLocalPlayerActorPointer);
    auto_save.due_vblank = 0u;
    reset_host_state_after_load(runtime.memory());
    post_save_state_result({true, SaveStateAction::Load, slot,
                            slot == kAutoSaveSlot ? "MISSION START LOADED" : "LOADED " + save_slot_name(slot)});
    std::cerr << "[savestate] loaded " << save_slot_name(slot) << " (pc=" << psprecomp::hex32(ctx.pc)
              << " thread=" << thread_table.current_uid << ")\n";
    return true;
}

void save_machine_to_slot(psprecomp::Runtime &runtime, const psprecomp::AllegrexContext &ctx, int slot) {
    wait_save_worker();
    (void)ge_async_wait_idle(runtime);
    psprecomp::AllegrexContext resume = ctx;
    resume.pc = ctx.gpr[31];
    auto payload = std::make_shared<std::vector<std::uint8_t>>();
    payload->reserve(runtime.memory().bytes().size() + runtime.memory().vram_bytes().size() + (4u << 20));
    StateWriter writer{*payload};
    io_machine(writer, runtime, resume);
    SaveSlotInfo info;
    info.slot = slot;
    info.saved_unix_time = static_cast<std::int64_t>(std::time(nullptr));
    const MissionLabel label = current_mission_label(runtime.memory());
    info.mission_file = label.file;
    info.mission_name = label.name;
    const std::filesystem::path directory = save_state_directory(runtime);
    {
        std::lock_guard lock(save_worker.mutex);
        save_worker.busy = true;
    }
    save_worker.thread = std::thread([directory, info, payload] {
        const auto begin = std::chrono::steady_clock::now();
        std::string error;
        const bool ok = write_save_slot(directory, info, *payload, error);
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count();
        std::cerr << "[savestate] save " << save_slot_name(info.slot) << (ok ? " ok" : " failed: " + error) << " ("
                  << payload->size() / (1024u * 1024u) << " MiB raw, " << elapsed << " ms)\n";
        std::lock_guard lock(save_worker.mutex);
        save_worker.busy = false;
        save_worker.result = SaveStateResult{ok, SaveStateAction::Save, info.slot,
                                             ok ? (info.slot == kAutoSaveSlot ? "CHECKPOINT: MISSION START"
                                                                              : "SAVED TO " + save_slot_name(info.slot))
                                                : "SAVE FAILED: " + error};
    });
}

// Called by the pad-read HLE after it filled the samples and set $v0: the
// snapshot resumes as if this pad read had just returned.
void serve_save_request(psprecomp::Runtime &runtime, const psprecomp::AllegrexContext &ctx) {
    if (dispatch_suspend_depth != 0u) return;
    psprecomp::GuestMemory &memory = runtime.memory();
    const std::uint32_t actor = memory.load32(kLocalPlayerActorPointer);
    if (actor != 0u && auto_save.last_actor == 0u) auto_save.due_vblank = display_vblank_index + kAutoSaveDelayVblanks;
    if (actor == 0u) auto_save.due_vblank = 0u;
    auto_save.last_actor = actor;
    if (save_state_request.action == SaveStateAction::Save) {
        const int slot = save_state_request.slot;
        save_state_request = {};
        save_machine_to_slot(runtime, ctx, slot);
        return;
    }
    if (auto_save.due_vblank != 0u && display_vblank_index >= auto_save.due_vblank) {
        if (memory.load32(kHudScreenState) != 1u || memory.load8(kPauseListVisible) != 0u) {
            auto_save.due_vblank = display_vblank_index + 30u;  // briefing, dialog: try again shortly
            return;
        }
        auto_save.due_vblank = 0u;
        std::cerr << "[savestate] autosave at vblank=" << display_vblank_index << " actor=" << psprecomp::hex32(actor)
                  << "\n";
        save_machine_to_slot(runtime, ctx, kAutoSaveSlot);
    }
}
