#pragma once
#include "Layout.hpp"
#include "VHENG_Spatial.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/parseutils.h>
}

#include <cstring>
#include <fstream>
#include <optional>

namespace vheng50 {

struct Frame {
    // Only one container is populated, as selected by the stream layout.
    std::vector<spatial50::Plane<8>> bytes;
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
    spatial50::InputBytes scratch;
    int64_t raw_count = 0, raw_position = 0;
    template <bool raw, class T> void load_planes(std::vector<OverwriteBuffer<T>>& data) {
        data.resize(layout->planes.size());
        for (size_t r = 0; r < layout->rows.size(); ++r) {
            const auto& row = layout->rows[r];
            const uint8_t* input;
            ptrdiff_t stride;
            if constexpr (raw) {
                stride = row.bytes;
            } else {
                input = frame->data[r];
                stride = frame->linesize[r];
                require(input && ((layout->palette && r == 1) || std::abs(int64_t(stride)) >= row.bytes),
                        "Invalid source plane or stride");
            }
            if (row.direct) {
                auto& plane = data[row.first];
                plane.resize(row.size() / sizeof(T));
                if constexpr (raw)
                    raw_stream.read(reinterpret_cast<char*>(plane.data()), row.size());
                else if (stride == row.bytes)
                    std::memcpy(plane.data(), input, row.size());
                else
                    for (int y = 0; y < row.height; ++y)
                        std::memcpy(plane.data() + size_t(y) * row.bytes / sizeof(T), input + ptrdiff_t(y) * stride,
                                    row.bytes);
                continue;
            }
            if constexpr (raw) {
                scratch.resize(row.size());
                raw_stream.read(reinterpret_cast<char*>(scratch.data()), scratch.size());
                input = scratch.data();
            }
            row.samples.extract(input, stride, row.bytes, row.height, layout->storage_shift(),
                                std::span(data).subspan(row.first, row.count));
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
            const auto frame_bytes = layout->bytes();
            require(bytes > 0 && bytes <= INT64_MAX && bytes % frame_bytes == 0,
                    "Raw file ends with an incomplete frame");
            raw_count = int64_t(bytes / frame_bytes);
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
            codec->thread_count = int(threads);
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
} // namespace vheng50
