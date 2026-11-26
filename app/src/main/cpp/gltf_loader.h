#pragma once

#include "character_skin.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#if defined(__ANDROID__)
struct AAssetManager;
#endif

namespace misfits {

enum class GlbLoadErrorCode : uint8_t {
    None,
    Io,
    InvalidHeader,
    UnsupportedVersion,
    InvalidChunk,
    InvalidJson,
    MissingBuffer,
    InvalidAccessor,
    UnsupportedPrimitive,
    ResourceLimit
};

struct GlbLoadError {
    GlbLoadErrorCode code = GlbLoadErrorCode::None;
    std::string message;
};

struct GlbMaterial {
    std::string name;
    Color4 baseColorFactor{1.0f, 1.0f, 1.0f, 1.0f};
    float metallicFactor = 1.0f;
    float roughnessFactor = 1.0f;
    Vec3 emissiveFactor{0.0f, 0.0f, 0.0f};
    int32_t baseColorTexture = -1;
    int32_t normalTexture = -1;
    int32_t metallicRoughnessTexture = -1;
    int32_t occlusionTexture = -1;
    int32_t emissiveTexture = -1;
};

struct GlbMesh {
    std::string name;
    MeshData geometry;
    int32_t materialIndex = -1;
};

struct GlbAsset {
    std::vector<GlbMesh> meshes;
    std::vector<GlbMaterial> materials;
    uint32_t totalTriangleCount = 0;
    uint32_t embeddedImageCount = 0;
    uint32_t skinCount = 0;
    uint32_t animationCount = 0;
};

class GlbLoader {
public:
    static constexpr size_t kMaximumFileBytes = 64u * 1024u * 1024u;
    static constexpr size_t kMaximumVertices = 1'000'000u;

    static bool loadFromMemory(
        const uint8_t* bytes,
        size_t byteCount,
        GlbAsset& outAsset,
        GlbLoadError& outError
    );

    static bool loadFromFile(
        const std::string& path,
        GlbAsset& outAsset,
        GlbLoadError& outError
    );

#if defined(__ANDROID__)
    static bool loadFromAndroidAsset(
        AAssetManager* manager,
        const std::string& assetPath,
        GlbAsset& outAsset,
        GlbLoadError& outError
    );
#endif
};

} // namespace misfits
