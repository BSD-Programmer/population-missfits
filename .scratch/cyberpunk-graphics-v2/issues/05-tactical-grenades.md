# Add tactical grenade systems

Type: task
Status: resolved
Blocked by: 01

Implement frag, zone, sticky, smoke, and electrical grenades with VR
controller-velocity throws, holographic trajectory preview, distinct
cyberpunk ordnance meshes, deterministic damage/effect rules, and PBR/HDR VFX.

## Acceptance criteria

- Frag and sticky grenades honor their fuses, blast radii, falloff, bounce and
  adhesion rules.
- Zone, smoke and electrical fields honor their radius and duration. Smoke
  suppresses bot target locks; EMP shreds shields, shocks health and slows
  movement by 40%.
- Public gameplay seams allow host tests to verify all five types without an
  OpenXR runtime.
- The right controller exposes cycle, pin/preview, and throw input without
  colliding with weapon fire or standing recalibration.

## Comments

## Answer

Implemented all five grenade types, controller-velocity throwing and cycling,
trajectory/landing preview, distinct PBR ordnance geometry, HDR effects, and
deterministic bounce, adhesion, damage, smoke line-of-sight, zone, and EMP
rules. The expanded host suite verifies every gameplay contract.
