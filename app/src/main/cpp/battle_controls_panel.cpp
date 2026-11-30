#include "battle_controls_panel.h"
#include "character_skin.h"
#include "hud_bitmap_font.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace misfits {

static const char* kControlLines[] = {
    "QUEST TOUCH CONTROLS",
    "OpenXR: oculus/touch, quest_pro, touch_plus",
    "",
    "MAIN MENU (PAUSE) / Y left",
    "Press Y cycles menus. Stop on",
    "PAUSE+CONTROLS to read this.",
    "Y tabs: HUD,LOCKER,EDITOR,MAPS",
    "HOST,ROADMAP,PAUSE+CONTROLS",
    "",
    "COMBAT (IN-GAME HUD)",
    "Move: left stick (head facing)",
    "Turn: right stick L/R snap 30deg",
    "Jump: right A (on ground)",
    "Fire: right trigger pull",
    "Reload: left X",
    "Next weapon: right B",
    "Climb: grip near wall L/R",
    "Glide: airborne arms out OR",
    "       hold left trigger",
    "",
    "GRENADES",
    "Type: click right stick",
    "Throw: hold L trigger click,",
    "       release to toss",
    "",
    "POINTER / AIM",
    "Right aim pose: gun laser,",
    "shots, grenade arc",
    "",
    "CHARACTER LOCKER",
    "X: cycle skin  B: gender",
    "",
    "MAP EDITOR",
    "B asset  X swatch  R trig place",
    "L grip+A del  A dup",
    "",
    "COMMUNITY MAPS",
    "B next map  X upvote",
    "",
    "HOST / SETTINGS",
    "B FFA/Squad  X low-gravity",
    "",
    "SCROLL: left stick up/down",
    "Meta button: Quest system menu",
};

int BattleControlsPanel::controlLineCount() {
    return static_cast<int>(sizeof(kControlLines) / sizeof(kControlLines[0]));
}

const char* BattleControlsPanel::controlLine(int index) {
    if (index < 0 || index >= controlLineCount()) return "";
    return kControlLines[index];
}

void BattleControlsPanel::appendPauseMenuPanel(
    MeshData& hudMesh,
    const Vec3& panelCenter,
    const Vec3& panelRight,
    const Vec3& panelUp,
    float scrollLineOffset) {
    const float lineStep = HudBitmapFont::lineHeight(kGlyphScale);
    const float panelHalfW = 0.62f;
    const float panelHalfH = 0.42f;
    const Color4 frame{0.08f, 0.18f, 0.32f, 0.92f};
    const Color4 fill{0.03f, 0.06f, 0.11f, 0.88f};
    const Color4 title{0.25f, 0.95f, 1.00f, 1.0f};
    const Color4 body{0.92f, 0.96f, 1.00f, 1.0f};
    const Color4 accent{0.95f, 0.55f, 0.15f, 1.0f};

    CharacterSystem::appendHexPrism(
        hudMesh,
        panelCenter - panelUp * panelHalfH,
        panelCenter + panelUp * panelHalfH,
        panelHalfW,
        panelHalfW,
        panelHalfW * 0.06f,
        panelHalfW * 0.06f,
        fill,
        7);
    CharacterSystem::appendHexPrism(
        hudMesh,
        panelCenter + panelUp * (panelHalfH - 0.01f),
        panelCenter + panelUp * panelHalfH,
        panelHalfW,
        panelHalfW,
        panelHalfW * 0.018f,
        panelHalfW * 0.018f,
        frame,
        7);

    const int totalLines = controlLineCount();
    const int startLine = std::clamp(
        static_cast<int>(std::floor(scrollLineOffset)),
        0,
        std::max(0, totalLines - kVisibleLines));
    const float fractional = scrollLineOffset - static_cast<float>(startLine);

    Vec3 textOrigin =
        panelCenter + panelUp * (panelHalfH - 0.06f) - panelRight * (panelHalfW - 0.08f);
  textOrigin -= panelUp * (fractional * lineStep);

    for (int i = 0; i < kVisibleLines; ++i) {
        const int lineIndex = startLine + i;
        if (lineIndex >= totalLines) break;
        const char* line = kControlLines[lineIndex];
        const bool isTitle = (lineIndex == 0);
        const bool isSection =
            line[0] != '\0' &&
            std::strchr(line, ':') != nullptr &&
            std::strlen(line) < 28;
        const Color4& color = isTitle ? title : (isSection ? accent : body);
        const Vec3 linePos = textOrigin - panelUp * (static_cast<float>(i) * lineStep);
        HudBitmapFont::appendTextLine(hudMesh, line, linePos, panelRight, panelUp, kGlyphScale, color);
    }
}

} // namespace misfits