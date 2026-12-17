#pragma once
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libavutil/parseutils.h>
}
#include <filesystem>
#include <thread>
#include <memory>
#include <cstring>

namespace vheng50 {
using spatial50::Bytes;
namespace fs=std::filesystem;
inline void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
inline void avcheck(int rc,const char* operation){
    if(rc>=0)return;
    char buf[AV_ERROR_MAX_STRING_SIZE];
    av_strerror(rc,buf,sizeof buf);
    throw std::runtime_error(std::string(operation)+": "+buf);
}
struct Shape {int width,height;};
struct Layout {
    int width,height;std::string name;
    std::vector<Shape> planes; // Stored byte widths and row counts for native I/O.
    std::vector<Shape> word_planes; // Sample dimensions for the native little-endian layouts.
    unsigned sample_max=0;
    bool byte_motion=false;
    Layout(int w,int h,std::string format):width(w),height(h),name(std::move(format)){
        require(w>0&&h>0&&w<=65535&&h<=65535,"Invalid image dimensions");
        const auto fmt=av_get_pix_fmt(name.c_str());
        auto* desc=av_pix_fmt_desc_get(fmt);
        require(desc && !(desc->flags&(AV_PIX_FMT_FLAG_HWACCEL|AV_PIX_FMT_FLAG_PAL|AV_PIX_FMT_FLAG_BITSTREAM)),
                "Expected an addressable native pixel format");
        const auto n=av_pix_fmt_count_planes(fmt);
        require(n>=1&&n<=4,"Unsupported native plane count");
        int strides[4]{};
        avcheck(av_image_fill_linesizes(strides,fmt,w),"Cannot calculate native row sizes");
        ptrdiff_t lines[4]{strides[0],strides[1],strides[2],strides[3]};
        size_t sizes[4]{};
        avcheck(av_image_fill_plane_sizes(sizes,fmt,h,lines),"Cannot calculate native plane sizes");
        for(int c=0;c<n;++c){
            require(strides[c]>0 && sizes[c] && sizes[c]%(unsigned)strides[c]==0 && sizes[c]<=512ull*1024*1024,
                    "Native plane exceeds supported bounds");
            planes.push_back({strides[c],int(sizes[c]/strides[c])});
        }
        byte_motion=desc->comp[0].depth==8 && planes.front().width==width && !(desc->flags&AV_PIX_FMT_FLAG_RGB);
        if(fmt==AV_PIX_FMT_GRAY16LE || fmt==AV_PIX_FMT_YUV420P10LE){
            sample_max=(1u<<desc->comp[0].depth)-1;
            for(auto plane:planes)word_planes.push_back({plane.width/2,plane.height});
        }
    }
    uint64_t bytes()const{uint64_t n=0;for(auto d:planes)n+=uint64_t(d.width)*d.height;return n;}
};
struct Frame {
    std::vector<Bytes> data;
    int64_t pts,duration;
    std::array<uint32_t,8> metadata;
};
class VideoSource {
    AVFormatContext* format=nullptr;
    AVCodecContext* codec=nullptr;
    AVFrame* frame=nullptr;
    AVPacket* packet=nullptr;
    int stream=-1;
    bool draining=false;
    void release()noexcept{av_packet_free(&packet);av_frame_free(&frame);avcodec_free_context(&codec);avformat_close_input(&format);}
public:
    std::unique_ptr<Layout> layout;
    AVRational timebase{};
    VideoSource(const fs::path& path,const RawInput& raw){
        AVDictionary* opts=nullptr;
        try{
            const AVInputFormat* demux=nullptr;
            const auto ext=path.extension().wstring();
            if(_wcsicmp(ext.c_str(),L".yuv")==0){
                require(raw.width&&raw.height&&!raw.format.empty()&&!raw.rate.empty(),
                    "Raw YUV requires width, height, pixel format and frame rate");
                Layout checked(raw.width,raw.height,raw.format);
                require(fs::file_size(path)>0&&fs::file_size(path)%checked.bytes()==0,"Raw file ends with an incomplete frame");
                AVRational rate{};avcheck(av_parse_video_rate(&rate,raw.rate.c_str()),"Invalid raw frame rate");
                require(rate.num>0&&rate.den>0,"Frame rate must be positive");
                demux=av_find_input_format("rawvideo");require(demux,"Missing rawvideo demuxer");
                avcheck(av_dict_set(&opts,"video_size",(std::to_string(raw.width)+"x"+std::to_string(raw.height)).c_str(),0),"Raw size");
                avcheck(av_dict_set(&opts,"pixel_format",raw.format.c_str(),0),"Raw format");
                avcheck(av_dict_set(&opts,"framerate",raw.rate.c_str(),0),"Raw frame rate");
            }else require(!raw.width,"Raw parameters require a .yuv input");
            const auto u8=path.u8string();
            avcheck(avformat_open_input(&format,reinterpret_cast<const char*>(u8.c_str()),demux,&opts),"Open input");
            av_dict_free(&opts);
            avcheck(avformat_find_stream_info(format,nullptr),"Read stream information");
            const AVCodec* decoder=nullptr;
            stream=av_find_best_stream(format,AVMEDIA_TYPE_VIDEO,-1,-1,&decoder,0);
            avcheck(stream,"Find video stream");
            codec=avcodec_alloc_context3(decoder);frame=av_frame_alloc();packet=av_packet_alloc();
            require(codec&&frame&&packet,"Cannot allocate FFmpeg decoder");
            avcheck(avcodec_parameters_to_context(codec,format->streams[stream]->codecpar),"Read codec parameters");
            codec->thread_count=std::clamp(std::thread::hardware_concurrency()/4,1u,16u);
            avcheck(avcodec_open2(codec,decoder,nullptr),"Open decoder");
            timebase=format->streams[stream]->time_base;
            require(timebase.num>0&&timebase.den>0,"Invalid source time base");
        }catch(...){av_dict_free(&opts);release();throw;}
    }
    VideoSource(const VideoSource&)=delete;
    ~VideoSource(){release();}
    bool next(Frame& out){
        for(;;){
            const auto rc=avcodec_receive_frame(codec,frame);
            if(rc==0)break;
            if(rc==AVERROR_EOF)return false;
            if(rc!=AVERROR(EAGAIN))avcheck(rc,"Decode frame");
            require(!draining,"Unexpected decoder stall");
            int read;
            do{av_packet_unref(packet);read=av_read_frame(format,packet);}while(read>=0&&packet->stream_index!=stream);
            if(read==AVERROR_EOF){avcheck(avcodec_send_packet(codec,nullptr),"Flush decoder");draining=true;}
            else{avcheck(read,"Read source packet");avcheck(avcodec_send_packet(codec,packet),"Submit source packet");}
        }
        require(!(frame->flags&AV_FRAME_FLAG_CORRUPT)&&!frame->decode_error_flags,"Corrupt source frame");
        auto* name=av_get_pix_fmt_name(AVPixelFormat(frame->format));require(name,"Unknown pixel format");
        if(!layout)layout=std::make_unique<Layout>(frame->width,frame->height,name);
        require(frame->width==layout->width&&frame->height==layout->height&&name==layout->name,"Source changes dimensions or pixel format");
        out.pts=frame->best_effort_timestamp;out.duration=frame->duration;
        out.metadata={unsigned(frame->color_range),unsigned(frame->color_primaries),unsigned(frame->color_trc),
            unsigned(frame->colorspace),unsigned(frame->chroma_location),unsigned(frame->sample_aspect_ratio.num),
            unsigned(frame->sample_aspect_ratio.den),unsigned(frame->flags & (AV_FRAME_FLAG_INTERLACED|AV_FRAME_FLAG_TOP_FIELD_FIRST))};
        out.data.resize(layout->planes.size());
        for(size_t c=0;c<out.data.size();++c){
            auto [w,h]=layout->planes[c];
            require(frame->data[c]&&std::abs(int64_t(frame->linesize[c]))>=w,"Invalid source stride");
            out.data[c].resize(size_t(w)*h);
            for(int y=0;y<h;++y)std::memcpy(out.data[c].data()+size_t(y)*w,frame->data[c]+ptrdiff_t(y)*frame->linesize[c],w);
        }
        av_frame_unref(frame);return true;
    }
};
}
