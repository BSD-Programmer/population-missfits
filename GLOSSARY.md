# Rebel Citizens Glossary

- **App space**: The active OpenXR world reference space. Rebel Citizens
  prefers `STAGE` and falls back to calibrated `LOCAL`.
- **Combatant hitbox**: The authoritative, visual-model-independent player or
  bot collider: 0.62 m radius, from 0.05 m below the feet to 1.92 m above.
- **District**: The built-in multi-story cyberpunk street-canyon combat map.
- **Operator**: One of the four visual combatant profiles; never a gameplay
  class and never a reason to alter the combatant hitbox.
- **PBR material**: A metallic-roughness material with base color, tangent
  normal, packed occlusion/roughness/metallic (ORM), emissive, and optional
  clearcoat properties.
- **Standing calibration**: The transformation from OpenXR tracking-space poses
  to a floor-relative player rig targeting a 1.68 m standing eye height.
- **Weapon aim pose**: The OpenXR `/input/aim/pose` used for ballistic and
  laser direction. Grip pose remains the hand/held-object pose.
