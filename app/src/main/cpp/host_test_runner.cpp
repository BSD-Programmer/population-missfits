#include "math3d.h"
#include "character_skin.h"
#include "customs_map.h"
#include "battle_gameplay.h"
#include "asset_catalog.h"
#include "gltf_loader.h"
#include "map_builder.h"
#include "pbr_pipeline.h"
#include "battle_controls_panel.h"

#include <iostream>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <string>

using namespace misfits;

namespace {

bool nearlyEqual(float a, float b, float epsilon = 0.001f) {
    return std::fabs(a - b) <= epsilon;
}

size_t countAssetType(const CustomMap& map, MapAssetType type) {
    size_t count = 0;
    for (const MapObject& object : map.objects) {
        if (object.type == type) ++count;
    }
    return count;
}

} // namespace

int main() {
    std::cout << "=== Rebel Citizens v1.0.5 Host Verification Suite ===\n";

    // 1. Verify Base Male & Base Female Hexagonal Low-Poly Blue Models + Layered Graphical Skins
    ArticulatedPose pose;
    pose.rootPos = {0.0f, 0.0f, 0.0f};
    pose.leftHandWorld = {-0.32f, 1.25f, -0.28f};
    pose.rightHandWorld = {0.32f, 1.25f, -0.28f};

    CharacterAppearance maleBlue{BodyGender::BaseMale, SkinLayerId::None_DefaultBlue, true, true, false, 0};
    CharacterAppearance femaleBlue{BodyGender::BaseFemale, SkinLayerId::None_DefaultBlue, true, true, false, 0};
    CharacterAppearance femaleCyber{BodyGender::BaseFemale, SkinLayerId::NeonCircuit_Overlay, true, true, false, 1};

    MeshData maleMesh = CharacterSystem::buildCharacterMesh(maleBlue, pose, false);
    MeshData femaleMesh = CharacterSystem::buildCharacterMesh(femaleBlue, pose, false);
    MeshData skinnedMesh = CharacterSystem::buildCharacterMesh(femaleCyber, pose, false);

    assert(!maleMesh.vertices.empty() && maleMesh.triangleCount() >= 180);
    assert(!femaleMesh.vertices.empty() && femaleMesh.triangleCount() >= 180);
    // Skinned mesh with armor/crest overlays has additional hexagonal armor layer geometry
    assert(skinnedMesh.triangleCount() > femaleMesh.triangleCount());
    assert(CharacterAppearance{}.dorsalWingPackEnabled == false);

    // Verify default unskinned base model uses the signature cobalt/cyan-blue color palette (blue > red)
    Color4 defaultTorsoCol = CharacterSystem::evaluateLayeredSkinColor({0.0f, 1.3f, 0.0f}, {0.0f, 0.0f, 1.0f}, 1, 0, maleBlue);
    assert(defaultTorsoCol.b > 0.70f && defaultTorsoCol.b > defaultTorsoCol.r * 3.0f);

    std::cout << "[PASS] Base Male (" << maleMesh.triangleCount() << " tris) & Base Female ("
              << femaleMesh.triangleCount() << " tris) Hexagonal Blue Models + Layered Skins ("
              << skinnedMesh.triangleCount() << " tris) verified.\n";

    // 2. Verify Customs System and the solid multi-story cyberpunk district.
    CustomsSystem customs;
    customs.initializeBuiltInMaps("/tmp");
    assert(customs.getMaps().size() == 3);
    assert(customs.getMaps()[0].title == "Rebel District");
    assert(customs.getMaps()[1].title == "Neon Spire Arena");
    assert(customs.getMaps()[2].title == "Skybridge Clash");
    const CustomMap& district = customs.getMaps()[0];
    assert(countAssetType(district, MapAssetType::BuildingBlock) >= 8);
    assert(countAssetType(district, MapAssetType::FireEscape) >= 4);
    assert(countAssetType(district, MapAssetType::SkyBridge) >= 2);
    assert(countAssetType(district, MapAssetType::RooftopHvac) >= 4);
    assert(countAssetType(district, MapAssetType::PipeRun) >= 4);
    assert(countAssetType(district, MapAssetType::NeonStorefront) >= 4);
    assert(countAssetType(district, MapAssetType::JerseyBarrier) >= 4);
    assert(countAssetType(district, MapAssetType::PoliceCruiser) >= 1);
    assert(countAssetType(district, MapAssetType::WetStreet) >= 1);
    assert(std::string(CustomsSystem::getStorefrontLabel(0)) == "REBEL CITIZENS VR");
    assert(std::string(CustomsSystem::getStorefrontLabel(1)) == "RAMEN");
    assert(std::string(CustomsSystem::getStorefrontLabel(2)) == "KIROSHI");
    assert(std::string(CustomsSystem::getStorefrontLabel(3)) == "CYBER WARE");

    size_t initialObjCount = customs.getActiveMap().objects.size();
    uint32_t placedId = customs.placeObject(MapAssetType::HexPillar, MaterialSwatch::NeonCyan, {4.0f, 0.0f, -4.0f}, 30.0f, {1.0f, 1.5f, 1.0f});
    assert(placedId > 0);
    assert(customs.getActiveMap().objects.size() == initialObjCount + 1);

    uint32_t dupId = customs.duplicateObject(placedId, {2.0f, 0.0f, 0.0f});
    assert(dupId > placedId);
    assert(customs.recolorObject(dupId, MaterialSwatch::SolarGold));

    std::string shareCode = CustomsSystem::exportMapCode(customs.getActiveMap());
    assert(shareCode.rfind("RC2|rebel-district-v2|Rebel District|", 0) == 0);

    CustomMap importedMap;
    bool importOk = CustomsSystem::importMapCode(shareCode, importedMap);
    assert(importOk);
    assert(importedMap.objects.size() == customs.getActiveMap().objects.size());
    assert(CustomsSystem::saveMapToDisk(importedMap, "/tmp"));

    std::cout << "[PASS] Cyberpunk district + Customs System verified.\n";

    // 3. Verify bounded GLB loading and packaged operator/firearm catalog.
    const std::filesystem::path assetsRoot = std::filesystem::path(RC_SOURCE_ROOT) / "app/src/main/assets/models";
    const std::vector<OperatorAsset>& operators = AssetCatalog::operators();
    const std::vector<FirearmAsset>& firearms = AssetCatalog::firearms();
    assert(operators.size() == 4);
    assert(firearms.size() == 5);
    for (const OperatorAsset& op : operators) {
        assert(op.assetPath.find("cyber_visor_helmet") == std::string::npos);
        assert(op.assetPath.find("operator_urban_citizen") == std::string::npos);
        GlbAsset loaded;
        GlbLoadError error;
        assert(GlbLoader::loadFromFile((assetsRoot / std::filesystem::path(op.assetPath).filename()).string(), loaded, error));
        assert(!loaded.meshes.empty() && loaded.totalTriangleCount > 300);
    }
    for (const FirearmAsset& weapon : firearms) {
        GlbAsset loaded;
        GlbLoadError error;
        assert(GlbLoader::loadFromFile((assetsRoot / std::filesystem::path(weapon.assetPath).filename()).string(), loaded, error));
        assert(!loaded.meshes.empty() && loaded.totalTriangleCount > 1000);
    }
    const uint8_t invalidGlb[] = {'g', 'l', 'T', 'F', 2, 0, 0, 0, 12, 0, 0, 0};
    GlbAsset invalidAsset;
    GlbLoadError invalidError;
    assert(!GlbLoader::loadFromMemory(invalidGlb, sizeof(invalidGlb), invalidAsset, invalidError));
    std::cout << "[PASS] Commercial release asset catalog and GLB validation verified.\n";

    // 4. Verify the GLES 3.2 renderer contract independently from a device GL context.
    const PbrPipelineSettings pbr = PbrPipelineContract::quest3Defaults();
    assert(pbr.glesMajor == 3 && pbr.glesMinor == 2);
    assert(pbr.msaaSamples == 4 && pbr.shadowMapResolution == 2048);
    assert(pbr.dualKawasePasses >= 3 && pbr.acesTonemapping);
    const std::string fragmentShader = PbrPipelineContract::fragmentShaderSource();
    assert(fragmentShader.find("#version 320 es") != std::string::npos);
    assert(fragmentShader.find("distributionGGX") != std::string::npos);
    assert(fragmentShader.find("geometrySmith") != std::string::npos);
    assert(fragmentShader.find("fresnelSchlick") != std::string::npos);
    assert(fragmentShader.find("sampler2DShadow") != std::string::npos);
    assert(fragmentShader.find("uIrradianceMap") != std::string::npos);
    assert(PbrPipelineContract::tonemapShaderSource().find("2.51") != std::string::npos);
    std::cout << "[PASS] GLES 3.2 Cook-Torrance, shadow, IBL, bloom and ACES contract verified.\n";

    // 5. Verify all five tactical grenade contracts and deterministic effects.
    assert(BattleEngine::getGrenadeSpec(GrenadeType::Frag).fuseSeconds == 2.5f);
    assert(BattleEngine::getGrenadeSpec(GrenadeType::Frag).radiusMeters == 5.5f);
    assert(BattleEngine::getGrenadeSpec(GrenadeType::Zone).durationSeconds == 8.0f);
    assert(BattleEngine::getGrenadeSpec(GrenadeType::Sticky).fuseSeconds == 1.8f);
    assert(BattleEngine::getGrenadeSpec(GrenadeType::Smoke).radiusMeters == 6.5f);
    assert(BattleEngine::getGrenadeSpec(GrenadeType::Electrical).durationSeconds == 4.5f);
    assert(nearlyEqual(BattleEngine::computeRadialDamage(110.0f, 5.5f, 0.0f), 110.0f));
    assert(nearlyEqual(BattleEngine::computeRadialDamage(110.0f, 5.5f, 2.75f), 55.0f));
    assert(nearlyEqual(BattleEngine::computeRadialDamage(110.0f, 5.5f, 6.0f), 0.0f));

    BattleEngine grenadeEngine;
    grenadeEngine.initialize("/tmp");
    const std::vector<Vec3> trajectory = BattleEngine::predictGrenadeTrajectory(
        {0.0f, 1.4f, 0.0f}, {0.0f, 5.0f, -8.0f}, 2.0f, 0.05f);
    assert(trajectory.size() >= 20);
    assert(trajectory[1].z < trajectory[0].z);

    grenadeEngine.spawnGrenade(GrenadeType::Frag, {0.0f, 2.0f, 12.0f}, {1.0f, 4.0f, 0.0f});
    grenadeEngine.tickGrenades(0.10f);
    assert(!grenadeEngine.getGrenades().empty());
    assert(grenadeEngine.getGrenades().front().position.x > 0.0f);
    grenadeEngine.tickGrenades(2.50f);
    assert(grenadeEngine.getGrenades().empty());
    assert(!grenadeEngine.getGrenadeBursts().empty());
    assert(grenadeEngine.getGrenadeBursts().back().type == GrenadeType::Frag);

    BattleEngine bounceEngine;
    bounceEngine.initialize("/tmp");
    bounceEngine.spawnGrenade(GrenadeType::Frag, {0.0f, 0.20f, 10.0f}, {0.0f, -4.0f, 0.0f});
    bounceEngine.tickGrenades(0.05f);
    assert(bounceEngine.getGrenades().front().velocity.y > 0.0f);
    assert(!bounceEngine.getGrenades().front().stuck);

    grenadeEngine.spawnGrenade(GrenadeType::Sticky, {-13.8f, 1.0f, 0.0f}, {-8.0f, 0.0f, 0.0f});
    grenadeEngine.tickGrenades(0.10f);
    assert(!grenadeEngine.getGrenades().empty());
    assert(grenadeEngine.getGrenades().front().stuck);
    assert(grenadeEngine.getGrenades().front().velocity.lengthSq() == 0.0f);

    BattleEngine stickyTargetEngine;
    stickyTargetEngine.initialize("/tmp");
    const CombatantState& stickyTarget = stickyTargetEngine.getCombatants().at(1);
    stickyTargetEngine.spawnGrenade(
        GrenadeType::Sticky,
        stickyTarget.footPosition + Vec3{0.0f, 0.9f, 0.0f},
        {},
        999u);
    stickyTargetEngine.tickGrenades(0.05f);
    assert(stickyTargetEngine.getGrenades().front().stuck);
    assert(stickyTargetEngine.getGrenades().front().stuckCombatantId == stickyTarget.id);

    BattleEngine fieldEngine;
    fieldEngine.initialize("/tmp");
    CombatantState& zoneTarget = fieldEngine.getLocalPlayerMutable();
    zoneTarget.footPosition = {0.0f, 0.0f, 12.0f};
    const float shieldBeforeZone = zoneTarget.shield;
    fieldEngine.spawnGrenade(
        GrenadeType::Zone, {0.0f, 0.15f, 12.0f}, {0.0f, -2.0f, 0.0f}, 999u);
    fieldEngine.tickGrenades(0.10f);
    assert(!fieldEngine.getGrenadeFields().empty());
    assert(fieldEngine.getGrenadeFields().back().type == GrenadeType::Zone);
    assert(nearlyEqual(fieldEngine.getGrenadeFields().back().radiusMeters, 6.0f));
    fieldEngine.tickGrenades(1.0f);
    assert(zoneTarget.shield < shieldBeforeZone);

    fieldEngine.spawnGrenade(GrenadeType::Smoke, {0.0f, 0.15f, 5.0f}, {0.0f, -2.0f, 0.0f});
    fieldEngine.tickGrenades(0.10f);
    assert(fieldEngine.isPositionObscuredBySmoke({1.0f, 1.0f, 5.0f}));
    assert(!fieldEngine.isPositionObscuredBySmoke({10.0f, 1.0f, 5.0f}));
    assert(!fieldEngine.hasLineOfSightForAi({-10.0f, 1.0f, 5.0f}, {10.0f, 1.0f, 5.0f}));
    assert(fieldEngine.hasLineOfSightForAi({-10.0f, 1.0f, -8.0f}, {10.0f, 1.0f, -8.0f}));

    CombatantState& empTarget = fieldEngine.getLocalPlayerMutable();
    empTarget.footPosition = {0.0f, 0.0f, -5.0f};
    empTarget.shield = 100.0f;
    empTarget.health = 100.0f;
    fieldEngine.spawnGrenade(GrenadeType::Electrical, {0.0f, 0.15f, -5.0f}, {0.0f, -2.0f, 0.0f}, 999u);
    fieldEngine.tickGrenades(0.10f);
    assert(empTarget.shield <= 40.0f);
    assert(nearlyEqual(fieldEngine.movementScaleAt(empTarget.footPosition), 0.6f));
    const float healthBeforeShock = empTarget.health;
    fieldEngine.tickGrenades(1.0f);
    assert(empTarget.health < healthBeforeShock);
    std::cout << "[PASS] Frag, zone, sticky, smoke and electrical grenades verified.\n";

    // 6. Verify standing calibration and the v1.0.3 gameplay corrections.
    StandingCalibration calibration;
    calibration.observeTrackingHeadHeight(1.13f);
    assert(calibration.isCalibrated());
    assert(nearlyEqual(calibration.trackingFloorOffset(), -0.55f));
    assert(nearlyEqual(calibration.toFloorRelative({0.0f, 1.13f, 0.0f}).y, 1.68f));
    calibration.observeTrackingHeadHeight(1.80f, true);
    assert(nearlyEqual(calibration.trackingFloorOffset(), 0.12f));

    BattleEngine engine;
    engine.initialize("/tmp");
    assert(std::string(BattleEngine::getMultiplayerBackendUrl()) ==
           "https://rebel-citizens-weur.rebelcitizens.workers.dev");
    const size_t localRosterSize = engine.getCombatants().size();
    engine.upsertRemoteCombatant(
        0x8000104u, "WEUR Remote Operator", {3.0f, 0.0f, 4.0f},
        0.75f, 82.0f, WeaponClass::SubmachineGun_V9);
    const size_t rosterBeforeBadNetwork = engine.getCombatants().size();
    engine.upsertRemoteCombatant(
        0x8000199u, "Bad WEUR", {std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f},
        0.0f, 50.0f, WeaponClass::Pistol_Sidearm);
    assert(engine.getCombatants().size() == rosterBeforeBadNetwork);
    assert(engine.getCombatants().size() == localRosterSize + 1);
    assert(engine.getCombatants().back().displayName == "WEUR Remote Operator");
    assert(nearlyEqual(engine.getCombatants().back().health, 82.0f));
    engine.removeRemoteCombatant(0x8000104u);
    assert(engine.getCombatants().size() == localRosterSize);
    engine.upsertRemoteCombatant(
        0x8000105u, "Expired WEUR Operator", {4.0f, 0.0f, 4.0f},
        0.0f, 100.0f, WeaponClass::Pistol_Sidearm);
    VRControllerInput idleNetworkInput{};
    for (int frame = 0; frame < 51; ++frame) {
        engine.tick(0.1f, idleNetworkInput);
    }
    assert(engine.getCombatants().size() == localRosterSize);
    assert(nearlyEqual(BattleEngine::kPlayerCollisionRadius, 0.42f));
    AABB combatHitbox = BattleEngine::makeCombatantHitbox({4.0f, 2.0f, -3.0f});
    assert(nearlyEqual(combatHitbox.min.x, 3.38f));
    assert(nearlyEqual(combatHitbox.max.x, 4.62f));
    assert(nearlyEqual(combatHitbox.min.y, 1.95f));
    assert(nearlyEqual(combatHitbox.max.y, 3.92f));

    Vec3 wallInside{-18.0f, 0.0f, -6.0f};
    assert(engine.overlapsAnySolidObstacle2D(wallInside, BattleEngine::kPlayerCollisionRadius, 0.0f));
    Vec3 resolved = engine.resolveHorizontalCollisions(
        {-12.0f, 0.0f, -6.0f}, {-20.0f, 0.0f, -6.0f}, BattleEngine::kPlayerCollisionRadius);
    assert(!engine.overlapsAnySolidObstacle2D(resolved, BattleEngine::kPlayerCollisionRadius, 0.0f));

    assert(BattleEngine::kTacticalCombatBuildingEnabledInV1 == false);
    std::string badge = BattleEngine::getTacticalBuildingRoadmapBadgeText();
    assert(badge.find("ROADMAP (v2)") != std::string::npos);

    VRControllerInput input{};
    // Move player next to the west building facade and test VCS climbing.
    engine.getLocalPlayerMutable().footPosition = {-14.0f, 0.0f, -6.0f};
    input.leftHandPos = {-0.5f, 1.6f, 0.0f};
    input.leftGrip = 0.95f;
    engine.tick(0.05f, input);
    assert(engine.getLocalPlayer().isClimbingLeft == true);

    // Pull hand downward by 0.6m to climb upward
    input.leftHandPos = {-0.5f, 1.0f, 0.0f};
    engine.tick(0.05f, input);
    assert(engine.getLocalPlayer().footPosition.y > 0.4f);

    // Release grip and extend arms outward in T-pose while high in the air to trigger VCS Gliding
    input.leftGrip = 0.0f;
    engine.getLocalPlayerMutable().footPosition = {5.0f, 12.0f, 5.0f};
    engine.getLocalPlayerMutable().onGround = false;
    engine.getLocalPlayerMutable().velocity = {0.0f, -1.0f, 0.0f};
    input.leftHandPos  = {-0.68f, 1.45f, 0.0f};
    input.rightHandPos = { 0.68f, 1.45f, 0.0f};
    engine.tick(0.05f, input);
    assert(engine.getLocalPlayer().isGliding == true);

    // Verify all 5 weapons fire and bots engage in Arena Combat
    engine.getLocalPlayerMutable().footPosition = {0.0f, 0.0f, 14.0f};
    engine.getLocalPlayerMutable().fireCooldownSec = 0.0f;
    input.rightAimPos = {0.25f, 1.35f, -0.35f};
    input.rightAimRot = Quat::identity();
    input.rightTrigger = 0.0f;
    engine.tick(0.05f, input);
    input.rightTrigger = 0.95f;
    engine.tick(0.05f, input);
    assert(!engine.getTracers().empty());
    const TracerBeam& firstShot = engine.getTracers().back();
    Vec3 expectedMuzzle = engine.getLocalPlayer().footPosition + input.rightAimPos +
                          input.rightAimRot.forward() * 0.38f;
    assert((firstShot.start - expectedMuzzle).length() < 0.01f);
    assert(dot((firstShot.end - firstShot.start).normalized(), input.rightAimRot.forward()) > 0.999f);

    engine.getLocalPlayerMutable().health = 10000.0f;
    engine.getLocalPlayerMutable().shield = 10000.0f;
    for (int w = 0; w < 5; ++w) {
        engine.getLocalPlayerMutable().fireCooldownSec = 0.0f;
        input.rightTrigger = 0.0f;
        engine.tick(0.05f, input);
        input.rightTrigger = 0.95f;
        engine.tick(0.05f, input);
        assert(!engine.getTracers().empty());
        engine.cyclePlayerWeapon();
    }

    MeshData worldMesh, hudMesh;
    engine.buildFrameGeometry(input, worldMesh, hudMesh);
    assert(worldMesh.triangleCount() > 3000);
    assert(hudMesh.triangleCount() > 20);

    // v1.0.6 P0 death fix: corpses use upright procedural ghost even when GLB operators render path is on.
    const size_t corpseWorldTris = worldMesh.triangleCount();
    engine.setExternalVisualAssetsEnabled(true);
    assert(engine.getCombatants().size() > 1);
    auto& allCombatants = const_cast<std::vector<CombatantState>&>(engine.getCombatants());
    CombatantState& botCorpse = allCombatants[1];
    botCorpse.alive = false;
    botCorpse.health = 0.0f;
    MeshData glbWorldMesh, glbHudMesh;
    engine.buildFrameGeometry(input, glbWorldMesh, glbHudMesh);
    assert(glbWorldMesh.triangleCount() > corpseWorldTris / 4);
    engine.setExternalVisualAssetsEnabled(false);
    botCorpse.alive = true;
    botCorpse.health = 100.0f;

    std::cout << "[PASS] Battle Engine (VCS Climbing, VCS Gliding, 5 Weapons, Standardized Hitboxes, AI Bots, v2 Roadmap HUD) verified ("
              << worldMesh.triangleCount() << " world tris, " << hudMesh.triangleCount() << " HUD tris).\n";
    GlbAsset soldierAsset;
    GlbLoadError soldierError;
    const std::string soldierPath =
        std::string(RC_SOURCE_ROOT) + "/app/src/main/assets/models/operator_tactical_soldier.glb";
    assert(GlbLoader::loadFromFile(soldierPath, soldierAsset, soldierError));
    const Quat soldierStandFix = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 90.0f * kDegToRad);
    Vec3 soldierMin{1.0e9f, 1.0e9f, 1.0e9f};
    Vec3 soldierMax{-1.0e9f, -1.0e9f, -1.0e9f};
    for (const GlbMesh& mesh : soldierAsset.meshes) {
        for (const Vertex& vertex : mesh.geometry.vertices) {
            const Vec3 corrected = soldierStandFix.rotate(vertex.pos);
            soldierMin.x = std::min(soldierMin.x, corrected.x);
            soldierMin.y = std::min(soldierMin.y, corrected.y);
            soldierMin.z = std::min(soldierMin.z, corrected.z);
            soldierMax.x = std::max(soldierMax.x, corrected.x);
            soldierMax.y = std::max(soldierMax.y, corrected.y);
            soldierMax.z = std::max(soldierMax.z, corrected.z);
        }
    }
    const float soldierHeightRaw = soldierMax.y - soldierMin.y;
    constexpr float kSoldierAssetUnitToMeters = 0.01f;
    const float soldierHeightMeters = soldierHeightRaw * kSoldierAssetUnitToMeters;
    assert(soldierHeightMeters > 1.2f);
    assert(soldierHeightMeters < 2.3f);

    BattleEngine botGroundTest;
    botGroundTest.initialize(std::string{RC_SOURCE_ROOT} + "/app/src/main/cpp");
    botGroundTest.setExternalVisualAssetsEnabled(true);
    botGroundTest.startMatch(botGroundTest.getCustoms().getHostedRoom().rules);
    for (int step = 0; step < 120; ++step) {
        VRControllerInput aiTick{};
        botGroundTest.tick(0.05f, aiTick);
    }
    const auto& bots = botGroundTest.getCombatants();
    bool anyBotGrounded = false;
    for (size_t bi = 1; bi < bots.size(); ++bi) {
        if (!bots[bi].isBot || !bots[bi].alive) continue;
        assert(bots[bi].onGround);
        assert(bots[bi].footPosition.y < 2.5f);
        anyBotGrounded = true;
    }
    assert(anyBotGrounded);
    std::cout << "[PASS] Bot grounded floor nav (no airborne volley loop).\n";

    GlbAsset xbotSample;
    GlbLoadError xbotError;
    assert(GlbLoader::loadFromFile(
        std::string{RC_SOURCE_ROOT} + "/app/src/main/assets/models/operator_cyber_xbot.glb",
        xbotSample,
        xbotError));
    assert(xbotSample.animationCount >= 3);
    assert(xbotSample.skinCount >= 1);

    assert(BattleControlsPanel::controlLineCount() >= 20);
    MeshData controlsHud;
    BattleControlsPanel::appendPauseMenuPanel(
        controlsHud,
        {0.0f, 1.6f, -0.8f},
        {1.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f},
        0.0f);
    assert(controlsHud.triangleCount() > 200);
    std::cout << "[PASS] Quest Touch controls panel (" << BattleControlsPanel::controlLineCount()
              << " lines, " << controlsHud.triangleCount() << " HUD tris).\n";

    std::cout << "=== ALL REBEL CITIZENS v1.0.10 VERIFICATION TESTS PASSED ===\n";
    return 0;
}
