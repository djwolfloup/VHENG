#pragma once
#include <array>
#include <cstdint>
#include <limits>

namespace entropy {
inline constexpr auto split_multipliers=[]{
    std::array<std::uint64_t,1024> table{};
    for(unsigned total=2;total<table.size();++total)
        table[total]=std::numeric_limits<std::uint64_t>::max()/total+1;
    return table;
}();
// n <= 2^32 * 1022. Rounding the reciprocal upward adds less than
// n/2^64, which is smaller than 1/total, the smallest nonzero gap
// from n/total to the next integer. This also holds at exact multiples.
inline std::uint64_t split_quotient(std::uint64_t n,unsigned total){
    return std::uint64_t((__uint128_t(n)*split_multipliers[total])>>64);
}
}
