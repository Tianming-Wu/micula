#include <micula/glb.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <memory>
#include <stdexcept>

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#include <mikktspace.h>

namespace micula::glb {
namespace {

void Require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}

using Context = SMikkTSpaceContext;
Vertex &Corner(const Context *ctx, int face, int corner) {
    return static_cast<Mesh *>(ctx->m_pUserData)->vertices[3 * face + corner];
}

void GenerateTangents(Mesh &mesh) {
    SMikkTSpaceInterface api{};
    api.m_getNumFaces = [](const Context *c) {
        return int(static_cast<Mesh *>(c->m_pUserData)->vertices.size() / 3);
    };
    api.m_getNumVerticesOfFace = [](const Context *, int) { return 3; };
    api.m_getPosition = [](const Context *c, float *v, int f, int i) {
        std::copy_n(Corner(c,f,i).position, 3, v);
    };
    api.m_getNormal = [](const Context *c, float *v, int f, int i) {
        std::copy_n(Corner(c,f,i).normal, 3, v);
    };
    api.m_getTexCoord = [](const Context *c, float *v, int f, int i) {
        std::copy_n(Corner(c,f,i).uv, 2, v);
    };
    api.m_setTSpaceBasic = [](const Context *c, const float *v, float sign, int f, int i) {
        auto &t = Corner(c,f,i).tangent;
        std::copy_n(v, 3, t);
        t[3] = sign;
    };
    Context ctx{&api, &mesh};
    Require(genTangSpaceDefault(&ctx) != 0, "MikkTSpace failed");
    mesh.generatedTangents = true;
}

Image ReadImage(const cgltf_texture_view &view, bool hasUV) {
    if (!view.texture) return {};
    auto *image = view.texture->image;
    Require(hasUV && !view.texcoord && !view.has_transform && image && image->buffer_view &&
            !image->uri && image->mime_type, "Expected an embedded image on TEXCOORD_0");
    auto *source = image->buffer_view;
    Require(source->size && source->size <= 128u * 1024 * 1024, "Invalid image length");
    auto *data = cgltf_buffer_view_data(source);
    Require(data != nullptr, "Missing image data");
    Image result;
    result.mimeType = image->mime_type;
    result.bytes.assign(data, data + source->size);
    return result;
}

void ReadMaterial(Mesh &mesh, const cgltf_material *src) {
    if (!src) return;
    Require(src->alpha_mode == cgltf_alpha_mode_opaque, "Expected opaque material");
    auto &mat = mesh.material;
    mat.doubleSided = src->double_sided != 0;
    auto &mr = src->pbr_metallic_roughness;
    std::copy_n(mr.base_color_factor, 4, mat.baseColor);
    mat.metallic = mr.metallic_factor;
    mat.roughness = mr.roughness_factor;
    if (src->normal_texture.texture) mat.normalScale = src->normal_texture.scale;
    mat.baseColorMap = ReadImage(mr.base_color_texture, mesh.hasUV);
    mat.normalMap = ReadImage(src->normal_texture, mesh.hasUV);
    mat.metallicRoughnessMap = ReadImage(mr.metallic_roughness_texture, mesh.hasUV);
}

void FlatNormal(Vertex *v) {
    const auto *a = v[0].position, *b = v[1].position, *c = v[2].position;
    float n[3];
    for (int i=0; i<3; ++i) {
        int j=(i+1)%3, k=(i+2)%3;
        n[i]=(b[j]-a[j])*(c[k]-a[k])-(b[k]-a[k])*(c[j]-a[j]);
    }
    float len = std::hypot(n[0], n[1], n[2]);
    Require(len>0 && std::isfinite(len), "Cannot generate a normal for a degenerate triangle");
    for (int i=0; i<3; ++i)
        for (int j=0; j<3; ++j) v[i].normal[j] = n[j]/len;
}

Mesh ReadPrimitive(const cgltf_primitive &p) {
    Require(p.type == cgltf_primitive_type_triangles && !p.targets_count && !p.has_draco_mesh_compression,
            "Expected static, uncompressed triangles");
    auto *pos = cgltf_find_accessor(&p, cgltf_attribute_type_position, 0);
    auto *norm = cgltf_find_accessor(&p, cgltf_attribute_type_normal, 0);
    auto *uv = cgltf_find_accessor(&p, cgltf_attribute_type_texcoord, 0);
    auto *tan = cgltf_find_accessor(&p, cgltf_attribute_type_tangent, 0);
    Require(pos && pos->type == cgltf_type_vec3 && (!norm || norm->type == cgltf_type_vec3) &&
            (!uv || uv->type == cgltf_type_vec2) && (!tan || tan->type == cgltf_type_vec4),
            "Invalid GLB vertex attributes");
    auto count = p.indices ? p.indices->count : pos->count;
    Require(count && count%3 == 0 && count <= 6000000, "Expected 1 to 2000000 triangles");
    Mesh mesh;
    mesh.hasUV = uv != nullptr;
    ReadMaterial(mesh, p.material);
    mesh.vertices.resize(count);
    for (std::size_t i=0; i<count; ++i) {
        auto index = p.indices ? cgltf_accessor_read_index(p.indices, i) : i;
        auto &v = mesh.vertices[i];
        auto read = [&](const cgltf_accessor *a, float *dst, int n) {
            Require(index<a->count && cgltf_accessor_read_float(a,index,dst,n), "Cannot read vertex");
            for (int j=0; j<n; ++j) Require(std::isfinite(dst[j]), "Invalid vertex component");
        };
        read(pos, v.position, 3);
        if (norm) read(norm, v.normal, 3);
        if (uv) read(uv, v.uv, 2);
        if (tan) read(tan, v.tangent, 4);
        for (int j=0; j<3; ++j) {
            mesh.minimum[j] = i ? std::min(mesh.minimum[j],v.position[j]) : v.position[j];
            mesh.maximum[j] = i ? std::max(mesh.maximum[j],v.position[j]) : v.position[j];
        }
    }
    if (!norm)
        for (std::size_t i=0; i<count; i+=3) FlatNormal(mesh.vertices.data()+i);
    if (uv && !tan) GenerateTangents(mesh);
    return mesh;
}
} // namespace

Mesh Load(const void *data, std::size_t length) {
    Require(data && length>20 && length<=MaxFileBytes, "Invalid GLB size");
    std::uint32_t header[3];
    std::memcpy(header, data, sizeof(header));
    Require(header[0]==0x46546c67 && header[1]==2 && header[2]==length, "Expected one complete GLB 2.0");
    cgltf_options opt{};
    opt.type = cgltf_file_type_glb;
    cgltf_data *raw = nullptr;
    Require(cgltf_parse(&opt,data,length,&raw)==cgltf_result_success, "Invalid GLB");
    std::unique_ptr<cgltf_data,decltype(&cgltf_free)> file(raw,cgltf_free);
    Require(raw->buffers_count==1 && !raw->buffers[0].uri && raw->bin &&
            raw->bin_size>=raw->buffers[0].size, "Only self-contained GLB is supported");
    Require(raw->nodes_count==1 && raw->nodes[0].mesh && raw->nodes[0].mesh->primitives_count==1 &&
            !raw->nodes[0].skin && !raw->animations_count && !raw->extensions_required_count,
            "Expected a single static mesh");
    auto &node = raw->nodes[0];
    Require(!node.has_matrix && !node.has_rotation && !node.has_scale && !node.has_translation,
            "Apply the node transform before export");
    for (std::size_t i=0; i<raw->buffer_views_count; ++i) {
        auto &v = raw->buffer_views[i];
        Require(v.buffer==raw->buffers && v.offset<=v.buffer->size && v.size<=v.buffer->size-v.offset &&
                !v.has_meshopt_compression, "Invalid or compressed buffer view");
    }
    for (std::size_t i=0; i<raw->accessors_count; ++i) {
        auto &a = raw->accessors[i];
        auto size = cgltf_calc_size(a.type,a.component_type);
        Require(!a.is_sparse && a.buffer_view && a.count && size && a.stride>=size &&
                a.offset<=a.buffer_view->size && size<=a.buffer_view->size-a.offset &&
                a.count-1<=(a.buffer_view->size-a.offset-size)/a.stride, "Invalid or sparse accessor");
    }
    Require(cgltf_load_buffers(&opt,raw,nullptr)==cgltf_result_success &&
            cgltf_validate(raw)==cgltf_result_success, "Invalid GLB buffers");
    return ReadPrimitive(node.mesh->primitives[0]);
}

Mesh Load(const std::filesystem::path &path) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    auto size = in.tellg();
    Require(size>20 && size<=MaxFileBytes, "Cannot open GLB or size exceeds 256 MiB");
    std::vector<char> bytes(static_cast<std::size_t>(size));
    in.seekg(0);
    Require(bool(in.read(bytes.data(),bytes.size())), "Short GLB read");
    return Load(bytes.data(),bytes.size());
}
} // namespace micula::glb
