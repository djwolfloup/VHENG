#pragma once
#include "IntervalSplit.hpp"
#include <cstdint>
#include <vector>
#include <span>
#include <stdexcept>

namespace entropy {
struct Probability {
    // The split needs the zero count and the total. Both advance from one decision.
    std::uint16_t zero = 1, total = 2;
    constexpr Probability() = default;
    constexpr Probability(std::uint16_t zeros, std::uint16_t ones)
        : zero(zeros), total(std::uint16_t(zeros + ones)) {}
    constexpr unsigned one() const { return unsigned(total) - zero; }

    void update(bool bit, unsigned threshold = 1024) {
        unsigned n = unsigned(total) + 1, z = unsigned(zero) + unsigned(!bit);
        if (n >= threshold) {
            // Each count rounds up on halving. For an even total, add one
            // only when both counts are odd. An odd total always rounds up.
            n = (n >> 1) + ((z | n) & 1u);
            z = (z + 1) >> 1;
        }
        zero = std::uint16_t(z);
        total = std::uint16_t(n);
    }
};
static_assert(sizeof(Probability) == 4);
inline uint32_t subdivision(uint32_t width, const Probability& p) {
    return uint32_t(split_quotient(uint64_t(width) * p.zero, p.total));
}
// Keep at least 24 significant range bits before every binary decision.
// The first cached byte receives any carry from unresolved 0xff bytes.
// At a total of at most 1023 and width >= 2^24, a decision needs at most two byte shifts.
constexpr uint32_t normalize_at = 1u << 24;
class Encoder {
    uint64_t low = 0, deferred = 0;
    uint32_t width = UINT32_MAX;
    unsigned cached = 0;
    std::vector<uint8_t>& packet;
    void advance() {
        const uint32_t bottom = uint32_t(low);
        const unsigned carry = unsigned(low >> 32);
        if (bottom < 0xff000000u || carry) {
            packet.push_back(uint8_t(cached + carry));
            if (deferred) {
                packet.insert(packet.end(), deferred, uint8_t(carry ? 0 : 255));
                deferred = 0;
            }
            cached = bottom >> 24;
        } else {
            ++deferred;
        }
        low = bottom << 8;
    }

  public:
    explicit Encoder(std::vector<uint8_t>& destination) : packet(destination) {}
    bool code(Probability& p, bool bit, unsigned threshold = 1024) {
        const uint32_t left = subdivision(width, p);
        low += bit ? left : 0u;
        width = bit ? width - left : left;
        p.update(bit, threshold);
        while (width < normalize_at) {
            width <<= 8;
            advance();
        }
        return bit;
    }
    void finish() {
        // Resolve the carry cache and write the low endpoint, including its four final bytes.
        for (unsigned i = 0; i < 5; ++i) advance();
    }
};
class Decoder {
    uint32_t width = UINT32_MAX, offset = 0;
    // One bounded cursor owns both the read limit and termination check.
    // The caller keeps the immutable packet alive through finish().
    std::span<const uint8_t> unread;
    unsigned byte() {
        if (unread.empty()) throw std::runtime_error("Truncated range packet");
        const auto value = unread.front();
        unread = unread.subspan(1);
        return value;
    }

  public:
    explicit Decoder(std::span<const uint8_t> packet) {
        if (packet.size() < 5 || packet[0] != 0) throw std::runtime_error("Invalid range packet prefix");
        for (unsigned i = 1; i < 5; ++i) offset = (offset << 8) | packet[i];
        if (offset >= width) throw std::runtime_error("Invalid range code");
        unread = packet.subspan(5);
    }
    [[gnu::always_inline]] bool code(Probability& p, bool, unsigned threshold = 1024) {
        const uint32_t left = subdivision(width, p);
        const bool bit = offset >= left;
        // Select the lower or upper interval without a data-dependent jump.
        const uint32_t mask = 0u - uint32_t(bit);
        offset -= mask & left;
        width = (left & ~mask) | ((width - left) & mask);
        p.update(bit, threshold);
        while (width < normalize_at) {
            width <<= 8;
            offset = (offset << 8) | byte();
        }
        return bit;
    }
    void finish() const {
        if (!unread.empty() || offset) throw std::runtime_error("Invalid range packet termination");
    }
};
}
