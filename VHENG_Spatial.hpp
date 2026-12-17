#pragma once
#include <filesystem>
#include <functional>
#include <cstdint>
#include <string>
namespace vheng50 {
struct RawInput { int width=0,height=0;std::string format,rate; };
struct Result {uint64_t frames=0,bytes=0,groups=0;};
using Progress=std::function<void(uint64_t)>;
Result compress(const std::filesystem::path&,const std::filesystem::path&,const RawInput&,const Progress&);
Result decompress(const std::filesystem::path&,const std::filesystem::path&,const Progress&);
}
