# Static GLB reader

Enable `MICULA_BUILD_GLB` to build a C++17 static library without the [viewer](../../examples/glb/README.md).
Both options default to off. Enabling the viewer also builds the reader. The first
configuration with the reader downloads hash-checked cgltf and MikkTSpace sources
into the build directory. The core Micula target stays header-only.

```powershell
cmake -S . -B build/reader -DMICULA_BUILD_GLB=ON -DMICULA_BUILD_EXAMPLES=OFF
cmake --build build/reader --config Release --target micula-glb-reader
cmake --install build/reader --config Release --prefix "$PWD/build/reader/install"
```

Link with `target_link_libraries(my_app PRIVATE micula::glb)` after adding the
Micula source directory or finding the installed package with `find_package(micula CONFIG REQUIRED)`.

```cpp
#include <micula/glb.h>

auto mesh = micula::glb::Load("model.glb");
auto triangleCount = mesh.vertices.size() / 3;
const auto &encoded = mesh.material.baseColorMap.bytes;
```

For a resource or memory buffer, call `micula::glb::Load(data, byteCount)` with one
complete GLB. The result owns its data. No COM, window or GPU initialization is needed.
Invalid or unsupported input can throw `std::runtime_error`.

The reader preserves glTF coordinates, scale and winding. Bounds cover the referenced
vertices. Indexed and unindexed triangles are expanded to three vertices per face.
Missing normals are generated per face. With UVs and no tangents, MikkTSpace generates
per-corner tangents. Without UVs or supplied tangents the tangent field stays zero.

The supported subset is GLB 2.0 with one static node without transforms, one triangle
primitive and an optional opaque metallic-roughness material. Base color, normal and
metallic-roughness maps are optional encoded images on TEXCOORD_0. Absent maps have
empty byte arrays. Image decoding, sampler settings, coordinate conversion and upload
belong to the application. Other channels such as emissive and occlusion are ignored.

Use self-contained assets with a single binary buffer. External resources, sparse
accessors, compressed geometry, animation, skinning and morph targets are unsupported.
Limits are 256 MiB per file, 128 MiB per encoded map and two million triangles.
