#pragma once

#include "math3d.h"
#include "character_skin.h"
#include "customs_map.h"
#include <vector>
#include <string>
#include <cstdint>

namespace misfits {

class StandingCalibration {
public:
    static constexpr float kTargetStandingEyeHeight = 1.68f;
    static constexpr float kMinStandingEyeHeight = 1.25f;

    void observeTrackingHeadHeight(float measuredHeadHeight, bool force = false);
    bool isCalibrated() const { return calibrated_; }
    float trackingFloorOffset() const { return floorOffset_; }
    Vec3 toFloorRelative(const Vec3& trackingPosition) const;

private:
    bool calibrated_ = false;
    float floorOffset_ = 0.0f;
};

enum class WeaponClass : uint8_t {
    AssaultRifle_HX4 = 0, // Balanced automatic carbine
    SubmachineGun_V9 = 1, // High-fire-rate close quarters shredder
    Shotgun_Hex8     = 2, // 8-pellet hexagonal spread scattergun
    Sniper_Apex50    = 3, // High-velocity long-range precision rifle
    Pistol_Sidearm   = 4  // Fast-reload backup sidearm
};

struct WeaponSpec {
    WeaponClass weaponClass;
    const char* name;
    float damagePerHit;
    float fireIntervalSec;
    uint16_t magazineSize;
    float reloadDurationSec;
    uint8_t pelletsPerShot;
    float spreadRadians;
    float recoilKickDeg;
    Color4 tracerColor;
};

enum class GrenadeType : uint8_t {
    Frag = 0,
    Zone = 1,
    Sticky = 2,
    Smoke = 3,
    Electrical = 4
};

struct GrenadeSpec {
    GrenadeType type;
    const char* name;
    float fuseSeconds;
    float radiusMeters;
    float durationSeconds;
    float maximumDamage;
    float damagePerSecond;
    float surfaceRestitution;
    Color4 emissiveColor;
};

struct GrenadeState {
    uint32_t id = 0;
    uint32_t ownerCombatantId = 0;
    GrenadeType type = GrenadeType::Frag;
    Vec3 position;
    Vec3 velocity;
    float remainingFuseSeconds = 0.0f;
    float ageSeconds = 0.0f;
    bool stuck = false;
    uint32_t stuckCombatantId = 0;
};

struct GrenadeField {
    GrenadeType type = GrenadeType::Zone;
    uint32_t ownerCombatantId = 0;
    Vec3 center;
    float radiusMeters = 0.0f;
    float remainingSeconds = 0.0f;
    float pulsePhase = 0.0f;
};

struct GrenadeBurst {
    GrenadeType type = GrenadeType::Frag;
    Vec3 center;
    Color4 emissiveColor;
    float remainingSeconds = 0.0f;
};

struct VRControllerInput {
    Vec3 headPos{0.0f, 1.70f, 0.0f};
    Quat headRot = Quat::identity();

    Vec3 leftHandPos{-0.25f, 1.35f, -0.35f};
    Quat leftHandRot = Quat::identity();
    Vec3 rightHandPos{0.25f, 1.35f, -0.35f};
    Quat rightHandRot = Quat::identity();
    Vec3 leftAimPos{-0.25f, 1.35f, -0.35f};
    Quat leftAimRot = Quat::identity();
    Vec3 rightAimPos{0.25f, 1.35f, -0.35f};
    Quat rightAimRot = Quat::identity();

    Vec2 leftThumbstick{0.0f, 0.0f};
    Vec2 rightThumbstick{0.0f, 0.0f};

    float leftTrigger = 0.0f;
    float rightTrigger = 0.0f;
    float leftGrip = 0.0f;
    float rightGrip = 0.0f;

    bool buttonAPressed = false; // Jump / Confirm UI
    bool buttonBPressed = false; // Cycle Weapon / Editor Tool
    bool buttonXPressed = false; // Reload / Toggle Locker Skin
    bool buttonYPressed = false; // Toggle Map Editor / Custom Room Menu
    Vec3 rightHandLinearVelocity{0.0f, 0.0f, 0.0f};
    bool grenadeCyclePressed = false;
    bool grenadePinHeld = false;
    bool grenadeThrowReleased = false;
};

struct TracerBeam {
    Vec3 start;
    Vec3 end;
    Color4 color;
    float remainingSec = 0.12f;
};

struct DamagePopup {
    Vec3 worldPos;
    int32_t damageAmount = 0;
    bool shieldHit = false;
    float remainingSec = 0.85f;
};

struct KillFeedItem {
    std::string killerName;
    std::string victimName;
    WeaponClass weaponUsed;
    float remainingSec = 5.0f;
};

struct CombatantState {
    uint32_t id = 0;
    std::string displayName;
    bool isBot = false;
    bool isRemote = false;
    float remoteSilenceSeconds = 0.0f;
    CharacterAppearance appearance;

    Vec3 footPosition{0.0f, 0.0f, 0.0f};
    Vec3 velocity{0.0f, 0.0f, 0.0f};
    float yawRad = 0.0f;
    float pitchRad = 0.0f;

    float health = 100.0f;
    float shield = 50.0f;
    bool alive = true;
    float respawnTimerSec = 0.0f;

    WeaponClass equippedWeapon = WeaponClass::AssaultRifle_HX4;
    uint16_t currentAmmo = 30;
    float fireCooldownSec = 0.0f;
    float reloadTimerSec = 0.0f;
    float recoilAccumDeg = 0.0f;

    // Vertical Combat System (VCS) states
    bool onGround = true;
    bool isClimbingLeft = false;
    bool isClimbingRight = false;
    Vec3 leftClimbAnchor{0.0f, 0.0f, 0.0f};
    Vec3 rightClimbAnchor{0.0f, 0.0f, 0.0f};
    bool isGliding = false;
    float walkPhase = 0.0f;

    // Scoreboard stats
    uint32_t kills = 0;
    uint32_t deaths = 0;
    uint32_t assists = 0;

    // Bot AI state
    uint32_t aiTargetWaypoint = 0;
    float aiDecisionTimer = 0.0f;
    float shootPoseSec = 0.0f;
    float locomotionSpeed = 0.0f;
};

enum class ActiveMenuTab : uint8_t {
    None_InGameHUD = 0,
    CharacterLocker = 1,
    CustomMapEditor = 2,
    CommunityMapBrowser = 3,
    HostCustomRoom = 4,
    RoadmapPreview_BuildingV2 = 5,
    PauseAndControls = 6
};

class BattleEngine {
public:
    BattleEngine();

    void initialize(const std::string& storagePath);
    void startMatch(const CustomRoomRules& rules);
    void tick(float dt, const VRControllerInput& input);
    void upsertRemoteCombatant(
        uint32_t id,
        const std::string& displayName,
        const Vec3& footPosition,
        float yawRad,
        float health,
        WeaponClass weapon);
    void removeRemoteCombatant(uint32_t id);
    void setExternalVisualAssetsEnabled(bool enabled) { externalVisualAssetsEnabled_ = enabled; }

    // Accessors
    const CombatantState& getLocalPlayer() const { return combatants_[0]; }
    CombatantState& getLocalPlayerMutable() { return combatants_[0]; }
    const std::vector<CombatantState>& getCombatants() const { return combatants_; }
    const std::vector<TracerBeam>& getTracers() const { return tracers_; }
    const std::vector<DamagePopup>& getDamagePopups() const { return damagePopups_; }
    const std::vector<KillFeedItem>& getKillFeed() const { return killFeed_; }
    const std::vector<GrenadeState>& getGrenades() const { return grenades_; }
    const std::vector<GrenadeField>& getGrenadeFields() const { return grenadeFields_; }
    const std::vector<GrenadeBurst>& getGrenadeBursts() const { return grenadeBursts_; }

    CustomsSystem& getCustoms() { return customs_; }
    const CustomsSystem& getCustoms() const { return customs_; }
    EditorToolState& getEditorState() { return editorState_; }
    const EditorToolState& getEditorState() const { return editorState_; }

    ActiveMenuTab getActiveMenuTab() const { return activeMenuTab_; }
    void setActiveMenuTab(ActiveMenuTab tab) { activeMenuTab_ = tab; }

    float getMatchTimeRemaining() const { return matchTimeRemainingSec_; }
    uint32_t getSquadAlphaScore() const { return squadAlphaKills_; }
    uint32_t getSquadOmegaScore() const { return squadOmegaKills_; }
    bool isMatchFinished() const { return matchFinished_; }

    // Explicit statement that tactical wall-building in active combat is NOT in v1 (planned for v2 Roadmap)
    static constexpr bool kTacticalCombatBuildingEnabledInV1 = false;
    static const char* getTacticalBuildingRoadmapBadgeText();
    static constexpr float kPlayerCollisionRadius = 0.42f;
    static constexpr float kCombatantHitboxRadius = 0.62f;
    static constexpr float kCombatantHitboxBottomOffset = -0.05f;
    static constexpr float kCombatantHitboxTopOffset = 1.92f;
    static constexpr float kMuzzleForwardOffset = 0.38f;
    static const char* getMultiplayerBackendUrl();
    static AABB makeCombatantHitbox(const Vec3& footPosition);
    static const GrenadeSpec& getGrenadeSpec(GrenadeType type);
    static float computeRadialDamage(float maximumDamage, float radius, float distance);
    static std::vector<Vec3> predictGrenadeTrajectory(
        const Vec3& start,
        const Vec3& initialVelocity,
        float durationSeconds,
        float stepSeconds
    );

    bool overlapsAnySolidObstacle2D(const Vec3& position, float radius, float footY) const;
    Vec3 resolveHorizontalCollisions(const Vec3& start, const Vec3& desired, float radius) const;
    uint32_t spawnGrenade(
        GrenadeType type,
        const Vec3& position,
        const Vec3& velocity,
        uint32_t ownerCombatantId = 1
    );
    void tickGrenades(float dt);
    bool isPositionObscuredBySmoke(const Vec3& position) const;
    bool hasLineOfSightForAi(const Vec3& observer, const Vec3& target) const;
    float movementScaleAt(const Vec3& position) const;
    GrenadeType getSelectedGrenadeType() const { return selectedGrenadeType_; }
    void cyclePlayerGrenade();

    static const WeaponSpec& getWeaponSpec(WeaponClass wc);
    void cyclePlayerWeapon();
    void cyclePlayerGender();
    void cyclePlayerSkin();

    // Builds the combined 3D scene geometry for the current frame (Arena + Custom Map + Bots + Player + HUD/Menus + Weapons)
    void buildFrameGeometry(
        const VRControllerInput& input,
        MeshData& outWorldMesh,
        MeshData& outHudMesh
    ) const;

private:
    CustomsSystem customs_;
    EditorToolState editorState_;
    ActiveMenuTab activeMenuTab_ = ActiveMenuTab::None_InGameHUD;

    std::vector<CombatantState> combatants_;
    std::vector<TracerBeam> tracers_;
    std::vector<DamagePopup> damagePopups_;
    std::vector<KillFeedItem> killFeed_;
    std::vector<GrenadeState> grenades_;
    std::vector<GrenadeField> grenadeFields_;
    std::vector<GrenadeBurst> grenadeBursts_;
    uint32_t nextGrenadeId_ = 1;
    GrenadeType selectedGrenadeType_ = GrenadeType::Frag;

    float matchTimeRemainingSec_ = 300.0f;
    uint32_t squadAlphaKills_ = 0;
    uint32_t squadOmegaKills_ = 0;
    bool matchFinished_ = false;
    bool externalVisualAssetsEnabled_ = false;

    bool prevBtnA_ = false;
    bool prevBtnB_ = false;
    bool prevBtnX_ = false;
    bool prevBtnY_ = false;
    bool prevRightTrig_ = false;
    bool prevGrenadeCycle_ = false;
    bool prevGrenadePin_ = false;
    float controlsScrollOffset_ = 0.0f;

    static constexpr int kActiveMenuTabCount = 7;
    float snapTurnCooldown_ = 0.0f;

    void tickLocalPlayerVCSAndMovement(float dt, const VRControllerInput& input);
    void tickWeaponsAndShooting(float dt, const VRControllerInput& input);
    void tickBotsAI(float dt);
    void tickPickupsAndSpawners(float dt);
    void tickMapEditorInteraction(float dt, const VRControllerInput& input);
    void tickGrenadeInput(const VRControllerInput& input);
    void detonateGrenade(const GrenadeState& grenade);
    void applyExplosionDamage(
        const Vec3& center,
        float radius,
        float maximumDamage,
        uint32_t ownerCombatantId,
        uint32_t preferredStuckTargetId = 0
    );

    void fireWeapon(
        CombatantState& shooter,
        const Vec3& muzzleOrigin,
        const Vec3& aimDir,
        bool zeroSpreadFirstPellet = false
    );
    void respawnCombatant(CombatantState& c, uint32_t index);
    bool isHandNearClimbableSurface(const Vec3& handWorldPos, float grabRadius) const;
    float sampleGroundAndPlatformHeight(const Vec3& footPos, float currentY, bool& outHitJumpPad) const;
};

} // namespace misfits
