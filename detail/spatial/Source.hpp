#pragma once
#include "PackedSamples.hpp"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libavutil/parseutils.h>
}
#include <filesystem>
#include <fstream>
#include <bit>
#include <optional>
#include <cstring>
#include <string_view>

namespace vheng50 {
using spatial50::Bytes;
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
struct Shape {
    int width, height;
};
struct Layout {
    static constexpr size_t max_planes = 4;
    struct Row {
        int bytes, height;
        size_t first = 0, count = 0;
        PackedSamples samples{};
        size_t size() const { return size_t(bytes) * height; }
    };
    struct Lane {
        size_t row;
        int offset, step;
    };
    int width, height;
    AVPixelFormat format;
    std::string_view name, revision;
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
        for (size_t r = 0; r < rows.size(); ++r) {
            if (direct(r)) continue;
            auto& row = rows[r];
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
                rows[r].count = 0;
                add(r, 0, 1);
            }
        }
    }
    uint64_t bytes() const { return frame_bytes; }
    int sample_bytes() const { return revision == byte_revision || revision == storage_revision ? 1 : 2; }
    bool direct(size_t r) const { return rows[r].count == 1 && !big && !shift; }

    template <class T>
    void extract(size_t r, const uint8_t* input, ptrdiff_t stride, std::vector<std::vector<T>>& data) const {
        const auto& row = rows[r];
        if (direct(r)) {
            auto& dest = data[row.first];
            dest.resize(row.size() / sizeof(T));
            if (stride == row.bytes)
                std::memcpy(dest.data(), input, row.size());
            else
                for (int y = 0; y < row.height; ++y)
                    std::memcpy(dest.data() + size_t(y) * row.bytes / sizeof(T), input + ptrdiff_t(y) * stride,
                                row.bytes);
            return;
        }
        row.samples.extract(input, stride, row.bytes, row.height, shift,
                            std::span(data).subspan(row.first, row.count));
    }
    // Combine channel interleaving, alignment and any sample conversion
    // in the one scratch row set owned by the current physical plane.
    template <class T, class Value> void pack(std::ostream& dest, size_t c, Bytes& scratch, Value value) const {
        const auto& lane = lanes[c];
        const auto& row = rows[lane.row];
        if (scratch.size() < row.size()) scratch.resize(row.size());
        auto* target = scratch.data() + lane.offset;
        const size_t n = size_t(planes[c].width) * row.height;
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
    template <class T> void write(std::ostream& dest, size_t c, const T* values, Bytes& scratch) const {
        const auto r = lanes[c].row;
        if (direct(r))
            dest.write(reinterpret_cast<const char*>(values), rows[r].size());
        else
            pack<T>(dest, c, scratch, [&](size_t i) { return values[i]; });
    }
};

struct Frame {
    // Only one container is populated, as selected by the stream layout.
    std::vector<Bytes> bytes;
    std::vector<NativePlane> words;
    int64_t pts, duration;
    std::array<uint32_t, 8> metadata;
};
class VideoSource {
    AVFormatContext* format = nullptr;
    AVCodecContext* codec = nullptr;
    AVFrame* frame = nullptr;
    AVPacket* packet = nullptr;
    int stream = -1;
    bool draining = false;
    void release() noexcept {
        av_packet_free(&packet);
        av_frame_free(&frame);
        avcodec_free_context(&codec);
        avformat_close_input(&format);
    }
    std::ifstream raw_stream;
    Bytes scratch;
    int64_t raw_count = 0, raw_position = 0;
    template <bool raw, class T> void load_planes(std::vector<std::vector<T>>& data) {
        data.resize(layout->planes.size());
        for (size_t r = 0; r < layout->rows.size(); ++r) {
            const auto& row = layout->rows[r];
            if constexpr (raw) {
                if (layout->direct(r)) {
                    auto& plane = data[row.first];
                    plane.resize(row.size() / sizeof(T));
                    raw_stream.read(reinterpret_cast<char*>(plane.data()), row.size());
                } else {
                    scratch.resize(row.size());
                    raw_stream.read(reinterpret_cast<char*>(scratch.data()), scratch.size());
                    layout->extract(r, scratch.data(), row.bytes, data);
                }
            } else {
                const auto stride = frame->linesize[r];
                require(frame->data[r] && ((layout->palette && r == 1) || std::abs(int64_t(stride)) >= row.bytes),
                        "Invalid source plane or stride");
                layout->extract(r, frame->data[r], stride, data);
            }
        }
    }
    template <bool raw> void load(Frame& out) {
        if (layout->sample_bytes() == 1)
            load_planes<raw>(out.bytes);
        else
            load_planes<raw>(out.words);
    }

  public:
    std::optional<Layout> layout;
    AVRational timebase{};
    VideoSource(const fs::path& path, const RawInput& raw, unsigned threads) {
        // An explicit layout defines an unframed, tightly packed stream.
        // Read it directly so even unused bits and changing palettes survive.
        if (raw.width) {
            layout.emplace(raw.width, raw.height, av_get_pix_fmt(raw.format.c_str()));
            const auto bytes = fs::file_size(path);
            require(bytes > 0 && bytes <= INT64_MAX && bytes % layout->bytes() == 0,
                    "Raw file ends with an incomplete frame");
            raw_count = int64_t(bytes / layout->bytes());
            AVRational rate{};
            avcheck(av_parse_video_rate(&rate, raw.rate.c_str()), "Invalid raw frame rate");
            require(rate.num > 0 && rate.den > 0, "Frame rate must be positive");
            timebase = av_inv_q(rate);
            raw_stream.exceptions(std::ios::badbit | std::ios::failbit);
            raw_stream.open(path, std::ios::binary);
            return;
        }
        try {
            const auto u8 = path.u8string();
            avcheck(avformat_open_input(&format, reinterpret_cast<const char*>(u8.c_str()), nullptr, nullptr),
                    "Open input");

            avcheck(avformat_find_stream_info(format, nullptr), "Read stream information");
            const AVCodec* decoder = nullptr;
            stream = av_find_best_stream(format, AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
            avcheck(stream, "Find video stream");
            codec = avcodec_alloc_context3(decoder);
            frame = av_frame_alloc();
            packet = av_packet_alloc();
            require(codec && frame && packet, "Cannot allocate FFmpeg decoder");
            avcheck(avcodec_parameters_to_context(codec, format->streams[stream]->codecpar),
                    "Read codec parameters");
            codec->thread_count = std::clamp(threads / 4, 1u, 16u);
            avcheck(avcodec_open2(codec, decoder, nullptr), "Open decoder");
            timebase = format->streams[stream]->time_base;
            require(timebase.num > 0 && timebase.den > 0, "Invalid source time base");
        } catch (...) {
            release();
            throw;
        }
    }
    VideoSource(const VideoSource&) = delete;
    ~VideoSource() { release(); }
    bool next(Frame& out) {
        if (raw_count) {
            if (raw_position == raw_count) return false;
            out.pts = raw_position++;
            out.duration = 1;
            out.metadata = {AVCOL_RANGE_UNSPECIFIED,
                            AVCOL_PRI_UNSPECIFIED,
                            AVCOL_TRC_UNSPECIFIED,
                            AVCOL_SPC_UNSPECIFIED,
                            AVCHROMA_LOC_UNSPECIFIED,
                            0,
                            1,
                            0};
            load<true>(out);
            return true;
        }
        for (;;) {
            const auto rc = avcodec_receive_frame(codec, frame);
            if (rc == 0) break;
            if (rc == AVERROR_EOF) return false;
            if (rc != AVERROR(EAGAIN)) avcheck(rc, "Decode frame");
            require(!draining, "Unexpected decoder stall");
            int read;
            do {
                av_packet_unref(packet);
                read = av_read_frame(format, packet);
            } while (read >= 0 && packet->stream_index != stream);
            if (read == AVERROR_EOF) {
                avcheck(avcodec_send_packet(codec, nullptr), "Flush decoder");
                draining = true;
            } else {
                avcheck(read, "Read source packet");
                avcheck(avcodec_send_packet(codec, packet), "Submit source packet");
            }
        }
        require(!(frame->flags & AV_FRAME_FLAG_CORRUPT) && !frame->decode_error_flags, "Corrupt source frame");
        if (!layout) {
            layout.emplace(frame->width, frame->height, AVPixelFormat(frame->format));
        } else {
            require(frame->width == layout->width && frame->height == layout->height &&
                        frame->format == layout->format,
                    "Source changes dimensions or pixel format");
        }
        out.pts = frame->best_effort_timestamp;
        out.duration = frame->duration;
        out.metadata = {unsigned(frame->color_range),
                        unsigned(frame->color_primaries),
                        unsigned(frame->color_trc),
                        unsigned(frame->colorspace),
                        unsigned(frame->chroma_location),
                        unsigned(frame->sample_aspect_ratio.num),
                        unsigned(frame->sample_aspect_ratio.den),
                        unsigned(frame->flags & (AV_FRAME_FLAG_INTERLACED | AV_FRAME_FLAG_TOP_FIELD_FIRST))};
        load<false>(out);
        av_frame_unref(frame);
        return true;
    }
};
}
