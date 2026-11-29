#pragma once

#include "math3d.h"

namespace misfits {

struct CyberpunkVisualPreset {
    static Color4 combatSkyClear();
    static Color4 editorSkyClear();
    static void neonTwilightSun(Vec3& outDirection, Vec3& outRadiance);
};

} // namespace misfits