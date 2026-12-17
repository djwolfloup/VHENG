#pragma once
#include <atomic>
namespace spatial50 {
inline std::atomic<int> charged_roles{};
struct ActiveRole {
    ActiveRole(){++charged_roles;}
    ~ActiveRole(){--charged_roles;}
    ActiveRole(const ActiveRole&)=delete;
};
}
