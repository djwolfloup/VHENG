#include "VHENG_Spatial.hpp"
#include "detail/spatial/QuarterMotion.hpp"
#include "detail/spatial/TilePrice.hpp"
#include "detail/spatial/Source.hpp"
#include "detail/spatial/ProcessorCapacity.hpp"
#include <deque>
#include <fstream>
#include <future>
#include <numeric>
#include <bit>
#include <optional>
#include <atomic>
#include <chrono>
#include <sstream>

namespace vheng50 {
namespace {
using namespace spatial50;
constexpr unsigned frames_per_group=48;
constexpr std::string_view byte_revision="QB016",ten_revision="QQ016",depth_revision="QD016";
constexpr unsigned spatial_mode=0,previous_mode=5,warped_mode=6;
constexpr unsigned chroma_flag(size_t plane){return 4u<<plane;}

class Publication {
    fs::path target,dir;
public:
    std::ofstream out;
    explicit Publication(const fs::path& dest):target(dest){
        require(!fs::exists(target),"Output already exists");
        const auto parent=fs::absolute(dest).parent_path();
        fs::create_directories(parent);
        for(unsigned i=0;;++i){
            dir=parent/(L".vheng-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(i));
            if(fs::create_directory(dir))break;
        }
        try{out.exceptions(std::ios::failbit|std::ios::badbit);out.open(dir/L"output",std::ios::binary);}
        catch(...){std::error_code ec;fs::remove(dir,ec);throw;}
    }
    ~Publication(){
        out.exceptions(std::ios::goodbit);out.close();std::error_code ec;
        fs::remove(dir/L"output",ec);fs::remove(dir,ec);
    }
    fs::path staging_path() const {return dir/L"output";}
    uint64_t finish(){
        out.close();const auto file=dir/L"output";const auto bytes=fs::file_size(file);
        require(MoveFileExW(file.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH),"Cannot publish output");return bytes;
    }
};
void number(std::ostream& o,uint64_t value,unsigned bytes=4){
    for(unsigned i=0;i<bytes;++i){o.put(char(value&255));value>>=8;}
}
bool advance_timestamp(int64_t& pts,int64_t duration){
    if((duration>0 && pts>INT64_MAX-duration) || (duration<0 && pts<INT64_MIN-duration))return false;
    pts+=duration;
    return true;
}
struct Reader {
    bool regular_metadata=false;
    bool has_padding=false;
    bool shifted_bytes=false;
    bool relative_luma=false;
    int64_t metadata_pts=0,metadata_duration=0;
    std::ifstream in;uint64_t left;
    explicit Reader(const fs::path& path):in(path,std::ios::binary),left(fs::file_size(path)){
        in.exceptions(std::ios::badbit|std::ios::failbit);
    }
    void read(void* dest,size_t n){require(n<=left,"Truncated file");in.read(static_cast<char*>(dest),n);left-=n;}
    uint64_t number(unsigned n=4){
        std::array<uint8_t,8> b{};read(b.data(),n);uint64_t v=0;
        for(unsigned i=0;i<n;++i)v|=uint64_t(b[i])<<(8*i);
        return v;
    }
    void skip(uint64_t size){
        require(size<=left,"Truncated packet");
        in.seekg(std::streamoff(size),std::ios::cur);
        left-=size;
    }
    void skip_frame_metadata(bool first){
        if(first){
            const auto mode=number(1);
            require(mode<=1,"Invalid group metadata mode");
            regular_metadata=mode==1;
        }
        if(!regular_metadata){skip(48);return;}
        if(first){
            metadata_pts=std::bit_cast<int64_t>(number(8));
            metadata_duration=std::bit_cast<int64_t>(number(8));
            skip(32);
        }else require(advance_timestamp(metadata_pts,metadata_duration),"Group timestamp overflow");
    }
    std::array<unsigned,12> widths{};
    Bytes value_blob(uint64_t limit,size_t role,bool last){
        uint64_t size=last?left:number(widths.at(role));
        require(size<=limit && size<=left,"Invalid compact packet length");
        Bytes out(size);read(out.data(),size);return out;
    }
    Bytes blob(uint64_t limit){
        auto n=number();require(n<=limit&&n<=left,"Invalid packet length");
        Bytes out(n);read(out.data(),n);return out;
    }
};
void blob(std::ostream& out,const Bytes& v){
    require(v.size()<=UINT32_MAX,"Packet too large");
    number(out,v.size());out.write(reinterpret_cast<const char*>(v.data()),v.size());
}
struct MapPlan {
    size_t bytes;
    unsigned tag;
};
MapPlan measure_map(const Bytes& map,int w,int h){
    const unsigned cols=(w+15)/16,rows=(h+15)/16;
    std::array<uint64_t,1+max_map_rice_k> bits;
    bits.fill(rows);
    for(unsigned y=0;y<rows;++y){
        const unsigned row=y*cols;
        for(unsigned x=0;x<cols;){
            unsigned end=x+1;
            while(end<cols && tile_bit(map,row+end)==tile_bit(map,row+x))++end;
            for(unsigned k=0;k<bits.size();++k)bits[k]+=run_length_bits(x,end,cols,k);
            x=end;
        }
    }
    MapPlan best{map.size()+1,0};
    for(unsigned k=0;k<bits.size();++k){
        const size_t bytes=1+(bits[k]+7)/8;
        if(bytes<best.bytes)best={bytes,1+k};
    }
    return best;
}
Bytes emit_map(const Bytes& map,int w,int h,MapPlan plan){
    Bytes result=plan.tag?encode_map(map,(w+15)/16,(h+15)/16,plan.tag-1).data:map;
    result.insert(result.begin(),uint8_t(plan.tag));
    require(result.size()==plan.bytes,"Tile map size mismatch");
    return result;
}
// Only runs touching the flipped tile or its immediate neighbours can change.
int flip_bits(const Bytes& map,unsigned id,unsigned cols,unsigned tag){
    if(!tag)return 0;
    const unsigned x=id%cols,row=id-x;
    unsigned start=x?x-1:x,end=std::min(cols,x+2);
    while(start && tile_bit(map,row+start-1)==tile_bit(map,row+start))--start;
    while(end<cols && tile_bit(map,row+end)==tile_bit(map,row+end-1))++end;
    auto cost=[&](bool flip){
        auto bit=[&](unsigned i){return tile_bit(map,row+i)^(flip && i==x);};
        int sum=0;
        for(unsigned i=start;i<end;){
            unsigned j=i+1;
            while(j<end && bit(j)==bit(i))++j;
            sum+=run_length_bits(i,j,cols,tag-1);
            i=j;
        }
        return sum;
    };
    return cost(true)-cost(false);
}
Bytes read_map(Reader& in,int w,int h){
    const size_t size=in.number();
    require(size && size<=map_size(w,h)+1 && size<=in.left,"Invalid tile map length");
    const unsigned tag=unsigned(in.number(1));
    Bytes coded(size-1);
    if(!coded.empty())in.read(coded.data(),coded.size());
    return restore_map(std::move(coded),(w+15)/16,(h+15)/16,tag);
}

template<class Policy,class T>
void read_warp(Reader& in,int w,int h,const std::vector<T>& previous,Bytes& tiles,std::vector<T>& warped){
    using Packet=quarter::Packet<Policy>;
    const quarter::Tiles shape(w,h);
    const auto field=in.blob(5+Packet::max_per_tile*shape.count());
    tiles=read_map(in,w,h);
    Packet::decode(shape,tiles,field,previous,warped);
}

// Only the searched alternative owns a warped plane. The stationary choice
// borrows the group's preceding plane until the current frame is complete.
template<unsigned depth> struct Motion {
    unsigned mode=spatial_mode;
    Bytes field;
    MapPlan wire_tiles{};
    Bytes tiles;
    Plane<depth> warped;
    const Plane<depth>& reference(const Plane<depth>& previous)const{
        return mode==previous_mode?previous:warped;
    }
};
template<unsigned depth> struct Session {
    using Samples=Plane<depth>;
    using Choice=Motion<depth>;
    std::vector<ValueModels<depth>> models;
    std::array<Samples,4> previous;
    Session(size_t planes,ModelUse use){
        models.reserve(planes);
        for(size_t c=0;c<planes;++c)models.emplace_back(c==0,use);
    }
    Choice choose(const Samples& native,int w,int h,MotionRows& pool)const{
        const auto& prior=previous[0];
        if(prior.empty())return {};
        const auto spatial=spatial_costs<depth>(native,w,h);
        struct Finalist {
            Choice m;
            std::vector<unsigned> close;
            int64_t gain=0;
            size_t field_cost=0;
            int64_t signaling()const{
                if(!m.mode)return 0;
                return int64_t(m.wire_tiles.bytes+4+(m.mode==warped_mode?field_cost+4:0));
            }
        };
        Finalist best;
        std::optional<Finalist> next;
        auto submit=[&](unsigned mode,Samples warped,size_t field_cost){
            Finalist f;
            auto& m=f.m;
            m.mode=mode;
            m.warped=std::move(warped);
            f.field_cost=field_cost;
            auto score=score_tiles<depth>(native,m.reference(prior),w,h,spatial);
            m.wire_tiles=measure_map(score.map,w,h);
            f.gain=score.gain-2048*f.signaling();
            if(next && f.gain<=next->gain)return;
            m.tiles=std::move(score.map);
            f.close=std::move(score.close);
            if(f.gain>best.gain){
                next=std::move(best);
                best=std::move(f);
            }else next=std::move(f);
        };
        // A strict improvement keeps the original tie order: spatial, same position, grid.
        submit(previous_mode,{},0);
        Grid grid(w,h);
        grid.search(prior,native,w,h,pool);
        submit(warped_mode,grid.warp(pool,prior,w,h),grid_estimate(w,h,grid.v));
        if(next && best.gain-next->gain<=int64_t(w)*h){
            const Bytes empty_map(map_size(w,h));
            const auto& a=best.m;
            const auto& b=next->m;
            const auto& am=a.mode?a.tiles:empty_map;
            const auto& bm=b.mode?b.tiles:empty_map;
            const int cols=(w+15)/16,rows=(h+15)/16;
            const auto& ar=a.reference(prior);
            const auto& br=b.reference(prior);
            int64_t delta=(next->signaling()-best.signaling())*32768;
            for(int id=0;id<rows*cols;++id){
                bool at=tile_bit(am,id),bt=tile_bit(bm,id);
                if(!at&&!bt)continue;
                const int x0=id%cols*16,y0=id/cols*16;
                auto prediction=[&](const Samples& ref,bool temporal,int x,int y){
                    const int i=y*w+x;
                    auto sample=[&](int p){return int(native[p])-(temporal?int(ref[p]):0);};
                    const int l=x?sample(i-1):0,t=y?sample(i-w):0;
                    const int corr=x&&y?median(l,t,sample(i-w-1)):x?l:t;
                    return std::clamp(corr+(temporal?int(ref[i]):0),0,(1<<depth)-1);
                };
                bool different=false;
                for(int y=y0;y<std::min(y0+16,h)&&!different;++y){
                    for(int x=x0;x<std::min(x0+16,w);++x){
                        if(prediction(ar,at,x,y)!=prediction(br,bt,x,y)){
                            different=true;break;
                        }
                    }
                }
                if(!different)continue;
                delta+=tile_cost(models[0],native,br,bm,w,h,id,bt)
                      -tile_cost(models[0],native,ar,am,w,h,id,at);
            }
            if(delta<0)best=std::move(*next);
        }
        auto& m=best.m;
        if(!best.close.empty()){
            const auto& ref=m.reference(prior);
            Bytes selected=m.tiles;
            for(const auto id:best.close){
                const bool temporal=tile_bit(m.tiles,id);
                const int gain=tile_cost(models[0],native,ref,m.tiles,w,h,id,false)
                              -tile_cost(models[0],native,ref,m.tiles,w,h,id,true);
                const auto delta=flip_bits(selected,id,(w+15)/16,m.wire_tiles.tag);
                if((temporal?-gain:gain)>4096LL*delta)selected[id/8]^=1u<<(id%8);
            }
            if(selected!=m.tiles){
                m.wire_tiles=measure_map(selected,w,h);
                m.tiles=std::move(selected);
            }
        }
        if(m.mode==warped_mode){
            m.field=quarter::Packet<quarter::Video>::encode({grid},pool,m.tiles,w,h,prior,native,m.warped);
        }
        return std::move(best.m);
    }
    Choice read_motion(Reader& in,unsigned mode,int w,int h)const{
        Choice m;
        if(mode==spatial_mode)return m;
        require(!previous[0].empty() && (mode==previous_mode || mode==warped_mode),
                "Unavailable luma reference");
        m.mode=mode;
        if(mode==previous_mode){
            m.tiles=read_map(in,w,h);
        }else{
            read_warp<quarter::Video>(in,w,h,previous[0],m.tiles,m.warped);
        }
        return m;
    }
};
bool has_regular_metadata(const std::vector<Frame>& frames){
    const auto& first=frames.front();
    auto pts=first.pts;
    for(size_t i=1;i<frames.size();++i){
        const auto& frame=frames[i];
        if(!advance_timestamp(pts,first.duration) || frame.pts!=pts ||
           frame.duration!=first.duration || frame.metadata!=first.metadata)return false;
    }
    return true;
}
void write_frame_metadata(std::ostream& out,const Frame& frame,bool first,bool regular){
    if(first)number(out,regular,1);
    if(regular && !first)return;
    number(out,std::bit_cast<uint64_t>(frame.pts),8);
    number(out,std::bit_cast<uint64_t>(frame.duration),8);
    for(auto value:frame.metadata)number(out,value);
}
// Frames retain their completed packets until ordered publication. Only sizes are
// visited to determine the group framing; payload bytes go directly to the sink.
struct EncodedFrame {
    std::string header;
    std::vector<Bytes> packets;
    void add_values(ValuePacket values){
        packets.push_back(std::move(values.zeros));
        packets.push_back(std::move(values.errors));
    }
};
struct EncodedGroup {
    std::vector<EncodedFrame> frames;
    std::optional<unsigned> storage_mode;
    EncodedGroup(size_t count,size_t roles):frames(count){
        for(auto& frame:frames)frame.packets.reserve(roles);
    }
    void publish(std::ostream& out) const {
        const size_t roles=frames.front().packets.size();
        require(roles && roles<=12,"Invalid packet role count");
        std::array<unsigned,12> widths{};
        const size_t selector_bytes=(roles+3)/4;
        uint64_t length=selector_bytes+storage_mode.has_value();
        for(const auto& frame:frames){
            require(frame.packets.size()==roles,"Incomplete group");
            length+=frame.header.size();
            for(size_t r=0;r<roles;++r){
                const auto n=frame.packets[r].size();
                require(n<=UINT32_MAX,"Packet too large");
                widths[r]=std::max(widths[r],std::max(1u,(std::bit_width(uint32_t(n))+7u)/8u));
                length+=n;
            }
        }
        unsigned selectors=0;
        for(size_t r=0;r<roles;++r){
            selectors|=(widths[r]-1)<<(2*r);
            length+=widths[r]*(frames.size()-(r+1==roles));
        }
        number(out,length,8);
        if(storage_mode.has_value())number(out,*storage_mode,1);
        number(out,selectors,unsigned(selector_bytes));
        for(const auto& frame:frames){
            out.write(frame.header.data(),frame.header.size());
            for(size_t r=0;r<roles;++r){
                const auto& packet=frame.packets[r];
                if(&frame!=&frames.back() || r+1!=roles)number(out,packet.size(),widths[r]);
                if(!packet.empty())out.write(reinterpret_cast<const char*>(packet.data()),packet.size());
            }
        }
    }
};
#include "detail/spatial/NativeGroup.inc"

// Extract native samples once. Padding belongs to the packet, never to motion or prediction.
template<unsigned depth>
Plane<depth> take_samples(Bytes& raw,Bytes& high){
    if constexpr(depth==8){
        return std::move(raw);
    }else{
        static_assert(depth==10);
        Plane<depth> plane(raw.size()/2);
        for(size_t i=0;i<plane.size();++i){
            const unsigned word=unsigned(raw[2*i])|(unsigned(raw[2*i+1])<<8);
            plane[i]=uint16_t(word&1023);
            if(word>>10){
                if(high.empty())high.resize(plane.size());
                high[i]=uint8_t(word>>10);
            }
        }
        Bytes{}.swap(raw);
        return plane;
    }
}
template<unsigned depth,bool motion=true>
EncodedGroup encode_group(std::vector<Frame> batch,const Layout& layout,MotionRows& pool,
                         std::atomic<uint64_t>& completed,const std::atomic<bool>& stop){
    const auto& shapes=layout.sample_max==1023?layout.word_planes:layout.planes;
    const auto [w,h]=shapes.front();
    Session<depth> session(shapes.size(),ModelUse::tile_pricing);
    ErrorHelper<depth> helper;
    EncodedGroup output(batch.size(),shapes.size()*(depth==10?3:2));
    if constexpr(depth==10)output.storage_mode=0;
    ActiveRole coordinator;
    const bool regular_metadata=has_regular_metadata(batch);
    for(size_t i=0;i<batch.size();++i){
        require(!stop.load(std::memory_order_relaxed),"Encoding stopped");
        Frame& frame=batch[i];
        auto& encoded=output.frames[i];
        std::ostringstream out(std::ios::binary|std::ios::out);
        out.exceptions(std::ios::failbit|std::ios::badbit);
        std::array<Bytes,4> high;
        std::array<Bytes,4> chroma_map;
        std::vector<std::future<ValuePacket>> chroma;
        for(size_t c=1;c<frame.data.size();++c){
            chroma.push_back(std::async(std::launch::async,[&,c]{
                ActiveRole active;
                auto [cw,ch]=shapes[c];
                auto plane=take_samples<depth>(frame.data[c],high[c]);
                auto& prev=session.previous[c];
                if constexpr(!motion)return encode_chroma(plane,cw,ch,session.models[c],prev,{});
                Bytes tiles;
                if(i){
                    auto sp=spatial_costs<depth>(plane,cw,ch);
                    auto score=score_tiles<depth,false>(plane,prev,cw,ch,sp);
                    auto plan=measure_map(score.map,cw,ch);
                    if(score.gain>2048*int64_t(plan.bytes+4)){
                        tiles=std::move(score.map);
                        chroma_map[c]=emit_map(tiles,cw,ch,plan);
                    }
                }
                auto values=encode_chroma(plane,cw,ch,session.models[c],prev,tiles);
                prev=std::move(plane);
                return values;
            }));
        }
        auto current=take_samples<depth>(frame.data[0],high[0]);
        Motion<depth> m;
        if constexpr(motion)m=session.choose(current,w,h,pool);
        number(out,m.mode+(i==0?128:0),1);
        write_frame_metadata(out,frame,i==0,regular_metadata);
        if(m.mode){
            if(m.mode==warped_mode)blob(out,m.field);
            blob(out,emit_map(m.tiles,w,h,m.wire_tiles));
        }
        auto add=[&](size_t c,ValuePacket packet){
            encoded.add_values(std::move(packet));
            if constexpr(depth==10){
                if(!high[c].empty())output.storage_mode=1;
                encoded.packets.push_back(std::move(high[c]));
            }
        };
        auto y=encode_luma(current,w,h,session.models[0],m.reference(session.previous[0]),m.tiles,helper);
        if constexpr(depth==10)if(i==0){
            ValueModels<10> alternative(true,ModelUse::tile_pricing);
            alternative.relative_steps=true;
            auto other=encode_luma(current,w,h,alternative,m.reference(session.previous[0]),m.tiles,helper);
            // Both calls have drained the same two-buffer helper. Keep only the winner.
            if(other.zeros.size()+other.errors.size()<y.zeros.size()+y.errors.size()){
                session.models[0]=std::move(alternative);
                y=std::move(other);
            }
        }
        add(0,std::move(y));
        for(size_t j=0;j<chroma.size();++j)add(j+1,chroma[j].get());
        if constexpr(motion){
            unsigned flags=0;
            for(size_t c=1;c<shapes.size();++c)if(!chroma_map[c].empty()){
                blob(out,chroma_map[c]);
                flags|=chroma_flag(c);
            }
            encoded.header=std::move(out).str();
            encoded.header[0]=char(unsigned(uint8_t(encoded.header[0]))|flags);
        }else encoded.header=std::move(out).str();
        if constexpr(motion)session.previous[0]=std::move(current);
        frame.data.clear();
        completed.fetch_add(1,std::memory_order_relaxed);
    }
    if constexpr(depth==10){
        if(!*output.storage_mode)for(auto& frame:output.frames){
            // Remove only empty handles once the whole group is known clean.
            for(size_t c=1;c<shapes.size();++c){
                frame.packets[2*c]=std::move(frame.packets[3*c]);
                frame.packets[2*c+1]=std::move(frame.packets[3*c+1]);
            }
            frame.packets.resize(2*shapes.size());
        }
    }
    if constexpr(depth==10)if(session.models[0].relative_steps)*output.storage_mode|=4u;
    return output;
}

// A clean group with only bits 2..9 populated can use the byte path exactly.
// A single off-lattice sample (including any storage bit) vetoes this for the group.
bool shifted_video(const std::vector<Frame>& group){
    for(const auto& f:group)for(const auto& plane:f.data)
        for(size_t i=0;i<plane.size();i+=2)
            if((plane[i]&3u) || (plane[i+1]&0xfcu))return false;
    return true;
}
EncodedGroup encode_ten(std::vector<Frame> group,const Layout& layout,MotionRows& pool,
                        std::atomic<uint64_t>& completed,const std::atomic<bool>& stop){
    if(!shifted_video(group))return encode_group<10>(std::move(group),layout,pool,completed,stop);
    for(auto& frame:group)for(auto& plane:frame.data){
        require(!stop.load(std::memory_order_relaxed),"Encoding stopped");
        for(size_t i=0;i<plane.size()/2;++i)plane[i]=uint8_t((plane[2*i]>>2)|(plane[2*i+1]<<6));
        plane.resize(plane.size()/2);
    }
    auto encoded=encode_group<8>(std::move(group),layout,pool,completed,stop);
    encoded.storage_mode=2;
    return encoded;
}
}
Result compress(const fs::path& input,const fs::path& output,const RawInput& raw,const Progress& progress){
    VideoSource source(input,raw);Frame frame;
    require(source.next(frame),"Input contains no video frames");
    const auto& layout=*source.layout;
    Publication publication(output);auto& out=publication.out;
    const auto encode=layout.sample_max==65535?encode_depth_group:layout.sample_max==1023?encode_ten:(layout.byte_motion?encode_group<8>:encode_group<8,false>);
    const auto revision=layout.sample_max==65535?depth_revision:layout.sample_max?ten_revision:byte_revision;
    out.write(revision.data(),revision.size());
    number(out,50,1);number(out,layout.width);number(out,layout.height);
    number(out,layout.name.size(),1);out.write(layout.name.data(),layout.name.size());
    number(out,source.timebase.num);number(out,source.timebase.den);
    auto count_pos=out.tellp();number(out,0,8);
    Result result;
    std::atomic<uint64_t> completed{0};
    std::atomic<bool> stop{false};
    MotionRows pool(layout.byte_motion || layout.sample_max!=0);
    std::deque<std::future<EncodedGroup>> pending;
    std::vector<Frame> group;
    uint64_t reported=0;
    if(progress)progress(0);
    auto report=[&]{
        const auto count=completed.load(std::memory_order_relaxed);
        while(reported<count){
            ++reported;
            if(progress)progress(reported);
        }
    };
    auto publish=[&]{
        auto& job=pending.front();
        while(job.wait_for(std::chrono::milliseconds(50))!=std::future_status::ready)report();
        auto output=job.get();
        pending.pop_front();
        output.publish(out);
        ++result.groups;
        report();
    };
    const unsigned group_limit=processor_capacity().cores;
    auto submit=[&]{
        pending.push_back(std::async(std::launch::async,encode,std::move(group),
                                     std::cref(layout),std::ref(pool),std::ref(completed),std::cref(stop)));
        group.clear();
        if(pending.size()==group_limit)publish();
    };
    try{
        do{
            group.push_back(std::move(frame));
            ++result.frames;
            if(group.size()==frames_per_group)submit();
            report();
        }while(source.next(frame));
        if(!group.empty())submit();
        while(!pending.empty())publish();
    }catch(...){
        stop.store(true,std::memory_order_relaxed);
        for(auto& job:pending)if(job.valid())job.wait();
        throw;
    }
    out.seekp(count_pos);number(out,result.frames,8);
    result.bytes=publication.finish();return result;
}
Result decompress(const fs::path& input,const fs::path& output,const Progress& progress){
    Reader in(input);std::array<char,5> magic{};in.read(magic.data(),5);
    const std::string_view revision(magic.data(),5);
    const bool depth_palette=revision==depth_revision,ten_bit=revision==ten_revision;
    require((depth_palette || ten_bit || revision==byte_revision) && in.number(1)==50,"Expected a VHENG Format 50 RC4 archive");
    auto w=in.number(),h=in.number(),n=in.number(1);require(n&&n<128,"Invalid pixel format name");
    std::string name(n,' ');in.read(name.data(),n);require(name.find(char(0))==name.npos,"Invalid pixel format");
    require(w<=65535&&h<=65535,"Invalid dimensions");Layout layout(int(w),int(h),name);
    require(layout.sample_max==(depth_palette?65535u:ten_bit?1023u:0u),"Group revision and pixel format disagree");
    const size_t value_roles=layout.planes.size()*2;
    auto num=in.number(),den=in.number();require(num&&den,"Invalid time base");
    auto count=in.number(8);require(count&&count<=in.left/value_roles,"Invalid frame count");
    require(count<=uint64_t(INT64_MAX)/layout.bytes(),"Decoded video exceeds file size limit");
    struct Boundary {uint64_t frame;std::streamoff offset;uint64_t bytes;};
    std::vector<Boundary> groups;
    for(uint64_t i=0;i<count;i+=frames_per_group){
        if(progress)progress(0);
        const auto length=in.number(8);
        require(length>(value_roles+3)/4+size_t(ten_bit) && length<=in.left,"Invalid group length");
        groups.push_back({i,std::streamoff(in.in.tellg()),length});
        in.skip(length);
    }
    require(in.left==0,"Trailing data after final frame");
    groups.push_back({count,in.in.tellg(),0});
    const auto capacity=processor_capacity();
    const size_t lanes=std::min<size_t>(groups.size()-1,capacity.cores);
    const size_t helpers=std::min<size_t>(layout.planes.size()-1,capacity.threads/lanes-1);
    Publication publication(output);
    std::atomic<size_t> next{0};
    std::atomic<uint64_t> completed{0};
    std::atomic<bool> stop{false};
    auto decode_video=[&]<unsigned depth,bool motion=true>(Reader& stream,std::ostream& dest,uint64_t frames){
        const auto& shapes=layout.sample_max==1023?layout.word_planes:layout.planes;

        const bool padding=depth==10 && stream.has_padding;
        Session<depth> session(shapes.size(),ModelUse::coding);
        if constexpr(depth==10)session.models[0].relative_steps=stream.relative_luma;
        const unsigned permitted=motion?(chroma_flag(shapes.size())-8):0;
        for(uint64_t frame=0;frame<frames;++frame){
            if(stop.load())return;
            const auto command=stream.number(1);
            const unsigned mode=command&7;
            require(bool(command&128)==(frame==0) && !(command&~(128u|7u|permitted)) &&
                    (frame!=0 || command==128) && (!mode || motion),
                    "Invalid compact frame command");
            stream.skip_frame_metadata(frame==0);
            auto m=session.read_motion(stream,mode,layout.width,layout.height);
            std::array<ValuePacket,4> packets;
            std::array<Bytes,4> chroma_map;
            if constexpr(motion)for(size_t c=1;c<shapes.size();++c){
                if(command & chroma_flag(c)){
                    auto [cw,ch]=shapes[c];
                    chroma_map[c]=read_map(stream,cw,ch);
                }
            }
            std::array<Plane<depth>,4> planes;
            std::array<Bytes,4> high;
            for(size_t c=0;c<shapes.size();++c){
                auto [pw,ph]=shapes[c];const uint64_t area=uint64_t(pw)*ph;
                const bool last=frame+1==frames && c+1==shapes.size();
                const size_t role=c*(padding?3:2);
                packets[c]={stream.value_blob(6+2*area,role,false),
                            stream.value_blob(16+(depth==10?64:32)*area,role+1,last && !padding)};
                if(padding){
                    high[c]=stream.value_blob(area,role+2,last);
                    require(high[c].empty() || high[c].size()==area,"Invalid sample padding length");
                }
            }
            auto decode_plane=[&](size_t c){
                auto [pw,ph]=shapes[c];
                const auto& ref=c?session.previous[c]:m.reference(session.previous[0]);
                planes[c]=decode_values(packets[c],pw,ph,!c,session.models[c],ref,c?chroma_map[c]:m.tiles);
            };
            std::array<std::future<void>,3> jobs;
            for(size_t j=0;j<helpers;++j){
                jobs[j]=std::async(std::launch::async,[&,j]{
                    for(size_t c=j+1;c<layout.planes.size();c+=helpers)decode_plane(c);
                });
            }
            decode_plane(0);
            if(!helpers)for(size_t c=1;c<layout.planes.size();++c)decode_plane(c);
            for(size_t j=0;j<helpers;++j)jobs[j].get();
            for(size_t c=0;c<shapes.size();++c){
                auto& plane=planes[c];
                if constexpr(depth==10){
                    // Apply storage bits only to the output copy. Retained samples stay in [0,1023].
                    static_assert(std::endian::native==std::endian::little);
                    if(!high[c].empty()){
                        Bytes raw(plane.size()*2);
                        for(size_t i=0;i<plane.size();++i){
                            require(high[c][i]<64,"Invalid sample padding");
                            raw[2*i]=uint8_t(plane[i]);
                            raw[2*i+1]=uint8_t((plane[i]>>8)|(high[c][i]<<2));
                        }
                        dest.write(reinterpret_cast<const char*>(raw.data()),raw.size());
                        continue;
                    }
                }
                if constexpr(depth==8){
                    if(stream.shifted_bytes){
                        NativePlane words(plane.size());
                        for(size_t i=0;i<plane.size();++i)words[i]=uint16_t(plane[i])<<2;
                        dest.write(reinterpret_cast<const char*>(words.data()),words.size()*2);
                        continue;
                    }
                }
                dest.write(reinterpret_cast<const char*>(plane.data()),plane.size()*sizeof(Pixel<depth>));
            }
            if constexpr(motion)session.previous=std::move(planes);
            ++completed;
        }
    };
    auto decode_bytes=[&](Reader& s,std::ostream& out,uint64_t n){decode_video.operator()<8>(s,out,n);};
    auto decode_storage=[&](Reader& s,std::ostream& out,uint64_t n){decode_video.operator()<8,false>(s,out,n);};
    auto decode_words=[&](Reader& s,std::ostream& out,uint64_t n){
        if(s.shifted_bytes)decode_video.operator()<8>(s,out,n);
        else decode_video.operator()<10>(s,out,n);
    };
    auto decode_depth=[&](Reader& stream,std::ostream& dest,uint64_t frames){
        if(stream.in.peek()==192)decode_depth_group<true>(stream,dest,layout,frames,completed,stop);
        else decode_depth_group<false>(stream,dest,layout,frames,completed,stop);
    };
    auto decode_lane=[&](auto decode_group){
        try{
            Reader stream(input);
            std::fstream dest(publication.staging_path(),std::ios::in|std::ios::out|std::ios::binary);
            dest.exceptions(std::ios::failbit|std::ios::badbit);
            while(!stop.load()){
                const auto g=next.fetch_add(1);
                if(g>=groups.size()-1)break;
                const auto begin=groups[g],end=groups[g+1];
                stream.in.seekg(begin.offset);
                stream.left=begin.bytes;
                if(ten_bit){
                    const auto flags=stream.number(1);
                    require(flags<=2 || flags==4 || flags==5,"Invalid 10-bit group flags");
                    const auto mode=flags&3u;
                    stream.relative_luma=bool(flags&4u);
                    stream.shifted_bytes=mode==2;
                    stream.has_padding=mode==1;
                }
                const size_t packets_per_frame=value_roles+(stream.has_padding?layout.planes.size():0);
                const size_t width_bytes=(packets_per_frame+3)/4;
                unsigned codes=unsigned(stream.number(unsigned(width_bytes)));
                for(size_t r=0;r<packets_per_frame;++r){
                    stream.widths[r]=1+(codes&3);
                    codes>>=2;
                }
                require(codes==0,"Invalid group widths");
                dest.seekp(std::streamoff(begin.frame*layout.bytes()));
                decode_group(stream,dest,end.frame-begin.frame);
                require(!stream.left,"Group boundary mismatch");
            }
            dest.close();
        }catch(...){stop.store(true);throw;}
    };
    std::vector<std::future<void>> jobs;
    uint64_t reported=0;
    auto report=[&]{
        if(!progress)return;
        const auto done=completed.load();
        if(done==reported){progress(0);return;}
        while(reported<done)progress(++reported);
    };
    try{
        auto start=[&](auto decode_group){
            for(size_t i=0;i<lanes;++i)jobs.push_back(std::async(std::launch::async,decode_lane,decode_group));
        };
        if(depth_palette)start(decode_depth);
        else if(ten_bit)start(decode_words);
        else if(layout.byte_motion)start(decode_bytes);
        else start(decode_storage);
        for(auto& job:jobs){
            while(job.wait_for(std::chrono::milliseconds(50))!=std::future_status::ready)report();
            job.get();
        }
        report();
    }catch(...){
        stop.store(true);
        for(auto& job:jobs)if(job.valid())job.wait();
        throw;
    }
    require(completed==count,"Incomplete decoded frame count");
    Result result;
    result.groups=groups.size()-1;result.frames=count;result.bytes=publication.finish();
    return result;
}
}
