#pragma once

#include "math3d.h"

#include <cstdint>
#include <string>
#include <vector>

namespace misfits {

enum class OperatorRole : uint8_t {
    UrbanCivilianCitizen,
    RebelVanguardOperator,
    SyndicateEnforcerHeavy,
    CyberSpecBreachUnit
};

struct OperatorAsset {
    OperatorRole role;
    const char* displayName;
    std::string assetPath;
    Color4 visorEmissive;
    uint32_t questTriangleBudget;
    float uniformScale;
    // Mixamo exports may embed ±90° X on the armature; rotate to Y-up before scaling.
    float bindCorrectionPitchDeg = 0.0f;
};

struct FirearmAsset {
    const char* displayName;
    std::string assetPath;
    Color4 opticEmissive;
    uint32_t questTriangleBudget;
    bool hasProceduralHoloOptic;
    bool hasProceduralAmmoCounter;
};

class AssetCatalog {
public:
    static const std::vector<OperatorAsset>& operators();
    static const std::vector<FirearmAsset>& firearms();
};

} // namespace misfits
