#pragma once
#include "ValueContext.hpp"

namespace spatial50 {

template <unsigned depth> struct ValueModels : ValueState<depth> {
    // Only video luma prices future tiles. Take independent copies before adaptation.
    struct Pricing {
        Quartet first;
        std::array<Probability, depth - 3> higher;
        std::array<Probability, depth - 1> sign, shared_sign;

        Pricing(const Luma& luma, const MagnitudeBank<depth>& bank) : first(luma.spatial) {
            for (unsigned e = 0; e < std::min(depth - 1, prior_orders); ++e) {
                // Orientations 0 and 8 share the special prior. All others start alike.
                sign[e] = bank.sign[e][1];
                shared_sign[e] = bank.sign[e][0];
                if (e >= 2) higher[e - 2] = bank.exponent[e][0];
            }
        }
    };
    std::vector<Pricing> pricing;

    explicit ValueModels(ModelUse use, bool price_next = false) : ValueState<depth>(use) {
        if (!price_next) return;
        // Pooled zero prices always use the ordinary priors, even for regional video.
        if constexpr (depth < 16) this->zero.assign(luma_zero_priors.begin(), luma_zero_priors.end());
        static const auto initial = [] {
            const auto& banks = magnitude_priors<depth, true>();
            std::vector<Pricing> rows;
            rows.reserve(contexts);
            for (unsigned ctx = 0; ctx < contexts; ++ctx)
                rows.emplace_back(luma_priors[ctx], banks[ctx]);
            return rows;
        }();
        pricing = initial;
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

template <bool first, bool priced = false, unsigned depth>
void magnitude(entropy::Encoder& coder, ValueModels<depth>& model, unsigned ctx, unsigned order, unsigned limit,
                   unsigned actual, bool temporal, bool busy, unsigned& e) {
    auto& bank = model.banks[ctx];
    e = 0;
    while ((2u << e) <= limit) {
        auto& p = magnitude_probability<first>(model, ctx, order, e, temporal, busy);
        const bool more = coder.code(p, actual >= (2u << e), e < 2 ? 256 : 1024);
        if constexpr (priced) {
            auto& pool = model.pricing[ctx];
            if (e == 0)
                pool.first[std::min(order, 3u)].update(more, 256);
            else if (e >= 2)
                pool.higher[e - 2].update(more);
        }
        if (!more) break;
        ++e;
    }
    unsigned m = 1u << e;
    for (unsigned j = e; j--;) {
        const unsigned n = 1u << j;
        if (m + n <= limit && coder.code(bank.suffix[j], actual & n)) m += n;
    }
}

} // namespace spatial50
