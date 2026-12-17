#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <set>
#include <vector>

namespace vheng50 {
struct ProcessorCapacity {
    unsigned cores,threads;
};

inline ProcessorCapacity processor_capacity(){
    HANDLE process=GetCurrentProcess();
    ULONG size=0,selected_count=0;
    GetSystemCpuSetInformation(nullptr,0,&size,process,0);
    std::vector<unsigned char> records(size);
    if(!size || !GetSystemCpuSetInformation(reinterpret_cast<PSYSTEM_CPU_SET_INFORMATION>(records.data()),
                                             size,&size,process,0))return {1,1};
    GetProcessDefaultCpuSets(process,nullptr,0,&selected_count);
    std::vector<ULONG> selected(selected_count);
    if(selected_count && !GetProcessDefaultCpuSets(process,selected.data(),selected_count,&selected_count))return {1,1};

    DWORD_PTR affinity=0,system_mask=0;
    GROUP_AFFINITY primary{};
    const bool have_mask=GetProcessAffinityMask(process,&affinity,&system_mask) && affinity &&
                         GetThreadGroupAffinity(GetCurrentThread(),&primary);
    const bool restricted=have_mask && affinity!=system_mask;
    std::set<std::pair<WORD,BYTE>> cores;
    unsigned threads=0;
    for(size_t offset=0;offset<size;){
        const auto* item=reinterpret_cast<const SYSTEM_CPU_SET_INFORMATION*>(records.data()+offset);
        if(item->Size==0 || item->Size>size-offset)return {1,1};
        offset+=item->Size;
        if(item->Type!=CpuSetInformation)continue;
        const auto& cpu=item->CpuSet;
        if(cpu.Allocated && !cpu.AllocatedToTargetProcess)continue;
        if(restricted && (cpu.Group!=primary.Group || !(affinity&(DWORD_PTR(1)<<cpu.LogicalProcessorIndex))))continue;
        if(!selected.empty() && std::find(selected.begin(),selected.end(),cpu.Id)==selected.end())continue;
        cores.emplace(cpu.Group,cpu.CoreIndex);
        ++threads;
    }
    return {std::max(1u,unsigned(cores.size())),std::max(1u,threads)};
}
}
