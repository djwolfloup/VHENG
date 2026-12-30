#pragma once
#include "IntervalSplit.hpp"
#include <array>
#include <bit>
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
// Doubled counts include a half observation for each outcome.
// Each 16-bit lane is a cumulative endpoint. No update can carry.
struct Pair {
    uint16_t a=1,b=2,c=3,total=4;
    [[gnu::noinline]] void halve() {
        auto f=[](unsigned x){return ((x>>2)<<1)+1;};
        unsigned d0=f(a),d1=f(b-a),d2=f(c-b),d3=f(total-c);
        a=d0;b=a+d1;c=b+d2;total=c+d3;
    }
    template<bool packed_total=false> void update(unsigned symbol) {
        static_assert(std::endian::native==std::endian::little);
        const uint64_t counts=std::bit_cast<uint64_t>(*this)+(0x0002000200020002ULL<<(16*symbol));
        *this=std::bit_cast<Pair>(counts);
        if(packed_total ? counts >= (uint64_t{2052}<<48) : total>=2052) [[unlikely]] halve();
    }
    uint32_t unit(uint32_t w) const {
        static constexpr auto reciprocal=[]{
            std::array<uint64_t,1026> t{};
            for(unsigned i=2;i<t.size();++i)t[i]=UINT64_MAX/(2*i)+1;
            return t;
        }();
        return (__uint128_t(w)*reciprocal[total>>1])>>64;
    }
};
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
    void pair(Pair& p,unsigned symbol) {
        const auto u=p.unit(width);
        const uint32_t cuts[]={0,u*p.a,u*p.b,u*p.c,width};
        low+=cuts[symbol];width=cuts[symbol+1]-cuts[symbol];
        p.update(symbol);
        while(width<normalize_at){width<<=8;advance();}
    }
    void finish() {
        // Resolve the carry cache and write the low endpoint, including its four final bytes.
        for (unsigned i = 0; i < 5; ++i) advance();
    }
};
// Secondary planes update the two 16-bit counts together. Primary planes
// and motion packets keep the scalar update.
template<bool packed> class RangeDecoder {
    [[gnu::noinline]] static uint32_t rescale(uint32_t counts) {
        // Clear both low bits before shifting. Round zero up when odd and
        // add one to the halved total when either field is odd.
        return ((counts & 0xfffefffeu) >> 1) + ((counts | (counts << 16)) & 0x10001u);
    }

    uint32_t width = UINT32_MAX, offset = 0;
    // The caller keeps the immutable packet alive through finish().
    const uint8_t *next, *end;

  public:
    explicit RangeDecoder(std::span<const uint8_t> packet) {
        if (packet.size() < 5 || packet[0] != 0) throw std::runtime_error("Invalid range packet prefix");
        for (unsigned i = 1; i < 5; ++i) offset = (offset << 8) | packet[i];
        if (offset >= width) throw std::runtime_error("Invalid range code");
        next = packet.data() + 5;
        end = packet.data() + packet.size();
    }
    [[gnu::always_inline]] bool code(Probability& p, bool, unsigned threshold = 1024) {
        const uint32_t left = subdivision(width, p);
        const bool bit = offset >= left;
        // Select the lower or upper interval without a data-dependent jump.
        const uint32_t mask = 0u - uint32_t(bit);
        offset -= mask & left;
        width = (left & ~mask) | ((width - left) & mask);
        if constexpr (packed) {
            static_assert(std::endian::native == std::endian::little);
            // The zero count is bounded by 1024 and cannot carry into total.
            uint32_t counts = std::bit_cast<uint32_t>(p) + (0x10001u - unsigned(bit));
            if (counts >= (threshold << 16)) [[unlikely]] counts = rescale(counts);
            p = std::bit_cast<Probability>(counts);
        } else {
            p.update(bit, threshold);
        }
        if (width < normalize_at) {
            // The selected interval needs one byte, or at most two for a rare outcome.
            if (width < (normalize_at >> 8)) [[unlikely]] {
                if (end - next < 2) throw std::runtime_error("Truncated range packet");
                width <<= 16;
                offset = (offset << 16) | (uint32_t(next[0]) << 8) | next[1];
                next += 2;
            } else {
                if (next == end) [[unlikely]] throw std::runtime_error("Truncated range packet");
                width <<= 8;
                offset = (offset << 8) | *next++;
            }
        }
        return bit;
    }
    // Two zero symbols in the same model. Preserve both integer roundings.
    // Decline before any mutation when either step would need normalization or rescaling.
    [[gnu::always_inline]] bool exact_twice(Pair& p) {
        if (p.total >= 2048) return false;
        const uint32_t first_width = p.unit(width) * p.a;
        Pair second = p;
        second.total += 2;
        const uint32_t final_width = second.unit(first_width) * (p.a + 2);
        if (final_width < normalize_at || offset >= final_width) return false;
        width = final_width;
        p = std::bit_cast<Pair>(std::bit_cast<uint64_t>(p) + 0x0004000400040004ULL);
        return true;
    }
    [[gnu::always_inline]] unsigned pair(Pair& p) {
        const auto u=p.unit(width);
        const uint32_t a=u*p.a,b=u*p.b,c=u*p.c;
        const unsigned symbol = unsigned(offset >= a) + unsigned(offset >= b) + unsigned(offset >= c);
        const uint32_t cuts[] = {0, a, b, c, width};
        offset -= cuts[symbol];
        width = cuts[symbol + 1] - cuts[symbol];
        p.update<true>(symbol);
        // Even a one-count symbol has at least floor(2^24/2050) units.
        static_assert(normalize_at/2050 >= normalize_at>>16);
        if(width<normalize_at){
            if(width<(normalize_at>>8)) [[unlikely]] {
                if(end-next<2)throw std::runtime_error("Truncated pair packet");
                width<<=16;
                offset=(offset<<16)|(uint32_t(next[0])<<8)|next[1];
                next+=2;
            }else{
                if(next==end)throw std::runtime_error("Truncated pair packet");
                width<<=8;offset=(offset<<8)|*next++;
            }
        }
        return symbol;
    }
    void finish() const {
        if (next != end || offset) throw std::runtime_error("Invalid range packet termination");
    }
};
using Decoder = RangeDecoder<false>;
}
