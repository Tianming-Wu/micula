#pragma once
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#include <mikktspace.h>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace preview {
using Microsoft::WRL::ComPtr;
inline void Check(bool ok,const char *what) { if (!ok) throw std::runtime_error(what); }
inline void HR(HRESULT hr) { if (FAILED(hr)) throw std::runtime_error("D3D or WIC error "+std::to_string(hr)); }

struct Vertex { float p[3], n[3], uv[2], t[4]; };
struct Corners {
    std::vector<Vertex> vertices;
    static Corners &Self(const SMikkTSpaceContext *ctx) { return *static_cast<Corners*>(ctx->m_pUserData); }
    static Vertex &At(const SMikkTSpaceContext *c,int f,int i) { return Self(c).vertices[f*3+i]; }
    void Generate() {
        SMikkTSpaceInterface api{};
        api.m_getNumFaces=[](auto *c){return int(Self(c).vertices.size()/3);};
        api.m_getNumVerticesOfFace=[](const SMikkTSpaceContext*,int){return 3;};
        api.m_getPosition=[](auto *c,float *v,int f,int i){std::copy_n(At(c,f,i).p,3,v);};
        api.m_getNormal=[](auto *c,float *v,int f,int i){std::copy_n(At(c,f,i).n,3,v);};
        api.m_getTexCoord=[](auto *c,float *v,int f,int i){std::copy_n(At(c,f,i).uv,2,v);};
        api.m_setTSpaceBasic=[](auto *c,const float *v,float sign,int f,int i) {
            auto &t=At(c,f,i).t;
            std::copy_n(v,3,t);
            t[3]=sign;
        };
        SMikkTSpaceContext ctx{&api,this};
        Check(genTangSpaceDefault(&ctx)!=0,"MikkTSpace failed");
    }
};

struct Model {
    ComPtr<ID3D11Buffer> buffer;
    ComPtr<ID3D11ShaderResourceView> maps[3];
    UINT count=0;
    float color[4]{}, metal=1, rough=1, normalScale=1;
    void Texture(ID3D11Device *dev,const cgltf_texture_view &view,int slot) {
        Check(view.texture && view.texture->image && !view.texcoord && !view.has_transform,"Expected an embedded texture on TEXCOORD_0");
        auto *source=view.texture->image->buffer_view;
        Check(source && source->size && source->size<=128*1024*1024,"Invalid image");
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> rgba;
        HR(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)));
        HR(wic->CreateStream(&stream));
        HR(stream->InitializeFromMemory(const_cast<BYTE*>(cgltf_buffer_view_data(source)),DWORD(source->size)));
        HR(wic->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder));
        HR(decoder->GetFrame(0,&frame));
        UINT w,h;
        HR(frame->GetSize(&w,&h));
        Check(w && h && w<=8192 && h<=8192,"Image exceeds 8192 pixels per side");
        HR(wic->CreateFormatConverter(&rgba));
        HR(rgba->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
        std::vector<BYTE> pixels(w*h*4);
        HR(rgba->CopyPixels(nullptr,4*w,UINT(pixels.size()),pixels.data()));
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=w; desc.Height=h; desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=slot==0 ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
        ComPtr<ID3D11Texture2D> image;
        ComPtr<ID3D11DeviceContext> immediate;
        dev->GetImmediateContext(&immediate);
        HR(dev->CreateTexture2D(&desc,nullptr,&image));
        immediate->UpdateSubresource(image.Get(),0,nullptr,pixels.data(),w*4,0);
        HR(dev->CreateShaderResourceView(image.Get(),nullptr,&maps[slot]));
        immediate->GenerateMips(maps[slot].Get());
        std::printf("map %d: %ux%u\n",slot,w,h);
    }
    static constexpr size_t maxBytes=256u*1024*1024;
    void Load(ID3D11Device *dev,const std::filesystem::path &path) {
        Check(dev!=nullptr,"No D3D11 device");
        std::ifstream in(path,std::ios::binary|std::ios::ate);
        auto size=in.tellg();
        Check(size>20 && size<=maxBytes,"Cannot open GLB or size exceeds 256 MiB");
        std::vector<char> bytes(static_cast<size_t>(size));
        in.seekg(0);
        Check(bool(in.read(bytes.data(),bytes.size())),"Short read");
        Load(dev,bytes.data(),bytes.size());
    }
    void Load(ID3D11Device *dev,const void *bytes,size_t length) {
        Check(dev && bytes && length>20 && length<=maxBytes,"Invalid embedded model or D3D device");
        cgltf_options opt{};
        opt.type=cgltf_file_type_glb;
        cgltf_data *raw=nullptr;
        Check(cgltf_parse(&opt,bytes,length,&raw)==cgltf_result_success,"Invalid GLB");
        std::unique_ptr<cgltf_data,decltype(&cgltf_free)> file(raw,cgltf_free);
        Check(raw->buffers_count==1 && !raw->buffers[0].uri && raw->bin && raw->bin_size>=raw->buffers[0].size,
              "Only self-contained GLB is supported");
        Check(cgltf_load_buffers(&opt,raw,nullptr)==cgltf_result_success &&
              cgltf_validate(raw)==cgltf_result_success,"Invalid GLB buffers");
        Check(raw->nodes_count==1 && raw->nodes[0].mesh && raw->nodes[0].mesh->primitives_count==1 &&
              !raw->nodes[0].skin && !raw->animations_count && !raw->extensions_required_count,
              "Expected a single static mesh");
        auto &node=raw->nodes[0];
        Check(!node.has_matrix && !node.has_rotation && !node.has_scale && !node.has_translation,
              "Apply the node transform before export");
        auto &p=node.mesh->primitives[0];
        Check(p.type==cgltf_primitive_type_triangles && p.indices && p.indices->count && p.indices->count%3==0 &&
              p.indices->count<=6000000 && !p.targets_count && p.material && p.material->alpha_mode==cgltf_alpha_mode_opaque,
              "Expected indexed opaque triangles (up to 2M)");
        auto &mat=*p.material;
        auto &mr=mat.pbr_metallic_roughness;
        std::copy_n(mr.base_color_factor,4,color);
        metal=mr.metallic_factor; rough=mr.roughness_factor; normalScale=mat.normal_texture.scale;
        Texture(dev,mr.base_color_texture,0);
        Texture(dev,mat.normal_texture,1);
        Texture(dev,mr.metallic_roughness_texture,2);
        auto *positions=cgltf_find_accessor(&p,cgltf_attribute_type_position,0);
        auto *normals=cgltf_find_accessor(&p,cgltf_attribute_type_normal,0);
        auto *uv=cgltf_find_accessor(&p,cgltf_attribute_type_texcoord,0);
        auto *tan=cgltf_find_accessor(&p,cgltf_attribute_type_tangent,0);
        Check(positions && normals && uv && positions->type==cgltf_type_vec3 && normals->type==cgltf_type_vec3 &&
              uv->type==cgltf_type_vec2 && (!tan || tan->type==cgltf_type_vec4),"Expected position, normal and UV");
        count=UINT(p.indices->count);
        Corners mesh;
        mesh.vertices.resize(count);
        float lo[3]{FLT_MAX,FLT_MAX,FLT_MAX},hi[3]{-FLT_MAX,-FLT_MAX,-FLT_MAX};
        for (UINT i=0;i<count;++i) {
            auto index=cgltf_accessor_read_index(p.indices,i);
            auto &v=mesh.vertices[i];
            auto read=[&](const cgltf_accessor *a,float *dst,int n) {
                Check(index<a->count && cgltf_accessor_read_float(a,index,dst,n),"Cannot read vertex");
                for(int j=0;j<n;++j) Check(std::isfinite(dst[j]),"Invalid vertex");
            };
            read(positions,v.p,3); read(normals,v.n,3); read(uv,v.uv,2);
            if (tan) read(tan,v.t,4);
            for (int j=0;j<3;++j) { lo[j]=std::min(lo[j],v.p[j]); hi[j]=std::max(hi[j],v.p[j]); }
        }
        float extent=std::max({hi[0]-lo[0],hi[1]-lo[1],hi[2]-lo[2]});
        Check(extent>0 && std::isfinite(extent),"Empty bounds");
        if (!tan) mesh.Generate();
        // Reflect glTF +Z into the Micula camera's -Z front, including tangent handedness.
        for (auto &v:mesh.vertices) {
            for(int j=0;j<3;++j) v.p[j]=(v.p[j]-(lo[j]+hi[j])*.5f)*7.3f/extent;
            v.p[2]*=-1; v.n[2]*=-1; v.t[2]*=-1; v.t[3]*=-1;
        }
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth=count*sizeof(Vertex);
        bd.Usage=D3D11_USAGE_IMMUTABLE;
        bd.BindFlags=D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA data{mesh.vertices.data(),0,0};
        HR(dev->CreateBuffer(&bd,&data,&buffer));
        std::printf("%u triangles, %s, metal %.2f rough %.2f normal %.2f\n",count/3,tan?"TANGENT":"MikkTSpace",metal,rough,normalScale);
    }
};
}
