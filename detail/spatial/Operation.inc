// Group fields shared by the writer and reader.
constexpr unsigned frames_per_group = 48;
constexpr size_t palette_limit = 4096;
enum class DepthMode : unsigned { native = 128, spatial = 192, stationary = 193 };
// Two packets per task and at most one padding packet per native plane.
using PacketWidths = std::array<unsigned, 2 * Layout::max_tasks + Layout::max_planes>;
static_assert(2 * PacketWidths{}.size() <= sizeof(uint64_t) * 8);
constexpr unsigned selector_bytes(size_t roles) {
    return unsigned((roles + 3) / 4);
}
constexpr unsigned spatial_mode = 0, previous_mode = 5, warped_mode = 6;
constexpr unsigned chroma_flag(size_t plane) {
    return 4u << plane;
}

bool advance_timestamp(int64_t& pts, int64_t duration) {
    if ((duration > 0 && pts > INT64_MAX - duration) || (duration < 0 && pts < INT64_MIN - duration)) return false;
    pts += duration;
    return true;
}

// Workers own the per-frame work. Only the coordinator polls the console.
class Operation {
    const std::atomic<bool>& cancel;
    FrameDisplay* const display;

  public:
    std::atomic<bool> stop{false};
    Operation(const std::atomic<bool>& requested, FrameDisplay* live) : cancel(requested), display(live) { poll(); }
    void check_encoding() const {
        require(!stop.load(std::memory_order_relaxed), "Encoding stopped");
    }
    void frame_done() {
        if (display) display->finished.fetch_add(1, std::memory_order_relaxed);
    }
    void poll() {
        require(!cancel.load(std::memory_order_relaxed), "Operation cancelled.");
        if (display) display->refresh();
    }
    template <class T> T join(std::future<T>& job) {
        while (job.wait_for(std::chrono::milliseconds(50)) != std::future_status::ready) poll();
        return job.get();
    }
    template <class Jobs> void drain(Jobs& jobs) {
        stop.store(true, std::memory_order_relaxed);
        for (auto& job : jobs)
            if (job.valid()) job.wait();
    }
};

class Publication {
    fs::path target, dir, file;
    bool sparse = false;

    static bool set_sparse(const fs::path& path, bool enabled) {
        const HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE) return false;
        FILE_SET_SPARSE_BUFFER mode{};
        mode.SetSparse = enabled;
        DWORD returned = 0;
        const bool ok = DeviceIoControl(handle, FSCTL_SET_SPARSE, &mode, sizeof(mode), nullptr, 0, &returned, nullptr);
        CloseHandle(handle);
        return ok;
    }

  public:
    std::ofstream out;
    explicit Publication(const fs::path& dest) : target(dest) {
        require(!fs::exists(target), "Output already exists");
        const auto parent = fs::absolute(dest).parent_path();
        fs::create_directories(parent);
        for (unsigned i = 0;; ++i) {
            dir = parent / (L".vheng-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(i));
            if (fs::create_directory(dir)) break;
        }
        try {
            out.exceptions(std::ios::failbit | std::ios::badbit);
            file = dir / L"output";
            out.open(file, std::ios::binary);
        } catch (...) {
            std::error_code ec;
            fs::remove(dir, ec);
            throw;
        }
    }
    ~Publication() {
        if (out.is_open()) {
            out.exceptions(std::ios::goodbit);
            out.close();
        }
        std::error_code ec;
        if (!file.empty()) fs::remove(file, ec);
        fs::remove(dir, ec);
    }
    const fs::path& staging_path() const { return file; }
    // Later groups may write first. Leave the gaps unallocated until their lanes
    // fill them. Volumes without sparse support retain ordinary file writes.
    void prepare_parallel_decode() { sparse = set_sparse(staging_path(), true); }
    uint64_t finish(std::optional<uint64_t> expected = std::nullopt) {
        out.close();
        const auto bytes = fs::file_size(file);
        if (expected) require(bytes == *expected, "Decoded file length mismatch");
        if (sparse) {
            // All lane streams are closed. Never publish a sparse staging file.
            require(set_sparse(file, false), "Cannot clear sparse allocation on decoded output");
            const auto attrs = GetFileAttributesW(file.c_str());
            require(attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_SPARSE_FILE),
                    "Cannot confirm decoded output is no longer sparse");
        }
        require(MoveFileExW(file.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH), "Cannot publish output");
        file.clear();
        return bytes;
    }
};
