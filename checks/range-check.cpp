#include "../VHENG_Entropy.hpp"
#include <iostream>
#include <fstream>
#include <vector>
#include <string>
using namespace entropy;
int main(int argc, char** argv) {
    if (argc != 2) return 1;
    std::ifstream f(argv[1], std::ios::binary);
    auto num = [&]() {
        char b[4];
        if (!f.read(b, 4)) throw std::runtime_error("incomplete record");
        return uint32_t(uint8_t(b[0])) | (uint32_t(uint8_t(b[1])) << 8) | (uint32_t(uint8_t(b[2])) << 16) |
               (uint32_t(uint8_t(b[3])) << 24);
    };
    const unsigned tests = num();
    uint64_t symbols = 0;
    for (unsigned i = 0; i < tests; i++) {
        const unsigned n = num(), size = num();
        std::vector<uint8_t> reference(size), encoded;
        if (!f.read(reinterpret_cast<char*>(reference.data()), size))
            throw std::runtime_error("incomplete reference");
        Encoder e(encoded);
        Decoder d(reference);
        for (unsigned j = 0; j < n; j++) {
            auto word = num();
            auto bit = bool(word & 1);
            Probability a{uint16_t((word >> 1) & 1023), uint16_t(word >> 11)}, b = a;
            e.code(a, bit);
            if (d.code(b, false) != bit) throw std::runtime_error("reference decode mismatch");
            if (a.zero != b.zero || a.one() != b.one()) throw std::runtime_error("state mismatch");
        }
        e.finish();
        d.finish();
        if (encoded != reference) throw std::runtime_error("packet does not match big integer oracle");
        symbols += n;
    }
    if (f.peek() != EOF) return 4;
    std::cout << tests << " streams, " << symbols << " symbols matched\n";
}
