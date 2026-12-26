#pragma once
#include "PackedSamples.hpp"
#include "TileMap.hpp"

extern "C" {
#include <libavutil/error.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
}

#include <bit>
#include <filesystem>
#include <ostream>
#include <string_view>

namespace vheng50 {
using spatial50::Shape;
using spatial50::OverwriteBuffer;
using NativePlane = spatial50::Plane<16>;
namespace fs = std::filesystem;

inline void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
inline void avcheck(int rc, const char* operation) {
    if (rc >= 0) return;
    char buf[AV_ERROR_MAX_STRING_SIZE];
    av_strerror(rc, buf, sizeof buf);
    throw std::runtime_error(std::string(operation) + ": " + buf);
}

// Format 50 stores the FFmpeg name. Both ends derive a reversible mapping
// between tight image rows and coding planes once, before the first group.
inline constexpr std::string_view byte_revision = "QB016", ten_revision = "QQ016", depth_revision = "QD016",
                                  word_revision = "QW016", storage_revision = "QS016";
struct Layout {
    static constexpr size_t max_planes = 4;
    struct Row {
        int bytes, height;
        size_t first = 0, count = 0;
        PackedSamples samples{};
        bool direct = true;
        size_t size() const { return size_t(bytes) * height; }
    };
    struct Lane {
        size_t row;
        int offset, step;
    };
    int width, height;
    AVPixelFormat format;
    std::string_view name, revision, wire_revision;
    // Packet order is top left, top right, bottom left, bottom right, then secondary planes.
    static constexpr size_t max_tasks = max_planes + spatial50::quadrants - 1;
    std::array<spatial50::Region, max_tasks> regions{};
    size_t primary_count = 1;
    std::vector<Shape> planes;
    std::vector<Row> rows;
    std::array<Lane, max_planes> lanes{};
    bool palette = false;

  private:
    bool big = false;
    int shift = 0;
    uint64_t frame_bytes = 0;
    void add(size_t r, int offset, int step) {
        auto& row = rows[r];
        if (!row.count) row.first = planes.size();
        ++row.count;
        lanes[planes.size()] = {r, offset, step};
        planes.push_back({row.bytes / step, row.height});
    }
    // Accept a component interpretation only after proving that the lanes
    // partition every byte of a repeating storage unit, including odd edges.
    bool components(const AVPixFmtDescriptor& d) {
        if (d.flags & (AV_PIX_FMT_FLAG_FLOAT | AV_PIX_FMT_FLAG_BITSTREAM | AV_PIX_FMT_FLAG_PAL)) return false;
        big = bool(d.flags & AV_PIX_FMT_FLAG_BE);
        if (d.flags & AV_PIX_FMT_FLAG_BAYER) {
            const int unit = rows[0].bytes / width;
            if (rows.size() != 1 || (unit != 1 && unit != 2) || rows[0].bytes != width * unit) return false;
            revision = unit == 1 ? byte_revision : word_revision;
            add(0, 0, unit);
            return true;
        }
        const int bits = d.comp[0].depth;
        shift = d.comp[0].shift;
        if (bits < 8 || bits > 16 || shift < 0 || bits + shift > 16) return false;
        const int unit = bits == 8 ? 1 : 2;
        if (shift && shift + bits != unit * 8) return false;
        for (int c = 0; c < d.nb_components; ++c) {
            const auto& a = d.comp[c];
            if (a.depth != bits || a.shift != shift || a.step < unit || a.step > 8 || a.step % unit ||
                a.offset < 0 || a.offset + unit > a.step || a.offset % unit)
                return false;
        }
        for (size_t r = 0; r < rows.size(); ++r) {
            int period = 0;
            for (int c = 0; c < d.nb_components; ++c)
                if (size_t(d.comp[c].plane) == r) period = std::max(period, d.comp[c].step);
            if (!period || rows[r].bytes % period) return false;
            unsigned occupied = 0;
            for (int c = 0; c < d.nb_components; ++c) {
                const auto& a = d.comp[c];
                if (size_t(a.plane) != r) continue;
                if (period % a.step || planes.size() == max_planes) return false;
                for (int i = a.offset; i < period; i += a.step) {
                    const unsigned bit = 1u << (i / unit);
                    if (occupied & bit) return false;
                    occupied |= bit;
                }
                add(r, a.offset, a.step);
            }
            // XRGB and similar layouts have a fourth stored value with no
            // colour interpretation. Preserve it even when it is nonzero.
            const unsigned missing = ((1u << (period / unit)) - 1u) ^ occupied;
            if (missing) {
                if (!std::has_single_bit(missing) || planes.size() == max_planes) return false;
                add(r, std::countr_zero(missing) * unit, period);
            }
        }
        revision = bits == 8                                                        ? byte_revision
                   : bits == 10                                                     ? ten_revision
                   : format == AV_PIX_FMT_GRAY16LE || format == AV_PIX_FMT_GRAY16BE ? depth_revision
                                                                                    : word_revision;
        return true;
    }
    // All sample layouts, including single-plane Bayer, have their final
    // lane order and word width here. Direct copies need no permutation.
    bool bind_samples() {
        for (auto& row : rows) {
            row.direct = row.count == 1 && !big && !shift;
            if (row.direct) continue;
            const auto fields = std::span<const Lane>(lanes).subspan(row.first, row.count);
            if (!row.samples.bind(fields, sample_bytes(), big)) return false;
        }
        return true;
    }

  public:
    Layout(int64_t w, int64_t h, AVPixelFormat fmt) : format(fmt) {
        require(w > 0 && h > 0 && w <= 65535 && h <= 65535, "Invalid image dimensions");
        width = int(w);
        height = int(h);
        const auto* desc = av_pix_fmt_desc_get(fmt);
        require(desc && desc->nb_components && !(desc->flags & AV_PIX_FMT_FLAG_HWACCEL),
                "Expected a software pixel format");
        name = desc->name;
        palette = bool(desc->flags & AV_PIX_FMT_FLAG_PAL);
        int strides[4]{};
        avcheck(av_image_fill_linesizes(strides, fmt, width), "Calculate active row sizes");
        const ptrdiff_t lines[4]{strides[0], strides[1], strides[2], strides[3]};
        size_t sizes[4]{};
        avcheck(av_image_fill_plane_sizes(sizes, fmt, height, lines), "Calculate active plane sizes");
        // FFmpeg stores PAL8's complete native palette separately, without a stride.
        if (palette) strides[1] = AVPALETTE_SIZE;
        for (size_t r = 0; r < max_planes; ++r)
            if (sizes[r]) {
                require(r == rows.size() && strides[r] > 0 && sizes[r] % strides[r] == 0 &&
                            sizes[r] <= 512ULL * 1024 * 1024 && sizes[r] / strides[r] <= size_t(height),
                        "Invalid or oversized native plane");
                rows.push_back({strides[r], int(sizes[r] / strides[r])});
                frame_bytes += sizes[r];
            }
        require(!rows.empty(), "Empty native layout");
        if (!components(*desc) || !bind_samples()) {
            // Floats, bit fields and indexed data have a distinct signature.
            // Keep the actual storage bits, including NaN payloads and row tails.
            revision = storage_revision;
            big = false;
            shift = 0;
            planes.clear();
            for (size_t r = 0; r < rows.size(); ++r) {
                rows[r].direct = true;
                rows[r].count = 0;
                add(r, 0, 1);
            }
        }

        // Use the final coding plane dimensions, including the storage-byte fallback.
        const auto& primary = planes.front();
        const bool split = primary.w >= 32 && primary.h >= 32;
        if (split) {
            const int x = 16 * ((primary.w + 16) / 32);
            const int y = 16 * ((primary.h + 16) / 32);
            primary_count = spatial50::quadrants;
            regions[0] = {0, 0, x, y};
            regions[1] = {x, 0, primary.w - x, y};
            regions[2] = {0, y, x, primary.h};
            regions[3] = {x, y, primary.w - x, primary.h};
        } else {
            regions[0] = primary.full();
        }

        // Internal layouts can share a wire signature when their primary models agree.
        if (revision == ten_revision) wire_revision = split ? "A410X" : "A110X";
        else if (revision == byte_revision || revision == storage_revision)
            wire_revision = split ? "A408X" : "A108X";
        else if (!split) wire_revision = revision;
        else wire_revision = revision == depth_revision ? "X416Z" : "X4W16";

        for (size_t c = 1; c < planes.size(); ++c) regions[task_for_plane(c)] = planes[c].full();
    }
    spatial50::ModelUse primary_model() const {
        if (revision == depth_revision) return spatial50::ModelUse::scan;
        return primary_count > 1 ? spatial50::ModelUse::regional : spatial50::ModelUse::video;
    }

    // Packet order and native plane order coincide only for unsplit frames.
    size_t task_count() const { return primary_count + planes.size() - 1; }
    // The last region of each native plane owns its optional padding packet.
    size_t task_for_plane(size_t c) const { return primary_count - 1 + c; }
    size_t plane_for_task(size_t task) const { return task < primary_count ? 0 : task - primary_count + 1; }
    size_t value_roles(bool padding = false) const {
        return 2 * task_count() + (padding ? planes.size() : 0);
    }
    std::span<const spatial50::Region> primary_regions() const {
        return {regions.data(), primary_count};
    }
    // Each task has a zero/error pair. Only the final task for a plane can carry its padding.
    template <class F> void visit_tasks(bool padding, F visit) const {
        size_t role = 0;
        for (size_t task = 0; task < task_count(); ++task) {
            const size_t plane = plane_for_task(task);
            const bool high = padding && task == task_for_plane(plane);
            visit(task, plane, role, high);
            role += 2 + high;
        }
    }
    uint64_t bytes() const { return frame_bytes; }
    int sample_bytes() const { return revision == byte_revision || revision == storage_revision ? 1 : 2; }

    int storage_shift() const { return shift; }

    // Combine channel interleaving, alignment and any sample conversion
    // in the one scratch row set owned by the current physical plane. Layout
    // binding covers every byte and only the final lane publishes the buffer.
    template <class T, class Value> void pack(std::ostream& dest, size_t c, OverwriteBuffer<uint8_t>& scratch, Value value) const {
        const auto& lane = lanes[c];
        const auto& row = rows[lane.row];
        if (scratch.size() < row.size()) scratch.resize(row.size());
        auto* target = scratch.data() + lane.offset;
        const size_t n = planes[c].samples();
        for (size_t i = 0; i < n; ++i) {
            auto* d = target + i * lane.step;
            if constexpr (sizeof(T) == 1)
                *d = value(i);
            else {
                const auto word = std::rotl(uint16_t(value(i)), shift);
                d[big] = uint8_t(word);
                d[!big] = uint8_t(word >> 8);
            }
        }
        if (c + 1 == row.first + row.count) dest.write(reinterpret_cast<const char*>(scratch.data()), row.size());
    }
    template <class T> void write(std::ostream& dest, size_t c, const T* values, OverwriteBuffer<uint8_t>& scratch) const {
        const auto r = lanes[c].row;
        if (rows[r].direct)
            dest.write(reinterpret_cast<const char*>(values), rows[r].size());
        else
            pack<T>(dest, c, scratch, [&](size_t i) { return values[i]; });
    }
};

} // namespace vheng50
