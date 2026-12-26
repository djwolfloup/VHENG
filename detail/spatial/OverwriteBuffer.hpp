#pragma once
#include <cstdint>
#include <memory>
#include <new>
#include <type_traits>
#include <vector>

namespace spatial50 {
// Only for planes and payloads with a complete producer before the first read.
// Start each scalar lifetime without clearing the value. Explicit construction
// (copies, push_back, resize(n, value)) retains normal vector semantics.
template <class T> struct OverwriteAllocator : std::allocator<T> {
    static_assert(std::is_same_v<T, uint8_t> || std::is_same_v<T, uint16_t>);
    OverwriteAllocator() = default;
    template <class U> OverwriteAllocator(const OverwriteAllocator<U>&) noexcept {}
    void construct(T* p) noexcept { ::new (static_cast<void*>(p)) T; }
};
template <class T> using OverwriteBuffer = std::vector<T, OverwriteAllocator<T>>;
using InputBytes = OverwriteBuffer<uint8_t>;
} // namespace spatial50
