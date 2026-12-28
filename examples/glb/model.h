#pragma once
#include <micula/glb.h>
#include <fstream>
#include <stdexcept>

namespace preview {
using Microsoft::WRL::ComPtr;
inline void Check(bool ok,const char *what) { if (!ok) throw std::runtime_error(what); }
inline void HR(HRESULT hr) { if (FAILED(hr)) throw std::runtime_error("D3D or WIC error "+std::to_string(hr)); }

using Vertex = micula::glb::Vertex;

struct Model {
    ComPtr<ID3D11Buffer> buffer;
    ComPtr<ID3D11ShaderResourceView> maps[3];
    UINT count=0;
    float color[4]{}, metal=1, rough=1, normalScale=1;
    void Texture(ID3D11Device *dev,micula::glb::Image &source,int slot) {
        if (source.bytes.empty()) {
            const BYTE white[4]={255,255,255,255};
            const BYTE flat[4]={128,128,255,255};
            UploadTexture(dev,slot,1,1,slot==1?flat:white);
            return;
        }
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> rgba;
        HR(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)));
        HR(wic->CreateStream(&stream));
        HR(stream->InitializeFromMemory(source.bytes.data(),DWORD(source.bytes.size())));
        HR(wic->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder));
        HR(decoder->GetFrame(0,&frame));
        UINT w,h;
        HR(frame->GetSize(&w,&h));
        Check(w && h && w<=8192 && h<=8192,"Image exceeds 8192 pixels per side");
        HR(wic->CreateFormatConverter(&rgba));
        HR(rgba->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
        std::vector<BYTE> pixels(w*h*4);
        HR(rgba->CopyPixels(nullptr,4*w,UINT(pixels.size()),pixels.data()));
        UploadTexture(dev,slot,w,h,pixels.data());
    }
    void UploadTexture(ID3D11Device *dev,int slot,UINT w,UINT h,const BYTE *pixels) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=w; desc.Height=h; desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=slot==0 ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
        ComPtr<ID3D11Texture2D> image;
        ComPtr<ID3D11DeviceContext> immediate;
        dev->GetImmediateContext(&immediate);
        HR(dev->CreateTexture2D(&desc,nullptr,&image));
        immediate->UpdateSubresource(image.Get(),0,nullptr,pixels,w*4,0);
        HR(dev->CreateShaderResourceView(image.Get(),nullptr,&maps[slot]));
        immediate->GenerateMips(maps[slot].Get());
        std::printf("map %d: %ux%u\n",slot,w,h);
    }
    void Upload(ID3D11Device *dev,micula::glb::Mesh mesh) {
        Check(dev!=nullptr,"No D3D11 device");
        auto &mat=mesh.material;
        std::copy_n(mat.baseColor,4,color);
        metal=mat.metallic;
        rough=mat.roughness;
        normalScale=mat.normalMap.bytes.empty()?0:mat.normalScale;
        Texture(dev,mat.baseColorMap,0);
        Texture(dev,mat.normalMap,1);
        Texture(dev,mat.metallicRoughnessMap,2);
        count=UINT(mesh.vertices.size());
        const auto &lo=mesh.minimum, &hi=mesh.maximum;
        float extent=std::max({hi[0]-lo[0],hi[1]-lo[1],hi[2]-lo[2]});
        Check(extent>0 && std::isfinite(extent),"Empty bounds");
        // Reflect glTF +Z into the Micula camera's -Z front, including tangent handedness.
        for (auto &v:mesh.vertices) {
            for(int j=0;j<3;++j) v.position[j]=(v.position[j]-(lo[j]+hi[j])*.5f)*7.3f/extent;
            v.position[2]*=-1; v.normal[2]*=-1; v.tangent[2]*=-1; v.tangent[3]*=-1;
        }
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth=count*sizeof(Vertex);
        bd.Usage=D3D11_USAGE_IMMUTABLE;
        bd.BindFlags=D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA data{mesh.vertices.data(),0,0};
        HR(dev->CreateBuffer(&bd,&data,&buffer));
        std::printf("%u triangles, %s, metal %.2f rough %.2f normal %.2f\n",count/3,mesh.generatedTangents?"MikkTSpace":"input or no tangent",metal,rough,normalScale);
    }
};
}
