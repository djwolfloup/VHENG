#pragma once
#include <windows.h>
#include <algorithm>
#include <set>
#include <vector>

namespace vheng50 {
struct ProcessorCapacity {
    unsigned cores, threads;
};

inline ProcessorCapacity processor_capacity() {
    const HANDLE process = GetCurrentProcess();
    ULONG size = 0, selected_count = 0;
    GetSystemCpuSetInformation(nullptr, 0, &size, process, 0);
    std::vector<unsigned char> records(size);
    if (!size || !GetSystemCpuSetInformation(reinterpret_cast<PSYSTEM_CPU_SET_INFORMATION>(records.data()),
                                              size, &size, process, 0))
        return {1, 1};
    GetProcessDefaultCpuSets(process, nullptr, 0, &selected_count);
    std::vector<ULONG> selected(selected_count);
    if (selected_count && !GetProcessDefaultCpuSets(process, selected.data(), selected_count, &selected_count))
        return {1, 1};

    DWORD_PTR affinity = 0, system_mask = 0;
    GROUP_AFFINITY primary{};
    const bool restricted = GetProcessAffinityMask(process, &affinity, &system_mask) && affinity &&
                            affinity != system_mask && GetThreadGroupAffinity(GetCurrentThread(), &primary);
    // Core indices are local to a Windows processor group. Count each sibling set once.
    std::set<std::pair<WORD, BYTE>> cores;
    unsigned threads = 0;
    for (size_t offset = 0; offset < size;) {
        const auto* item = reinterpret_cast<const SYSTEM_CPU_SET_INFORMATION*>(records.data() + offset);
        if (!item->Size || item->Size > size - offset) return {1, 1};
        offset += item->Size;
        if (item->Type != CpuSetInformation) continue;
        const auto& cpu = item->CpuSet;
        if (cpu.Allocated && !cpu.AllocatedToTargetProcess) continue;
        if (restricted && (cpu.Group != primary.Group || !(affinity & (DWORD_PTR(1) << cpu.LogicalProcessorIndex))))
            continue;
        if (!selected.empty() && std::find(selected.begin(), selected.end(), cpu.Id) == selected.end()) continue;
        cores.emplace(cpu.Group, cpu.CoreIndex);
        ++threads;
    }
    if (!threads) return {1, 1};
    return {unsigned(cores.size()), threads};
}
} // namespace vheng50
