// Select tiles against the preceding slice at the same position. Refine
// only admitted tiles after pricing the map and the zero-motion estimate.
MapPlan depth_tiles(const NativePlane& current, const NativePlane& previous, int w, int h, size_t field_cost,
                    Bytes& tiles) {
    const auto tile_error_cost = [](int difference) {
        const unsigned magnitude = unsigned(std::abs(difference));
        return magnitude ? 1 + 2 * int(std::bit_width(magnitude)) : 0;
    };
    tiles.assign(map_size(w, h), 0);
    int64_t estimated_bits = 0;
    for (int top = 0; top < h; top += 16)
        for (int left = 0; left < w; left += 16) {
            int spatial = 0, temporal = 0;
            for (int y = top; y < std::min(h, top + 16); ++y)
                for (int x = left; x < std::min(w, left + 16); ++x) {
                    const size_t i = size_t(y) * w + x;
                    const int pred = predict(x, y, x ? current[i - 1] : 0, y ? current[i - w] : 0,
                                             x && y ? current[i - w - 1] : 0);
                    spatial += tile_error_cost(current[i] - pred);
                    const int l = x ? current[i - 1] - previous[i - 1] : 0;
                    const int t = y ? current[i - w] - previous[i - w] : 0;
                    const int ul = x && y ? current[i - w - 1] - previous[i - w - 1] : 0;
                    const int correction = predict(x, y, l, t, ul);
                    temporal += tile_error_cost(current[i] - std::clamp(previous[i] + correction, 0, 65535));
                }
            if (temporal < spatial) {
                const int tile = (top / 16) * ((w + 15) / 16) + left / 16;
                tiles[tile / 8] |= uint8_t(1u << (tile % 8));
                estimated_bits += spatial - temporal;
            }
        }
    if (estimated_bits) {
        auto plan = measure_map(tiles, w, h);
        if (estimated_bits > 8 * int64_t(field_cost + plan.bytes + 8)) return plan;
    }
    tiles.clear();
    return {};
}

constexpr size_t palette_limit = 4096;
enum class DepthMode : unsigned { native = 128, spatial = 192, stationary = 193 };
struct DepthPalette {
    NativePlane levels, rank;
    bool discover(const std::vector<Frame>& frames, const std::atomic<bool>& stop) {
        rank.assign(65536, UINT16_MAX);
        for (const auto& frame : frames) {
            require(!stop.load(std::memory_order_relaxed), "Encoding stopped");
            for (uint16_t word : frame.words.front()) {
                if (rank[word] != UINT16_MAX) continue;
                if (levels.size() == palette_limit) return false;
                rank[word] = 0;
                levels.push_back(word);
            }
        }
        std::sort(levels.begin(), levels.end());
        for (size_t i = 0; i < levels.size(); ++i) rank[levels[i]] = uint16_t(i);
        return true;
    }
    // Sample the same locations for native and rank estimates. The native
    // estimate can choose per tile. Rank prediction must win for the group.
    DepthMode choose(const std::vector<Frame>& batch, int w, int h, size_t packet_bytes,
                     const std::atomic<bool>& stop) const {
        if (levels.size() == 1) return DepthMode::spatial;
        const int ceiling = int(levels.size() - 1);
        const int cols = (w + 15) / 16, nt = cols * ((h + 15) / 16), strata = std::min(8, nt);
        int64_t spatial = 0, stationary = 0, native = 0;
        unsigned prefer_spatial = 0, prefer_stationary = 0;
        unsigned moving = 0, aligned = 0;
        auto sign = [](int d) {
            return (d > 0) - (d < 0);
        };
        auto cost = [](int e) {
            return 2 * int(std::bit_width(unsigned(std::abs(e))));
        };
        for (size_t f = 0; f < batch.size(); ++f) {
            require(!stop.load(std::memory_order_relaxed), "Encoding stopped");
            const auto& raw = batch[f].words.front();
            const auto& prev = batch[f ? f - 1 : 0].words.front();
            for (int k = 0; k < strata; ++k) {
                const int begin = int(int64_t(k) * nt / strata), end = int(int64_t(k + 1) * nt / strata);
                const uint32_t phase = uint32_t(f + 1) * 2654435761u + uint32_t(k) * 2246822519u;
                const int id = begin + int((uint64_t(phase) * unsigned(end - begin)) >> 32);
                const int x0 = (id % cols) * 16, y0 = (id / cols) * 16;
                int ns = 0, nm = 0, rs = 0, rm = 0, horizontal = 0, vertical = 0;
                for (int y = y0; y < std::min(y0 + 16, h); ++y)
                    for (int x = x0; x < std::min(x0 + 16, w); ++x) {
                        const size_t i = size_t(y) * w + x;
                        const int v = raw[i], l = x ? raw[i - 1] : 0, t = y ? raw[i - w] : 0,
                                  d = x && y ? raw[i - w - 1] : 0;
                        const int r = rank[v], rl = x ? rank[l] : 0, rt = y ? rank[t] : 0,
                                  rd = x && y ? rank[d] : 0;
                        ns += cost(v - predict(x, y, l, t, d));
                        rs += cost(r - predict(x, y, rl, rt, rd));
                        if (f) {
                            const int a = prev[i], b = x ? prev[i - 1] : 0, c = y ? prev[i - w] : 0,
                                      e = x && y ? prev[i - w - 1] : 0;
                            nm += cost(v - std::clamp(a + predict(x, y, l - b, t - c, d - e), 0, 65535));
                            const int correction = predict(x, y, x ? rl - rank[b] : 0, y ? rt - rank[c] : 0,
                                                           x && y ? rd - rank[e] : 0);
                            rm += cost(r - std::clamp(rank[a] + correction, 0, ceiling));
                            // A pan makes changes track the preceding plane's slope.
                            // Count agreement by axis without searching any offsets.
                            if (v != a && x && y && x + 1 < w && y + 1 < h) {
                                const int dx = sign(prev[i + 1] - b), dy = sign(prev[i + w] - c);
                                moving += dx != 0 || dy != 0;
                                const int direction = sign(v - a);
                                horizontal += direction * dx;
                                vertical += direction * dy;
                            }
                        }
                    }
                native += int64_t(f ? std::min(ns, nm) : ns) * (end - begin);
                spatial += int64_t(rs) * (end - begin);
                stationary += int64_t(f ? rm : rs) * (end - begin);
                if (f) {
                    aligned += std::max(std::abs(horizontal), std::abs(vertical));
                    prefer_spatial += rs < rm;
                    prefer_stationary += rm < rs;
                }
            }
        }
        const int64_t table = 8 * int64_t(packet_bytes + 4);
        // Keep native search available for coherent displacement or when
        // the dictionary would consume over 1/8 of the residual estimate.
        if (stationary < spatial && (3 * aligned > moving || 8 * table > stationary))
            return spatial + table < native ? DepthMode::spatial : DepthMode::native;
        const bool same_position = stationary < spatial;
        const auto best = same_position ? DepthMode::stationary : DepthMode::spatial;
        const int64_t excess = std::min(spatial, stationary) + table - native;
        if (excess < 0) return best;
        // Only break close estimates with consistent, non-tied tile evidence.
        // Work in signed 64-bit costs, including the whole table and its length.
        const unsigned votes = prefer_spatial + prefer_stationary;
        const unsigned dissent = same_position ? prefer_spatial : prefer_stationary;
        if (votes >= 16 && 32 * dissent <= votes && excess <= native / 100) return best;
        return DepthMode::native;
    }
    Bytes packet() const {
        Bytes bytes;
        unsigned previous = 0;
        for (auto word : levels) {
            unsigned delta = word - previous;
            while (delta >= 128) {
                bytes.push_back(uint8_t((delta & 127) | 128));
                delta >>= 7;
            }
            bytes.push_back(uint8_t(delta));
            previous = word;
        }
        return bytes;
    }
};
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

template <bool indexed = false>
EncodedGroup encode_depth_impl(std::vector<Frame> batch, const Layout& layout, Operation& op,
                               const DepthPalette* palette, const Bytes& declaration, MotionRows& pool,
                               DepthMode mode = DepthMode::native) {
    ActiveRole coordinator;
    const auto [w, h] = layout.planes.front();
    Bytes tiles;
    const size_t field_cost = !indexed && batch.size() > 1 ? grid_estimate(w, h) : 0;
    EncodedGroup output(batch.size(), 1);
    NativePlane previous, warped;
    constexpr unsigned maximum = 65535;
    const bool regular_metadata = has_regular_metadata(batch);
    const int ceiling = indexed ? int(palette->levels.size() - 1) : int(maximum);
    ValueModels<16> model(ModelUse::first);
    for (size_t frame_index = 0; frame_index < batch.size(); ++frame_index) {
        require(!op.stop.load(), "Encoding stopped");
        auto& frame = batch[frame_index];
        auto& header = output.headers[frame_index];
        auto plane = std::move(frame.words.front());
        const bool first = frame_index == 0;
        if (first) header.data.push_back(uint8_t(mode));
        if constexpr (indexed) {
            header.metadata(frame, first, regular_metadata);
            if (first) header.blob(declaration);
            for (auto& word : plane) word = palette->rank[word];
        } else {
            MapPlan plan{};
            if (!first) {
                plan = depth_tiles(plane, previous, w, h, field_cost, tiles);
                header.data.push_back(tiles.empty() ? 0 : 2);
            }
            header.metadata(frame, first, regular_metadata);
            if (!tiles.empty()) {
                header.blob(quarter::Packet<quarter::Scan>::encode({}, pool, tiles, w, h, previous, plane, warped));
                header.map(tiles, layout.planes.front(), plan);
            }
        }
        output.values[frame_index] =
            encode_values<true, indexed>(plane, w, h, model, warped.empty() ? previous : warped, tiles, ceiling);
        if (!indexed || mode == DepthMode::stationary) previous = std::move(plane);
        op.frame_done();
    }
    return output;
}
EncodedGroup encode_depth_group(std::vector<Frame> batch, const Layout& layout, MotionRows& pool, Operation& op) {
    {
        DepthPalette palette;
        if (palette.discover(batch, op.stop)) {
            const auto declaration = palette.packet();
            const auto mode = palette.choose(batch, layout.width, layout.height, declaration.size(), op.stop);
            if (mode != DepthMode::native)
                return encode_depth_impl<true>(std::move(batch), layout, op, &palette, declaration, pool, mode);
        }
    } // Release the rejected rank table before native motion search.
    return encode_depth_impl<>(std::move(batch), layout, op, nullptr, {}, pool);
}
template <bool indexed>
void decode_depth_group(Reader& stream, std::ostream& dest, const Layout& layout, uint64_t frames, Operation& op,
                        bool stationary = false) {
    const auto [w, h] = layout.planes.front();
    const size_t area = size_t(w) * h;
    NativePlane previous, warped, levels, plane;
    Bytes packed;
    constexpr unsigned maximum = 65535;
    // The opening command has already selected the group. Only native
    // continuations have a command byte before their metadata.
    stream.skip_frame_metadata(true);
    if constexpr (indexed) {
        levels = read_depth_levels(stream);
        require(!stationary || (frames >= 2 && levels.size() > 1), "Invalid stationary group");
    }
    const int ceiling = indexed ? int(levels.size() - 1) : int(maximum);
    ValueModels<16> model(ModelUse::first);
    for (uint64_t frame = 0; frame < frames; ++frame) {
        if (op.stop.load()) return;
        Bytes tiles;
        if (frame) {
            bool motion = false;
            if constexpr (!indexed) {
                const auto command = stream.number(1);
                require(command == 0 || command == 2, "Invalid native frame command");
                motion = command == 2;
            }
            stream.skip_frame_metadata(false);
            if (motion) read_warp<quarter::Scan>(stream, w, h, previous, tiles, warped);
        }
        const auto values = stream.values<16>(area, 0, frame + 1 == frames);
        decode_values<true, indexed>(plane, values, w, h, model, warped.empty() ? previous : warped, tiles,
                                     ceiling);
        if constexpr (indexed) {
            layout.pack<uint16_t>(dest, 0, packed, [&](size_t i) {
                require(plane[i] < levels.size(), "Invalid depth palette index");
                return levels[plane[i]];
            });
            if (stationary) previous.swap(plane);
        } else {
            layout.write(dest, 0, plane.data(), packed);
            previous.swap(plane);
        }
        op.frame_done();
    }
}
