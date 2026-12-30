NativePlane read_depth_levels(Reader& stream) {
    auto bytes = stream.blob(3 * palette_limit);
    require(!bytes.empty(), "Missing depth palette");
    NativePlane levels;
    unsigned previous = 0;
    for (size_t pos = 0; pos < bytes.size();) {
        unsigned delta = 0;
        for (unsigned shift = 0;; shift += 7) {
            require(shift <= 14 && pos < bytes.size(), "Invalid depth palette delta");
            unsigned part = bytes[pos++];
            delta |= (part & 127) << shift;
            if (part < 128) {
                require(!shift || part, "Noncanonical depth palette delta");
                break;
            }
        }
        require(levels.size() < palette_limit && (levels.empty() || delta) && delta <= 65535 - previous,
                "Invalid depth palette level");
        previous += delta;
        levels.push_back(uint16_t(previous));
    }
    return levels;
}

inline void checked_words(const uint16_t* src, uint16_t* dst, size_t count, const uint16_t* table, size_t levels) {
    for (size_t i = 0; i < count; ++i) {
        require(src[i] < levels, "Invalid depth palette index");
        dst[i] = table[src[i]];
    }
}

#if VHENG_X86_SIMD
__attribute__((target("avx2"))) void block_words(const uint16_t* src, uint16_t* dst, size_t count,
                                                const uint16_t* table, size_t levels) {
    const auto last = _mm256_set1_epi16(short(levels - 1));
    size_t i = 0;
    for (; i + 16 <= count; i += 16) {
        // Validate all 16 ranks before any in-place replacement.
        const auto ranks = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + i));
        const auto excess = _mm256_subs_epu16(ranks, last);
        require(_mm256_testz_si256(excess, excess), "Invalid depth palette index");
        for (size_t j = 0; j < 16; ++j) dst[i + j] = table[src[i + j]];
    }
    checked_words(src + i, dst + i, count - i, table, levels);
}
#endif

void decode_constant_depth(Reader& stream, std::ostream& dest, const Layout& layout, uint64_t frames,
                           DecodeOutput& output, uint16_t level) {
    OverwriteBuffer<uint8_t> packed;
    const size_t roles = layout.value_roles();
    for (uint64_t frame = 0; frame < frames; ++frame) {
        if (output.stopped()) return;
        if (frame) stream.skip_frame_metadata(false);
        // An empty arithmetic stream still carries its five-byte termination.
        for (size_t role = 0; role < roles; ++role) {
            const bool last = frame + 1 == frames && role + 1 == roles;
            std::array<uint8_t, 5> packet;
            require(stream.value_length(role, last) == packet.size(), "Invalid constant packet length");
            stream.read(packet.data(), packet.size());
            entropy::Decoder(packet).finish();
        }
        // Pack the native value once, including the layout's byte order.
        if (!frame)
            layout.pack<uint16_t>(dest, 0, packed, [&](size_t) { return level; });
        else
            dest.write(reinterpret_cast<const char*>(packed.data()), packed.size());
        output.frame_done(dest);
    }
}

template <DepthMode mode>
void decode_depth_group(Reader& stream, std::ostream& dest, const Layout& layout, uint64_t frames, DecodeOutput& output,
                        const WorkerShare& share) {
    constexpr bool indexed = mode != DepthMode::native;
    constexpr bool stationary = mode == DepthMode::stationary;
    NativePlane levels;
    auto restore = checked_words;
    // The opening command has already selected the group. Only native
    // continuations have a command byte before their metadata.
    stream.skip_frame_metadata(true);
    if constexpr (indexed) {
        levels = read_depth_levels(stream);
        require(!stationary || (frames >= 2 && levels.size() > 1), "Invalid stationary group");
        if (levels.size() == 1) return decode_constant_depth(stream, dest, layout, frames, output, levels.front());
        // Convert only the palette to storage order. Stationary references remain ranks.
        if (layout.format == AV_PIX_FMT_GRAY16BE)
            for (auto& word : levels) word = uint16_t((word << 8) | (word >> 8));
#if VHENG_X86_SIMD
        if (spatial70::simd::has_avx2()) restore = block_words;
#endif
    }
    Session<16> session(layout, share, false, unsigned(levels.size()));
    session.compiled=std::make_unique<magnitude_codec::DecodeTables>();
    session.compiled->wider(stream,true);
    auto& plane = session.planes[0];
    auto& previous = session.previous[0];
    OverwriteBuffer<uint8_t> packed;
    const int ceiling = indexed ? int(levels.size() - 1) : 65535;
    for (uint64_t frame = 0; frame < frames; ++frame) {
        if (output.stopped()) return;
        if constexpr (indexed) {
            // Palette groups never carry maps. Only stationary groups retain a reference.
            if (frame) stream.skip_frame_metadata(false);
            // A stationary group opens spatially, before its first rank reference exists.
            if (stationary && !frame)
                session.reconstruct<DepthMode::spatial>(stream, frame + 1 == frames, previous, ceiling);
            else
                session.reconstruct<mode>(stream, frame + 1 == frames, previous, ceiling);
            // All regions have finished reading the old reference. Keep the new
            // ranks for stationary prediction and reuse the old plane for output.
            // Spatial groups can replace their ranks directly.
            if (stationary) {
                previous.swap(plane);
                if (!frame) plane.resize(previous.size());
            }
            const auto& ranks = stationary ? previous : plane;
            restore(ranks.data(), plane.data(), plane.size(), levels.data(), levels.size());
            dest.write(reinterpret_cast<const char*>(plane.data()), plane.size() * sizeof(uint16_t));
        } else {
            const NativePlane* ref = &previous;
            if (frame) {
                const auto command = stream.number(1);
                require(command == 0 || command == 2, "Invalid native frame command");
                stream.skip_frame_metadata(false);
                if (command == 2) ref = &session.read_warp<quarter::Scan>(stream);
                else session.maps[0].clear();
            }
            session.reconstruct(stream, frame + 1 == frames, *ref);
            layout.write(dest, 0, plane.data(), packed);
            previous.swap(plane);
        }
        output.frame_done(dest);
    }
}
