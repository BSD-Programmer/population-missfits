#include "asset_catalog.h"

namespace misfits {

const std::vector<OperatorAsset>& AssetCatalog::operators() {
    static const std::vector<OperatorAsset> assets = {
        {
            OperatorRole::UrbanCivilianCitizen,
            "Urban Civilian Citizen",
            "models/operator_female_michelle.glb",
            {0.25f, 0.75f, 1.0f, 1.0f},
            30000,
            1.0f,
            0.0f
        },
        {
            OperatorRole::RebelVanguardOperator,
            "Rebel Vanguard Operator",
            "models/operator_tactical_soldier.glb",
            {0.0f, 1.0f, 1.0f, 1.0f},
            15000,
            0.01f,
            90.0f
        },
        {
            OperatorRole::SyndicateEnforcerHeavy,
            "Syndicate Enforcer Heavy",
            "models/operator_cyber_xbot.glb",
            {1.0f, 0.05f, 0.85f, 1.0f},
            50000,
            1.0f,
            0.0f
        },
        {
            OperatorRole::CyberSpecBreachUnit,
            "Cyber-Spec Breach Unit",
            "models/operator_cyber_xbot.glb",
            {1.0f, 0.42f, 0.04f, 1.0f},
            50000,
            1.0f,
            0.0f
        }
    };
    return assets;
}

const std::vector<FirearmAsset>& AssetCatalog::firearms() {
    static const std::vector<FirearmAsset> assets = {
        {
            "HX-4 Assault Carbine",
            "models/weapon_hx4_assault_carbine.glb",
            {0.0f, 0.95f, 1.0f, 1.0f},
            24000,
            true,
            true
        },
        {
            "V9-K Tactical SMG",
            "models/weapon_v9_tactical_smg.glb",
            {0.0f, 0.95f, 1.0f, 1.0f},
            32000,
            true,
            true
        },
        {
            "M10-Breach Shotgun",
            "models/weapon_m10_breach_shotgun.glb",
            {1.0f, 0.32f, 0.04f, 1.0f},
            24000,
            true,
            true
        },
        {
            "AWP-X7 Marksman Sniper",
            "models/weapon_awp_marksman_sniper.glb",
            {0.0f, 0.85f, 1.0f, 1.0f},
            24000,
            true,
            true
        },
        {
            "PX-9 Service Pistol",
            "models/weapon_px_service_pistol.glb",
            {1.0f, 0.08f, 0.12f, 1.0f},
            32000,
            true,
            true
        }
    };
    return assets;
}

} // namespace misfits
