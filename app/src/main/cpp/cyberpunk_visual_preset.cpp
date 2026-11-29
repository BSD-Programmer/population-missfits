#include "cyberpunk_visual_preset.h"

namespace misfits {

Color4 CyberpunkVisualPreset::combatSkyClear() {
    return {0.012f, 0.018f, 0.055f, 1.0f};
}

Color4 CyberpunkVisualPreset::editorSkyClear() {
    return {0.02f, 0.03f, 0.07f, 1.0f};
}

void CyberpunkVisualPreset::neonTwilightSun(Vec3& outDirection, Vec3& outRadiance) {
    outDirection = Vec3{-0.32f, -0.78f, -0.54f}.normalized();
    outRadiance = {0.42f, 0.48f, 0.92f};
}

} // namespace misfits