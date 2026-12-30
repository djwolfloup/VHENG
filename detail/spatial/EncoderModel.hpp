#pragma once
#include "Magnitude.hpp"

namespace spatial70 {
struct LumaPrices {
    std::array<uint8_t,magnitude_codec::keys/3> ids;
    int cost[magnitude_codec::rows][256];
    void prepare(unsigned level, const uint8_t* map, bool wide=false) {
        std::copy_n(map, ids.size(), ids.begin());
        for (unsigned j = 0; j < magnitude_codec::rows; ++j) {
            const auto* row = magnitude_codec::weights(level, j, wide);
            for (unsigned m = 1; m < 256; ++m) {
                const double frequency = magnitude_codec::word(row + 4 * m);
                cost[j][m] = int(std::lround(4096 * (magnitude_codec::precision - std::log2(frequency))));
            }
        }
    }
};

struct TenPrices : LumaPrices {
    // An escape costs the row's 255 entry plus one token and its raw low bits.
    std::array<int,1024-255> extension;
    int price_at(unsigned key, unsigned m) const {
        const unsigned id=ids[key];
        return m<255 ? cost[id][m] : cost[id][255]+extension[m-255];
    }
};

template <unsigned depth> struct ValueModels : ValueState<depth, true> {
    // Only generic word video uses separate sign price histories.
    struct WordPrices {
        Quartet first;
        std::array<Probability, depth - 3> higher;
    };
    struct NoWordPrices {};
    struct Pricing : std::conditional_t<depth==16,WordPrices,NoWordPrices> {
        std::array<Probability, depth - 1> sign, shared_sign;

        Pricing(const Luma& luma,const MagnitudeBank<depth>& bank) {
            if constexpr(depth==16)this->first=luma.spatial;
            for (unsigned e = 0; e < std::min(depth - 1, prior_orders); ++e) {
                // Orientations 0 and 8 share the special prior. All others start alike.
                if constexpr(depth==16)if(e>=2)this->higher[e-2]=bank.exponent[e][0];
                sign[e] = bank.sign[e][1];
                shared_sign[e] = bank.sign[e][0];
            }
        }
    };
    struct NoPricing {};
    [[no_unique_address]] std::conditional_t<depth==10,NoPricing,std::vector<Pricing>> pricing;
    magnitude_codec::Collector collection{};std::vector<Probability> transmitted;
    const std::conditional_t<depth==10,TenPrices,LumaPrices>* prices=nullptr;

    explicit ValueModels(ModelUse use, bool price_next = false, unsigned palette_size = 0) : ValueState<depth, true>(use, palette_size) {
        if (!price_next) return;
        if constexpr(depth==16) {
            static const auto initial = [] {
                const auto& banks = magnitude_priors<depth, true>();
                std::vector<Pricing> rows;
                rows.reserve(contexts);
                for (unsigned ctx = 0; ctx < contexts; ++ctx)
                    rows.emplace_back(luma_priors[ctx],banks[ctx]);
                return rows;
            }();
            pricing = initial;
        }
    }
};

inline int price(const Probability& p, bool one) {
    static const auto log = [] {
        std::array<int, 1024> t{};
        for (size_t i = 1; i < t.size(); ++i) t[i] = int(std::lround(4096 * std::log2(double(i))));
        return t;
    }();
    return log[p.total] - log[one ? p.one() : p.zero];
}

} // namespace spatial70
