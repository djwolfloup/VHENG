#pragma once
#include "Magnitude.hpp"
#include <windows.h>

namespace spatial70::magnitude_codec {
// Nonzero evidence is ordered per packet. Above 128 MiB, move complete
// packets to a private delete-on-close file, then retrieve in FIFO order.
class Journal {
    using Block=std::vector<Record>;
    std::vector<Block> packets;
    std::vector<size_t> counts;
    HANDLE file=INVALID_HANDLE_VALUE;
    size_t pending=0;
    void transfer(Block& b,bool writing){
        size_t left=b.size()*sizeof(Record);
        auto* p=reinterpret_cast<uint8_t*>(b.data());
        while(left){
            DWORD n=DWORD(std::min<size_t>(left,1<<24)),done=0;
            BOOL ok=writing?WriteFile(file,p,n,&done,nullptr):ReadFile(file,p,n,&done,nullptr);
            if(!ok||done!=n)throw std::runtime_error("magnitude temporary storage failure");
            p+=n;left-=n;
        }
    }
    void spill(){
        if(file==INVALID_HANDLE_VALUE){
            wchar_t dir[MAX_PATH+1],path[MAX_PATH+1];
            DWORD n=GetTempPathW(MAX_PATH,dir);
            if(!n||n>=MAX_PATH||!GetTempFileNameW(dir,L"VH1",0,path))
                throw std::runtime_error("Cannot allocate magnitude temporary storage");
            file=CreateFileW(path,GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,
                FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
            if(file==INVALID_HANDLE_VALUE){
                DeleteFileW(path);
                throw std::runtime_error("Cannot open magnitude temporary storage");
            }
        }
        for(;stored<next;++stored){
            transfer(packets[stored],true);
            Block{}.swap(packets[stored]);
        }
        pending=0;
    }
    size_t stored=0,next=0;
  public:
    std::vector<Histogram> hist;
    using Compact=std::array<uint32_t,256>;
    std::vector<Compact> compact;
    // At most one first-level token per sample. Plane 3 shares plane 2's range.
    static bool fits(const auto& planes,size_t frames){
        uint64_t samples[3]{};
        for(size_t c=0;c<planes.size();++c)
            samples[std::min<size_t>(2,c)]+=uint64_t(planes[c].w)*planes[c].h;
        for(auto n:samples)if(frames && n>UINT32_MAX/frames)return false;
        return true;
    }
    Journal(size_t count,const auto& planes,size_t frames,bool wide,unsigned contexts_count=keys):packets(count),counts(count){
        if(wide && fits(planes,frames))compact.resize(contexts_count);
        else hist.resize(contexts_count);
    }
    uint64_t frequency(unsigned i,unsigned m)const{
        return compact.empty()?hist[i][m]:compact[i][m];
    }
    Journal(const Journal&)=delete;
    ~Journal(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
    Collector bind(size_t slot,unsigned plane){
        return {hist.data(),&packets[slot],plane};
    }
    void commit(size_t end){
        for(;next<end;++next){
            auto& b=packets[next];
            counts[next]=b.size();pending+=sizeof(Record)*b.capacity();
        }
        if(pending>=128u*1024*1024)spill();
    }
    void swap_block(size_t slot,Block& from){packets[slot].swap(from);}
    std::vector<uint64_t> exceptional;
    unsigned maximum=0;

#if VHENG_SENSORS
    unsigned long long cycles[2]{},calls[2]{},records[2]{};
    void report()const{
        std::fprintf(stderr,"[129] %llu %llu %llu %llu %llu %llu\n",calls[0],records[0],cycles[0],calls[1],records[1],cycles[1]);
    }
#endif
    void count_range(const Block& b,size_t begin,auto* table){
            for(size_t j=begin;j<b.size();j++){
                auto [lo,hi,m]=b[j];++table[lo+256u*hi][m];
                if(m!=255)continue;
                unsigned x=255;
                if(j+1<b.size()&&b[j+1].hi==255){auto e=b[++j];x=e.lo+256u*e.m;}
                maximum=std::max(maximum,x);
                if(exceptional.size()<=x-254)exceptional.resize(x-253);
                ++exceptional[x-254];
            }
    }
    template<bool local> void accumulate(const Block& b,size_t begin){

#if VHENG_SENSORS
        ULONG64 t;QueryThreadCycleTime(GetCurrentThread(),&t);
#endif
        if(!compact.empty())count_range(b,begin,compact.data());
        else count_range(b,begin,hist.data());

#if VHENG_SENSORS
        ULONG64 end;QueryThreadCycleTime(GetCurrentThread(),&end);
        cycles[local]+=end-t;++calls[local];records[local]+=b.size()-begin;
#endif
    }
    void collect(size_t end,size_t skip=0){
        for(size_t i=next+skip;i<end;i++)accumulate<false>(packets[i],0);
        commit(end);
    }
    Block take(size_t slot){
        if(slot<stored){
            if(!slot&&!SetFilePointerEx(file,LARGE_INTEGER{},nullptr,FILE_BEGIN))
                throw std::runtime_error("Cannot rewind magnitude temporary storage");
            packets[slot].resize(counts[slot]);transfer(packets[slot],false);
        }
        return std::move(packets[slot]);
    }
};

// The ordered concentration grid is separate from the unordered row IDs.
struct Encoder {
    std::array<uint8_t,keys> ids{};
    std::vector<std::array<EncodingRow, rows>> grid;
    using Costs=std::array<double,rows>;
    std::unique_ptr<EncodingRow> extension;
    template<bool opening=false> Bytes select_wide(const Journal& j,bool gray=false){
        return j.compact.empty()?select<opening>(j.hist.data(),true,gray):select<opening>(j.compact.data(),true,gray);
    }
    template<bool opening=false> Bytes select(const auto* hist,bool wide=false,bool gray=false){
        const unsigned count=opening||gray?primary_keys:keys;
        const unsigned bands=opening||gray?1:2;
        if constexpr (!opening) grid.resize(bands);
        Bytes header;
        header.reserve(bands + (opening?0:descriptor_bytes(count)));
        struct Item { unsigned m; double count; };
        std::vector<Item> items;
        std::vector<size_t> offsets(count+1);
        for(unsigned i=0;i<count;++i){
            for(unsigned m=1;m<=255;++m)
                if(hist[i][m])items.push_back({m,double(hist[i][m])});
            offsets[i+1]=items.size();
        }
        std::vector<Costs> price(256);
        std::array<uint8_t,keys> trial{};
        for(unsigned c=0;c<bands;++c){
            const unsigned begin=c?keys/3:0,end=c?keys:keys/3;
            unsigned best=0;
            double minimum=std::numeric_limits<double>::max();
            auto fit=[&](unsigned i){
                    const auto prior=(wide?_binary_wider_bin_start:_binary_universal_bin_start)[i];
                    if(offsets[i]==offsets[i+1]){
                        trial[i]=prior;
                        return 0.0;
                    }
                    Costs score{};
                    static_assert(rows%16==0);
                    for(unsigned lo=0;lo<rows;lo+=16){
                        for(size_t a=offsets[i];a<offsets[i+1];++a){
                            auto [m,n]=items[a];
                            for(unsigned j=lo;j<lo+16;++j)score[j]+=n*price[m][j];
                        }
                    }
                    const auto winner=std::min_element(score.begin(),score.end())-score.begin();
                    trial[i]=score[winner]<score[prior]?uint8_t(winner):prior;
                    return score[trial[i]];
            };
            auto prices=[&](unsigned l){
                for(unsigned j=0;j<rows;++j)
                    for(unsigned m=1;m<=255;++m)
                        price[m][j]=precision-std::log2(word(weights(l,j,wide)+4*m));
            };
            std::array<bool,128> seen{};
            auto evaluate=[&](unsigned l){
                if(seen[l])return;
                seen[l]=true;
                prices(l);
                double bits=0;
                for(unsigned i=begin;i<end;++i)bits+=fit(i);
                if(bits<minimum||(bits==minimum&&l<best)){
                    minimum=bits;
                    best=l;
                    std::copy(trial.begin()+begin,trial.begin()+end,ids.begin()+begin);
                }
            };
            // Sample both ends and every sixteenth level, then halve the step around the winner.
            constexpr unsigned stride = 16;
            for (unsigned l = 0; l < 128; l += stride) evaluate(l);
            evaluate(127);
            for(unsigned gap=stride/2;gap;gap/=2){
                const auto center=best;
                evaluate(center>=gap?center-gap:0);
                evaluate(std::min(127u,center+gap));
            }
            header.push_back(uint8_t(best));
            if constexpr(opening) return header;
            prepare(grid[c],best,wide);
        }
        unsigned bits=0,n=0;
        for(unsigned i=0;i<count;++i){
            const unsigned id=ids[i];
            bits|=id<<n;n+=7;
            if(n>=8){header.push_back(uint8_t(bits));bits>>=8;n-=8;}
        }
        if(n)header.push_back(uint8_t(bits));
        return header;
    }
    void pack(Bytes& signs,std::span<const Record> records,bool secondary,bool wave=false)const{
        if(signs.size()>UINT32_MAX)throw std::runtime_error("magnitude sign packet too large");
        const uint32_t len=uint32_t(signs.size());
        signs.insert(signs.begin(),4,0);
        std::memcpy(signs.data(),&len,4);
        size_t offset=signs.size();
        uint64_t states[8];std::fill_n(states,8,lower);size_t state_bytes=wave?64:32;
        signs.resize(offset+state_bytes);
        const auto& bank=grid[secondary];
        for(size_t i=records.size();i--;){
            auto [lo,hi,m]=records[i];
            const uint32_t* ends=hi==255?extension->end:bank[ids[lo+256u*hi]].end;
            uint32_t start=ends[m-1],freq=ends[m]-start;
            auto& x=states[i&(wave?7:3)];
            if(x>=((lower>>precision)<<32)*freq){
                const auto pos=signs.size();
                uint32_t low=uint32_t(x);
                signs.resize(pos+4);
                std::memcpy(signs.data()+pos,&low,4);
                x>>=32;
            }
            x=((x/freq)<<precision)+x%freq+start;
        }
        std::memcpy(signs.data()+offset,states,state_bytes);
    }
};
}
