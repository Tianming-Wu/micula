#include <micula/glb.h>
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;

void Check(bool value) {
    if (!value) throw std::runtime_error("GLB reader regression");
}

void Append(Bytes &out, std::uint32_t value) {
    for (int shift=0; shift<32; shift+=8) out.push_back(std::uint8_t(value>>shift));
}

// One triangle away from the origin. The four image bytes are opaque to the reader.
Bytes Triangle(bool indexed, bool textured, bool invalidIndex=false) {
    const float data[]{2,3,4, 4,3,4, 2,5,4, 0,0, 1,0, 0,1};
    std::string json=R"({
        "asset":{"version":"2.0"},
        "buffers":[{"byteLength":68}],
        "bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":24},
                       {"buffer":0,"byteOffset":60,"byteLength":3},{"buffer":0,"byteOffset":64,"byteLength":4}],
        "accessors":[{"bufferView":0,"componentType":5126,"type":"VEC3","count":3,"min":[2,3,4],"max":[4,5,4]},
                     {"bufferView":1,"componentType":5126,"type":"VEC2","count":3},
                     {"bufferView":2,"componentType":5121,"type":"SCALAR","count":3}],
        "textures":[{"source":0}],"images":[{"bufferView":3,"mimeType":"image/png"}],
        "materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0},"metallicFactor":0.25}}],
        "nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0,
        "meshes":[{"primitives":[{"attributes":{"POSITION":0)";
    if (textured) json+=R"(,"TEXCOORD_0":1)";
    json+="}";
    if (indexed) json+=R"(,"indices":2)";
    if (textured) json+=R"(,"material":0)";
    json+="}]}]}";
    while (json.size()%4) json+=' ';
    Bytes out;
    Append(out,0x46546c67); Append(out,2); Append(out,std::uint32_t(28+json.size()+68));
    Append(out,std::uint32_t(json.size())); Append(out,0x4e4f534a);
    out.insert(out.end(),json.begin(),json.end());
    Append(out,68); Append(out,0x004e4942);
    auto *p=reinterpret_cast<const std::uint8_t *>(data);
    out.insert(out.end(),p,p+sizeof(data));
    out.insert(out.end(),{0,1,std::uint8_t(invalidIndex?3:2),0,137,80,78,71});
    return out;
}

void Reject(const Bytes &input) {
    try { micula::glb::Load(input.data(),input.size()); }
    catch (const std::runtime_error &) { return; }
    throw std::runtime_error("Accepted invalid GLB");
}
}

int main(int argc, char **argv) try {
    using micula::glb::Load;
    auto input=Triangle(true,true);
    auto model=Load(input.data(),input.size());
    std::fill(input.begin(),input.end(),0);
    Check(model.vertices.size()==3 && model.hasUV && model.generatedTangents);
    Check(model.minimum[0]==2 && model.maximum[1]==5 && model.vertices[2].position[2]==4);
    Check(model.vertices[0].normal[2]==1 && model.vertices[0].tangent[0]>.999f);
    Check(model.material.baseColorMap.bytes==Bytes({137,80,78,71}));
    Check(model.material.baseColorMap.mimeType=="image/png" && model.material.metallic==.25f);
    Check(model.material.normalMap.bytes.empty() && model.material.normalScale==1);
    input=Triangle(false,false);
    auto plain=Load(input.data(),input.size());
    Check(!plain.hasUV && !plain.generatedTangents && plain.vertices.size()==3);
    Check(plain.vertices[1].normal[2]==1 && plain.material.baseColor[0]==1);
    Reject({});
    Reject(Triangle(true,true,true));
    input.pop_back();
    Reject(input);
    if (argc==2) {
        auto file=Load(std::filesystem::path(argv[1]));
        Check(!file.vertices.empty());
        std::printf("%zu triangles\n",file.vertices.size()/3);
    }
    return 0;
} catch (const std::exception &e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
