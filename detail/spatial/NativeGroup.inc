using NativePlane = std::vector<uint16_t>;

int spatial_word(const NativePlane& plane,int w,int x,int y){
    const size_t i=size_t(y)*w+x;
    if(x && y)return median(plane[i-1],plane[i-w],plane[i-w-1]);
    return x?plane[i-1]:y?plane[i-w]:0;
}

// Select tiles against the preceding slice at the same position. Refine
// only admitted tiles after pricing the map and the zero-motion estimate.
MapPlan depth_tiles(const NativePlane& current,const NativePlane& previous,int w,int h,
                    size_t field_cost,Bytes& tiles){
    const auto tile_error_cost=[](int difference){
        const unsigned magnitude=unsigned(std::abs(difference));
        return magnitude ? 1+2*int(std::bit_width(magnitude)) : 0;
    };
    tiles.assign(map_size(w,h),0);
    int64_t estimated_bits=0;
    for(int top=0;top<h;top+=16)for(int left=0;left<w;left+=16){
        int spatial=0,temporal=0;
        for(int y=top;y<std::min(h,top+16);++y)for(int x=left;x<std::min(w,left+16);++x){
            const size_t i=size_t(y)*w+x;
            spatial+=tile_error_cost(current[i]-spatial_word(current,w,x,y));
            const int l=x?current[i-1]-previous[i-1]:0;
            const int t=y?current[i-w]-previous[i-w]:0;
            const int ul=x&&y?current[i-w-1]-previous[i-w-1]:0;
            const int correction=x&&y?median(l,t,ul):x?l:t;
            temporal+=tile_error_cost(current[i]-std::clamp(previous[i]+correction,0,65535));
        }
        if(temporal<spatial){
            const int tile=(top/16)*((w+15)/16)+left/16;
            tiles[tile/8]|=uint8_t(1u<<(tile%8));
            estimated_bits+=spatial-temporal;
        }
    }
    if(estimated_bits){
        auto plan=measure_map(tiles,w,h);
        if(estimated_bits>8*int64_t(field_cost+plan.bytes+8))return plan;
    }
    tiles.clear();
    return {};
}

constexpr size_t palette_limit=4096;
constexpr size_t direct_palette_levels=1024;
static_assert(direct_palette_levels<=palette_limit);
struct DepthPalette {
    NativePlane levels,rank;
    bool discover(const std::vector<Frame>& frames,const std::atomic<bool>& stop){
        rank.assign(65536,UINT16_MAX);
        for(const auto& frame:frames){
            require(!stop.load(std::memory_order_relaxed),"Encoding stopped");
            const auto& raw=frame.data.front();
            for(size_t i=0;i<raw.size();i+=2){
                const uint16_t word=uint16_t(raw[i]|(unsigned(raw[i+1])<<8));
                if(rank[word]!=UINT16_MAX)continue;
                if(levels.size()==palette_limit)return false;
                rank[word]=0;
                levels.push_back(word);
            }
        }
        std::sort(levels.begin(),levels.end());
        for(size_t i=0;i<levels.size();++i)rank[levels[i]]=uint16_t(i);
        return true;
    }
    // One spatially stratified sample of up to eight 16x16 tiles per frame.
    // Compare signed-error length estimates. Give the native path its better spatial or
    // zero-displacement temporal estimate per tile without charging it motion overhead.
    bool worth_signaling(const std::vector<Frame>& frames,int w,int h,size_t packet_bytes,
                         const std::atomic<bool>& stop)const{
        const int cols=(w+15)/16,tiles=cols*((h+15)/16);
        const int strata=std::min(8,tiles);
        int64_t estimated_saving=0;
        auto word=[](const Bytes& raw,size_t i){return int(raw[2*i])|(int(raw[2*i+1])<<8);};
        auto predict=[](int x,int y,int l,int t,int d){return x&&y?median(l,t,d):x?l:t;};
        auto cost=[](int error){return 2*int(std::bit_width(unsigned(std::abs(error))));};
        for(size_t f=0;f<frames.size();++f){
            require(!stop.load(std::memory_order_relaxed),"Encoding stopped");
            const auto& raw=frames[f].data.front();
            const auto& prev=frames[f?f-1:0].data.front();
            for(int k=0;k<strata;++k){
                const int begin=k*tiles/strata,end=(k+1)*tiles/strata;
                const uint32_t phase=uint32_t(f+1)*2654435761u+uint32_t(k)*2246822519u;
                const int id=begin+int((uint64_t(phase)*unsigned(end-begin))>>32);
                const int left=(id%cols)*16,top=(id/cols)*16;
                int spatial=0,temporal=0,indexed=0;
                for(int y=top;y<std::min(top+16,h);++y)for(int x=left;x<std::min(left+16,w);++x){
                    const size_t i=size_t(y)*w+x;
                    const int v=word(raw,i),l=x?word(raw,i-1):0,t=y?word(raw,i-w):0;
                    const int d=x&&y?word(raw,i-w-1):0;
                    spatial+=cost(v-predict(x,y,l,t,d));
                    indexed+=cost(rank[v]-predict(x,y,x?rank[l]:0,y?rank[t]:0,x&&y?rank[d]:0));
                    if(f){
                        const int correction=predict(x,y,x?l-word(prev,i-1):0,y?t-word(prev,i-w):0,
                                                     x&&y?d-word(prev,i-w-1):0);
                        temporal+=cost(v-std::clamp(word(prev,i)+correction,0,65535));
                    }
                }
                const int native=f?std::min(spatial,temporal):spatial;
                estimated_saving+=int64_t(native-indexed)*(end-begin);
            }
        }
        return estimated_saving>int64_t(4+packet_bytes)*8;
    }
    Bytes packet()const{
        Bytes bytes;
        unsigned previous=0;
        for(auto word:levels){
            unsigned delta=word-previous;
            while(delta>=128){bytes.push_back(uint8_t((delta&127)|128));delta>>=7;}
            bytes.push_back(uint8_t(delta));
            previous=word;
        }
        return bytes;
    }
};
NativePlane read_depth_levels(Reader& stream){
    auto bytes=stream.blob(3*palette_limit);
    require(!bytes.empty(),"Missing depth palette");
    NativePlane levels;
    unsigned previous=0;
    for(size_t pos=0;pos<bytes.size();){
        unsigned delta=0;
        for(unsigned shift=0;;shift+=7){
            require(shift<=14 && pos<bytes.size(),"Invalid depth palette delta");
            unsigned part=bytes[pos++];
            delta|=(part&127)<<shift;
            if(part<128){
                require(!shift || part,"Noncanonical depth palette delta");
                break;
            }
        }
        require(levels.size()<palette_limit && (levels.empty() || delta) && delta<=65535-previous,
                "Invalid depth palette level");
        previous+=delta;
        levels.push_back(uint16_t(previous));
    }
    return levels;
}

template<bool indexed=false>
EncodedGroup encode_depth_impl(std::vector<Frame> batch,const Layout& layout,
                              std::atomic<uint64_t>& completed,const std::atomic<bool>& stop,const DepthPalette* palette,const Bytes& declaration,MotionRows& pool){
    ActiveRole coordinator;
    const auto [w,h]=layout.word_planes.front();
    const size_t area=size_t(w)*h;
    Bytes tiles;
    const size_t field_cost=!indexed && batch.size()>1 ? grid_estimate(w,h) : 0;
    EncodedGroup output(batch.size(),2);
    NativePlane previous,warped;
    constexpr unsigned maximum=65535;
    const bool regular_metadata=has_regular_metadata(batch);
    const int ceiling=indexed?int(palette->levels.size()-1):int(maximum);
    ValueModels<16> model(true,ModelUse::coding);
    for(size_t frame_index=0;frame_index<batch.size();++frame_index){
        require(!stop.load(),"Encoding stopped");
        auto& frame=batch[frame_index];
        auto& encoded=output.frames[frame_index];
        std::ostringstream out(std::ios::binary|std::ios::out);
        out.exceptions(std::ios::failbit|std::ios::badbit);
        const auto& raw=frame.data.front();
        NativePlane plane(area);
        for(size_t i=0;i<area;++i){
            const uint16_t word=uint16_t(raw[2*i]|(unsigned(raw[2*i+1])<<8));
            plane[i]=indexed?palette->rank[word]:word;
        }
        MapPlan plan{};
        if constexpr(!indexed)if(frame_index)plan=depth_tiles(plane,previous,w,h,field_cost,tiles);
        if(!indexed || frame_index==0)
            number(out,frame_index==0?(indexed?192:128):(!tiles.empty()?2u:0u),1);
        write_frame_metadata(out,frame,frame_index==0,regular_metadata);
        if constexpr(indexed)if(!frame_index)blob(out,declaration);
        if constexpr(!indexed){
            if(!tiles.empty()){
                blob(out,quarter::Packet<quarter::Scan>::encode({},pool,tiles,w,h,previous,plane,warped));
                blob(out,emit_map(tiles,w,h,plan));
            }
        }
        encoded.header=std::move(out).str();
        ValuePacket packet;
        entropy::Encoder zero([&](unsigned v){packet.zeros.push_back(v);});
        entropy::Encoder error([&](unsigned v){packet.errors.push_back(v);});
        RasterHistory history(w);
        for(int y=0;y<h;++y){
            raster_row<true,maximum,indexed>(plane,w,true,model,warped,tiles,
                [&](Probability& p,bool v){zero.put(v,p);return v;},
                [&](Probability& p,bool v){error.put(v,p);return v;},y,history,ceiling);
        }
        zero.finish();error.finish();
        encoded.add_values(std::move(packet));
        if constexpr(!indexed)previous=std::move(plane);
        frame.data.clear();
        ++completed;
    }
    return output;
}
EncodedGroup encode_depth_group(std::vector<Frame> batch,const Layout& layout,MotionRows& pool,
                              std::atomic<uint64_t>& completed,const std::atomic<bool>& stop){
    DepthPalette palette;
    if(palette.discover(batch,stop)){
        const auto declaration=palette.packet();
        if(palette.levels.size()<=direct_palette_levels ||
           palette.worth_signaling(batch,layout.width,layout.height,declaration.size(),stop))
            return encode_depth_impl<true>(std::move(batch),layout,completed,stop,&palette,declaration,pool);
    }
    return encode_depth_impl<>(std::move(batch),layout,completed,stop,nullptr,{},pool);
}
template<bool indexed=false>
void decode_depth_group(Reader& stream,std::ostream& dest,const Layout& layout,uint64_t frames,
                       std::atomic<uint64_t>& completed,const std::atomic<bool>& stop){
    const auto [w,h]=layout.word_planes.front();
    const size_t area=size_t(w)*h;
    NativePlane previous,warped,levels;
    constexpr unsigned maximum=65535;
    ValueModels<16> model(true,ModelUse::coding);
    for(uint64_t frame=0;frame<frames;++frame){
        if(stop.load())return;
        const auto command=indexed && frame!=0?0:stream.number(1);
        require(frame ? (command==0 || command==2) : command==(indexed?192:128),
                "Invalid native frame command");
        stream.skip_frame_metadata(frame==0);
        if constexpr(indexed)if(!frame)levels=read_depth_levels(stream);
        const int ceiling=indexed?int(levels.size()-1):int(maximum);
        Bytes tiles;
        if constexpr(!indexed){
            if(command==2)read_warp<quarter::Scan>(stream,w,h,previous,tiles,warped);
        }
        NativePlane plane(area);
        auto zeros=stream.value_blob(6+2*area,0,false);
        auto errors=stream.value_blob(16+64*area,1,frame+1==frames);
        size_t zi=0,ei=0;
        entropy::Decoder zero(zeros.size(),[&]{return zeros.at(zi++);});
        entropy::Decoder error(errors.size(),[&]{return errors.at(ei++);});
        RasterHistory history(w);
        for(int y=0;y<h;++y){
            raster_row<false,maximum,indexed>(plane,w,true,model,warped,tiles,
                [&](Probability& p,bool){return zero.get(p);},
                [&](Probability& p,bool){return error.get(p);},y,history,ceiling);
        }
        zero.finish();error.finish();
        static_assert(std::endian::native==std::endian::little);
        if constexpr(indexed)for(auto& sample:plane)sample=levels[sample];
        dest.write(reinterpret_cast<const char*>(plane.data()),area*sizeof(uint16_t));
        if constexpr(!indexed)previous=std::move(plane);
        ++completed;
    }
}
