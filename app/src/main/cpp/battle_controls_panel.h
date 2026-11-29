#pragma once

#include "character_skin.h"

namespace misfits {

// Quest Touch bindings as implemented in quest_openxr_main + battle_gameplay (v1.0.9).
class BattleControlsPanel {
public:
    static int controlLineCount();
    static const char* controlLine(int index);

    static void appendPauseMenuPanel(
        MeshData& hudMesh,
        const Vec3& panelCenter,
        const Vec3& panelRight,
        const Vec3& panelUp,
        float scrollLineOffset);

    static constexpr int kVisibleLines = 14;
    static constexpr float kGlyphScale = 0.0115f;
};

} // namespace misfits