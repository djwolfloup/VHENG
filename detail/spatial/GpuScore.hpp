#pragma once
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <mutex>
#include <vector>
#include <memory>

#include "TileShader.inc"
namespace spatial50::gpu {
using Microsoft::WRL::ComPtr;
using Buf=ComPtr<ID3D11Buffer>;
using View=ComPtr<ID3D11ShaderResourceView>;
struct Unavailable {};
inline void check(HRESULT hr){
    if(FAILED(hr)) throw Unavailable{};
}
struct Device {
    ComPtr<ID3D11Device> d;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGIDevice2> dx;
    ComPtr<ID3D11ComputeShader> shader;
    std::mutex lock;
    Device(){
        D3D_FEATURE_LEVEL level;
        check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&d,&level,&ctx));
        check(d.As(&dx));
        check(d->CreateComputeShader(bytecode,sizeof(bytecode),nullptr,&shader));
    }
    Buf buffer(UINT bytes,UINT flags,const void* data=nullptr,UINT access=0){
        D3D11_BUFFER_DESC b{};
        b.ByteWidth=bytes;b.BindFlags=flags;b.CPUAccessFlags=access;
        b.Usage=access?D3D11_USAGE_STAGING:data?D3D11_USAGE_IMMUTABLE:D3D11_USAGE_DEFAULT;
        D3D11_SUBRESOURCE_DATA init{data,0,0};
        Buf out;
        check(d->CreateBuffer(&b,data?&init:nullptr,&out));
        return out;
    }
    View view(const Buf& b,UINT n,DXGI_FORMAT format){
        D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
        desc.Format=format;desc.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;desc.Buffer.NumElements=n;
        View out;
        check(d->CreateShaderResourceView(b.Get(),&desc,&out));
        return out;
    }
};
inline Device* device() {
    static auto instance = []() -> std::unique_ptr<Device> {
        try { return std::make_unique<Device>(); }
        catch (Unavailable&) { return {}; }
    }();
    return instance.get();
}
struct Pair {int spatial,temporal;};
static_assert(sizeof(Pair)==8);
// One owner per active encoding group. Only the immediate context is shared.
struct Lane {
    Device& dev;
    UINT w,h,bytes,cols,rows;
    Buf planes[2],upload,constants,result,readback;
    View inputs[2],prices;
    ComPtr<ID3D11UnorderedAccessView> output;
    HANDLE ready=nullptr;
    unsigned frame=0;
    std::vector<Pair> values;
    Lane(Device& owner, UINT width,UINT height,unsigned depth,const int* costs):
        dev(owner),w(width),h(height),bytes(w*h*(depth==8?1u:2u)),cols((w+15)/16),rows((h+15)/16),values(cols*rows){

        for(int i=0;i<2;i++){
            planes[i]=dev.buffer(bytes,D3D11_BIND_SHADER_RESOURCE);
            inputs[i]=dev.view(planes[i],w*h,depth==8?DXGI_FORMAT_R8_UINT:DXGI_FORMAT_R16_UINT);
        }
        upload=dev.buffer(bytes,0,nullptr,D3D11_CPU_ACCESS_WRITE);
        UINT geometry[]={w,h,cols,(1u<<depth)-1};
        constants=dev.buffer(16,D3D11_BIND_CONSTANT_BUFFER,geometry);
        prices=dev.view(dev.buffer(4u<<depth,D3D11_BIND_SHADER_RESOURCE,costs),1u<<depth,DXGI_FORMAT_R32_SINT);
        result=dev.buffer(cols*rows*8,D3D11_BIND_UNORDERED_ACCESS);
        readback=dev.buffer(cols*rows*8,0,nullptr,D3D11_CPU_ACCESS_READ);
        D3D11_UNORDERED_ACCESS_VIEW_DESC u{};
        u.Format=DXGI_FORMAT_R32G32_SINT;u.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;u.Buffer.NumElements=cols*rows;
        check(dev.d->CreateUnorderedAccessView(result.Get(),&u,&output));
        ready=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!ready) throw Unavailable{};
    }
    ~Lane(){CloseHandle(ready);}
    static std::unique_ptr<Lane> create(UINT w, UINT h, unsigned depth, const int* costs) {
        // The shader uses one dispatch group per 16x16 tile and typed buffer views.
        if (w > 65535u*16 || h > 65535u*16 || uint64_t(w)*h > (1u<<27)) return {};
        try {
            if (auto* owner = device()) return std::make_unique<Lane>(*owner,w,h,depth,costs);
        } catch (Unavailable&) {
            // A device can exist but lack the typed views or memory for this group.
        } catch (std::bad_alloc&) {}
        return {};
    }
    Lane(const Lane&)=delete;
    void post(const void* data){
        std::unique_lock guard(dev.lock);
        auto* c=dev.ctx.Get();
        const unsigned index=frame++&1;
        if(frame==1){
            c->UpdateSubresource(planes[0].Get(),0,nullptr,data,0,0);
            return;
        }
        D3D11_MAPPED_SUBRESOURCE map{};
        check(c->Map(upload.Get(),0,D3D11_MAP_WRITE,0,&map));
        std::memcpy(map.pData,data,bytes);
        c->Unmap(upload.Get(),0);
        c->CopyResource(planes[index].Get(),upload.Get());
        ID3D11ShaderResourceView* srv[]={inputs[index].Get(),inputs[1-index].Get(),prices.Get()};
        c->CSSetShader(dev.shader.Get(),nullptr,0);
        c->CSSetConstantBuffers(0,1,constants.GetAddressOf());
        c->CSSetShaderResources(0,3,srv);
        c->CSSetUnorderedAccessViews(0,1,output.GetAddressOf(),nullptr);
        c->Dispatch(cols,rows,1);
        c->CopyResource(readback.Get(),result.Get());
        // The shared context must not retain the last group's plane allocations.
        ID3D11ShaderResourceView* empty[3]{};
        ID3D11UnorderedAccessView* none = nullptr;
        c->CSSetShaderResources(0,3,empty);
        c->CSSetUnorderedAccessViews(0,1,&none,nullptr);
        check(dev.dx->EnqueueSetEvent(ready));
        c->Flush();
    }
    void collect(){
        if(WaitForSingleObject(ready,10000)!=WAIT_OBJECT_0)throw Unavailable{};
        std::unique_lock guard(dev.lock);
        auto* c=dev.ctx.Get();
        D3D11_MAPPED_SUBRESOURCE map{};
        check(c->Map(readback.Get(),0,D3D11_MAP_READ,0,&map));
        std::memcpy(values.data(),map.pData,values.size()*sizeof(Pair));
        c->Unmap(readback.Get(),0);
    }
};
}
