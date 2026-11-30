#pragma once

#include "customs_map.h"

namespace misfits {

class MapBuilder {
public:
    static CustomMap buildCyberpunkDistrict(uint32_t& nextObjectId);
    static bool isSolid(MapAssetType type);
    static bool isWalkableSurface(MapAssetType type);
};

} // namespace misfits
