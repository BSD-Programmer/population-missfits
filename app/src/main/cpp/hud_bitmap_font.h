#pragma once

#include "character_skin.h"

namespace misfits {

// Billboard quads and 5×7 bitmap glyphs for in-world HUD strings (no texture atlas).
class HudBitmapFont {
public:
    static void appendText(
        MeshData& mesh,
        const char* text,
        const Vec3& origin,
        const Vec3& right,
        const Vec3& up,
        float glyphScale,
        const Color4& color,
        float charSpacing = 1.15f);

    static void appendTextLine(
        MeshData& mesh,
        const char* text,
        const Vec3& lineOrigin,
        const Vec3& right,
        const Vec3& up,
        float glyphScale,
        const Color4& color);

    static float lineHeight(float glyphScale);
};

} // namespace misfits