// Select tiles against the preceding slice at the same position. Refine
// only admitted tiles after pricing the map and the zero-motion estimate.
MapPlan depth_tiles(const NativePlane& current, const NativePlane& previous, Shape shape, size_t field_cost,
                    Bytes& tiles) {
    const auto tile_error_cost = [](int difference) {
        const unsigned magnitude = unsigned(std::abs(difference));
        return magnitude ? 1 + 2 * int(std::bit_width(magnitude)) : 0;
    };
    const int w = shape.w, h = shape.h;
    tiles.assign(shape.map_bytes(), 0);
    int64_t estimated_bits = 0;
    for (int top = 0; top < h; top += 16)
        for (int left = 0; left < w; left += 16) {
            int spatial = 0, temporal = 0;
            for (int y = top; y < std::min(h, top + 16); ++y)
                for (int x = left; x < std::min(w, left + 16); ++x) {
                    const size_t i = size_t(y) * w + x;
                    const auto native = TileNeighbours::load(current, i, w, x, y);
                    const auto taps = native.relative_to(TileNeighbours::load(previous, i, w, x, y));
                    spatial += tile_error_cost(current[i] - native.spatial());
                    temporal += tile_error_cost(current[i] - taps.temporal(previous[i], 65535));
                }
            if (temporal < spatial) {
                const int tile = (top / 16) * shape.cols + left / 16;
                tiles[tile / 8] |= uint8_t(1u << (tile % 8));
                estimated_bits += spatial - temporal;
            }
        }
    if (estimated_bits) {
        auto plan = measure_map(tiles, shape);
        if (estimated_bits > 8 * int64_t(field_cost + plan.bytes + 8)) return plan;
    }
    tiles.clear();
    return {};
}

struct DepthPalette {
    NativePlane levels, rank;
    bool discover(const std::vector<Frame>& frames, const Operation& op) {
        // Allocate the rank table only when a second distinct sample appears.
        const auto initial = frames.front().words.front().front();
        levels.push_back(initial);
        for (const auto& frame : frames) {
            op.check_encoding();
            std::span<const uint16_t> words(frame.words.front());
            if (rank.empty()) {
                const auto next = std::find_if(words.begin(), words.end(), [initial](auto v) { return v != initial; });
                if (next == words.end()) continue;
                words = words.subspan(size_t(next - words.begin()));
                rank.assign(65536, UINT16_MAX);
                rank[initial] = 0;
            }
            for (uint16_t word : words) {
                if (rank[word] != UINT16_MAX) continue;
                if (levels.size() == palette_limit) return false;
                rank[word] = 0;
                levels.push_back(word);
            }
        }
        if (rank.empty()) return true;
        std::sort(levels.begin(), levels.end());
        for (size_t i = 0; i < levels.size(); ++i) rank[levels[i]] = uint16_t(i);
        return true;
    }
    // Sample the same locations for native and rank estimates. The native
    // estimate can choose per tile. Rank prediction must win for the group.
    DepthMode choose(const std::vector<Frame>& batch, Shape shape, size_t packet_bytes,
                     const Operation& op) const {
        const int ceiling = int(levels.size() - 1);
        const int w = shape.w, h = shape.h, cols = shape.cols;
        const int nt = shape.tile_count(), strata = std::min(8, nt);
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
            op.check_encoding();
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
                        ns += cost(v - median(l, t, d));
                        rs += cost(r - median(rl, rt, rd));
                        if (f) {
                            const int a = prev[i], b = x ? prev[i - 1] : 0, c = y ? prev[i - w] : 0,
                                      e = x && y ? prev[i - w - 1] : 0;
                            nm += cost(v - std::clamp(a + median(l - b, t - c, d - e), 0, 65535));
                            const int correction = median(x ? rl - rank[b] : 0, y ? rt - rank[c] : 0,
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
        const bool same_position = stationary < spatial;
        if (same_position && (3 * aligned > moving || 8 * table > stationary))
            return spatial + table < native ? DepthMode::spatial : DepthMode::native;
        const auto best = same_position ? DepthMode::stationary : DepthMode::spatial;
        const int64_t excess = (same_position ? stationary : spatial) + table - native;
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
template <bool indexed = false>
EncodedGroup encode_depth_impl(std::vector<Frame> batch, const Layout& layout, Operation& op,
                               const DepthPalette* palette, const Bytes& declaration, MotionRows& pool,
                               DepthMode mode = DepthMode::native) {
    const auto shape = layout.planes.front();
    Bytes tiles;
    const size_t field_cost = !indexed && batch.size() > 1 ? grid_estimate(shape.w, shape.h) : 0;
    EncodedGroup output(batch.size(), layout);
    NativePlane previous, warped;
    const bool regular_metadata = has_regular_metadata(batch);
    const bool keep_reference = mode != DepthMode::spatial;
    const int ceiling = indexed ? int(palette->levels.size() - 1) : 65535;
    auto models = primary_models<16>(layout, false, indexed ? unsigned(ceiling + 1) : 0u);
    ErrorHelper<16, true> helper(pool.budget);
    magnitude_codec::Journal journal(output.values.size(),layout.planes,batch.size(),true,magnitude_codec::primary_keys);
    for (size_t frame_index = 0; frame_index < batch.size(); ++frame_index) {
        op.check_encoding();
        auto& frame = batch[frame_index];
        auto& header = output.headers[frame_index];
        auto plane = std::move(frame.words.front());
        const bool first = frame_index == 0;
        MapPlan plan{};
        if (first)
            header.data.push_back(uint8_t(mode));
        else if constexpr (!indexed) {
            plan = depth_tiles(plane, previous, shape, field_cost, tiles);
            header.data.push_back(tiles.empty() ? 0 : 2);
        }
        header.metadata(frame, first, regular_metadata);
        if constexpr (indexed) {
            if (first) header.blob(declaration);
            for (auto& word : plane) word = palette->rank[word];
        } else if (!tiles.empty()) {
            header.blob(quarter::Packet<quarter::Scan>::encode<16>({}, pool, tiles, shape, previous, plane, warped));
            header.map(tiles, shape, plan);
        }
        const auto& ref = warped.empty() ? previous : warped;
        for(size_t r=0;r<layout.primary_count;r++)models[r].collection=journal.bind(frame_index*layout.task_count()+r,0);
        encode_primary<indexed, 16>(plane, shape, layout.primary_regions(), models, ref, tiles, helper,
                                    output.frame_values(frame_index), false, ceiling);
        journal.collect((frame_index+1)*layout.task_count());
        if (keep_reference) previous = std::move(plane);
        op.frame_done();
    }
    finish_wide(output,journal,layout,true,op);
    return output;
}
// A one-level palette has no residuals, but each region still terminates both arithmetic streams.
EncodedGroup constant_depth_group(const std::vector<Frame>& batch, const Layout& layout, Operation& op,
                                  const Bytes& declaration) {
    EncodedGroup output(batch.size(), layout);
    const bool regular = has_regular_metadata(batch);
    const auto empty = Streams{}.seal();
    for (size_t i = 0; i < batch.size(); ++i) {
        op.check_encoding();
        auto& header = output.headers[i];
        if (!i) header.data.push_back(uint8_t(DepthMode::spatial));
        header.metadata(batch[i], i == 0, regular);
        if (!i) header.blob(declaration);
        std::fill_n(output.frame_values(i), layout.primary_count, empty);
        op.frame_done();
    }
    return output;
}

EncodedGroup encode_depth_group(std::vector<Frame> batch, const Layout& layout, MotionRows& pool, Operation& op) {
    DepthPalette palette;
    if (palette.discover(batch, op)) {
        const auto declaration = palette.packet();
        if (palette.levels.size() == 1) return constant_depth_group(batch, layout, op, declaration);
        const auto mode = palette.choose(batch, layout.planes.front(), declaration.size(), op);
        if (mode != DepthMode::native)
            return encode_depth_impl<true>(std::move(batch), layout, op, &palette, declaration, pool, mode);
    }
    palette = {}; // Release the rejected rank table before native motion search.
    return encode_depth_impl<>(std::move(batch), layout, op, nullptr, {}, pool);
}
