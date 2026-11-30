#include "map_builder.h"

namespace misfits {

namespace {

void addObject(
    CustomMap& map,
    uint32_t& nextId,
    MapAssetType type,
    MaterialSwatch material,
    const Vec3& position,
    const Vec3& scale = {1.0f, 1.0f, 1.0f},
    float yawDegrees = 0.0f,
    uint8_t subType = 0
) {
    MapObject object;
    object.id = nextId++;
    object.type = type;
    object.material = material;
    object.position = position;
    object.scale = scale;
    object.yawDegrees = yawDegrees;
    object.subType = subType;
    object.climbable = type == MapAssetType::BuildingBlock ||
                       type == MapAssetType::FireEscape ||
                       type == MapAssetType::SkyBridge ||
                       type == MapAssetType::RooftopHvac ||
                       type == MapAssetType::PipeRun ||
                       type == MapAssetType::JerseyBarrier ||
                       type == MapAssetType::PoliceCruiser;
    map.objects.push_back(object);
}

} // namespace

CustomMap MapBuilder::buildCyberpunkDistrict(uint32_t& nextObjectId) {
    CustomMap map;
    map.mapId = "rebel-district-v2";
    map.title = "Rebel District";
    map.author = "Rebel Citizens Studio";
    map.description =
        "Rain-slicked multi-story street canyon with climbable fire escapes, "
        "skybridges, rooftop routes, neon storefronts and armored street cover.";
    map.version = 2;
    map.upvotes = 2404;

    // Dark wet asphalt under the playable street and sidewalks.
    addObject(map, nextObjectId, MapAssetType::WetStreet, MaterialSwatch::ObsidianHex,
              {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f});

    // Two solid rows of buildings create the street canyon. The central
    // storefront bays remain offset from the player's spawn/traffic lanes.
    constexpr float kBuildingZ[] = {-18.0f, -6.0f, 6.0f, 18.0f};
    for (int side : {-1, 1}) {
        for (int i = 0; i < 4; ++i) {
            const float x = static_cast<float>(side) * 18.0f;
            const float heightScale = (i % 2 == 0) ? 1.0f : 0.82f;
            addObject(map, nextObjectId, MapAssetType::BuildingBlock,
                      (i % 2 == 0) ? MaterialSwatch::ObsidianHex : MaterialSwatch::CobaltSteel,
                      {x, 0.0f, kBuildingZ[i]}, {1.0f, heightScale, 1.0f});
        }
    }

    // Exterior steel fire escapes and rooftop service equipment.
    for (int side : {-1, 1}) {
        for (float z : {-14.0f, 10.0f}) {
            addObject(map, nextObjectId, MapAssetType::FireEscape, MaterialSwatch::TitaniumWhite,
                      {static_cast<float>(side) * 14.55f, 1.2f, z}, {1.0f, 1.0f, 1.0f},
                      side < 0 ? 90.0f : -90.0f);
        }
        addObject(map, nextObjectId, MapAssetType::RooftopHvac, MaterialSwatch::TitaniumWhite,
                  {static_cast<float>(side) * 18.0f, 12.2f, -11.0f});
        addObject(map, nextObjectId, MapAssetType::RooftopHvac, MaterialSwatch::CobaltSteel,
                  {static_cast<float>(side) * 18.0f, 12.2f, 13.0f});
        addObject(map, nextObjectId, MapAssetType::PipeRun, MaterialSwatch::SolarGold,
                  {static_cast<float>(side) * 15.0f, 8.0f, -5.0f}, {1.0f, 1.0f, 1.5f});
        addObject(map, nextObjectId, MapAssetType::PipeRun, MaterialSwatch::CrimsonCore,
                  {static_cast<float>(side) * 15.0f, 5.2f, 15.0f}, {1.0f, 1.0f, 1.3f});
    }

    // Traversable bridges link both sides at two elevations.
    addObject(map, nextObjectId, MapAssetType::SkyBridge, MaterialSwatch::CobaltSteel,
              {0.0f, 6.4f, -9.0f}, {1.0f, 1.0f, 1.0f});
    addObject(map, nextObjectId, MapAssetType::SkyBridge, MaterialSwatch::ObsidianHex,
              {0.0f, 10.2f, 11.0f}, {1.0f, 1.0f, 1.0f});

    // Four canonical neon storefronts. subType selects the in-world sign.
    const MaterialSwatch signColors[] = {
        MaterialSwatch::NeonCyan,
        MaterialSwatch::CrimsonCore,
        MaterialSwatch::VioletPulse,
        MaterialSwatch::SolarGold
    };
    const Vec3 signPositions[] = {
        {-14.7f, 0.0f, -16.0f},
        {-14.7f, 0.0f, 4.0f},
        {14.7f, 0.0f, -4.0f},
        {14.7f, 0.0f, 16.0f}
    };
    for (uint8_t i = 0; i < 4; ++i) {
        addObject(map, nextObjectId, MapAssetType::NeonStorefront, signColors[i],
                  signPositions[i], {1.0f, 1.0f, 1.0f}, i < 2 ? 90.0f : -90.0f, i);
    }

    // Street cover preserves broad combat lanes while breaking long sightlines.
    for (float z : {-12.0f, -4.0f, 5.0f, 13.0f}) {
        addObject(map, nextObjectId, MapAssetType::JerseyBarrier, MaterialSwatch::TitaniumWhite,
                  {(static_cast<int>(z) & 1) ? -2.5f : 2.5f, 0.0f, z},
                  {1.0f, 1.0f, 1.0f}, (z > 0.0f) ? 8.0f : -8.0f);
    }
    addObject(map, nextObjectId, MapAssetType::PoliceCruiser, MaterialSwatch::ObsidianHex,
              {2.8f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, 8.0f);

    // Gameplay markers, pickups and team spawns remain part of the map.
    addObject(map, nextObjectId, MapAssetType::SpawnSquadAlpha, MaterialSwatch::NeonCyan,
              {0.0f, 0.0f, 21.0f});
    addObject(map, nextObjectId, MapAssetType::SpawnSquadOmega, MaterialSwatch::CrimsonCore,
              {0.0f, 0.0f, -21.0f}, {1.0f, 1.0f, 1.0f}, 180.0f);
    for (uint8_t weapon = 0; weapon < 5; ++weapon) {
        addObject(map, nextObjectId, MapAssetType::WeaponSpawner, MaterialSwatch::SolarGold,
                  {-6.0f + 3.0f * weapon, 0.0f, (weapon % 2 == 0) ? 8.0f : -8.0f},
                  {1.0f, 1.0f, 1.0f}, 0.0f, weapon);
    }
    addObject(map, nextObjectId, MapAssetType::ShieldSodaSpawner, MaterialSwatch::NeonCyan,
              {-7.0f, 0.0f, 0.0f});
    addObject(map, nextObjectId, MapAssetType::ShieldSodaSpawner, MaterialSwatch::EmeraldGrid,
              {7.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, 0.0f, 1);

    return map;
}

bool MapBuilder::isSolid(MapAssetType type) {
    switch (type) {
        case MapAssetType::BuildingBlock:
        case MapAssetType::FireEscape:
        case MapAssetType::SkyBridge:
        case MapAssetType::RooftopHvac:
        case MapAssetType::PipeRun:
        case MapAssetType::NeonStorefront:
        case MapAssetType::JerseyBarrier:
        case MapAssetType::PoliceCruiser:
        case MapAssetType::HexPillar:
        case MapAssetType::ClimbWall:
        case MapAssetType::SniperTower:
        case MapAssetType::CoverCrate:
        case MapAssetType::NeonArchway:
            return true;
        default:
            return false;
    }
}

bool MapBuilder::isWalkableSurface(MapAssetType type) {
    return type == MapAssetType::SkyBridge ||
           type == MapAssetType::FireEscape ||
           type == MapAssetType::RooftopHvac ||
           type == MapAssetType::WetStreet ||
           type == MapAssetType::SkyPlatform;
}

} // namespace misfits
