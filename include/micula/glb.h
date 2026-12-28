#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

// Optional micula::glb target. No graphics device, COM apartment or window required.
namespace micula::glb {

inline constexpr std::size_t MaxFileBytes = 256u * 1024 * 1024;

struct Vertex {
    float position[3]{};
    float normal[3]{};
    float uv[2]{};
    float tangent[4]{}; // xyz and sign for bitangent = sign * cross(normal, tangent)
};

struct Image {
    std::string mimeType;
    std::vector<std::uint8_t> bytes; // Encoded image, empty for an absent map.
};

struct Material {
    float baseColor[4]{1,1,1,1};
    float metallic = 1, roughness = 1, normalScale = 1;
    bool doubleSided = false;
    Image baseColorMap, normalMap, metallicRoughnessMap;
};

struct Mesh {
    // Independent triangle corners preserve tangent discontinuities and glTF winding.
    std::vector<Vertex> vertices;
    Material material;
    float minimum[3]{}, maximum[3]{};
    bool hasUV = false;
    bool generatedTangents = false;
};

// One static, untransformed triangle primitive. All returned data is owned.
// Throws std::runtime_error for unreadable, malformed or unsupported input.
Mesh Load(const void *data, std::size_t length);
Mesh Load(const std::filesystem::path &path);

} // namespace micula::glb
