#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>

#ifndef VHENG_SENSORS
#define VHENG_SENSORS 0
#endif
#if VHENG_SENSORS != 0 && VHENG_SENSORS != 1
#error "VHENG_SENSORS must be 0 or 1"
#endif

namespace vheng70 {
inline constexpr unsigned archive_format = 80;

struct RawInput {
    int width = 0, height = 0;
    std::string format, rate;
};

struct Result {
    uint64_t frames, native_bytes, archive_bytes;
};

// The caller owns the display for the duration of the operation. Workers
// only publish finished frames. The coordinator is the sole renderer.
struct FrameDisplay {
    std::atomic<uint64_t> finished{0};
    virtual void refresh() = 0;

  protected:
    ~FrameDisplay() = default;
};

std::string pixel_formats();
std::string archive_info(const std::filesystem::path& input);

Result compress(const std::filesystem::path& input, const std::filesystem::path& output, const RawInput& raw,
                const std::atomic<bool>& cancel, FrameDisplay* display = nullptr);
Result decompress(const std::filesystem::path& input, const std::filesystem::path& output,
                  const std::atomic<bool>& cancel, FrameDisplay* display = nullptr);

} // namespace vheng70
